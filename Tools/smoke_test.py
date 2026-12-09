"""One-command smoke test: build -> map check -> save migration -> screenshots of scripted scenes -> replay tapes.

    python Tools/smoke_test.py                  # Debug build
    python Tools/smoke_test.py --config Release
    python Tools/smoke_test.py --no-build       # test the exe that is already there

Writes tests/out/report.md and tests/out/scene*.png (look at the pictures: a scene can render
"successfully" and still be wrong). Exit code 0 only if every step passed.
"""
import argparse
import os
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAME_DIR = os.path.join(ROOT, "SimpleGame")
OUT = os.path.join(ROOT, "tests", "out")
MSBUILD = r"C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe"

# debug scene -> what it shows (Game::SetupDebug)
SCENES = {0: "new game", 1: "hub plaza", 2: "dialogue", 3: "village", 5: "overhearing", 6: "road combat",
          7: "PK", 8: "king slime", 9: "stats", 10: "title", 13: "after a murder", 14: "night",
          15: "quest offer", 16: "quest log", 17: "bus stop", 18: "world gate", 19: "village hunters"}


def run(cmd, cwd=ROOT, timeout=600):
    start = time.time()
    try:
        p = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, encoding="utf-8",
                           errors="replace", timeout=timeout)
        return p.returncode, p.stdout + p.stderr, time.time() - start
    except subprocess.TimeoutExpired:
        return -1, "TIMEOUT", time.time() - start


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--config", default="Debug", choices=["Debug", "Release"])
    ap.add_argument("--no-build", action="store_true")
    ap.add_argument("--scenes", help="comma-separated scene numbers (default: all known)")
    ap.add_argument("--no-replay", action="store_true")
    args = ap.parse_args()
    os.makedirs(OUT, exist_ok=True)
    exe = os.path.join(ROOT, "x64", args.config, "SimpleGame.exe")
    rows, failed = [], 0

    def step(name, ok, took, note=""):
        nonlocal failed
        failed += not ok
        rows.append(f"| {'PASS' if ok else '**FAIL**'} | {name} | {took:.1f} s | {note} |")
        print(f"  {'PASS' if ok else 'FAIL'}  {name:28s} {took:6.1f} s  {note}")

    if not args.no_build:
        code, out, took = run([MSBUILD, "SimpleGame.sln", f"-p:Configuration={args.config}", "-p:Platform=x64",
                               "-m", "-nologo", "-v:minimal"])
        errors = [l.strip() for l in out.splitlines() if ": error" in l]
        warnings = sum(": warning" in l for l in out.splitlines())
        step(f"build {args.config}", code == 0, took, f"{warnings} warnings" if code == 0 else "; ".join(errors[:3]))
        if code != 0:
            return finish(rows, 1)
    if not os.path.isfile(exe):
        step("exe present", False, 0, exe)
        return finish(rows, 1)

    code, out, took = run([exe, "--mapcheck", "3", "--monitor", "off"], cwd=GAME_DIR, timeout=300)
    step("mapcheck (3 seeds)", code == 0, took, f"exit {code}")

    code, out, took = run([exe, "--savecheck"], cwd=GAME_DIR, timeout=60)
    step("savecheck (format 2 -> 3)", code == 0, took, f"exit {code}")

    scenes = [int(s) for s in args.scenes.split(",")] if args.scenes else list(SCENES)
    for n in scenes:
        png = os.path.join(OUT, f"scene{n}.png")
        if os.path.exists(png):
            os.remove(png)
        code, out, took = run([exe, "--shot", png, "--scene", str(n), "--frames", "90", "--monitor", "off"],
                              cwd=GAME_DIR, timeout=120)
        size = os.path.getsize(png) if os.path.exists(png) else 0
        # an all-black or failed frame compresses to almost nothing
        step(f"scene {n:2d} {SCENES.get(n, '')}", code == 0 and size > 20000, took, f"exit {code}, {size // 1024} KB")

    if not args.no_replay:
        run([sys.executable, os.path.join(ROOT, "Tools", "make_tape.py")])   # writes only missing/unsealed tapes
        code, out, took = run([sys.executable, os.path.join(ROOT, "Tools", "replay_check.py"), "--exe", exe],
                              timeout=1800)
        for line in out.splitlines():
            line = line.rstrip()
            if line.strip().startswith(("PASS", "FAIL", "seal")):
                print("        " + line.strip())
        summary = (out.strip().splitlines() or [""])[-1]
        step("replay tapes", code == 0, took, summary)
    return finish(rows, 1 if failed else 0)


def finish(rows, code):
    with open(os.path.join(OUT, "report.md"), "w", encoding="utf-8") as f:
        f.write(f"# Smoke test {time.strftime('%Y-%m-%d %H:%M')}\n\n| result | step | time | note |\n|---|---|---|---|\n")
        f.write("\n".join(rows) + "\n")
    print("ALL PASS" if code == 0 else "FAILED", "- tests/out/report.md")
    return code


if __name__ == "__main__":
    sys.exit(main())
