// phatz_engine.h - Phatz DSP: six modules in a row, two LFOs and an envelope follower, modelled on what a well-loved
// "phattening" multi-effect of the 2000s describes in its manual. Original code; the signal order, the controls, the LFO
// shapes and the sync table are the original's, the curves and ranges are our own reading (docs/DESIGN.md).
//
// SPDX-License-Identifier: MIT
//
// Signal flow (stereo in / out; the wet path is 12 samples late, the dry half of MIX is delayed to match):
//   in -> INPUT trim (the envelope follower listens here)
//      -> BP FILTER    2-pole high-pass at LOW, 2-pole low-pass at HIGH, each with a resonance.
//                      What it rejects goes round every other module and comes back in by BR MIX
//      -> DISTORTION   4x oversampled TUBE (soft, lopsided) -> MECH (hard, folds back); then BIT CRUSHER, then EXCITE
//                      (harmonics added above 3 kHz). LOW KEEP (ours): the lows go round TUBE and MECH
//      -> MM FILTER    33 types (low / band / high-pass in eight flavours, peak, notch, formant, two combs, ring, three
//                      distortions), cutoff moved by the envelope follower, own dry / wet mix
//      -> FLANGER -> MAGIC EQ (a tuned, saturating low boost + a little air) -> COMPRESSOR (soft limiting into a ceiling)
//      -> + BR MIX -> WIDTH (ours) -> VOLUME -> MIX (dry / wet) -> LEVEL (ours) -> soft ceiling
//   out = MASTER crossfade (4 ms) between the dry input and the effect; bit-exact dry once it is off.
// LFO: at DEPTH 100 % it sweeps its target through the knob's whole range, below that it pulls the knob part of the way.
// BENT: six bends and a switch that rewires the order of the modules, all gated by the Bend master, with their own random
// generator: with Bend Off the output is bit-identical whatever they say.
//
// Realtime: nothing is allocated in process(). Work is done in slices of 16 samples; pow / tan / sin sit in the control
// step between slices, per-sample work is multiplies, adds and square roots.

#pragma once

#include "phatz_params.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace phz {

constexpr float kPi = 3.14159265358979f;
constexpr int kBlk = 16;                 // slice length
constexpr int kOs = 4;                   // oversampling of TUBE and MECH
constexpr int kTaps = 12 * kOs + 1;      // the interpolation / decimation filter, at the 4x rate
constexpr int kDelay = 12;               // its round trip in samples at the base rate
constexpr int kLine = 8192;              // comb and flanger lines (a power of two)

inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float dbGain(float db) { return std::pow(10.0f, db / 20.0f); }
inline float soft(float u) { return u / std::sqrt(1.0f + u * u); }

// --- MM FILTER types, grouped the way the menu lists them ---------------------------------------------------------------
enum Type
{
    kLp0 = 0, kBp0 = 8, kHp0 = 16,       // eight flavours each: Clean, Fat, SVF, K, X, M, 4-pole X, 4-pole M
    kPeak = 24, kNotch, kFormant, kCombPlus, kCombMinus, kRing, kFxTube, kFxMech, kFxBits, kNumTypes
};
enum Shape { kSine, kTriangle, kSquare, kSawDown, kSawUp, kStep, kDrift, kInvSine, kInvTri, kInvSquare, kNumShapes };

// --- LFO sync: 33 steps, from 32 bars dotted to 1/32 triplet --------------------------------------------------------------
constexpr int kNumSync = 33;
inline int syncStep(float v) { return (int)std::lround(clamp01(v) * (float)(kNumSync - 1)); }
inline float syncQuarters(int step)       // one cycle, in quarter notes
{
    const float bars = 32.0f / (float)(1 << (step / 3));
    return 4.0f * bars * (step % 3 == 0 ? 1.5f : step % 3 == 2 ? 2.0f / 3.0f : 1.0f);
}

// --- parameter maps (shared by the plugin's value text, the tests and - as a mirror - the skin's pictures) -----------
inline float bandHz(float v) { return 20.0f * std::pow(1000.0f, clamp01(v)); }          // 20 Hz .. 20 kHz
inline float bandQ(float v) { v = clamp01(v); return 0.7071f * std::exp2(v < 0.5f ? (v - 0.5f) : (v - 0.5f) * 7.0f); }   // 0.5 .. 8
inline float crushBits(float v) { return 16.0f - 13.0f * clamp01(v); }
inline float attackMs(float v) { return std::pow(500.0f, clamp01(v)); }                 // 1 .. 500 ms
inline float releaseMs(float v) { return 10.0f * std::pow(200.0f, clamp01(v)); }        // 10 ms .. 2 s
inline float flangeHz(float v) { return 0.1f * std::pow(110.0f, clamp01(v)); }          // 0.1 .. 11 Hz
inline float tuneHz(float v) { return 30.0f * std::pow(9.0f, clamp01(v)); }             // 30 .. 270 Hz, 90 Hz in the middle
inline float compRelMs(float v) { return std::max(5.0f, 2500.0f * clamp01(v)); }
inline float lfoHz(float v) { return 0.05f * std::pow(1000.0f, clamp01(v)); }           // 0.05 .. 50 Hz
inline float tubeDb(float a) { return 20.0f * a; }
inline float mechDb(float a) { return 36.0f * a; }
inline float distTrimDb(float tube, float mech) { return -9.0f * tube - 6.0f * mech; }
inline float headroomOf(float a) { const float q = 1.0f - a, q2 = q * q, q4 = q2 * q2; return 1.0f + 7.0f * q4 * q4; }
inline float volumeGain(float v) { v = clamp01(v); return v * std::sqrt(v); }            // full = unity
inline float clipMech(float u)
{
    const float u2 = u * u;
    const float hard = u / std::sqrt(std::sqrt(1.0f + u2 * u2));
    return hard * (1.0f - 0.35f * u2 / (u2 + 9.0f));                                     // pushed hard, the top folds back
}
constexpr float kPushDb = 18.0f, kCeiling = 0.5f;

struct Lfo { bool on = false, sync = true; int target = tCutoff, shape = 0; };
struct Settings
{
    float n[kNumPadTargets] = {};                         // every knob an LFO or the pad can turn, 0..1 (enum T)
    bool bpOn = false, distOn = false, mmOn = false, flgOn = false, eqOn = false, compOn = false, master = true;
    bool eqPhat = false, compPhat = false;
    int type = 0;
    Lfo lfo[2];
    float level = 0, input = 0, lowKeep = 0, width = 1;   // dB, dB, 0..1, 0..2
    bool bend = false;
    float bDrunk = 0, bStuck = 0, bGrowl = 0, bRegen = 0, bGulp = 0, bDroop = 0;         // 0..1
    int bChain = 0;                                       // 0 stock, 1 back to front, 2 EQ + compressor first
};

// coefficients of a TPT state-variable filter
struct SvfC { float a1 = 1, a2 = 0, a3 = 0, k = 1.4142f; };
inline SvfC svfC(float fs, float f, float q)
{
    SvfC c;
    const float g = std::tan(kPi * clampf(f, 10.0f, 0.45f * fs) / fs);
    c.k = 1.0f / q; c.a1 = 1.0f / (1.0f + g * (g + c.k)); c.a2 = g * c.a1; c.a3 = g * c.a2;
    return c;
}
struct Svf
{
    float s1, s2;
    inline void tick(float x, const SvfC& c, float& lo, float& band)
    {
        const float v3 = x - s2;
        band = c.a1 * s1 + c.a2 * v3;
        lo = s2 + c.a2 * s1 + c.a3 * v3;
        s1 = 2.0f * band - s1; s2 = 2.0f * lo - s2;
    }
    inline float low(float x, const SvfC& c) { float l, b; tick(x, c, l, b); return l; }
    inline float high(float x, const SvfC& c) { float l, b; tick(x, c, l, b); return x - c.k * b - l; }
};

class Engine
{
public:
    Engine() { for (Chan& c : ch_) c.clear(); }

    void prepare(float fs)
    {
        fs_ = fs > 8000.0f ? fs : 48000.0f;
        // windowed sinc (Kaiser, beta 5), cutoff 0.46 fs at the 4x rate
        auto i0 = [](double x) { double s = 1, t = 1; for (int k = 1; k < 24; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
        double sum = 0, h[kTaps];
        const int mid = (kTaps - 1) / 2;
        for (int i = 0; i < kTaps; ++i)
        {
            const double n = i - mid, fc = 0.46 / kOs;
            const double sinc = i == mid ? 2 * fc : std::sin(2 * 3.14159265358979 * fc * n) / (3.14159265358979 * n);
            const double r = n / (mid + 1.0);
            h[i] = sinc * i0(5.0 * std::sqrt(1 - r * r)) / i0(5.0);
            sum += h[i];
        }
        for (int i = 0; i < kTaps; ++i) fir_[i] = (float)(h[i] / sum);
        attS_ = coef(0.004f); attP_ = coef(0.0006f);
        slowA_ = coef(0.010f); slowR_ = coef(0.180f);
        dcR_ = 1.0f - 2.0f * kPi * 8.0f / fs_;
        low_ = svfC(fs_, 150.0f, 0.7071f);
        exc_ = svfC(fs_, 3000.0f, 0.7071f);
        airA_ = 1.0f - std::exp(-2.0f * kPi * 6000.0f / fs_);
        detHp_ = 1.0f / (1.0f + 2.0f * kPi * 140.0f / fs_);
        shelfA_ = 1.0f - std::exp(-2.0f * kPi * 95.0f / fs_);
        rampN_ = std::max(1, (int)(0.004f * fs_));
        reset();
    }

    void reset()
    {
        for (Chan& c : ch_) c.clear();
        env_ = 0; follow_ = 0; sag_ = 0; flgPh_ = 0; ringC_ = 1; ringS_ = 0; pos_ = 0; w_ = 0; gulpW_ = 0; gulpG_ = 1; drunk_ = 0; drunkTo_ = 0;
        for (float& g : gulp_) g = 0;
        for (double& f : free_) f = 0;
        rng_ = 0x2545F491u; first_ = true; type_ = -1;
        engage_ = s_.master ? 1.0f : 0.0f;
    }

    void set(const Settings& s)
    {
        s_ = s;
        s_.type = std::clamp(s.type, 0, (int)kNumTypes - 1);
        if (first_) engage_ = s.master ? 1.0f : 0.0f;
        gInp_ = dbGain(s.input); gLvl_ = dbGain(s.level);
        for (int i = 0; i < 2; ++i)
        {
            const float r = s.n[i ? tL2Rate : tL1Rate];
            quarters_[i] = syncQuarters(syncStep(r)); hz_[i] = lfoHz(r);
        }
    }

    // bpm: the song's tempo. quarter: where the song is, or a negative number while it is stopped (the LFOs then run on).
    void process(const float* inL, const float* inR, float* outL, float* outR, int n, double bpm = 120.0, double quarter = -1.0)
    {
        if (quarter >= 0.0) pos_ = quarter;
        const double step = (double)clampf((float)bpm, 20.0f, 400.0f) / 60.0 / (double)fs_;
        for (int i = 0; i < n; i += kBlk)
        {
            const int m = std::min(kBlk, n - i);
            slice(inL + i, inR + i, outL + i, outR + i, m);
            pos_ += step * m;
            for (int k = 0; k < 2; ++k) { free_[k] += (double)hz_[k] * m / (double)fs_; if (free_[k] > 1e6) free_[k] -= 1e6; }
        }
    }

private:
    struct Chan                                 // plain numbers only: clear() zeroes the lot
    {
        float up[12 + kBlk];                    // distortion input history, base rate
        float down[kTaps - 1 + kBlk * kOs];     // distortion output history, 4x rate
        float clean[kDelay + kBlk];             // the distortion's own clean path (module off)
        float lows[kDelay + kBlk];              // the lows LOW KEEP sends round the clippers
        float dry[kDelay + kBlk];               // the dry half of MIX
        float rej[kDelay + kBlk];               // what the BP FILTER rejected
        Svf hp, lp, x1, x2, x3, exc, mmA, mmB, eq;
        float dcX, dcY, hold, lad[4], air, hpX, hpY, shelf, growl;
        int holdN;
        float comb[kLine], flg[kLine];
        void clear() { std::memset(static_cast<void*>(this), 0, sizeof *this); }
    };

    float coef(float sec) const { return 1.0f - std::exp(-1.0f / (sec * fs_)); }
    float rnd() { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return (float)(rng_ >> 8) * (1.0f / 8388608.0f) - 1.0f; }
    static float dice(int64_t cycle, int which)        // the random shapes: the same throw for the same place in the song
    {
        uint32_t h = (uint32_t)cycle * 2654435761u + (uint32_t)which * 40503u + 12345u;
        h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
        return (float)(h >> 8) * (1.0f / 16777216.0f);
    }

    float lfo(int i) const                              // 0..1
    {
        const Lfo& l = s_.lfo[i];
        double c = l.sync ? pos_ / (double)quarters_[i] : free_[i];
        if (s_.bend) c += (double)(0.4f * s_.bDrunk * drunk_);
        const double f = std::floor(c);
        const float p = (float)(c - f);
        switch (l.shape)
        {
            case kTriangle: return p < 0.5f ? 2.0f * p : 2.0f - 2.0f * p;
            case kSquare: return p < 0.5f ? 1.0f : 0.0f;
            case kSawDown: return 1.0f - p;
            case kSawUp: return p;
            case kStep: return dice((int64_t)f, i);
            case kDrift: { const float t = 0.5f - 0.5f * std::cos(kPi * p), a = dice((int64_t)f, i); return a + t * (dice((int64_t)f + 1, i) - a); }
            case kInvSine: return 0.5f - 0.5f * std::sin(2.0f * kPi * p);
            case kInvTri: return p < 0.5f ? 1.0f - 2.0f * p : 2.0f * p - 1.0f;
            case kInvSquare: return p < 0.5f ? 0.0f : 1.0f;
            default: return 0.5f + 0.5f * std::sin(2.0f * kPi * p);
        }
    }

    void control(int n)
    {
        const bool drunk = s_.bend && s_.bDrunk > 0.0f;
        if (drunk)
        {   // a wandering clock: a new random place to stumble to about five times a second
            if (rnd() > 1.0f - 2.0f * 5.0f * (float)n / fs_) drunkTo_ = rnd();
            drunk_ += (drunkTo_ - drunk_) * std::min(1.0f, 9.0f * (float)n / fs_);
        }
        float t[kNumPadTargets];
        for (int i = 0; i < kNumPadTargets; ++i) t[i] = clamp01(s_.n[i]);
        for (int i = 0; i < 2; ++i)
            if (s_.lfo[i].on)
            {
                float& v = t[std::clamp(s_.lfo[i].target, 0, (int)kNumLfoTargets - 1)];
                v += clamp01(s_.n[i ? tL2Depth : tL1Depth]) * (lfo(i) - v);
            }
        if (drunk) t[tCutoff] = clamp01(t[tCutoff] + 0.12f * s_.bDrunk * drunk_);
        const bool all = first_;
        auto sl = [all](float& cur, float tgt, float a) { cur += (tgt - cur) * (all ? 1.0f : a); if (std::fabs(tgt - cur) < 1e-5f) cur = tgt; };
        bool moved[kNumPadTargets] = {};
        for (int i = 0; i < kNumLfoTargets; ++i) { const float o = m_[i]; sl(m_[i], t[i], 0.35f); moved[i] = all || m_[i] != o; }
        sl(dOn_, s_.distOn ? 1.0f : 0.0f, 0.12f); sl(bOn_, s_.bpOn ? 1.0f : 0.0f, 0.12f); sl(mOn_, s_.mmOn ? 1.0f : 0.0f, 0.12f);
        sl(fOn_, s_.flgOn ? 1.0f : 0.0f, 0.12f); sl(eOn_, s_.eqOn ? 1.0f : 0.0f, 0.12f); sl(cOn_, s_.compOn ? 1.0f : 0.0f, 0.12f);
        sl(ePh_, s_.eqPhat ? 1.0f : 0.0f, 0.12f); sl(cPh_, s_.compPhat ? 1.0f : 0.0f, 0.12f);
        sl(inp_, gInp_, 0.25f); sl(lvl_, gLvl_, 0.25f); sl(keep_, clamp01(s_.lowKeep), 0.25f); sl(wid_, clampf(s_.width, 0.0f, 2.0f), 0.25f);
        vol_ = volumeGain(m_[tVolume]);
        // BP FILTER
        if (moved[tLow] || moved[tLowRes]) hpC_ = svfC(fs_, bandHz(m_[tLow]), bandQ(m_[tLowRes]));
        if (moved[tHigh] || moved[tHighRes]) lpC_ = svfC(fs_, bandHz(m_[tHigh]), bandQ(m_[tHighRes]));
        // DISTORTION
        if (moved[tTube] || moved[tMech])
        {
            gT_ = dbGain(tubeDb(m_[tTube])); sT_ = headroomOf(m_[tTube]);
            gM_ = dbGain(mechDb(m_[tMech])); sM_ = headroomOf(m_[tMech]);
            trim_ = dbGain(distTrimDb(m_[tTube], m_[tMech]));
            biasT_ = 0.42f * m_[tTube]; biasOut_ = soft(biasT_);
        }
        if (moved[tCrush]) crushN_ = std::exp2(crushBits(m_[tCrush]) - 1.0f);
        // MM FILTER: the envelope follower adds to the cutoff
        if (moved[tAttack]) folA_ = coef(0.001f * attackMs(m_[tAttack]));
        if (moved[tRelease]) folR_ = coef(0.001f * releaseMs(m_[tRelease]));
        const float cut = clamp01(m_[tCutoff] + m_[tEnv] * std::min(1.0f, 1.5f * follow_));
        if (all || cut != cut_ || moved[tRes] || s_.type != type_)
        {
            if (s_.type != type_)
                for (Chan& k : ch_) { k.mmA = k.mmB = Svf{ 0, 0 }; for (float& l : k.lad) l = 0; for (float& b : k.comb) b = 0; }
            cut_ = cut; type_ = s_.type; filterCoefs(cut, m_[tRes]);
        }
        if (moved[tFlgRate]) flgInc_ = flangeHz(m_[tFlgRate]) / fs_;
        // MAGIC EQ
        if (moved[tEqTune]) eqC_ = svfC(fs_, tuneHz(m_[tEqTune]), 1.2f);
        // COMPRESSOR
        if (moved[tAmount]) { push_ = dbGain(kPushDb * m_[tAmount]); knee_ = std::sqrt(m_[tAmount]) / kCeiling; }
        if (moved[tCompRel]) relC_ = coef(0.001f * compRelMs(m_[tCompRel]));
        first_ = false;
    }

    void filterCoefs(float cut, float res)
    {
        const float f = std::min(bandHz(cut), 0.45f * fs_);
        fam_ = type_ < kPeak ? type_ % 8 : 0;
        switch (type_)
        {
            case kPeak: mmC_ = svfC(fs_, f, 2.5f); mmG_ = dbGain(24.0f * res) - 1.0f; break;
            case kNotch: mmC_ = svfC(fs_, f, 0.7071f * std::pow(12.0f, res)); break;
            case kFormant: mmC_ = svfC(fs_, f, 36.0f * std::pow(0.04f, res)); mmG_ = 1.0f + 1.6f * (1.0f - res); break;
            case kCombPlus: case kCombMinus:
                combD_ = clampf(fs_ / f, 2.0f, (float)kLine - 4.0f);
                mmG_ = (type_ == kCombPlus ? 0.96f : -0.96f) * res; break;
            case kRing: { const float w = 2.0f * kPi * f / fs_; rotC_ = std::cos(w); rotS_ = std::sin(w); break; }
            case kFxTube: mmG_ = dbGain(26.0f * cut); break;
            case kFxMech: mmG_ = dbGain(38.0f * cut); break;
            case kFxBits: mmG_ = std::exp2(crushBits(cut) - 1.0f); break;
            default:
            {
                static constexpr float qTop[8] = { 8.0f, 14.0f, 22.0f, 18.0f, 10.0f, 1.0f, 10.0f, 1.0f };
                static constexpr float clip[8] = { 0.0f, 1.6f, 0.05f, 0.8f, 0.3f, 0.0f, 0.3f, 0.0f };
                clip_ = clip[fam_];
                const float q0 = fam_ == 6 ? 1.3066f : 0.7071f;
                mmC_ = svfC(fs_, f, q0 * std::pow(qTop[fam_] / q0, res));
                if (fam_ == 6) mmC2_ = svfC(fs_, f, 0.5412f);
                if (fam_ == 5 || fam_ == 7)
                {
                    const float g = std::tan(kPi * clampf(f, 10.0f, 0.45f * fs_) / fs_);
                    ladG_ = g / (1.0f + g); ladK_ = 3.9f * res;
                    ladU_ = 1.0f / (1.0f + ladK_ * ladG_ * ladG_ * ladG_ * ladG_);
                }
                drive_ = fam_ == 1 ? 1.0f + 2.2f * res * res : 1.0f;
            }
        }
    }

    // ---- the six modules, each working on a slice of both channels --------------------------------------------------
    void bandFilter(float* b[2], int n)
    {
        if (bOn_ <= 0.0f) return;
        for (int c = 0; c < 2; ++c)
        {
            Chan& k = ch_[c];
            for (int i = 0; i < n; ++i)
            {
                const float x = b[c][i];
                const float y = k.lp.low(k.hp.high(x, hpC_), lpC_);
                k.rej[kDelay + i] = bOn_ * (x - y);
                b[c][i] = x + bOn_ * (y - x);
            }
        }
    }

    void distortion(float* b[2], int n)
    {
        for (int c = 0; c < 2; ++c)
        {
            Chan& k = ch_[c];
            float* x = b[c];
            for (int i = 0; i < n; ++i)
            {
                float lo = 0.0f, hi = x[i];
                if (keep_ > 0.0f)
                {   // a 24 dB / octave crossover: the kept lows never meet the clippers
                    float l1, b1;
                    k.x1.tick(x[i], low_, l1, b1);
                    const float h2 = k.x2.high(x[i] - low_.k * b1 - l1, low_);
                    lo = keep_ * k.x3.low(l1, low_);
                    hi += keep_ * (h2 - hi);
                }
                k.clean[kDelay + i] = x[i]; k.lows[kDelay + i] = lo;
                k.up[12 + i] = hi;
            }
            if (dOn_ > 0.0f)
            {
                float* w = k.down + kTaps - 1;
                const bool tube = m_[tTube] > 0.0f, mech = m_[tMech] > 0.0f, stuck = s_.bend && s_.bStuck > 0.0f;
                for (int i = 0; i < n; ++i)
                {
                    const float* h = k.up + i;                           // h[12] is the newest sample
                    for (int p = 0; p < kOs; ++p)
                    {
                        float u = 0.0f;
                        for (int j = 0; j < 12; ++j) u += fir_[p + kOs * j] * h[12 - j];
                        if (p == 0) u += fir_[48] * h[0];
                        u *= (float)kOs;
                        if (tube) u = sT_ * (soft(u * gT_ / sT_ + biasT_) - biasOut_);
                        if (mech) u = sM_ * clipMech(u * gM_ / sM_);
                        w[i * kOs + p] = u;
                    }
                }
                const float ex = m_[tExcite], cr = m_[tCrush];
                for (int i = 0; i < n; ++i)
                {
                    const float* q = k.down + i * kOs;                   // the filter is symmetric: no need to turn it round
                    float y = 0.0f;
                    for (int j = 0; j < kTaps; ++j) y += fir_[j] * q[j];
                    y *= trim_;
                    const float z = y - k.dcX + dcR_ * k.dcY;            // DC blocker
                    k.dcX = y; k.dcY = z;
                    y = z + k.lows[i];
                    if (cr > 0.0f)
                    {   // fewer bits, and from a third of the way up also a slower clock
                        if (--k.holdN <= 0) { k.holdN = 1 + (int)(9.0f * cr * cr); k.hold = std::floor(y * crushN_ + 0.5f) / crushN_; }
                        y = k.hold;
                    }
                    if (stuck)
                    {   // two data lines of the crusher soldered high: they only show while something is playing
                        const int v = (int)(std::min(1.0f, std::fabs(y)) * 127.0f);
                        const float s = (float)(v > 1 ? (v | 20) : v) * (1.0f / 127.0f);
                        y += s_.bStuck * ((y >= 0.0f ? s : -s) - y);
                    }
                    if (ex > 0.0f)
                    {
                        const float h = k.exc.high(y, exc_);
                        y += ex * (0.45f * soft(5.0f * h * (1.0f + 0.5f * h)) + 0.6f * h);
                    }
                    const float cl = k.clean[i];
                    x[i] = dOn_ >= 1.0f ? y : cl + dOn_ * (y - cl);
                }
                for (int j = 0; j < kTaps - 1; ++j) k.down[j] = k.down[j + n * kOs];
            }
            else
                for (int i = 0; i < n; ++i) x[i] = k.clean[i];
            for (int j = 0; j < 12; ++j) k.up[j] = k.up[j + n];
            for (int j = 0; j < kDelay; ++j) { k.clean[j] = k.clean[j + n]; k.lows[j] = k.lows[j + n]; }
        }
    }

    inline float mmTick(Chan& k, float x, float ring, int w)
    {
        float l, bd;
        switch (type_)
        {
            case kPeak: k.mmA.tick(x, mmC_, l, bd); return x + mmG_ * soft(mmC_.k * bd);
            case kNotch: k.mmA.tick(x, mmC_, l, bd); return x - mmC_.k * bd;
            case kFormant: k.mmA.tick(x, mmC_, l, bd); return mmG_ * mmC_.k * bd;
            case kCombPlus: case kCombMinus:
            {
                const float rd = (float)(w + kLine) - combD_;
                const int i = (int)rd; const float f = rd - (float)i;
                const float d = k.comb[i & (kLine - 1)] * (1.0f - f) + k.comb[(i + 1) & (kLine - 1)] * f;
                const float y = x + mmG_ * d;
                k.comb[w & (kLine - 1)] = y / std::sqrt(1.0f + 0.08f * y * y);
                return (y + (type_ == kCombPlus ? 0.5f : -0.5f) * d) * (1.0f - 0.35f * std::fabs(mmG_));
            }
            case kRing: return x * ring;
            case kFxTube: return x + m_[tRes] * (0.75f * (soft(x * mmG_ + 0.3f) - 0.287348f) - x);
            case kFxMech: return x + m_[tRes] * (0.6f * clipMech(x * mmG_) - x);
            case kFxBits: return x + m_[tRes] * (std::floor(x * mmG_ + 0.5f) / mmG_ - x);
            default: break;
        }
        const int pass = type_ >> 3;                                     // 0 low, 1 band, 2 high
        if (fam_ == 5 || fam_ == 7)
        {   // a four-stage ladder; the clip at its input keeps the resonance in bounds
            float* s = k.lad;
            const float G = ladG_, q = 1.0f - G;
            const float S = q * (G * G * G * s[0] + G * G * s[1] + G * s[2] + s[3]);
            const float u = soft((x * (1.0f + 0.45f * ladK_) - ladK_ * S) * ladU_);
            float y[5]; y[0] = u;
            for (int j = 0; j < 4; ++j) { const float v = G * (y[j] - s[j]); y[j + 1] = v + s[j]; s[j] = y[j + 1] + v; }
            if (fam_ == 5) return pass == 0 ? y[2] : pass == 1 ? 2.0f * (y[1] - y[2]) : y[0] - 2.0f * y[1] + y[2];
            return pass == 0 ? y[4] : pass == 1 ? 4.0f * (y[2] - 2.0f * y[3] + y[4]) : y[0] - 4.0f * y[1] + 6.0f * y[2] - 4.0f * y[3] + y[4];
        }
        x *= drive_;
        if (fam_ == 6)
        {
            float l2, b2;
            k.mmB.tick(x, mmC2_, l2, b2);
            x = pass == 0 ? l2 : pass == 1 ? mmC2_.k * b2 : x - mmC2_.k * b2 - l2;
        }
        k.mmA.tick(x, mmC_, l, bd);
        if (clip_ > 0.0f) k.mmA.s1 /= std::sqrt(1.0f + clip_ * k.mmA.s1 * k.mmA.s1);      // the resonance saturates
        const float y = pass == 0 ? l : pass == 1 ? bd * (0.5f + 0.5f * mmC_.k) : x - mmC_.k * bd - l;
        return fam_ == 1 ? 1.15f * soft(y * 0.87f) : y;
    }

    void multiFilter(float* b[2], int n)
    {
        const float wet = mOn_ * m_[tMmMix], off = 0.5f * m_[tRes];
        if (wet <= 0.0f) return;
        const bool growl = s_.bend && s_.bGrowl > 0.0f;
        for (int i = 0; i < n; ++i)
        {
            float ring = 0.0f;
            if (type_ == kRing)
            {
                const float c = ringC_ * rotC_ - ringS_ * rotS_;
                ringS_ = ringC_ * rotS_ + ringS_ * rotC_; ringC_ = c;
                ring = ringS_ * (1.0f - off) + off;                      // RES lifts the carrier: ring mod turns into tremolo
            }
            for (int c = 0; c < 2; ++c)
            {
                Chan& k = ch_[c];
                const float x = b[c][i];
                float y = mmTick(k, x, ring, w_ + i);
                if (growl)
                {   // the filter's output wired to its own volume pin: it chews on itself
                    k.growl += 0.06f * (y - k.growl);
                    y += s_.bGrowl * 4.0f * y * soft(3.0f * k.growl);
                }
                b[c][i] = x + wet * (y - x);
            }
        }
        if (type_ == kRing) { const float g = 1.5f - 0.5f * (ringC_ * ringC_ + ringS_ * ringS_); ringC_ *= g; ringS_ *= g; }
    }

    void flanger(float* b[2], int n)
    {
        const float regen = s_.bend ? s_.bRegen : 0.0f;
        const float amt = 0.5f * std::max(fOn_ * m_[tFlgAmt], 0.9f * regen), fb = 0.5f + 0.46f * regen;
        if (amt <= 0.0f)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) ch_[c].flg[(w_ + i) & (kLine - 1)] = b[c][i];
            return;
        }
        const float ms = 0.001f * fs_;
        float d0[2], d1[2];
        for (int c = 0; c < 2; ++c) d0[c] = (0.6f + 2.7f * (1.0f + std::sin(2.0f * kPi * flgPh_ + (c ? 1.5f : 0.0f)))) * ms;
        flgPh_ += flgInc_ * (float)n; flgPh_ -= std::floor(flgPh_);
        for (int c = 0; c < 2; ++c) d1[c] = (0.6f + 2.7f * (1.0f + std::sin(2.0f * kPi * flgPh_ + (c ? 1.5f : 0.0f)))) * ms;
        for (int c = 0; c < 2; ++c)
        {
            Chan& k = ch_[c];
            const float dd = (d1[c] - d0[c]) / (float)n;
            for (int i = 0; i < n; ++i)
            {
                const float rd = (float)(w_ + i + kLine) - (d0[c] + dd * (float)i);
                const int j = (int)rd; const float f = rd - (float)j;
                const float d = k.flg[j & (kLine - 1)] * (1.0f - f) + k.flg[(j + 1) & (kLine - 1)] * f;
                const float x = b[c][i], z = x + fb * d;
                k.flg[(w_ + i) & (kLine - 1)] = z / std::sqrt(1.0f + 0.15f * z * z);
                b[c][i] = x + amt * (d - x);
            }
        }
    }

    void magicEq(float* b[2], int n)
    {
        if (eOn_ <= 0.0f) return;
        const float a = m_[tEqAmt];
        const float g = a * (3.6f + 2.2f * ePh_), hot = 0.7f + 1.5f * ePh_, air = 0.55f * a, trim = 1.0f - 0.22f * a;
        for (int c = 0; c < 2; ++c)
        {
            Chan& k = ch_[c];
            for (int i = 0; i < n; ++i)
            {
                const float x = b[c][i];
                float l, bd;
                k.eq.tick(x, eqC_, l, bd);
                const float e = g * eqC_.k * bd;                         // the tuned band, pushed into a soft clip of its own
                const float s = e / std::sqrt(1.0f + hot * e * e * (e > 0.0f ? 1.3f : 0.8f));
                k.air += airA_ * (x - k.air);
                const float y = (x + s + air * (x - k.air)) * trim;
                b[c][i] = x + eOn_ * (y - x);
            }
        }
    }

    void compressor(float* b[2], int n)
    {
        const bool gulps = s_.bend && s_.bGulp > 0.0f;
        if (cOn_ <= 0.0f && !gulps) return;
        const float att = attS_ + cPh_ * (attP_ - attS_);
        const float lift = 0.55f * cPh_ * std::min(1.0f, 4.0f * m_[tAmount]);
        float gulp = 1.0f;
        if (gulps)
        {   // the detector hears the box's own past: it swallows, lets go, swallows again
            const int len = std::min(kGulp - 1, (int)(0.11f * fs_ / (float)kBlk));
            gulp = 1.0f / (1.0f + 14.0f * s_.bGulp * gulp_[(gulpW_ - len + kGulp) & (kGulp - 1)]);
        }
        float big = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            float a = 0.0f, d = 0.0f;
            for (int c = 0; c < 2; ++c)
            {
                Chan& k = ch_[c];
                const float x = b[c][i];
                const float h = detHp_ * (k.hpY + x - k.hpX); k.hpX = x; k.hpY = h;
                a = std::max(a, std::fabs(x)); d = std::max(d, std::fabs(h));
            }
            a += cPh_ * 0.6f * (d - a);                                   // PHAT: the detector mostly ignores the lows
            env_ += (a > env_ ? att : relC_) * (a - env_);
            const float t = push_ * env_ * knee_;
            const float g = push_ / std::sqrt(1.0f + t * t);              // soft limiting: tends to a fixed ceiling
            gulpG_ += 0.004f * (gulp - gulpG_);
            for (int c = 0; c < 2; ++c)
            {
                Chan& k = ch_[c];
                const float x = b[c][i];
                float y = x * g;
                if (cPh_ > 0.0f)
                {
                    k.shelf += shelfA_ * (y - k.shelf);
                    const float f = y + lift * k.shelf;
                    const float e = f / std::sqrt(1.0f + cPh_ * 0.9f * m_[tAmount] * f * f);    // the colour it adds
                    y += cPh_ * (e - y);
                }
                y = x + cOn_ * (y - x);
                if (gulps) y *= gulpG_;
                big = std::max(big, std::fabs(y));
                b[c][i] = y;
            }
        }
        gulp_[gulpW_] = big; gulpW_ = (gulpW_ + 1) & (kGulp - 1);
    }

    void slice(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        control(n);
        float w[2][kBlk], d0[2][kBlk];
        float* b[2] = { w[0], w[1] };
        const float* in[2] = { inL, inR };
        float* out[2] = { outL, outR };
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
            {
                const float x = std::isfinite(in[c][i]) ? clampf(in[c][i], -8.0f, 8.0f) : 0.0f;
                d0[c][i] = in[c][i];
                ch_[c].dry[kDelay + i] = x;
                ch_[c].rej[kDelay + i] = 0.0f;
                w[c][i] = x * inp_;
            }
        const bool droop = s_.bend && s_.bDroop > 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float a = std::max(std::fabs(w[0][i]), std::fabs(w[1][i]));
            follow_ += (a > follow_ ? folA_ : folR_) * (a - follow_);
            if (droop)
            {   // a supply with a dying cap: every loud moment pulls the rails down and they creep back
                sag_ += (a > sag_ ? slowA_ : slowR_) * (a - sag_);
                const float rail = std::max(0.04f, 0.9f - 2.2f * s_.bDroop * sag_);
                for (int c = 0; c < 2; ++c) { const float y = rail * soft(w[c][i] / rail); w[c][i] += s_.bDroop * (y - w[c][i]); }
            }
        }
        const int chain = s_.bend ? s_.bChain : 0;
        if (chain == 1) { compressor(b, n); magicEq(b, n); flanger(b, n); multiFilter(b, n); distortion(b, n); bandFilter(b, n); }
        else if (chain == 2) { magicEq(b, n); compressor(b, n); bandFilter(b, n); distortion(b, n); multiFilter(b, n); flanger(b, n); }
        else { bandFilter(b, n); distortion(b, n); multiFilter(b, n); flanger(b, n); magicEq(b, n); compressor(b, n); }
        w_ = (w_ + n) & (kLine - 1);

        const float tgt = s_.master ? 1.0f : 0.0f, mixv = m_[tMix], br = m_[tBrMix];
        for (int i = 0; i < n; ++i)
        {
            float l = w[0][i] + br * ch_[0].rej[i], r = w[1][i] + br * ch_[1].rej[i];
            if (wid_ != 1.0f) { const float mid = 0.5f * (l + r), sd = 0.5f * (l - r) * wid_; l = mid + sd; r = mid - sd; }
            if (engage_ < tgt) engage_ = std::min(tgt, engage_ + 1.0f / (float)rampN_);
            else if (engage_ > tgt) engage_ = std::max(tgt, engage_ - 1.0f / (float)rampN_);
            const float wet[2] = { l, r };
            for (int c = 0; c < 2; ++c)
            {
                const float dr = ch_[c].dry[i];
                float y = wet[c] * vol_;
                y = mixv >= 1.0f ? y : dr + (y - dr) * mixv;
                y *= lvl_;
                const float a = std::fabs(y);
                if (a > 0.75f) y = (y > 0.0f ? 1.0f : -1.0f) * (0.75f + 0.2f * soft((a - 0.75f) / 0.2f));      // never over 0.95
                if (!std::isfinite(y)) { ch_[c].clear(); env_ = follow_ = 0.0f; y = 0.0f; }
                out[c][i] = engage_ >= 1.0f ? y : (engage_ <= 0.0f ? d0[c][i] : d0[c][i] + (y - d0[c][i]) * engage_);
            }
        }
        for (Chan& k : ch_) for (int j = 0; j < kDelay; ++j) { k.dry[j] = k.dry[j + n]; k.rej[j] = k.rej[j + n]; }
    }

    static constexpr int kGulp = 2048;
    float fs_ = 48000.0f;
    Settings s_;
    Chan ch_[2];
    float m_[kNumPadTargets] = {};                       // the knobs as they sound right now: LFOs in, smoothed
    float dOn_ = 0, bOn_ = 0, mOn_ = 0, fOn_ = 0, eOn_ = 0, cOn_ = 0, ePh_ = 0, cPh_ = 0, inp_ = 1, lvl_ = 1, keep_ = 0, wid_ = 1, vol_ = 1;
    float gInp_ = 1, gLvl_ = 1;
    SvfC hpC_, lpC_, low_, exc_, mmC_, mmC2_, eqC_;
    float fir_[kTaps] = {};
    float gT_ = 1, sT_ = 8, gM_ = 1, sM_ = 8, biasT_ = 0, biasOut_ = 0, trim_ = 1, crushN_ = 32768;
    float cut_ = -1, mmG_ = 0, clip_ = 0, drive_ = 1, combD_ = 100, rotC_ = 1, rotS_ = 0, ringC_ = 1, ringS_ = 0, ladG_ = 0, ladK_ = 0, ladU_ = 1;
    int type_ = -1, fam_ = 0;
    float follow_ = 0, folA_ = 1, folR_ = 1, flgPh_ = 0, flgInc_ = 0, airA_ = 0;
    float push_ = 1, knee_ = 0, attS_ = 0, attP_ = 0, relC_ = 0, detHp_ = 1, shelfA_ = 0, env_ = 0;
    float slowA_ = 0, slowR_ = 0, sag_ = 0, dcR_ = 0.999f, engage_ = 1;
    float gulp_[kGulp] = {}, gulpG_ = 1, drunk_ = 0, drunkTo_ = 0;
    int gulpW_ = 0, w_ = 0, rampN_ = 192;
    double pos_ = 0, free_[2] = {};
    float quarters_[2] = { 1, 1 }, hz_[2] = { 1, 1 };
    bool first_ = true;
    uint32_t rng_ = 0x2545F491u;
};

}  // namespace phz
