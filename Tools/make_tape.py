"""Write a scripted input tape (no hashes yet) for the replay regression check.

A scripted tape is a list of steps "<seconds> <keys...>": hold those keys for that long, then the
next step. The first replay of such a tape "seals" it: the game writes the state hashes it
produced into the file (and the real world seed / data hash). Every later replay must reproduce
them exactly, so the sealed tape is a regression test of the whole simulation.

    python Tools/make_tape.py                 # (re)write every built-in script into tests/replays/
    python Tools/make_tape.py hub_walk        # just one
    python Tools/make_tape.py --list

Keys: up down left right confirm shot attack potion stats cancel pk quests (combine with +, "-" = none).
A tape that was sealed is only overwritten with --force (re-sealing accepts the current behaviour).
"""
import argparse
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "tests", "replays")
TICKS = 60

# bit numbers from Input.h
KEYS = {"up": 0, "down": 1, "left": 2, "right": 3, "confirm": 4, "shot": 5, "attack": 6, "potion": 7,
        "stats": 8, "cancel": 9, "pk": 11, "quests": 12}

# name -> (debug scene to start from, steps). Taps are short holds followed by a release, because
# the game reacts to key presses (edges), not to keys being held.
SCRIPTS = {
    # wander around the hub plaza, talk to whoever is in front, leave every dialogue
    "hub_walk": (0, [
        (1.0, "-"),
        (2.0, "right"), *[(0.1, "confirm"), (0.4, "-")] * 5,
        (2.0, "down"), (1.5, "down+left"), *[(0.1, "confirm"), (0.4, "-")] * 5,
        (2.5, "left"), (2.0, "up"), *[(0.1, "confirm"), (0.4, "-")] * 12,
        (3.0, "up+right"), (2.0, "right"), (4.0, "-"),
        (2.0, "-"), (0.1, "cancel"), (1.0, "-"),   # the last tap starts one more talk: close it
        (0.1, "quests"), (1.0, "-"), (0.1, "quests"), (0.5, "-"),
        (0.1, "stats"), (1.0, "-"), (0.1, "stats"), (8.0, "-"),
    ]),
    # out on the road: swing at whatever comes, drink a potion, keep walking
    "road_fight": (6, [
        (0.5, "-"),
        *[(0.12, "attack"), (0.25, "-")] * 8,
        (1.5, "right"), *[(0.12, "attack"), (0.25, "-")] * 6,
        (0.1, "potion"), (0.5, "-"),
        (2.0, "left"), *[(0.12, "attack"), (0.25, "-")] * 6,
        (2.0, "up"), (2.0, "down"), (10.0, "-"),
    ]),
    # stand still and let the villages live: schedules, gossip spreading, monsters - a long idle run
    "idle_world": (1, [(1.0, "-"), (0.1, "cancel"), (1.0, "-"), (0.1, "cancel"),   # pause menu open / close
                       (150.0, "-")]),
    # the village head's favour: accept it, read the rest, check the quest log, walk off
    "quest_accept": (15, [
        (0.6, "-"), (0.1, "confirm"), (0.5, "-"), (0.1, "confirm"),   # accept, close the thanks
        (1.2, "-"), (0.1, "cancel"), (0.8, "-"),   # a neighbour comes over to greet the newcomer: wave her off
        (0.1, "quests"), (1.5, "-"), (0.1, "quests"), (0.5, "-"),
        (2.0, "down"), (2.0, "right"), (6.0, "-"),
    ]),
    # the elite king slime: trade blows, drink potions, back off and come again
    "king_fight": (8, [
        (0.5, "-"), (0.6, "up"),
        *[(0.12, "attack"), (0.3, "-")] * 12,
        (0.1, "potion"), (0.4, "-"), (1.0, "down"),
        (0.8, "up"), *[(0.12, "attack"), (0.3, "-")] * 12,
        (0.1, "potion"), (8.0, "-"),
    ]),
    # night in the hub: sleeping villagers, guards, lamps; then a walk out toward the fields
    "night_walk": (14, [(20.0, "-"), (4.0, "right"), (4.0, "down"), (3.0, "left"), (30.0, "-")]),
    # PK duel: fight back against the red-named player killer
    "pk_duel": (7, [
        (0.4, "-"), *[(0.12, "attack"), (0.3, "-")] * 15,
        (0.1, "potion"), (0.4, "-"), *[(0.12, "attack"), (0.3, "-")] * 10, (8.0, "-"),
    ]),
}


def key_mask(spec):
    if spec in ("-", ""):
        return 0
    mask = 0
    for k in spec.split("+"):
        if k not in KEYS:
            raise SystemExit(f"unknown key '{k}' (known: {', '.join(KEYS)})")
        mask |= 1 << KEYS[k]
    return mask


def build(scene, steps):
    lines = ["haetsal-replay 1", "seed 0", "data 0", f"scene {scene}"]
    tick, last = 0, None
    for seconds, spec in steps:
        mask = key_mask(spec)
        if mask != last:
            lines.append(f"f {tick} {mask:x} -1 -1 0")
            last = mask
        tick += max(1, round(seconds * TICKS))
    if last != 0:
        lines.append(f"f {tick} 0 -1 -1 0")
        tick += 1
    lines.append(f"end {tick}")
    return "\n".join(lines) + "\n"


def is_sealed(path):
    if not os.path.exists(path):
        return False
    with open(path, encoding="utf-8", errors="replace") as f:
        return any(line.startswith("h ") for line in f)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("names", nargs="*", help="scripts to write (default: all)")
    ap.add_argument("--force", action="store_true", help="overwrite tapes that are already sealed")
    ap.add_argument("--list", action="store_true")
    args = ap.parse_args()
    if args.list:
        for name, (scene, steps) in SCRIPTS.items():
            print(f"{name:12s} scene {scene:2d}  {sum(s for s, _ in steps):6.1f} s")
        return 0
    os.makedirs(OUT_DIR, exist_ok=True)
    for name in args.names or SCRIPTS:
        if name not in SCRIPTS:
            print(f"unknown script '{name}'")
            return 1
        path = os.path.join(OUT_DIR, name + ".rep")
        if is_sealed(path) and not args.force:
            print(f"  keep   {name}.rep (sealed; --force to rewrite)")
            continue
        scene, steps = SCRIPTS[name]
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(build(scene, steps))
        print(f"  wrote  {name}.rep (unsealed)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
