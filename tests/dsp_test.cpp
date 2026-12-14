// dsp_test.cpp - Phatz engine tests. Built and run by tools/run_tests.py (exit code = number of failures).
//
// SPDX-License-Identifier: MIT

#include "signals.h"

#include <chrono>
#include <cstdio>
#include <string>

static int gFail = 0;
static void check(bool ok, const char* what)
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++gFail;
}

// a tone's level: DFT at f over [a, b)
static double bin(const Buf& x, double f, size_t a, size_t b)
{
    double re = 0, im = 0;
    for (size_t i = a; i < b; ++i) { const double w = 2.0 * 3.14159265358979 * f * (double)i / FS; re += x[i] * std::cos(w); im += x[i] * std::sin(w); }
    return 2.0 * std::sqrt(re * re + im * im) / (double)(b - a);
}
static double thd(const Buf& x, double f)
{
    const size_t a = 24000, b = x.size();
    double h = 0.0;
    for (int k = 2; k <= 9; ++k) { const double m = bin(x, f * k, a, b); h += m * m; }
    return std::sqrt(h) / std::max(1e-9, bin(x, f, a, b));
}
static double diff(const Buf& a, const Buf& b) { double d = 0; for (size_t i = 0; i < a.size(); ++i) d += std::fabs(a[i] - b[i]); return d / (double)a.size(); }
static int find(const char* name) { for (int i = 0; i < numPatches(); ++i) if (std::string(patchName(i)) == name) return i; std::printf("no patch %s\n", name); ++gFail; return 0; }
static Buf flat() { return patch(1); }

static void testBypass()
{
    Buf L, R, oL, oR;
    sawIn(L, R, 48000);
    auto v = patch(60); v[kMaster] = 0;
    render(v, L, R, oL, oR);
    check(oL == L && oR == R, "MASTER off is bit-exact dry");
    v = patch(60); v[kMix] = 0; v[kLevel] = 0; v[kL1On] = v[kL2On] = 0;
    render(v, L, R, oL, oR, 100);
    bool same = true;
    for (size_t i = kDelay; i < L.size(); ++i) same = same && std::fabs(oL[i] - L[i - kDelay]) < 1e-6f;
    check(same, "MIX 0 is the dry signal, 12 samples late");
    render(flat(), L, R, oL, oR);
    double worst = 0;
    for (size_t i = 4800; i < L.size(); ++i) worst = std::max(worst, (double)std::fabs(oL[i] - L[i - kDelay]));
    check(worst < 1e-5, "Flat: every module off, the signal passes untouched");
}

static void testBand()
{
    Buf L, R, oL, oR;
    auto v = flat(); v[kBpOn] = 1; v[kLow] = 35; v[kHigh] = 70;
    const double lo = bandHz(0.35f), hi = bandHz(0.70f);
    auto gain = [&](double f) { sineIn(L, R, 48000, (float)f, 0.1f); render(v, L, R, oL, oR); return db(bin(oL, f, 24000, 48000) / 0.1); };
    const double a = gain(lo), b = gain(hi), mid = gain(std::sqrt(lo * hi)), below = gain(lo / 4);
    v[kLowRes] = 100; const double pk = gain(lo); v[kLowRes] = 50;
    v[kBrMix] = 100; const double back = gain(lo / 4);
    std::printf("      LOW %.0f Hz: %.1f dB, HIGH %.0f Hz: %.1f dB, middle %.1f dB, two octaves below %.1f dB, RES up %+.1f dB, BR MIX up %.1f dB\n", lo, a, hi, b, mid, below, pk, back);
    check(std::fabs(a + 3) < 1 && std::fabs(b + 3) < 1 && std::fabs(mid) < 1 && below < -20 && pk > 12 && std::fabs(back) < 1.5, "BP FILTER: cuts at LOW and HIGH, RES peaks, BR MIX brings the rest back");
    // the rejected band skips the distortion
    v = flat(); v[kBpOn] = 1; v[kLow] = 60; v[kBrMix] = 100; v[kDistOn] = 1; v[kMech] = 100;
    sineIn(L, R, 48000, 60.0f, 0.3f); render(v, L, R, oL, oR);
    const double clean = thd(oL, 60); v[kBpOn] = 0; render(v, L, R, oL, oR);
    std::printf("      60 Hz under a 1.3 kHz LOW with MECH 100: thd %.1f %% (without the BP FILTER %.1f %%)\n", 100 * clean, 100 * thd(oL, 60));
    check(clean < 0.25 * thd(oL, 60), "what the BP FILTER rejects goes round the distortion");
}

static void testDist()
{
    Buf L, R, oL, oR;
    auto base = flat(); base[kDistOn] = 1;
    sineIn(L, R, 48000, 440.0f, 0.3f);
    render(base, L, R, oL, oR);
    check(thd(oL, 440) < 0.0005, "DISTORTION on with all four at 0: clean");
    const char* names[4] = { "CRUSH", "MECH", "TUBE", "EXCITE" };
    for (int w = 0; w < 4; ++w)
    {
        double last = -1; bool up = true;
        sineIn(L, R, 48000, w == 3 ? 4000.0f : 440.0f, 0.3f);
        std::printf("      %s:", names[w]);
        for (int a : { 10, 40, 70, 100 })
        {
            auto v = base; v[(size_t)(kCrush + w)] = (float)a;
            render(v, L, R, oL, oR);
            const double f = w == 3 ? 4000 : 440, fund = bin(oL, f, 24000, 48000), tot = rms(oL, 24000, 48000);
            const double t = std::sqrt(std::max(0.0, 2 * tot * tot - fund * fund)) / std::max(1e-9, fund);             // everything that is not the tone
            std::printf("  %d%%: %.2f%%", a, 100 * t);
            up = up && t > last; last = t;
        }
        std::printf("\n");
        char msg[60]; std::snprintf(msg, sizeof msg, "%s: more knob, more dirt", names[w]);
        check(up && last > (w == 3 ? 0.04 : 0.15), msg);
    }
    sineIn(L, R, 48000, 5000.0f, 0.5f);
    auto v = base; v[kTube] = v[kMech] = 100;
    render(v, L, R, oL, oR);
    const double f = bin(oL, 5000, 24000, 48000), a13 = bin(oL, 13000, 24000, 48000), a8 = bin(oL, 8000, 24000, 48000);
    std::printf("      5 kHz, TUBE and MECH at 100 %%: aliases at 13 kHz %.0f dB, 8 kHz %.0f dB\n", db(a13 / f), db(a8 / f));
    check(db(a13 / f) < -30 && db(a8 / f) < -30, "4x oversampling: aliases 30 dB down");
}

static void testFilter()
{
    Buf L, R, oL, oR;
    auto v = flat(); v[kMmOn] = 1; v[kMmMix] = 100; v[kCutoff] = 50; v[kRes] = 0;
    const double fc = bandHz(0.5f);
    auto gain = [&](double f) { sineIn(L, R, 24000, (float)f, 0.03f); render(v, L, R, oL, oR); return db(bin(oL, f, 12000, 24000) / 0.03); };
    static const char* fl[8] = { "Clean", "Fat", "SVF", "K", "X", "M", "4X", "4M" };
    bool ok = true;
    for (int t = 0; t < 8; ++t)
    {
        double g[3][3];
        for (int p = 0; p < 3; ++p) { v[kType] = (float)(p * 8 + t); g[p][0] = gain(fc / 8); g[p][1] = gain(fc); g[p][2] = gain(fc * 8); }
        v[kType] = (float)t; v[kRes] = 100; const double r = gain(fc); v[kRes] = 0;
        std::printf("      %-5s 3 oct below / at / above %.0f Hz:  LP %5.1f %5.1f %5.1f   BP %5.1f %5.1f %5.1f   HP %5.1f %5.1f %5.1f   LP res 100: %+.1f dB\n", fl[t], fc,
                    g[0][0], g[0][1], g[0][2], g[1][0], g[1][1], g[1][2], g[2][0], g[2][1], g[2][2], r);
        const double slope = t >= 6 ? -55 : -28;
        ok = ok && std::fabs(g[0][0]) < 2.5 && g[0][2] < slope && g[2][0] < slope && std::fabs(g[2][2]) < 2.5 && g[1][0] < -12 && g[1][2] < -12 && g[1][1] > -7 && g[1][1] < 3 && r > g[0][1] + 8;
    }
    check(ok, "MM FILTER: all eight low / band / high-pass flavours do their job, RES resonates");
    v[kRes] = 100; v[kType] = kPeak; const double pk = gain(fc); v[kRes] = 0; const double p0 = gain(fc);
    v[kType] = kNotch; const double no = gain(fc), nf = gain(fc * 8);
    std::printf("      Peak RES 100 %+.1f dB, RES 0 %+.1f dB; Notch %.1f dB at the cutoff, %.1f dB three octaves up\n", pk, p0, no, nf);
    check(pk > 15 && std::fabs(p0) < 0.5 && no < -30 && std::fabs(nf) < 1, "Peak boosts by RES, Notch takes the cutoff out");
    v[kType] = kRing; v[kRes] = 0; sineIn(L, R, 48000, 1000.0f, 0.2f); render(v, L, R, oL, oR);
    const double side = bin(oL, 1000 + fc, 24000, 48000), car = bin(oL, 1000, 24000, 48000);
    check(side > 0.08 && car < 0.005, "Ring: the sum and difference tones, the note itself gone");
    // every type: finite, bounded, audible, and gone when the input stops
    drumsIn(L, R, 48000 * 4);
    for (size_t i = 48000; i < L.size(); ++i) L[i] = R[i] = 0;
    bool fin = true, aud = true, dies = true;
    for (int t = 0; t < kNumTypes; ++t)
        for (float c : { 20.0f, 55.0f, 85.0f })
            for (float r : { 0.0f, 60.0f, 100.0f })
            {
                v[kType] = (float)t; v[kCutoff] = c; v[kRes] = r;
                render(v, L, R, oL, oR);
                const double tail = peak(Buf(oL.end() - 9600, oL.end())), lv = db(rms(oL, 2400, 48000) / rms(L, 2400, 48000));
                fin = fin && finite(oL) && peak(oL) <= 0.951;
                if (tail > 0.002) { dies = false; std::printf("      type %d cutoff %.0f res %.0f: tail %.4f\n", t, c, r, tail); }
                if (lv < -45 || lv > 16) { aud = false; std::printf("      type %d cutoff %.0f res %.0f: %+.1f dB\n", t, c, r, lv); }
            }
    check(fin, "all 33 types at 9 settings: finite, under full scale");
    check(dies, "... and silent three seconds after the input stops");
    check(aud, "... and none is dead or a jump scare");
    // envelope follower
    v = flat(); v[kMmOn] = 1; v[kType] = 0; v[kCutoff] = 25; v[kEnv] = 0; drumsIn(L, R, 96000);
    render(v, L, R, oL, oR); const double shut = rms(oL, 0, 96000); v[kEnv] = 80; render(v, L, R, oL, oR);
    check(rms(oL, 0, 96000) > 1.1 * shut, "ENV opens the filter with the playing");
}

static void testLfo()
{
    Buf L, R, oL, oR;
    sineIn(L, R, 96000, 1000.0f, 0.3f);
    auto v = flat(); v[kL1On] = 1; v[kL1Target] = tVolume; v[kL1Shape] = kSquare; v[kL1Depth] = 100; v[kL1Rate] = 68.75f; v[kL1Sync] = 1;
    render(v, L, R, oL, oR);          // 1/4 at 120 BPM = one cycle every 24000 samples, high first
    bool ok = true;
    for (int c = 0; c < 4; ++c) ok = ok && rms(oL, (size_t)c * 24000 + 2400, (size_t)c * 24000 + 11000) > 0.2 && rms(oL, (size_t)c * 24000 + 14400, (size_t)c * 24000 + 23000) < 0.01;
    check(ok, "LFO: a 1/4 square on VOLUME at 100 % chops exactly on the beat");
    check(std::fabs(syncQuarters(16) - 4) < 1e-6 && std::fabs(syncQuarters(22) - 1) < 1e-6 && std::fabs(syncQuarters(26) - 1.0f / 3) < 1e-5 && std::fabs(syncQuarters(0) - 192) < 1e-3, "sync table: 1 bar, 1/4, 1/8 T, 32 bars dotted");
    Buf aL, aR; v[kL1Shape] = kStep; v[kL1Depth] = 70;
    render(v, L, R, aL, aR, 128); render(v, L, R, oL, oR, 128);
    check(aL == oL, "Random throws the same dice at the same place in the song");
    bool all = true;
    for (int t = 0; t < kNumLfoTargets; ++t)
    {
        auto a = patch(0); for (int k : { (int)kBpOn, (int)kFlgOn }) a[(size_t)k] = 1;
        a[kLow] = 20; a[kHigh] = 80; a[kBrMix] = 20; a[kMech] = 20; a[kCutoff] = 60; a[kRes] = 30; a[kEnv] = 30; a[kMmMix] = 70; a[kMix] = 80; a[kL1Target] = (float)t; a[kL1Depth] = 100; a[kL1Rate] = 78.125f;
        drumsIn(L, R, 48000); render(a, L, R, aL, aR); a[kL1On] = 1; render(a, L, R, oL, oR);
        if (diff(aL, oL) < 1e-4) { all = false; std::printf("      target %d does nothing\n", t); }
    }
    check(all, "every LFO target is heard");
}

static void testRest()
{
    Buf L, R, oL, oR;
    auto v = flat(); v[kCompOn] = 1; v[kAmount] = 80;
    bool ok = true;
    for (int ph = 0; ph < 2; ++ph)
    {
        v[kCompPhat] = (float)ph;
        double o[3]; int i = 0;
        for (float a : { 0.03f, 0.3f, 0.9f }) { sineIn(L, R, 96000, 1000.0f, a); render(v, L, R, oL, oR); o[i++] = db(rms(oL, 72000, 96000)); }
        std::printf("      AMOUNT 80 %%, P %s: in -30 / -10 / -1 dBFS -> out %.1f / %.1f / %.1f dB rms\n", ph ? "on" : "off", o[0], o[1], o[2]);
        ok = ok && o[2] - o[1] < 2.5 && o[1] - o[0] < 14 && o[1] > o[0];
    }
    check(ok, "COMPRESSOR: quiet comes up, loud meets a ceiling");
    v = flat(); v[kEqOn] = 1; v[kEqAmt] = 100; v[kEqTune] = 50;
    auto gain = [&](double f) { sineIn(L, R, 48000, (float)f, 0.03f); render(v, L, R, oL, oR); return db(bin(oL, f, 24000, 48000) / 0.03); };
    const double at = gain(90), far = gain(1200), top = gain(14000); v[kEqPhat] = 1; const double ph = gain(90);
    std::printf("      MAGIC EQ 100 %% at 90 Hz: %+.1f dB there (P: %+.1f), %+.1f dB at 1.2 kHz, %+.1f dB at 14 kHz\n", at, ph, far, top);
    check(at > 8 && at < 16 && ph > at + 1 && std::fabs(far) < 4 && top > far + 1, "MAGIC EQ: a tuned low boost, more of it with P, a little air");
    v = flat(); v[kFlgOn] = 1; v[kFlgAmt] = 100; drumsIn(L, R, 48000); render(v, L, R, oL, oR); Buf d(L.size()); for (size_t i = kDelay; i < L.size(); ++i) d[i] = L[i - kDelay];
    check(diff(d, oL) > 0.005, "FLANGER is heard");
}

static void testBend()
{
    Buf L, R, aL, aR, bL, bR, cL, cR;
    drumsIn(L, R, 48000);
    std::mt19937 rng(7);
    bool off = true, zero = true, heard = true;
    for (int p : { 0, 2, 6, 20, 90, 170, 250, 330, 410 })
    {
        auto a = patch(p), b = a, c = a;
        for (int k = kBDrunk; k <= kBDroop; ++k) b[(size_t)k] = (float)(rng() % 101);
        b[kBChain] = (float)(rng() % 3);
        c[kBend] = 1;
        render(a, L, R, aL, aR); render(b, L, R, bL, bR); render(c, L, R, cL, cR);
        off = off && aL == bL && aR == bR; zero = zero && aL == cL && aR == cR;
    }
    check(off, "Bend Off: bit-identical whatever the bend knobs say");
    check(zero, "Bend On with every bend at zero: bit-identical to stock");
    for (int k = kBDrunk; k <= kBChain; ++k)
    {
        auto a = patch(0); a[kCutoff] = 60; a[kL1On] = 1; a[kBend] = 1; auto b = a; b[(size_t)k] = k == kBChain ? 1.0f : 100.0f;
        render(a, L, R, aL, aR); render(b, L, R, bL, bR);
        const double d = diff(aL, bL);
        if (d < 0.002) { heard = false; std::printf("      bend %d does too little (%.5f)\n", k - kBDrunk, d); }
    }
    check(heard, "every bend is heard");
    auto a = patch(13); for (int k = kBDrunk; k <= kBDroop; ++k) a[(size_t)k] = 100;
    for (size_t i = 24000; i < L.size(); ++i) L[i] = R[i] = 0.0f;
    L.resize(48000 * 6, 0.0f); R.resize(48000 * 6, 0.0f);
    render(a, L, R, aL, aR);
    const double tail = peak(Buf(aL.end() - 24000, aL.end()));
    std::printf("      5 s after the input stops, every bend full up: peak %.6f\n", tail);
    check(tail < 0.003, "every bend at full dies away when the input stops");
}

static void testPatches()
{
    check(numPatches() == numOwn() + kNumFactory && (int)(sizeof kOwnTrim / sizeof *kOwnTrim) == numOwn(), "patch tables agree");
    int perShelf[kNumShelves] = {}; bool order = true, inRange = true;
    for (int i = 0; i < numPatches(); ++i)
    {
        ++perShelf[patchShelf(i)];
        if (i && patchShelf(i) < patchShelf(i - 1)) order = false;
        const Buf v = patch(i);
        for (int k = 0; k < kNumParams; ++k)
        {
            const float hi = k == kLevel || k == kInput ? 12.0f : k == kWidth ? 200.0f : isSwitch(k) || k == kLfoView ? 1.0f : choicesOf(k) ? (float)choicesOf(k) - 1 : k == kPatch ? 1e4f : 100.0f;
            if (v[(size_t)k] > hi || v[(size_t)k] < (k == kLevel || k == kInput ? -12.0f : 0.0f)) inRange = false;
        }
    }
    bool fits = true; for (int n : perShelf) fits = fits && n > 0 && n <= 32;
    check(order && fits && inRange, "17 shelves of at most 32 patches, in order, every value inside its knob");
    // a spot check against what the original shows for this patch
    const Buf b = patch(find("BigBadBeat"));
    std::printf("      BigBadBeat: type %d, cutoff %.0f Hz, LFO 1 target %d\n", (int)b[kType], bandHz(0.01f * b[kCutoff]), (int)b[kL1Target]);
    check(b[kType] == 1.0f, "BigBadBeat has the fat low-pass its screenshot shows");
    bool ok = true; double lo = 99, hi = -99, pk = 0; int wide = 0;
    for (int i = 0; i < numPatches(); ++i)
    {
        const Level l = levelOf(patch(i), 96000);
        const double m = l.mean();
        lo = std::min(lo, m); hi = std::max(hi, m); pk = std::max(pk, l.peak);
        if (!l.fin || l.peak > 0.951) { ok = false; std::printf("      %d %s: peak %.2f finite %d\n", i, patchName(i), l.peak, l.fin); }
        if (m < -6.0 || m > 4.0) { ++wide; std::printf("      %3d %-22s saws %+5.1f  drums %+5.1f dB, peak %.2f, trim %+.1f\n", i, patchName(i), l.saws, l.drums, l.peak, patch(i)[kLevel]); }
        if (m < -30.0) ok = false;
    }
    std::printf("      %d patches: mean level %+.1f .. %+.1f dB against dry, loudest peak %.2f, %d outside -6 .. +4 dB\n", numPatches(), lo, hi, pk, wide);
    check(ok, "every patch: finite, under full scale, none silent");
    check(wide <= 12, "... and level with the dry signal (a few of the original's narrow effects aside)");
}

static void testRandomize()
{
    std::mt19937 g(11);
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    Buf L, R, oL, oR;
    drumsIn(L, R, 48000);
    const double in = rms(L, 2400, 48000);
    double lo = 99, hi = -99; bool ok = true;
    for (int k = 0; k < 400; ++k)
    {
        auto v = patch(0); for (int m : { (int)kBpOn, (int)kFlgOn, (int)kL1On }) v[(size_t)m] = (float)(g() & 1);
        randomize(v.data(), [&] { return u(g); });
        render(v, L, R, oL, oR);
        const double d = db(rms(oL, 2400, 48000) / in);
        lo = std::min(lo, d); hi = std::max(hi, d); ok = ok && finite(oL);
    }
    std::printf("      400 throws of RANDOMIZE on drums: %.1f .. %+.1f dB\n", lo, hi);
    check(ok && lo > -20 && hi < 8, "RANDOMIZE: never silent, never a jump scare");
    auto v = patch(0); v[kMmOn] = 0; const auto w = v;
    randomize(v.data(), [&] { return u(g); });
    check(v[kCutoff] == w[kCutoff] && v[kRes] == w[kRes] && v[kType] == w[kType] && v[kAmount] != w[kAmount], "RANDOMIZE leaves a module that is off alone");
}

static void testFuzz()
{
    for (float fs : { 44100.0f, 48000.0f, 96000.0f })
    {
        std::mt19937 rng(1234);
        auto e = std::make_unique<Engine>();
        e->prepare(fs);
        Buf L, R;
        sawIn(L, R, 16 * 48000, 1.0f);
        Buf oL(L.size()), oR(R.size()), v = patch(0);
        size_t i = 0;
        while (i < L.size())
        {
            const int m = std::min<int>(1 + (int)(rng() % 512), (int)(L.size() - i));
            for (int k = 1; k < kNumParams; ++k)
            {
                if (rng() % 6 != 0) continue;
                if (choicesOf(k)) v[(size_t)k] = (float)((int)rng() & 0x7fff) , v[(size_t)k] = std::fmod(v[(size_t)k], (float)choicesOf(k));
                else if (isSwitch(k)) v[(size_t)k] = (float)(rng() % 2);
                else if (k == kInput) v[(size_t)k] = (float)(rng() % 25) - 12.0f;
                else if (k == kWidth) v[(size_t)k] = (float)(rng() % 201);
                else v[(size_t)k] = (float)(rng() % 101);
            }
            e->set(toSettings(v.data()));
            e->process(L.data() + i, R.data() + i, oL.data() + i, oR.data() + i, m, 60.0 + rng() % 120, rng() % 3 ? (double)(rng() % 4000) * 0.25 : -1.0);
            i += (size_t)m;
        }
        const double pk = std::max(peak(oL), peak(oR));
        char msg[120];
        std::snprintf(msg, sizeof msg, "fuzz at %.1f kHz, blocks of 1..512: finite, peak %.2f", fs / 1000, pk);
        check(finite(oL) && finite(oR) && pk <= 1.001, msg);
    }
}

// The sanitizer build (tools/check_linux.sh) runs several times slower; the 5 % limit is for the normal build.
#if defined(__SANITIZE_ADDRESS__)
static const double kCpuSlack = 10.0;
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
static const double kCpuSlack = 10.0;
#else
static const double kCpuSlack = 1.0;
#endif
#else
static const double kCpuSlack = 1.0;
#endif

static void testCpu()
{
    Buf L, R, oL, oR;
    sawIn(L, R, 10 * 48000);
    for (int k = 0; k < 3; ++k)
    {
        auto v = patch(0);
        if (k) { for (int m : { (int)kBpOn, (int)kFlgOn, (int)kL1On, (int)kL2On }) v[(size_t)m] = 1; v[kType] = 7; v[kCrush] = v[kMech] = v[kExcite] = 40; v[kLow] = 10; v[kLowKeep] = 50; v[kCutoff] = 70; }
        if (k == 2) { v[kBend] = 1; for (int b = kBDrunk; b <= kBDroop; ++b) v[(size_t)b] = 60; }
        const auto t0 = std::chrono::steady_clock::now();
        render(v, L, R, oL, oR);
        const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        static const char* what[3] = { "Init", "everything on", "everything on + every bend" };
        std::printf("      CPU %s: %.2f %% of a core on this PC\n", what[k], 100 * sec / 10);
        check(sec < 0.5 * kCpuSlack, "CPU: under 5 % of a PC core (50 % in the sanitizer build)");
    }
}

int main()
{
    testBypass(); testBand(); testDist(); testFilter(); testLfo(); testRest(); testBend(); testPatches(); testRandomize(); testFuzz(); testCpu();
    std::printf("\n%s: %d failure(s)\n", gFail ? "FAILED" : "ALL PASS", gFail);
    return gFail;
}
