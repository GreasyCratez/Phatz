#!/usr/bin/env python3
"""Writes src/phatz_factory.h from the decoded factory banks (briefs/Phatz-ref/factory-banks.json, numbers only).

    make_factory.py <factory-banks.json> [trims.json]

Each row is one factory patch: its shelf (the screen of the PATCH page it sits on), our LEVEL trim in tenths of a dB
(trims.json, written by build/level_fit: the original's own knobs are never changed) and the original's 44 values, 0..1 as
0..10000, in the order the original stores them. How that order was found: docs/DESIGN.md.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
# the original's bank, our shelves (at most 32 patches each)
BANKS = (("Bass", ("Bass 1", "Bass 2")), ("Drums1", ("Drums 1", "Drums 2")), ("Drums2", ("Drums 3", "Drums 4")),
         ("Guitar", ("Guitar 1", "Guitar 2")), ("Mix", ("Mix",)), ("Pads", ("Pads",)), ("Rhythmic", ("Rhythm 1", "Rhythm 2")),
         ("Sound Effects", ("FX 1", "FX 2")), ("Synth", ("Synth",)), ("Vocals", ("Vocals",)))
# no artists, brands, characters or the original's coined words in a name; the two repeated names told apart
RENAME = {("Bass", "The Cure"): "The Remedy", ("Vocals", "Britney"): "Breathy Pop", ("Guitar", "Santana Row"): "Sustain Row",
          ("Guitar", "Telecaster"): "Twang Plank", ("Guitar", "Camel"): "Dromedary", ("Drums1", "mechagodzilla"): "Mecha Lizard",
          ("Bass", "Hellboy"): "Hell Kid", ("Bass", "Circle Phvker"): "Circle Breaker", ("Drums2", "Xcita"): "Exciter Snap",
          ("Mix", "Xciter"): "Exciter", ("Sound Effects", "Liquid"): "Liquid FX", ("Sound Effects", "Narrow Way"): "Narrow Way FX",
          ("Vocals", "Zardozer VO"): "Stone Head VO"}


def main():
    banks = json.load(open(sys.argv[1], encoding="utf-8"))
    trims = json.load(open(sys.argv[2])) if len(sys.argv) > 2 else {}
    rows, shelves, seen = [], ["Ours"], set()
    for bank, names in BANKS:
        live = [(n, v) for n, v in banks[bank] if n]
        half = (len(live) + 1) // 2 if len(names) == 2 else len(live)
        for i, (n, v) in enumerate(live):
            s = names[0 if i < half else 1]
            if s not in shelves:
                shelves.append(s)
            n = RENAME.get((bank, n), n)
            assert n not in seen and len(n) <= 24 and n.isascii() and '"' not in n, n
            seen.add(n)
            t = int(round(10 * trims.get(n, 0.0)))
            vals = [int(round(x * 10000)) for x in v[:29] + v[30:48]]        # 29 = the master switch, on everywhere
            assert v[29] == 1.0
            rows.append('    { "%s", %d, %d, { %s } },' % (n, shelves.index(s), t, ", ".join(map(str, vals))))
    out = ["// phatz_factory.h - the original's factory patches, knob for knob. Written by tools/make_factory.py; do not edit.",
           "//", "// SPDX-License-Identifier: MIT", "", "#pragma once", "", "#include <cstdint>", "", "namespace phz {", "",
           "constexpr int kNumShelves = %d;" % len(shelves),
           "inline const char* const kShelfNames[kNumShelves] = { %s };" % ", ".join('"%s"' % s for s in shelves), "",
           "struct FactoryRow { const char* name; uint8_t shelf; int16_t trim; uint16_t v[47]; };",
           "constexpr int kNumFactory = %d;" % len(rows), "inline const FactoryRow kFactory[kNumFactory] = {"] + rows + ["};", "", "}  // namespace phz", ""]
    with open(os.path.join(HERE, "..", "src", "phatz_factory.h"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out))
    print("make_factory: %d patches on %d shelves" % (len(rows), len(shelves)))


if __name__ == "__main__":
    main()
