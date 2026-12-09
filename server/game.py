"""Логика игры «Мем-Пати» (рабочее название): комнаты, фазы, подсчёт очков.
Три режима: «Шутки» (ответы + голосование), «Блеф» (ложные ответы на факт), «Жми-жми» (мини-игра).
Сервер — единственный источник правды; хост и телефоны только показывают состояние."""
import glob, json, os, random, re, time

MIN_PLAYERS, MAX_PLAYERS = 3, 8
COLORS = ["#ff5d8f", "#ffd23f", "#3ddc97", "#4cc9f0", "#b388ff", "#ff9f1c", "#6ee7b7", "#f87171"]
SPEED = float(os.environ.get("PARTY_SPEED", "1"))   # для тестов: 0.05 = всё в 20 раз быстрее

MODES = {
    "mix":   {"title": "Микс",   "list": ["jokes", "bluff", "tap", "jokes"]},
    "jokes": {"title": "Шутки",  "list": ["jokes", "jokes", "jokes"]},
    "bluff": {"title": "Блеф",   "list": ["bluff", "bluff", "bluff"]},
}
KINDS = {
    "jokes": ("ШУТКИ", "Отвечай смешнее остальных — все голосуют за лучший ответ"),
    "bluff": ("БЛЕФ", "Придумай ложный ответ так, чтобы поверили. Угадай настоящий"),
    "tap":   ("ЖМИ-ЖМИ", "10 секунд жми на кнопку как можно быстрее"),
}


def T(s): return s * SPEED
def norm(s): return re.sub(r"\W+", "", (s or "").lower().replace("ё", "е"))
def clean(s, n): return re.sub(r"\s+", " ", str(s or "")).strip()[:n]


def load_pack(folder):
    pack = {"jokes": [], "facts": []}
    for f in sorted(glob.glob(os.path.join(folder, "*.json"))):
        try:
            d = json.load(open(f, encoding="utf-8"))
        except Exception as e:
            print("пак пропущен:", f, e); continue
        pack["jokes"] += [x for x in d.get("jokes", []) if isinstance(x, str) and x.strip()]
        for x in d.get("facts", []):
            if isinstance(x, dict) and x.get("q") and x.get("a"):
                pack["facts"].append({"q": x["q"], "a": x["a"], "d": [z for z in x.get("d", []) if isinstance(z, str)]})
    return pack


class Room:
    def __init__(s, code, pack):
        s.code, s.pack = code, pack
        s.players, s.hosts = {}, []
        s.vip = None
        s.used = set()
        s.touched = time.time()
        s.last_push = 0
        s.reset()

    def reset(s):
        s.phase, s.deadline, s.d = "lobby", 0, {}
        s.playlist, s.ri, s.mode = [], 0, "mix"
        for p in s.players.values():
            p["score"] = p["delta"] = 0

    # ---------- вспомогательное ----------
    def active(s): return [pid for pid, p in s.players.items() if p["conn"]]
    def name(s, pid): return s.players[pid]["name"] if pid in s.players else "—"
    def mult(s): return 2 if len(s.playlist) >= 3 and s.ri == len(s.playlist) - 1 else 1

    def plist(s):
        return [{"id": pid, "name": p["name"], "color": p["color"], "score": p["score"], "delta": p["delta"],
                 "online": bool(p["conn"]), "vip": pid == s.vip} for pid, p in s.players.items()]

    def board(s):
        return sorted(s.plist(), key=lambda x: -x["score"])

    def pick(s, key, n):
        src = s.pack[key]
        key_of = (lambda x: x) if key == "jokes" else (lambda x: x["q"])
        free = [x for x in src if (key, key_of(x)) not in s.used]
        if len(free) < n:
            s.used = {u for u in s.used if u[0] != key}
            free = list(src)
        random.shuffle(free)
        out = free[:n]
        for x in out:
            s.used.add((key, key_of(x)))
        return out

    def add(s, pid, pts):
        if pid in s.players and pts:
            s.players[pid]["score"] += pts
            s.players[pid]["delta"] += pts

    # ---------- рассылка ----------
    def stamp(s, v):
        v.update(now=int(time.time() * 1000), deadline=int(s.deadline * 1000) if s.deadline else 0,
                 phase=s.phase, code=s.code, round=s.ri + 1, rounds=len(s.playlist), mult=s.mult() if s.playlist else 1)
        return v

    def broadcast(s):
        hv = s.stamp(s.host_view())
        for h in list(s.hosts):
            h.push(hv)
        for p in s.players.values():
            if p["conn"]:
                p["conn"].push(s.stamp(s.player_view(p)))

    def go(s, phase, secs=None, d=None):
        s.phase, s.d = phase, d if d is not None else {}
        s.deadline = time.time() + T(secs) if secs else 0
        s.broadcast()

    # ---------- подключение ----------
    def join(s, name, pid, conn):
        name = clean(name, 14)
        if pid and pid in s.players:
            p = s.players[pid]; p["conn"] = conn
            return pid, None
        if not name:
            return None, "Введите имя"
        if s.phase != "lobby":
            return None, "Игра уже идёт — дождитесь следующей"
        if len(s.players) >= MAX_PLAYERS:
            return None, "Комната заполнена"
        base, k = name, 2
        while any(p["name"].lower() == name.lower() for p in s.players.values()):
            name = f"{base} {k}"; k += 1
        pid = "p%04x" % random.randrange(65536)
        while pid in s.players:
            pid = "p%04x" % random.randrange(65536)
        s.players[pid] = {"id": pid, "name": name, "color": COLORS[len(s.players) % len(COLORS)],
                          "score": 0, "delta": 0, "conn": conn}
        if not s.vip:
            s.vip = pid
        return pid, None

    def leave(s, pid, conn):
        p = s.players.get(pid)
        if p and p["conn"] is conn:
            p["conn"] = None
            if s.vip == pid:
                nxt = s.active()
                if nxt:
                    s.vip = nxt[0]
            if s.phase == "lobby":     # в лобби вышедший исчезает совсем
                del s.players[pid]
                if s.vip == pid:
                    s.vip = next(iter(s.players), None)
            s.broadcast()

    # ---------- сообщения ----------
    def on_host(s, m):
        if m.get("t") == "skip":
            s.skip()

    def skip(s):
        if s.phase in ("intro", "j_reveal", "b_reveal", "tap_ready", "tap_result", "scores"):
            s.advance()

    def on_player(s, pid, m):
        t, ph, d = m.get("t"), s.phase, s.d
        if t == "start" and ph == "lobby" and pid == s.vip:
            if len(s.players) < MIN_PLAYERS:
                return s.err(pid, f"Нужно минимум {MIN_PLAYERS} игрока")
            s.mode = m.get("mode") if m.get("mode") in MODES else "mix"
            s.playlist, s.ri = list(MODES[s.mode]["list"]), 0
            return s.begin_round()
        if t == "skip" and pid == s.vip:
            return s.skip()
        if t == "again" and pid == s.vip and ph == "final":
            s.reset(); return s.broadcast()
        if t == "answer" and ph == "j_write":
            try:
                mt = d["m"][int(m.get("i"))]
            except (ValueError, TypeError, IndexError):
                return
            text = clean(m.get("text"), 70)
            if pid in mt["who"] and text:
                mt["ans"][pid] = text
                s.broadcast()
        elif t == "vote" and ph == "j_vote":
            mt = d["m"][d["k"]]
            try:
                tgt = mt["order"][int(m.get("c"))]
            except (ValueError, TypeError, IndexError):
                return
            if pid not in mt["who"] and pid not in mt["votes"]:
                mt["votes"][pid] = tgt
                s.broadcast()
        elif t == "fake" and ph == "b_write":
            q = d["qs"][d["k"]]; text = clean(m.get("text"), 40)
            if not text:
                return
            if norm(text) == norm(q["a"]):
                return s.err(pid, "Это и есть правда! Придумай ложный вариант")
            q["fakes"][pid] = text
            s.broadcast()
        elif t == "pick" and ph == "b_pick":
            q = d["qs"][d["k"]]
            try:
                o = q["opts"][int(m.get("i"))]
            except (ValueError, TypeError, IndexError):
                return
            if pid not in o["authors"] and pid not in q["picks"]:
                q["picks"][pid] = int(m["i"])
                s.broadcast()
        elif t == "tap" and ph == "tap_go":
            d["taps"][pid] = d["taps"].get(pid, 0) + max(1, min(5, int(m.get("n", 1) or 1)))

    def err(s, pid, msg):
        p = s.players.get(pid)
        if p and p["conn"]:
            p["conn"].push({"t": "err", "msg": msg})

    # ---------- такт ----------
    def done(s):
        ph, d, act = s.phase, s.d, s.active()
        if not act:
            return False
        if ph == "j_write":
            return all(all(p in mt["ans"] or p not in act for p in mt["who"]) for mt in d["m"])
        if ph == "j_vote":
            mt = d["m"][d["k"]]
            return all(p in mt["votes"] for p in act if p not in mt["who"])
        if ph == "b_write":
            return all(p in d["qs"][d["k"]]["fakes"] for p in act)
        if ph == "b_pick":
            return all(p in d["qs"][d["k"]]["picks"] for p in act)
        return False

    def tick(s):
        t = time.time()
        if s.phase in ("lobby", "final"):
            return
        if s.deadline and t >= s.deadline:
            return s.advance()
        if s.done():
            return s.advance()
        if s.phase == "tap_go" and t - s.last_push > 0.4:
            s.last_push = t
            hv = s.stamp(s.host_view())
            for h in list(s.hosts):
                h.push(hv)
            for pid, p in s.players.items():
                if p["conn"]:
                    p["conn"].push(s.stamp(s.player_view(p)))

    def advance(s):
        f = getattr(s, "adv_" + s.phase, None)
        if f:
            f()

    # ---------- раунды ----------
    def begin_round(s):
        for p in s.players.values():
            p["delta"] = 0
        kind = s.playlist[s.ri]
        s.go("intro", 5, {"kind": kind})

    def adv_intro(s):
        {"jokes": s.j_start, "bluff": s.b_question, "tap": s.t_start}[s.d["kind"]]()

    # --- Шутки ---
    def j_start(s):
        pids = list(s.players); random.shuffle(pids); n = len(pids)
        prompts = s.pick("jokes", n)
        m = [{"prompt": prompts[i], "who": [pids[i], pids[(i + 1) % n]], "ans": {}, "votes": {}} for i in range(n)]
        s.go("j_write", 75, {"m": m, "k": -1})

    def adv_j_write(s): s.j_next()

    def j_next(s):
        d = s.d; k = d["k"] + 1
        while k < len(d["m"]) and not d["m"][k]["ans"]:
            k += 1
        if k >= len(d["m"]):
            return s.to_scores()
        d["k"] = k; mt = d["m"][k]
        mt["order"] = [p for p in mt["who"] if p in mt["ans"]]
        random.shuffle(mt["order"])
        if len(mt["order"]) < 2:        # соперник не ответил — победа без голосования
            return s.j_reveal()
        s.go("j_vote", 25, d)

    def adv_j_vote(s): s.j_reveal()

    def j_reveal(s):
        d = s.d; mt = d["m"][d["k"]]; mult = s.mult()
        voters = [p for p in s.players if p not in mt["who"]]
        V = len(voters); res = []; gains = {}
        for pid in mt["order"]:
            vs = [v for v, c in mt["votes"].items() if c == pid]
            solo = len(mt["order"]) < 2
            pts = 500 if solo else (round(1000 * len(vs) / V / 10) * 10 if V else 0)
            bonus = V >= 2 and not solo and len(vs) == V
            tot = (pts + (250 if bonus else 0)) * mult
            gains[pid] = tot; s.add(pid, tot)
            res.append({"pid": pid, "name": s.name(pid), "color": s.players[pid]["color"], "text": mt["ans"][pid],
                        "votes": len(vs), "points": tot, "bonus": bool(bonus), "solo": solo})
        d["res"], d["gains"] = res, gains
        s.go("j_reveal", 7, d)

    def adv_j_reveal(s): s.j_next()

    # --- Блеф ---
    def b_question(s, k=0):
        if k == 0:
            facts = s.pick("facts", 2)
            qs = [{"q": f["q"], "a": f["a"], "decoys": f["d"], "fakes": {}, "picks": {}} for f in facts]
            d = {"qs": qs, "k": 0}
        else:
            d = s.d; d["k"] = k
        s.go("b_write", 45, d)

    def adv_b_write(s):
        d = s.d; q = d["qs"][d["k"]]
        opts = {norm(q["a"]): {"text": q["a"], "authors": [], "truth": True}}
        for pid, text in q["fakes"].items():
            o = opts.setdefault(norm(text), {"text": text, "authors": [], "truth": False})
            if not o["truth"]:
                o["authors"].append(pid)
        for dc in q["decoys"]:
            if norm(dc) not in opts and len(opts) < len(s.players) + 3:
                opts[norm(dc)] = {"text": dc, "authors": [], "truth": False, "game": True}
        q["opts"] = list(opts.values()); random.shuffle(q["opts"])
        s.go("b_pick", 30, d)

    def adv_b_pick(s):
        d = s.d; q = d["qs"][d["k"]]; mult = s.mult(); gains = {}
        for pid, i in q["picks"].items():
            o = q["opts"][i]
            if o["truth"]:
                gains[pid] = gains.get(pid, 0) + 500 * mult
            for a in o["authors"]:
                gains[a] = gains.get(a, 0) + 250 * mult
        for pid, g in gains.items():
            s.add(pid, g)
        d["gains"] = gains
        s.go("b_reveal", 9, d)

    def adv_b_reveal(s):
        k = s.d["k"] + 1
        s.b_question(k) if k < len(s.d["qs"]) else s.to_scores()

    # --- Жми-жми ---
    def t_start(s):
        s.go("tap_ready", 3, {"taps": {p: 0 for p in s.players}})

    def adv_tap_ready(s):
        s.go("tap_go", 10, s.d)

    def adv_tap_go(s):
        d = s.d; mult = s.mult()
        ranking = sorted(s.players, key=lambda p: -d["taps"].get(p, 0))
        table = [600, 400, 250]; gains = {}
        for i, pid in enumerate(ranking):
            if d["taps"].get(pid, 0) > 0:
                gains[pid] = (table[i] if i < len(table) else 100) * mult
                s.add(pid, gains[pid])
        d["gains"], d["rank"] = gains, ranking
        s.go("tap_result", 7, d)

    def adv_tap_result(s): s.to_scores()

    # --- итоги ---
    def to_scores(s):
        s.go("scores", 9, {})

    def adv_scores(s):
        s.ri += 1
        if s.ri >= len(s.playlist):
            s.ri = len(s.playlist) - 1
            s.go("final", None, {})
        else:
            s.begin_round()

    # ---------- что видят экраны ----------
    def host_view(s):
        ph, d = s.phase, s.d
        v = {"t": "state", "role": "host", "players": s.plist(), "vip": s.vip, "kinds": KINDS}
        if ph == "lobby":
            v.update(minp=MIN_PLAYERS, maxp=MAX_PLAYERS, modes={k: m["title"] for k, m in MODES.items()})
        elif ph == "intro":
            v["kind"] = d["kind"]
        elif ph == "j_write":
            act = s.active()
            v.update(done=sum(all(p in mt["ans"] for mt in d["m"] if p in mt["who"]) for p in act), total=len(act))
        elif ph == "j_vote":
            mt = d["m"][d["k"]]; voters = [p for p in s.active() if p not in mt["who"]]
            v.update(prompt=mt["prompt"], answers=[mt["ans"][p] for p in mt["order"]],
                     voted=sum(p in mt["votes"] for p in voters), need=len(voters), n=d["k"] + 1, of=len(d["m"]))
        elif ph == "j_reveal":
            v.update(prompt=d["m"][d["k"]]["prompt"], res=d["res"])
        elif ph == "b_write":
            q = d["qs"][d["k"]]; act = s.active()
            v.update(q=q["q"], done=sum(p in q["fakes"] for p in act), total=len(act), n=d["k"] + 1, of=len(d["qs"]))
        elif ph == "b_pick":
            q = d["qs"][d["k"]]; act = s.active()
            v.update(q=q["q"], options=[o["text"] for o in q["opts"]], picked=sum(p in q["picks"] for p in act), need=len(act))
        elif ph == "b_reveal":
            q = d["qs"][d["k"]]
            opts = []
            for i, o in enumerate(q["opts"]):
                opts.append({"text": o["text"], "truth": o["truth"],
                             "by": [s.name(a) for a in o["authors"]] or (["ИГРА"] if not o["truth"] else []),
                             "pickers": [s.name(p) for p, j in q["picks"].items() if j == i]})
            v.update(q=q["q"], truth=q["a"], opts=opts,
                     gains=[{"name": s.name(p), "points": g} for p, g in sorted(d["gains"].items(), key=lambda x: -x[1])])
        elif ph in ("tap_go", "tap_ready", "tap_result"):
            taps = d["taps"]
            v["tap"] = [{"name": p["name"], "color": p["color"], "taps": taps.get(pid, 0), "points": d.get("gains", {}).get(pid, 0)}
                        for pid, p in s.players.items()]
            v["tap"].sort(key=lambda x: -x["taps"])
        elif ph in ("scores", "final"):
            v["board"] = s.board()
        return v

    def player_view(s, p):
        pid, ph, d = p["id"], s.phase, s.d
        v = {"t": "state", "role": "player", "you": {"id": pid, "name": p["name"], "color": p["color"], "score": p["score"]},
             "vip": pid == s.vip, "count": len(s.players), "kinds": KINDS}
        if ph == "lobby":
            v.update(canStart=len(s.players) >= MIN_PLAYERS, minp=MIN_PLAYERS,
                     modes={k: m["title"] for k, m in MODES.items()})
        elif ph == "intro":
            v["kind"] = d["kind"]
        elif ph == "j_write":
            v["prompts"] = [{"i": i, "text": mt["prompt"], "mine": mt["ans"].get(pid, "")}
                            for i, mt in enumerate(d["m"]) if pid in mt["who"]]
        elif ph == "j_vote":
            mt = d["m"][d["k"]]
            v.update(prompt=mt["prompt"], voter=pid not in mt["who"], answers=[mt["ans"][x] for x in mt["order"]],
                     voted=pid in mt["votes"], choice=next((i for i, x in enumerate(mt["order"]) if mt["votes"].get(pid) == x), -1))
        elif ph == "j_reveal":
            v["gain"] = d["gains"].get(pid, 0)
        elif ph == "b_write":
            q = d["qs"][d["k"]]
            v.update(q=q["q"], submitted=q["fakes"].get(pid, ""))
        elif ph == "b_pick":
            q = d["qs"][d["k"]]
            v.update(q=q["q"], picked=q["picks"].get(pid, -1),
                     options=[{"i": i, "text": o["text"], "mine": pid in o["authors"]} for i, o in enumerate(q["opts"])])
        elif ph == "b_reveal":
            q = d["qs"][d["k"]]
            v.update(truth=q["a"], gain=d["gains"].get(pid, 0), correct=q["picks"].get(pid, -1) >= 0 and q["opts"][q["picks"][pid]]["truth"])
        elif ph in ("tap_ready", "tap_go", "tap_result"):
            v.update(taps=d["taps"].get(pid, 0), gain=d.get("gains", {}).get(pid, 0))
        if ph in ("scores", "final"):
            b = s.board()
            v.update(rank=1 + [x["id"] for x in b].index(pid), delta=p["delta"])
        return v
