"""Прогон целой игры ботами по WebSocket: python3 tests/bots.py [порт] [игроков]  (сервер: PARTY_SPEED=0.1 python3 server.py)."""
import asyncio, base64, json, os, random, struct, sys

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8080
N = int(sys.argv[2]) if len(sys.argv) > 2 else 4
MODE = sys.argv[3] if len(sys.argv) > 3 else "mix"

class WS:
    async def open(self):
        self.r, self.w = await asyncio.open_connection("127.0.0.1", PORT)
        key = base64.b64encode(os.urandom(16)).decode()
        self.w.write(f"GET /ws HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n".encode())
        await self.r.readuntil(b"\r\n\r\n"); return self
    def send(self, o):
        d = json.dumps(o, ensure_ascii=False).encode(); m = os.urandom(4); n = len(d)
        h = bytes([0x81, 0x80 | n]) if n < 126 else bytes([0x81, 0xFE]) + struct.pack("!H", n)
        self.w.write(h + m + bytes(c ^ m[i % 4] for i, c in enumerate(d)))
    async def recv(self):
        b1, b2 = await self.r.readexactly(2); n = b2 & 0x7F
        if n == 126: n = struct.unpack("!H", await self.r.readexactly(2))[0]
        elif n == 127: n = struct.unpack("!Q", await self.r.readexactly(8))[0]
        return json.loads(await self.r.readexactly(n))

seen, log = [], []
async def host():
    ws = await (WS().open()); ws.send({"t": "host"}); code = None
    while True:
        m = await ws.recv()
        if m.get("t") != "state": continue
        code = code or m["code"]
        if not seen or seen[-1] != m["phase"]: seen.append(m["phase"])
        if m["phase"] == "final":
            log.append(m["board"]); return
        if m["phase"] == "lobby" and "code" not in host.__dict__: host.code = m["code"]

async def player(i, code, ready):
    ws = await (WS().open()); name = f"Бот{i}"; ws.send({"t": "join", "code": code, "name": name}); answered = set()
    while True:
        m = await ws.recv()
        if m.get("t") == "err": log.append(("ERR", name, m)); continue
        if m.get("t") != "state": continue
        ph = m["phase"]
        if ph == "lobby" and m["vip"] and m["canStart"]:
            await asyncio.sleep(0.3); ws.send({"t": "start", "mode": MODE}); continue
        key = (ph, json.dumps(m.get("prompts") or m.get("q") or m.get("prompt") or ""), m["round"])
        if ph == "j_write":
            for p in m["prompts"]:
                if (p["i"], m["round"]) not in answered:
                    answered.add((p["i"], m["round"])); ws.send({"t": "answer", "i": p["i"], "text": f"ответ {name} №{p['i']}"})
        elif ph == "j_vote" and m["voter"] and not m["voted"]:
            ws.send({"t": "vote", "c": random.randrange(len(m["answers"]))})
        elif ph == "b_write" and not m["submitted"]:
            ws.send({"t": "fake", "text": f"ложь {name}"})
        elif ph == "b_pick" and m["picked"] < 0:
            ws.send({"t": "pick", "i": random.choice([o["i"] for o in m["options"] if not o["mine"]])})
        elif ph == "tap_go":
            for _ in range(random.randint(5, 20)): ws.send({"t": "tap", "n": 1})
        elif ph == "final": return

async def main():
    if os.environ.get('BOT_CODE'):
        await asyncio.gather(*[player(i, os.environ['BOT_CODE'], None) for i in range(N)]); return
    ws = await (WS().open()); ws.send({"t": "host"})
    while True:
        m = await ws.recv()
        if m.get("t") == "state": code = m["code"]; break
    async def hostloop():
        while True:
            m = await ws.recv()
            if m.get("t") != "state": continue
            if not seen or seen[-1] != m["phase"]: seen.append(m["phase"])
            if m["phase"] == "final": log.append(m["board"]); return
    ht = asyncio.create_task(hostloop())
    ps = [asyncio.create_task(player(i, code, None)) for i in range(N)]
    await asyncio.wait_for(asyncio.gather(ht, *ps), timeout=120)
    print("фазы:", " → ".join(seen))
    print("итог:", [(x["name"], x["score"]) for x in log[-1]])
    errors = [l for l in log if isinstance(l, tuple)]
    print("ошибки:", errors)
    if errors or seen[-1:] != ["final"]:
        sys.exit(1)      # чтобы GitHub Actions отметил прогон красным

asyncio.run(main())
