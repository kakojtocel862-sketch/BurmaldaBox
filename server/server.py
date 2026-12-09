#!/usr/bin/env python3
"""Сервер «Мем-Пати»: раздаёт страницы и держит WebSocket /ws (только стандартная библиотека Python 3.8+).

  python3 server.py [порт]        # по умолчанию 8080

  Большой экран (ПК / браузер PS4):  http://IP:порт/
  Телефон (контроллер):              http://IP:порт/play
Все устройства — в одной сети Wi-Fi. Трафик не шифруется: только для домашней сети.
"""
import asyncio, base64, hashlib, json, os, random, socket, struct, sys, time
from game import Room, load_pack

ROOT = os.path.dirname(os.path.abspath(__file__))
WEB = os.path.join(ROOT, "web")
GUID = b"258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
MAX_FRAME = 16 * 1024
ROUTES = {"/": "host.html", "/play": "play.html", "/manifest.json": "manifest.json", "/sw.js": "sw.js",
          "/common.css": "common.css", "/icon.svg": "icon.svg"}
TYPES = {".html": "text/html; charset=utf-8", ".json": "application/json", ".js": "text/javascript",
         ".css": "text/css", ".svg": "image/svg+xml"}
PACK = load_pack(os.path.join(ROOT, "content"))
rooms = {}
PORT = 8080


def lan_ip():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("10.255.255.255", 1)); return s.getsockname()[0]
    except OSError:
        return "127.0.0.1"
    finally:
        s.close()


def frame(op, payload=b""):
    n = len(payload)
    head = struct.pack("!BB", 0x80 | op, n) if n < 126 else struct.pack("!BBH", 0x80 | op, 126, n) if n < 65536 \
        else struct.pack("!BBQ", 0x80 | op, 127, n)
    return head + payload


async def read_frame(reader):
    b1, b2 = await reader.readexactly(2)
    op, masked, n = b1 & 0x0F, b2 & 0x80, b2 & 0x7F
    if n == 126:
        n = struct.unpack("!H", await reader.readexactly(2))[0]
    elif n == 127:
        n = struct.unpack("!Q", await reader.readexactly(8))[0]
    if n > MAX_FRAME:
        raise ValueError("frame too large")
    mask = await reader.readexactly(4) if masked else b""
    data = await reader.readexactly(n)
    if masked:
        data = bytes(c ^ mask[i % 4] for i, c in enumerate(data))
    return b1 & 0x80, op, data


class Conn:
    def __init__(self, writer):
        self.w, self.alive = writer, True

    def push(self, obj):
        if not self.alive:
            return
        try:
            self.w.write(frame(1, json.dumps(obj, ensure_ascii=False, separators=(",", ":")).encode()))
        except Exception:
            self.alive = False


def new_code():
    while True:
        c = "".join(random.choice("ABCDEFGHJKLMNPQRSTUVWXYZ") for _ in range(4))
        if c not in rooms:
            return c


async def serve_ws(reader, writer, headers):
    key = headers.get("sec-websocket-key", "")
    accept = base64.b64encode(hashlib.sha1(key.encode() + GUID).digest()).decode()
    writer.write(("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                  f"Sec-WebSocket-Accept: {accept}\r\n\r\n").encode())
    await writer.drain()
    conn, who = Conn(writer), None
    try:
        while True:
            fin, op, data = await read_frame(reader)
            if op == 0x8:
                break
            if op == 0x9:
                writer.write(frame(0xA, data)); continue
            if op not in (0x1, 0x0) or not fin:
                continue
            try:
                m = json.loads(data.decode())
                assert isinstance(m, dict)
            except Exception:
                continue
            t = m.get("t")
            if who is None:
                if t == "host":
                    room = rooms.get(str(m.get("code", "")).upper())
                    if not room:
                        code = new_code()
                        room = rooms[code] = Room(code, PACK)
                    room.hosts.append(conn); who = ("host", room, None)
                    room.broadcast()
                elif t == "join":
                    room = rooms.get(str(m.get("code", "")).upper().strip())
                    if not room:
                        conn.push({"t": "err", "fatal": True, "msg": "Комнаты с таким кодом нет"}); continue
                    pid, err = room.join(m.get("name"), m.get("pid"), conn)
                    if err:
                        conn.push({"t": "err", "fatal": True, "msg": err}); continue
                    who = ("player", room, pid)
                    conn.push({"t": "joined", "pid": pid, "code": room.code})
                    room.broadcast()
            else:
                room = who[1]; room.touched = time.time()
                (room.on_host(m) if who[0] == "host" else room.on_player(who[2], m))
    except (asyncio.IncompleteReadError, ConnectionError, ValueError):
        pass
    finally:
        conn.alive = False
        if who:
            room = who[1]
            if who[0] == "host":
                if conn in room.hosts:
                    room.hosts.remove(conn)
            else:
                room.leave(who[2], conn)
        writer.close()


async def handle(reader, writer):
    try:
        head = await asyncio.wait_for(reader.readuntil(b"\r\n\r\n"), 10)
    except Exception:
        writer.close(); return
    lines = head.decode("latin1").split("\r\n")
    try:
        method, path, _ = lines[0].split(" ", 2)
    except ValueError:
        writer.close(); return
    headers = {k.strip().lower(): v.strip() for k, _, v in (ln.partition(":") for ln in lines[1:]) if k}
    if headers.get("upgrade", "").lower() == "websocket":
        await serve_ws(reader, writer, headers); return
    p = path.split("?")[0]
    if method == "GET" and p == "/info":      # реальный адрес в сети — его показывает большой экран (он может быть открыт на 127.0.0.1)
        data = json.dumps({"play": f"http://{lan_ip()}:{PORT}/play"}).encode()
        writer.write(("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                      f"Content-Length: {len(data)}\r\nCache-Control: no-store\r\n\r\n").encode() + data)
        try:
            await writer.drain()
        finally:
            writer.close()
        return
    name = ROUTES.get(p)
    fp = os.path.join(WEB, name) if name else None
    if method == "GET" and fp and os.path.isfile(fp):
        data = open(fp, "rb").read()
        ctype = TYPES.get(os.path.splitext(fp)[1], "application/octet-stream")
        writer.write((f"HTTP/1.1 200 OK\r\nContent-Type: {ctype}\r\nContent-Length: {len(data)}\r\n"
                      "Cache-Control: no-store\r\n\r\n").encode() + data)
    else:
        writer.write(b"HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n")
    try:
        await writer.drain()
    finally:
        writer.close()


DISCOVERY_PORT = 48080


class Discovery(asyncio.DatagramProtocol):
    """Отвечает приложению на «MEMEPARTY?» (широковещательный UDP), чтобы не вводить IP вручную."""
    def __init__(self, port):
        self.port = port

    def connection_made(self, transport):
        self.t = transport

    def datagram_received(self, data, addr):
        if data.startswith(b"MEMEPARTY?"):
            self.t.sendto(f"MEMEPARTY!{self.port}".encode(), addr)


async def ticker():
    while True:
        await asyncio.sleep(0.25)
        for code, r in list(rooms.items()):
            try:
                r.tick()
            except Exception as e:                       # ошибка в одной комнате не должна ронять сервер
                print("tick error", code, repr(e))
            if not r.hosts and not r.active() and time.time() - r.touched > 600:
                del rooms[code]


async def main():
    global PORT
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8080
    PORT = port
    server = await asyncio.start_server(handle, "0.0.0.0", port)
    ip = lan_ip()
    print(f"Мем-Пати запущена (вопросов в паке: шуток {len(PACK['jokes'])}, фактов {len(PACK['facts'])}).\n"
          f"  Большой экран:  http://{ip}:{port}/\n  Телефон:        http://{ip}:{port}/play\n  Приложения на телефоне и ТВ найдут сервер сами (UDP {DISCOVERY_PORT}).\nCtrl+C — остановить.")
    asyncio.create_task(ticker())
    try:
        await asyncio.get_running_loop().create_datagram_endpoint(
            lambda: Discovery(port), local_addr=("0.0.0.0", DISCOVERY_PORT), allow_broadcast=True)
    except OSError as e:
        print("автопоиск отключён (UDP %d занят): %s" % (DISCOVERY_PORT, e))
    async with server:
        await server.serve_forever()


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        pass
