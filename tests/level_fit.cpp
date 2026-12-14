// level_fit.cpp - finds the LEVEL trim that brings every patch to the loudness of the dry signal (house rule: programs sit
// within a few dB of bypass). The original's own knobs are never touched. Run by tools/fit_levels.py, which writes the
// trims into src/. One line per patch on stdout: index, trim, saws dB, drums dB, peak, name.
//
// SPDX-License-Identifier: MIT

#include "signals.h"

#include <cstdio>

int main()
{
    constexpr double kTarget = -0.5;
    for (int i = 0; i < numPatches(); ++i)
    {
        Buf v = patch(i);
        double t = 0.0;
        if (i < 2)                                  // Init sits right by itself, Flat is the untouched signal
        {
            v[kLevel] = 0; const Level f = levelOf(v);
            std::printf("%d\t0\t%.1f\t%.1f\t%.3f\t%s\n", i, f.saws, f.drums, f.peak, patchName(i));
            continue;
        }
        Level l{};
        for (int pass = 0; pass < 5; ++pass)
        {
            v[kLevel] = (float)t;
            l = levelOf(v);
            if (pass == 4) break;
            t = std::clamp(t + (kTarget - l.mean()), -12.0, 12.0);          // the ceiling bends the answer: ask again
            t = std::round(t * 10.0) / 10.0;
        }
        std::printf("%d\t%.1f\t%.1f\t%.1f\t%.3f\t%s\n", i, t, l.saws, l.drums, l.peak, patchName(i));
    }
    return 0;
}
