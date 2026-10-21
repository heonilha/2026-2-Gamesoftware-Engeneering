"""Simulated world that speaks the monitoring protocol.

Use it to check the dashboard without building the game, or to stand in for the other
worlds that will later be integrated (each one connects with its own world id).

    python fake_world.py                         # world "mountain-town": 2 villages + 1 field
    python fake_world.py --world harbor --villages 1 --fields 2
    python fake_world.py --open-world            # like the game now: 5 villages with moods + rumor spread
"""

import argparse
import json
import math
import os
import random
import socket
import time

NAMES = ["김민수", "이서연", "박지훈", "최수아", "정우진", "한지민", "오세훈", "윤하늘", "장미래", "송바다"]
ROLES = ["elder", "neighbour", "neighbour", "walker", "walker", "walker"]
MOBS = [("slime", "슬라임", 1, False, 18), ("mushroom", "버섯돌이", 2, False, 10),
        ("boar", "멧돼지", 3, False, 6), ("king", "왕슬라임", 5, True, 1)]
MOB_STATES = ["idle", "wander", "wander", "chase", "windup", "attack", "recover", "return"]


class Village:
    def __init__(self, zid, name, rng):
        self.id, self.name, self.rng = zid, name, rng
        self.npcs = []
        for i in range(rng.randint(5, 8)):
            self.npcs.append({
                "id": "npc%d" % i, "name": rng.choice(NAMES), "role": ROLES[min(i, len(ROLES) - 1)],
                "state": "idle", "x": rng.uniform(10, 90), "y": rng.uniform(10, 90), "facing": "down",
                "player_dist": 0.0, "affinity": rng.randint(-3, 8), "tone": rng.choice(["", "friendly", "polite", "cold"]),
                "greeted": rng.random() < 0.5, "memories": [],
            })

    def step(self, dt, events):
        for n in self.npcs:
            r = self.rng.random()
            if r < 0.05:
                n["state"] = self.rng.choice(["idle", "walking", "walking", "resting", "talking"])
            if n["state"] == "walking":
                a = self.rng.uniform(0, math.tau)
                n["x"] = min(100, max(0, n["x"] + math.cos(a) * dt * 1.4))
                n["y"] = min(100, max(0, n["y"] + math.sin(a) * dt * 1.4))
            if r > 0.995:
                d = self.rng.choice([-1, 1, 2, 3])
                n["affinity"] += d
                events.append(("npc.affinity", {"zone": self.id, "npc": n["id"], "delta": d,
                                                "affinity": n["affinity"], "tone": n["tone"]}))

    def report(self, active):
        st = [n["state"] for n in self.npcs]
        res = [n for n in self.npcs if n["role"] != "walker"]
        return {
            "id": self.id, "name": self.name, "kind": "village", "active": active,
            "summary": {
                "npcs": len(self.npcs), "residents": len(res), "walkers": len(self.npcs) - len(res),
                "talking": st.count("talking"), "walking": st.count("walking"),
                "idle": len(st) - st.count("talking") - st.count("walking"),
                "greeted": sum(n["greeted"] for n in res),
                "avg_affinity": sum(n["affinity"] for n in res) / max(1, len(res)),
                "mode": "explore", "mobs": 0,
            },
            "player": {"x": 50.0, "y": 50.0},
            "npcs": self.npcs,
        }


class Field:
    def __init__(self, zid, name, rng):
        self.id, self.name, self.rng = zid, name, rng
        self.kills = {}
        self.mobs = []
        for mid, _, _, _, count in MOBS:
            for _ in range(count):
                self.mobs.append({"type": mid, "state": "wander", "hp": 1.0, "max_hp": 1.0,
                                  "x": rng.uniform(5, 107), "y": rng.uniform(5, 107)})
        for m in self.mobs:
            m["max_hp"] = m["hp"] = {"slime": 22.0, "mushroom": 40.0, "boar": 70.0, "king": 220.0}[m["type"]]

    def step(self, dt, events):
        for m in self.mobs:
            if m["state"] == "dead":
                m["respawn_in"] -= dt
                if m["respawn_in"] <= 0:
                    m.pop("respawn_in")
                    m["state"], m["hp"] = "wander", m["max_hp"]
                continue
            if self.rng.random() < 0.04:
                m["state"] = self.rng.choice(MOB_STATES)
            if m["state"] in ("chase", "attack") and self.rng.random() < 0.08:
                m["hp"] -= m["max_hp"] * self.rng.uniform(0.1, 0.4)
                if m["hp"] <= 0:
                    m["hp"], m["state"], m["respawn_in"] = 0.0, "dead", self.rng.uniform(8, 16)
                    self.kills[m["type"]] = self.kills.get(m["type"], 0) + 1
                    events.append(("monster.killed", {"zone": self.id, "monster": m["type"],
                                                          "monster_name": dict((t[0], t[1]) for t in MOBS)[m["type"]]}))
            m["x"] = min(110, max(2, m["x"] + self.rng.uniform(-1, 1) * dt))
            m["y"] = min(110, max(2, m["y"] + self.rng.uniform(-1, 1) * dt))

    def report(self, active):
        alive = [m for m in self.mobs if m["state"] != "dead"]
        engaged = [m for m in alive if m["state"] in ("chase", "windup", "attack")]
        types = []
        for mid, name, lvl, elite, _ in MOBS:
            ms = [m for m in self.mobs if m["type"] == mid]
            types.append({"id": mid, "name": name, "level": lvl, "elite": elite, "total": len(ms),
                          "alive": sum(m["state"] != "dead" for m in ms),
                          "engaged": sum(m in engaged for m in ms), "kills": self.kills.get(mid, 0)})
        return {
            "id": self.id, "name": self.name, "kind": "field", "active": active, "seed": 4242,
            "summary": {"npcs": 0, "mobs": len(self.mobs), "mobs_alive": len(alive),
                        "mobs_dead": len(self.mobs) - len(alive), "mobs_engaged": len(engaged),
                        "elites_alive": sum(m["type"] == "king" for m in alive),
                        "kills": sum(self.kills.values()), "chests": 4, "chests_opened": 1,
                        "drops_on_ground": 3, "play_time": 0.0, "goal_level": 5, "cleared": False},
            "player": {"x": 56.0, "y": 56.0, "dead": False},
            "mob_types": types,
            "mobs": self.mobs,
        }


OPEN_VILLAGES = [("haetsal", "햇살마을", 144, 144, 0.55, 72, 72, 58), ("solbaram", "솔바람마을", 70, 70, 0.3, 78, 55, 45),
                 ("mulangae", "물안개마을", 214, 74, 0.8, 66, 70, 55), ("jangteo", "장터마을", 218, 218, 0.75, 64, 76, 62),
                 ("doldam", "돌담마을", 74, 214, 0.45, 74, 50, 38)]
RUMOR_TYPES = [("murder", -1, -34, -14, -48), ("assault", -0.6, -14, -4, -24), ("monster_hunt", 0.5, 9, 3, 12),
               ("slain_by_monster", -0.7, -24, -10, 0), ("rescue", 0.8, 8, 12, 30), ("elite_slain", 1, 18, 16, 32)]
SUBJECTS = [("햇살마을 새내기", True), ("붉은늑대", False), ("바람검객", False), ("수호기사", False)]


class OpenWorld:
    """Stand-in for the game's open world: villages whose mood follows rumors spreading between them."""

    def __init__(self, rng):
        self.rng = rng
        self.rumors = []   # dict(id, type, valence, effects, subject, about_player, origin, heat, age, awareness[5], ...)
        self.villages = [dict(id=v[0], name=v[1], x=v[2], y=v[3], gossip=v[4], base=(v[5], v[6], v[7]), alive=20) for v in OPEN_VILLAGES]
        self.next_id = 0

    def step(self, dt, events):
        if self.rng.random() < 0.06:
            t = self.rng.choice(RUMOR_TYPES)
            subj = self.rng.choice(SUBJECTS)
            origin = self.rng.randrange(5)
            aw = [0.0] * 5
            aw[origin] = self.rng.uniform(0.1, 0.25)
            r = dict(id=self.next_id, type=t[0], valence=t[1], fx=t[2:], subject=subj[0], about_player=subj[1],
                     origin=origin, heat=1.0, age=0.0, awareness=aw, versions=0, max_exaggeration=0, misattributed=False)
            self.next_id += 1
            self.rumors.append(r)
            v = self.villages[origin]
            events.append(("rumor.born", {"zone": "village." + v["id"], "rumor": r["id"], "rumor_type": t[0], "subject": subj[0],
                                          "victim": "", "place": v["name"], "witnesses": self.rng.randint(1, 4)}))
            if t[0] == "murder":
                v["alive"] = max(10, v["alive"] - 1)
        for r in self.rumors:
            r["age"] += dt
            r["heat"] *= 0.5 ** (dt / 180.0)
            for i, v in enumerate(self.villages):
                a = r["awareness"][i]
                if a > 0:
                    grow = v["gossip"] * r["heat"] * 0.05 * (1 - a)
                    r["awareness"][i] = min(1.0, a + grow)
                elif r["heat"] > 0.2 and self.rng.random() < 0.01 * (2 if i == 0 or r["origin"] == 0 else 1):
                    r["awareness"][i] = 0.05   # a carrier brought it here
                    events.append(("rumor.arrived", {"zone": "village." + v["id"], "rumor": r["id"], "rumor_type": r["type"],
                                                     "subject": r["subject"], "origin": self.villages[r["origin"]]["id"],
                                                     "delay": r["age"]}))
            if self.rng.random() < 0.01 and r["valence"] < 0:
                r["versions"] += 1
                r["max_exaggeration"] = min(3, r["max_exaggeration"] + 1)
        self.rumors = [r for r in self.rumors if r["heat"] > 0.03][-30:]
        for v in self.villages:
            if v["alive"] < 20 and self.rng.random() < 0.01:
                v["alive"] += 1

    def mood(self, i):
        v = self.villages[i]
        safety, cheer, trust = v["base"]
        buzz = 0.0
        for r in self.rumors:
            a = r["awareness"][i]
            w = a * (0.35 + 0.65 * r["heat"])
            safety += r["fx"][0] * w
            cheer += r["fx"][1] * w
            if r["about_player"]:
                trust += r["fx"][2] * w
            buzz += r["heat"] * a * 100
        cheer -= (1 - v["alive"] / 20) * 35
        clamp = lambda x: max(0.0, min(100.0, x))
        safety, cheer, trust = clamp(safety), clamp(cheer), clamp(trust)
        key = "fear" if safety < 28 else "uneasy" if safety < 45 or buzz > 140 else "lively" if cheer > 66 and safety > 60 else "calm"
        label = {"fear": "흉흉함", "uneasy": "불안" if safety < 45 else "술렁임", "lively": "활기참", "calm": "평온"}[key]
        return safety, cheer, trust, buzz, key, label

    def report(self, active):
        zones = []
        for i, v in enumerate(self.villages):
            safety, cheer, trust, buzz, key, label = self.mood(i)
            npcs = [{"id": "%s.%d" % (v["id"], k), "name": "주민 %d" % (k + 1), "role": self.rng.choice(["farmer", "elder", "kid", "youth", "guard"]),
                     "special": False, "state": self.rng.choice(["idle", "walking", "chatting", "idle"]),
                     "x": v["x"] + self.rng.uniform(-12, 12), "y": v["y"] + self.rng.uniform(-12, 12), "away": False, "hp": 70,
                     "knows": self.rng.randint(0, 4), "player_dist": 50.0, "affinity": 0, "greeted": False, "talks_about": "", "memories": []}
                    for k in range(v["alive"])]
            zones.append({
                "id": "village." + v["id"], "name": v["name"], "kind": "village", "active": active, "theme": "farm",
                "summary": {"npcs": v["alive"], "residents": 20, "dead": 20 - v["alive"], "specials": 0, "guards": 2,
                            "talking": 0, "chatting": sum(n["state"] == "chatting" for n in npcs), "walking": sum(n["state"] == "walking" for n in npcs),
                            "fleeing": 0, "carriers_away": self.rng.randint(0, 1), "mobs": 0, "visited": i == 0, "player_inside": i == 0,
                            "mood": label, "mood_key": key, "safety": safety, "cheer": cheer, "trust": trust, "buzz": buzz,
                            "rumors_known": sum(r["awareness"][i] > 0 for r in self.rumors), "gossip": v["gossip"], "distort": 0.3},
                "bounds": {"x": v["x"], "y": v["y"], "r": 16},
                "player": {"x": 144.0, "y": 146.0},
                "npcs": npcs,
                "rumors": [{"id": r["id"], "type": r["type"], "subject": r["subject"], "about_player": r["about_player"],
                            "valence": r["valence"], "heat": r["heat"], "awareness": r["awareness"][i], "belief": 0.8}
                           for r in self.rumors if r["awareness"][i] > 0],
            })
        zones.append({
            "id": "world.rumors", "name": "소문", "kind": "rumors", "active": active,
            "summary": {"npcs": 0, "mobs": 0, "rumors": len(self.rumors), "versions": sum(r["versions"] for r in self.rumors),
                        "retellings": self.next_id * 9, "distortions": sum(r["max_exaggeration"] for r in self.rumors), "unfound_bodies": 0},
            "villages": [v["name"] for v in self.villages],
            "rumors": [{"id": r["id"], "type": r["type"], "subject": r["subject"], "about_player": r["about_player"], "victim": "",
                        "place": self.villages[r["origin"]]["name"], "origin": self.villages[r["origin"]]["name"],
                        "valence": r["valence"], "heat": r["heat"], "count": 1, "age": r["age"], "versions": r["versions"],
                        "misattributed": r["misattributed"], "max_exaggeration": r["max_exaggeration"], "awareness": r["awareness"]}
                       for r in sorted(self.rumors, key=lambda r: -r["heat"])],
        })
        return zones


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=7770)
    ap.add_argument("--world", default="mountain-town")
    ap.add_argument("--name", default="산골마을 (시뮬레이션)")
    ap.add_argument("--villages", type=int, default=2)
    ap.add_argument("--fields", type=int, default=1)
    ap.add_argument("--seconds", type=float, default=0, help="stop after this long (0 = forever)")
    ap.add_argument("--open-world", action="store_true", help="five villages with moods and spreading rumors (all zones live)")
    args = ap.parse_args()

    rng = random.Random(args.world)
    world = OpenWorld(rng) if args.open_world else None
    if world:
        args.villages = 0
    zones = [Village("village.%s.%d" % (args.world, i + 1), "%s %d번 마을" % (args.name.split()[0], i + 1), rng)
             for i in range(args.villages)]
    zones += [Field("field.%s.%d" % (args.world, i + 1), "사냥터 %d" % (i + 1), rng) for i in range(args.fields)]

    sock = socket.create_connection((args.host, args.port))
    seq = 0
    start = time.time()

    def send(kind, **fields):
        nonlocal seq
        seq += 1
        msg = {"type": kind, "world": args.world, "seq": seq, "t": time.time() - start}
        msg.update(fields)
        sock.sendall((json.dumps(msg, ensure_ascii=False) + "\n").encode("utf-8"))

    send("hello", protocol=1, world_name=args.name, pid=os.getpid(), build="sim")
    send("event", name="scene.enter", scene="village")
    level, exp = 3, 0
    active = 0   # the simulated player stands in one zone at a time, like the real game
    try:
        while not args.seconds or time.time() - start < args.seconds:
            events = []
            for z in zones:
                z.step(1.0, events)
            if world:
                world.step(1.0, events)
            for name, data in events:
                send("event", name=name, **data)
            if rng.random() < 0.05:
                active = rng.randrange(len(zones))
                send("event", name="scene.enter", scene=zones[active].id)
            exp += rng.randint(0, 6)
            if exp >= 40:
                level, exp = level + 1, 0
                send("event", name="player.level_up", level=level)
            # like the game, only the zone the player is in is simulated and reported;
            # the server keeps the others at their last known state
            current = [zones[active].report(True)] if seq > 4 else [z.report(True) for z in zones]
            if world:
                current = world.report(True) + [z.report(True) for z in zones]   # one seamless world: everything is live
            send("snapshot", scene="world" if world else zones[active].report(True)["kind"],
                 player={"level": level, "exp": exp, "exp_next": 40, "points": 0, "gold": 120,
                         "hp": 80.0, "max_hp": 100, "attack": 14},
                 zones=current)
            time.sleep(1.0)
        send("bye")
    finally:
        sock.close()


if __name__ == "__main__":
    main()
