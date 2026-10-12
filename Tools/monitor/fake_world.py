"""Simulated world that speaks the monitoring protocol.

Use it to check the dashboard without building the game, or to stand in for the other
worlds that will later be integrated (each one connects with its own world id).

    python fake_world.py                         # world "mountain-town": 2 villages + 1 field
    python fake_world.py --world harbor --villages 1 --fields 2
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
                "greeted": rng.random() < 0.5, "quest_target": i in (1, 2, 3), "memories": [],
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
                "greeted": sum(n["greeted"] for n in self.npcs if n["quest_target"]),
                "greet_targets": sum(n["quest_target"] for n in self.npcs),
                "avg_affinity": sum(n["affinity"] for n in res) / max(1, len(res)),
                "quest_stage": 1, "quest": "이웃에게 인사하기", "mode": "explore", "mobs": 0,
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


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=7770)
    ap.add_argument("--world", default="mountain-town")
    ap.add_argument("--name", default="산골마을 (시뮬레이션)")
    ap.add_argument("--villages", type=int, default=2)
    ap.add_argument("--fields", type=int, default=1)
    ap.add_argument("--seconds", type=float, default=0, help="stop after this long (0 = forever)")
    args = ap.parse_args()

    rng = random.Random(args.world)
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
            send("snapshot", scene=zones[active].report(True)["kind"],
                 player={"level": level, "exp": exp, "exp_next": 40, "points": 0, "gold": 120,
                         "hp": 80.0, "max_hp": 100, "attack": 14},
                 zones=[zones[active].report(True)] if seq > 4 else [z.report(True) for z in zones])
            time.sleep(1.0)
        send("bye")
    finally:
        sock.close()


if __name__ == "__main__":
    main()
