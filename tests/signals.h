// signals.h - test signals, rendering and measuring, shared by dsp_test.cpp and level_fit.cpp.
//
// SPDX-License-Identifier: MIT

#pragma once

#include "phatz_map.h"

#include <cmath>
#include <memory>
#include <random>
#include <vector>

using namespace phz;
using Buf = std::vector<float>;
constexpr float FS = 48000.0f;

inline void sawIn(Buf& L, Buf& R, int n, float amp = 0.5f)
{
    L.resize((size_t)n); R.resize((size_t)n);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / (double)FS;
        double s = 0.0;
        for (double f : { 110.0, 138.6, 164.8 }) s += 2.0 * std::fmod(t * f, 1.0) - 1.0;
        L[(size_t)i] = (float)(amp * s / 3.0);
        R[(size_t)i] = (float)(amp * s / 3.0 * 0.9);
    }
}
inline void sineIn(Buf& L, Buf& R, int n, float f, float amp = 0.5f)
{
    L.resize((size_t)n); R.resize((size_t)n);
    for (int i = 0; i < n; ++i) L[(size_t)i] = R[(size_t)i] = amp * (float)std::sin(2.0 * 3.14159265358979 * f * i / FS);
}
// a drum loop stand-in at 120 BPM: a kick on every beat, noise snares between, the two sides a little different
inline void drumsIn(Buf& L, Buf& R, int n)
{
    L.resize((size_t)n); R.resize((size_t)n);
    std::mt19937 g(3);
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / (double)FS, tb = std::fmod(t, 0.5), ts = std::fmod(t + 0.25, 0.5);
        const double k = 0.6 * std::sin(6.2832 * (50 * tb + 6 * (1 - std::exp(-30 * tb)))) * std::exp(-9 * tb);
        const double e = 0.3 * std::exp(-22 * ts);
        L[(size_t)i] = (float)(k + e * u(g)); R[(size_t)i] = (float)(k + e * u(g));
    }
}
inline Buf patch(int i) { Buf v((size_t)kNumParams); patchValues(i, v.data()); return v; }

// playing at 120 BPM from bar 1; playing = false leaves the LFOs on their own clock
inline void render(const Buf& v, const Buf& inL, const Buf& inR, Buf& oL, Buf& oR, int block = 128, bool playing = true)
{
    auto e = std::make_unique<Engine>();
    const Settings s = toSettings(v.data());
    e->prepare(FS);
    const int n = (int)inL.size();
    oL.assign((size_t)n, 0.0f); oR.assign((size_t)n, 0.0f);
    for (int i = 0; i < n; i += block)
    {
        e->set(s);
        e->process(inL.data() + i, inR.data() + i, oL.data() + i, oR.data() + i, std::min(block, n - i), 120.0, playing ? i / (double)FS * 2.0 : -1.0);
    }
}
inline double rms(const Buf& x, size_t a, size_t b)
{
    double s = 0.0;
    for (size_t i = a; i < b && i < x.size(); ++i) s += (double)x[i] * x[i];
    return std::sqrt(s / (double)std::max<size_t>(1, b - a));
}
inline double peak(const Buf& x) { double p = 0.0; for (float s : x) p = std::max(p, (double)std::fabs(s)); return p; }
inline bool finite(const Buf& x) { for (float s : x) if (!std::isfinite(s)) return false; return true; }
inline double db(double x) { return 20.0 * std::log10(x + 1e-12); }

struct Level { double saws, drums, peak; bool fin; double mean() const { return 0.5 * (saws + drums); } };
inline Level levelOf(const Buf& v, int n = 192000)
{
    static Buf sL, sR, dL, dR;
    if ((int)sL.size() != n) { sawIn(sL, sR, n); drumsIn(dL, dR, n); }
    Buf a, b, c, d;
    render(v, sL, sR, a, b); render(v, dL, dR, c, d);
    Level l;
    const size_t N = (size_t)n;
    l.saws = db(rms(a, 4800, N) / rms(sL, 4800, N)); l.drums = db(rms(c, 4800, N) / rms(dL, 4800, N));
    l.peak = std::max(std::max(peak(a), peak(b)), std::max(peak(c), peak(d)));
    l.fin = finite(a) && finite(b) && finite(c) && finite(d);
    return l;
}
