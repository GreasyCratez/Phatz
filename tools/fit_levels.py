#!/usr/bin/env python3
"""Level-matches every patch: builds and runs tests/level_fit.cpp, writes the trims into src/phatz_map.h (ours) and
src/phatz_factory.h (the original's, through the trim column only). Run it after any change to the engine's loudness."""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
sys.path.insert(0, HERE)
from run_tests import SDK, compiler  # noqa: E402


def main():
    os.makedirs(os.path.join(PROJ, "build"), exist_ok=True)
    exe = os.path.join(PROJ, "build", "level_fit" + (".exe" if os.name == "nt" else ""))
    subprocess.check_call(compiler() + ["-std=c++17", "-O2", "-I" + os.path.join(PROJ, "src"), "-isystem", os.path.join(SDK, "framework"),
                                        os.path.join(PROJ, "tests", "level_fit.cpp"), "-o", exe])
    out = subprocess.check_output([exe], text=True)
    with open(os.path.join(PROJ, "build", "levels.tsv"), "w") as f:
        f.write(out)
    rows = [r.split("\t") for r in out.splitlines()]
    trims = [float(r[1]) for r in rows]
    fac = os.path.join(PROJ, "src", "phatz_factory.h")
    txt = open(fac, encoding="utf-8").read()
    own = len(trims) - len(re.findall(r'^    \{ "', txt, re.M))
    it = iter(trims[own:])
    txt = re.sub(r'^(    \{ "[^"]+", \d+, )-?\d+(, \{)', lambda m: m[1] + str(int(round(10 * next(it)))) + m[2], txt, flags=re.M)
    open(fac, "w", encoding="utf-8", newline="\n").write(txt)
    mp = os.path.join(PROJ, "src", "phatz_map.h")
    txt = open(mp, encoding="utf-8").read()
    txt = re.sub(r"kOwnTrim\[\] = \{[^}]*\}", "kOwnTrim[] = { %s }" % ", ".join("%gf" % t if t % 1 else "%d" % t for t in trims[:own]), txt)
    open(mp, "w", encoding="utf-8", newline="\n").write(txt)
    print("fit_levels: %d patches, trims %.1f .. %.1f dB" % (len(trims), min(trims), max(trims)))


if __name__ == "__main__":
    main()
