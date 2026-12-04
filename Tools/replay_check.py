"""Replay regression check: play every recorded input tape and compare the world-state hashes.

The game's simulation is deterministic (fixed 1/60 s ticks, seeded random numbers), so a tape
recorded with --record must replay to exactly the same state hashes. If a code change makes a
tape diverge, either the change altered gameplay on purpose (re-record the tape) or it introduced
nondeterminism / a behaviour change you did not mean (fix it). See docs/world_design.md 5.1.

    python Tools/replay_check.py                     # every tests/replays/*.rep
    python Tools/replay_check.py tests/replays/hunt.rep --exe x64/Release/SimpleGame.exe

Adding a tape (from the SimpleGame folder):
    ..\\x64\\Debug\\SimpleGame.exe --record ..\\tests\\replays\\<name>.rep     (play, then close the window)

Exit code: 0 all OK, 1 something diverged / failed, 2 no tapes or no executable.
"""
import argparse
import glob
import os
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAME_DIR = os.path.join(ROOT, "SimpleGame")   # the game runs from here (Assets/, Shaders/)
RESULT = os.path.join(GAME_DIR, "logs", "replay_result.txt")
EXE_CANDIDATES = ["x64/Release/SimpleGame.exe", "x64/Debug/SimpleGame.exe",
                  "SimpleGame/x64/Release/SimpleGame.exe", "SimpleGame/x64/Debug/SimpleGame.exe"]


def find_exe(given):
    if given:
        return os.path.abspath(given)
    found = [os.path.join(ROOT, c) for c in EXE_CANDIDATES if os.path.isfile(os.path.join(ROOT, c))]
    return max(found, key=os.path.getmtime) if found else None   # the most recently built one


def tape_length(path):
    """Seconds of play on the tape (from its 'end' line), for the timeout and the report."""
    end = 0
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if line.startswith("end ") or line.startswith("h "):
                try:
                    end = max(end, int(line.split()[1]))
                except (IndexError, ValueError):
                    pass
    return end / 60.0


def zero_checkpoints(path):
    """Ticks whose state hash is 0: no world was running (a sealed tape should never have one)."""
    ticks = []
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            p = line.split()
            if len(p) >= 3 and p[0] == "h" and int(p[2], 16) == 0:
                ticks.append(int(p[1]))
    return ticks


def run_tape(exe, tape, timeout_scale):
    if os.path.exists(RESULT):
        os.remove(RESULT)
    seconds = tape_length(tape)
    # --fast plays 8 ticks per rendered frame; allow generous time plus the asset loading
    timeout = 60 + seconds * timeout_scale
    start = time.time()
    try:
        proc = subprocess.run([exe, "--replay", os.path.abspath(tape), "--fast", "--monitor", "off"],
                              cwd=GAME_DIR, capture_output=True, text=True, encoding="utf-8",
                              errors="replace", timeout=timeout)
    except subprocess.TimeoutExpired:
        return "TIMEOUT", seconds, time.time() - start, ""
    out = proc.stdout + proc.stderr
    verdict = "NO RESULT"
    if os.path.exists(RESULT):
        with open(RESULT, encoding="utf-8") as f:
            parts = f.read().split()
        if parts:
            verdict = parts[0] if len(parts) < 3 else f"{parts[0]} ({parts[1]} ok, {parts[2]} bad)"
        with open(RESULT, encoding="utf-8") as f:
            notes = f.read().splitlines()[1:]   # MISMATCH lines (stdout is lost: the game is a GUI app)
    else:
        notes = []
    detail = "\n".join(notes + [l for l in out.splitlines() if l.startswith("replay:")])
    return verdict, seconds, time.time() - start, detail


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("tapes", nargs="*", help="tape files (default: tests/replays/*.rep)")
    ap.add_argument("--exe", help="SimpleGame.exe to test (default: the newest build under x64/)")
    ap.add_argument("--timeout-scale", type=float, default=1.0, help="seconds allowed per second of tape (after 60 s)")
    args = ap.parse_args()

    tapes = args.tapes or sorted(glob.glob(os.path.join(ROOT, "tests", "replays", "*.rep")))
    if not tapes:
        print("no tapes: record one with  SimpleGame.exe --record ..\\tests\\replays\\<name>.rep")
        return 2
    exe = find_exe(args.exe)
    if not exe or not os.path.isfile(exe):
        print("SimpleGame.exe not found; build it or pass --exe")
        return 2
    print(f"exe: {os.path.relpath(exe, ROOT)}")

    failed = 0
    for tape in tapes:
        verdict, seconds, took, detail = run_tape(exe, tape, args.timeout_scale)
        if verdict.startswith("SEALED"):
            # a scripted tape got its reference hashes just now: a second run must reproduce them
            print(f"  seal  {os.path.basename(tape):28s} {seconds:7.1f} s of play  {took:6.1f} s  {verdict}")
            verdict, seconds, took, detail = run_tape(exe, tape, args.timeout_scale)
            empty = zero_checkpoints(tape)
            if empty:
                # the script wandered out of the world (title screen...): it would test nothing from there on
                verdict, detail = "LEFT THE WORLD", f"state hash is 0 from tick {empty[0]} - fix the script and --force it"
        ok = verdict.startswith("OK")
        failed += not ok
        print(f"  {'PASS' if ok else 'FAIL'}  {os.path.basename(tape):28s} {seconds:7.1f} s of play  {took:6.1f} s  {verdict}")
        if not ok and detail:
            for line in detail.splitlines():
                print(f"        {line}")
    print(f"{len(tapes) - failed} / {len(tapes)} tapes replayed identically")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
