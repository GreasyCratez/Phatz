// phatz_map.h - parameter defaults, the plain-value -> engine Settings map, the patches and RANDOMIZE.
//
// SPDX-License-Identifier: MIT
//
// Shared by the plugin, the tests and tools/level_fit.cpp, so they all render exactly the patches the user gets.

#pragma once

#include "phatz_engine.h"
#include "phatz_factory.h"
#include "phatz_params.h"

#include <cmath>
#include <initializer_list>

namespace phz {

// Plain defaults, in parameter order (knobs in %, trims in dB, choices = index, switches 0/1). This is the Init patch:
// the modules behind the six knobs the MPC Sample offers are on, the rest is off and set to something sensible.
constexpr float kDef[kNumParams] = {
    0,                                  // Level: 0 dB
    0, 0, 100, 50, 50, 0, 0,            // BP FILTER off, Low, High, Low Res, High Res, BR Mix, Link
    1, 0, 0, 30, 0,                     // DISTORTION on: Crush, Mech, Tube, Excite
    1, 1, 100, 0, 30, 50, 0, 100,       // MM FILTER on: LP Fat, Cutoff open, Res, Attack, Release, Env, Mix
    0, 50, 10,                          // FLANGER off: Amount, Rate 0.16 Hz
    1, 30, 50, 0,                       // MAGIC EQ on: Amount, Tune 90 Hz, Phat
    1, 35, 10, 0,                       // COMPRESSOR on: Amount, Release 250 ms, Phat
    1, 58, 100,                         // Master on, Volume, Mix
    0, tCutoff, kSine, 50, 68.75f, 1,   // LFO 1 off: Cutoff, sine, half depth, 1/4, synced
    0, tVolume, kSine, 50, 78.125f, 1,  // LFO 2 off: Volume, sine, half depth, 1/8, synced
    tCutoff, tRes, 100, 0,              // X/Y pad: Cutoff, Res
    0, 0, 100,                          // Input 0 dB, Low Keep off, Width 100 %
    0, 0, 0, 0, 0, 0, 0,                // LFO view, open list, Patch, Shelf, Prev, Next, Randomize
    0, 0, 0, 0, 0, 0, 0, 0,             // BENT
};

inline bool isSwitch(int k)
{
    switch (k)
    {
        case kBpOn: case kLink: case kDistOn: case kMmOn: case kFlgOn: case kEqOn: case kEqPhat: case kCompOn: case kCompPhat:
        case kMaster: case kL1On: case kL1Sync: case kL2On: case kL2Sync: case kPrev: case kNext: case kRandom: case kBend: return true;
        default: return false;
    }
}
inline int choicesOf(int k)                     // how many values a choice has, 0 = not a choice
{
    switch (k)
    {
        case kType: return kNumTypes;
        case kL1Target: case kL2Target: return kNumLfoTargets;
        case kL1Shape: case kL2Shape: return kNumShapes;
        case kXTarget: case kYTarget: return kNumPadTargets;
        case kBChain: return 3;
        default: return 0;
    }
}

inline Settings toSettings(const float* v)
{
    auto on = [&](int k) { return v[k] >= 0.5f; };
    auto pc = [&](int k) { return clamp01(v[k] * 0.01f); };
    auto ix = [&](int k) { return std::clamp((int)std::lround(v[k]), 0, choicesOf(k) - 1); };
    Settings s;
    for (int i = 0; i < kNumPadTargets; ++i) s.n[i] = pc(kTargetParam[i]);
    s.bpOn = on(kBpOn); s.distOn = on(kDistOn); s.mmOn = on(kMmOn); s.flgOn = on(kFlgOn); s.eqOn = on(kEqOn);
    s.compOn = on(kCompOn); s.master = on(kMaster); s.eqPhat = on(kEqPhat); s.compPhat = on(kCompPhat);
    s.type = ix(kType);
    for (int i = 0; i < 2; ++i)
    {
        const int b = i ? kL2On : kL1On;
        s.lfo[i].on = on(b); s.lfo[i].target = ix(b + 1); s.lfo[i].shape = ix(b + 2); s.lfo[i].sync = on(b + 5);
    }
    s.level = v[kLevel]; s.input = v[kInput]; s.lowKeep = pc(kLowKeep); s.width = v[kWidth] * 0.01f;
    s.bend = on(kBend);
    s.bDrunk = pc(kBDrunk); s.bStuck = pc(kBStuck); s.bGrowl = pc(kBGrowl);
    s.bRegen = pc(kBRegen); s.bGulp = pc(kBGulp); s.bDroop = pc(kBDroop);
    s.bChain = ix(kBChain);
    return s;
}

// The original numbers its filter types in the order they were added; our menu groups them. Its number -> ours.
inline int typeFromOriginal(int t)
{
    static constexpr int lowBandHigh[3] = { kLp0, kBp0, kHp0 };
    static constexpr int single[9] = { kPeak, kNotch, kCombPlus, kRing, kCombMinus, kLp0, kFxTube, kFxMech, kFxBits };   // 6..14
    if (t < 3) return lowBandHigh[t];                        // Clean
    if (t < 6) return lowBandHigh[t - 3] + 1;                // Fat
    if (t < 15) return single[t - 6];
    if (t < 33) return lowBandHigh[(t - 15) / 6] + 2 + (t - 15) % 6;
    return kFormant;
}

// --- our own patches: what differs from Init ------------------------------------------------------------------------------
struct KV { int p; float v; };
struct OwnPatch { const char* name; std::initializer_list<KV> kv; };

inline const std::initializer_list<OwnPatch>& ownPatches()
{
    static const std::initializer_list<OwnPatch> p = {
        { "Init", {} },
        { "Flat", { { kDistOn, 0 }, { kMmOn, 0 }, { kEqOn, 0 }, { kCompOn, 0 }, { kTube, 0 }, { kEqAmt, 0 }, { kAmount, 0 }, { kVolume, 100 } } },
        { "Drum Butter", { { kTube, 42 }, { kExcite, 18 }, { kEqAmt, 45 }, { kEqTune, 35 }, { kAmount, 55 }, { kCompPhat, 1 }, { kMix, 70 }, { kLowKeep, 40 } } },
        { "Sub Bloom", { { kTube, 55 }, { kEqAmt, 70 }, { kEqTune, 25 }, { kEqPhat, 1 }, { kAmount, 40 }, { kCompPhat, 1 }, { kLowKeep, 70 } } },
        { "Dusty Crate", { { kBpOn, 1 }, { kLow, 22 }, { kHigh, 78 }, { kCrush, 38 }, { kTube, 48 }, { kCutoff, 84 }, { kEqAmt, 40 }, { kAmount, 50 }, { kWidth, 70 } } },
        { "Breathing Room", { { kTube, 20 }, { kL2On, 1 }, { kL2Target, tVolume }, { kL2Shape, kSawUp }, { kL2Depth, 45 }, { kL2Rate, 68.75f }, { kCompPhat, 1 } } },
        { "Slow Tide", { { kType, 7 }, { kCutoff, 62 }, { kRes, 38 }, { kL1On, 1 }, { kL1Depth, 42 }, { kL1Rate, 40.625f }, { kFlgOn, 1 }, { kFlgAmt, 45 } } },
        { "Touch Funk", { { kType, 2 }, { kCutoff, 34 }, { kRes, 62 }, { kAttack, 15 }, { kRelease, 48 }, { kEnv, 55 }, { kTube, 35 } } },
        { "Vowel Dancer", { { kType, kFormant }, { kCutoff, 55 }, { kRes, 55 }, { kMmMix, 70 }, { kL1On, 1 }, { kL1Shape, kDrift }, { kL1Depth, 50 }, { kL1Rate, 68.75f }, { kTube, 55 } } },
        { "Late Night Radio", { { kBpOn, 1 }, { kLow, 44 }, { kHigh, 70 }, { kLowRes, 62 }, { kTube, 50 }, { kBrMix, 8 }, { kAmount, 60 }, { kWidth, 40 } } },
        { "Bent: Drunk Clock", { { kBend, 1 }, { kBDrunk, 75 }, { kType, 1 }, { kCutoff, 58 }, { kRes, 45 }, { kL1On, 1 }, { kL1Depth, 45 }, { kL1Rate, 78.125f } } },
        { "Bent: Stuck Bits", { { kBend, 1 }, { kBStuck, 65 }, { kCrush, 25 }, { kTube, 40 }, { kCutoff, 88 } } },
        { "Bent: Growler", { { kBend, 1 }, { kBGrowl, 80 }, { kType, 5 }, { kCutoff, 64 }, { kRes, 40 }, { kEqAmt, 45 } } },
        { "Bent: Feedback Pipe", { { kBend, 1 }, { kBRegen, 75 }, { kFlgOn, 1 }, { kFlgAmt, 70 }, { kFlgRate, 20 }, { kTube, 25 } } },
        { "Bent: Hiccup", { { kBend, 1 }, { kBGulp, 85 }, { kAmount, 60 }, { kCompPhat, 1 } } },
        { "Bent: Back To Front", { { kBend, 1 }, { kBChain, 1 }, { kBDroop, 55 }, { kTube, 50 }, { kMech, 15 }, { kCutoff, 82 } } },
    };
    return p;
}
// our own LEVEL trims, dB, in the same order (from tools/level_fit.cpp)
constexpr float kOwnTrim[] = { 0, 0, 0.3f, -1.3f, 1.1f, 0.7f, 3.5f, -0.1f, 4.3f, 6.1f, -0.8f, -1.1f, 1.5f, 2.1f, 4.7f, -4 };

inline int numOwn() { return (int)ownPatches().size(); }
inline int numPatches() { return numOwn() + kNumFactory; }
inline const char* patchName(int i) { return i < numOwn() ? (ownPatches().begin() + i)->name : kFactory[i - numOwn()].name; }
inline int patchShelf(int i) { return i < numOwn() ? 0 : (int)kFactory[i - numOwn()].shelf; }

// a patch as plain parameter values, in parameter order
inline void patchValues(int index, float* v)
{
    index = std::clamp(index, 0, numPatches() - 1);
    for (int i = 0; i < kNumParams; ++i) v[i] = kDef[i];
    if (index < numOwn())
    {
        v[kLevel] = kOwnTrim[index];
        for (const KV& x : (ownPatches().begin() + index)->kv) v[x.p] = x.v;
    }
    else
    {
        // where each of the original's 47 numbers goes; the knobs are 0..100 %
        static constexpr int to[47] = {
            kBpOn, kLow, kHigh, kLowRes, kHighRes, kBrMix, kLink, kDistOn, kCrush, kMech, kTube, kExcite,
            kMmOn, kMmMix, kType, kAttack, kRelease, kEnv, kCutoff, kRes, kFlgOn, kFlgAmt, kFlgRate, kEqOn, kEqAmt, kEqTune,
            kCompOn, kAmount, kCompRel, kMix, kVolume,
            kL1On, kL1Target, kL1Shape, kL1Depth, kL1Rate, kL1Sync, kL2On, kL2Target, kL2Shape, kL2Depth, kL2Rate, kL2Sync,
            kXTarget, kYTarget, kCompPhat, kEqPhat };
        const FactoryRow& r = kFactory[index - numOwn()];
        for (int i = 0; i < 47; ++i)
        {
            const int k = to[i], c = choicesOf(k), whole = (int)(r.v[i] / 100);          // choices are stored in hundredths
            if (k == kType) v[k] = (float)typeFromOriginal(std::min(whole, 33));
            else if (c > 0) v[k] = (float)std::min(whole, c - 1);
            else if (isSwitch(k)) v[k] = r.v[i] >= 5000 ? 1.0f : 0.0f;
            else v[k] = 0.01f * (float)r.v[i];
        }
        v[kLevel] = 0.1f * (float)r.trim;
    }
    v[kPadX] = v[kTargetParam[(int)v[kXTarget]]];
    v[kPadY] = v[kTargetParam[(int)v[kYTarget]]];
    v[kPatch] = (float)index;
    v[kShelf] = (float)patchShelf(index);
}

// RANDOMIZE, like the original's: new values for every module that is switched on, none for one that is off, steered away
// from settings that make no sound, with VOLUME following the drive. r() gives 0..1.
template <class Rand>
inline void randomize(float* v, Rand&& r)
{
    auto on = [&](int k) { return v[k] >= 0.5f; };
    auto pick = [&](int n) { return (float)std::min(n - 1, (int)(r() * (float)n)); };
    float heat = 0.0f;                           // a guess at how much louder the box gets, dB
    if (on(kBpOn))
    {
        v[kLow] = 45.0f * r() * r(); v[kHigh] = 100.0f - 35.0f * r() * r();
        v[kLowRes] = 30.0f + 45.0f * r(); v[kHighRes] = 30.0f + 45.0f * r(); v[kBrMix] = r() < 0.5f ? 0.0f : 60.0f * r();
    }
    if (on(kDistOn))
    {   // one or two of the four, rarely all
        for (int k : { kCrush, kMech, kTube, kExcite }) v[k] = r() < (k == kTube ? 0.2f : 0.6f) ? 0.0f : 100.0f * r() * (k == kTube ? 1.0f : r());
        heat += 0.06f * v[kTube] + 0.10f * v[kMech] + 0.02f * v[kExcite];
    }
    if (on(kMmOn))
    {
        const int t = (int)pick(kNumTypes);
        v[kType] = (float)t;
        const int pass = t < kPeak ? t / 8 : 3;
        v[kCutoff] = pass == 0 ? 45.0f + 55.0f * r() : pass == 1 ? 35.0f + 35.0f * r() : pass == 2 ? 40.0f * r() : 25.0f + 50.0f * r();
        v[kRes] = t >= kFxTube ? 100.0f * r() : 80.0f * r() * r();
        if (t == kPeak) heat += 0.08f * v[kRes];
        v[kAttack] = 70.0f * r(); v[kRelease] = 20.0f + 60.0f * r(); v[kEnv] = r() < 0.5f ? 0.0f : 60.0f * r();
        v[kMmMix] = pass == 1 || t == kFormant || t == kRing ? 35.0f + 30.0f * r() : r() < 0.5f ? 100.0f : 50.0f + 50.0f * r();
    }
    if (on(kFlgOn)) { v[kFlgAmt] = 15.0f + 75.0f * r(); v[kFlgRate] = 70.0f * r() * r(); }
    if (on(kEqOn)) { v[kEqAmt] = 90.0f * r(); v[kEqTune] = 15.0f + 65.0f * r(); v[kEqPhat] = r() < 0.4f ? 1.0f : 0.0f; heat += 0.03f * v[kEqAmt]; }
    if (on(kCompOn)) { v[kAmount] = 90.0f * r(); v[kCompRel] = 2.0f + 25.0f * r() * r(); v[kCompPhat] = r() < 0.5f ? 1.0f : 0.0f; heat += 0.085f * v[kAmount]; }
    for (int b : { (int)kL1On, (int)kL2On })
        if (on(b))
        {
            // a whole sweep of the volume or the mix is fine, one of a filter that is off would do nothing
            v[b + 1] = pick(kNumLfoTargets); v[b + 2] = pick(kNumShapes); v[b + 3] = 15.0f + 60.0f * r();
            v[b + 4] = on(b + 5) ? (13.0f + pick(16)) * 3.125f : 5.0f + 60.0f * r();
            if ((int)v[b + 1] == tVolume || (int)v[b + 1] == tHigh || (int)v[b + 1] == tLow) v[b + 3] *= 0.6f;
        }
    if (on(kMaster)) { v[kVolume] = 100.0f * std::pow(10.0f, -heat / 30.0f); v[kMix] = r() < 0.6f ? 100.0f : 45.0f + 55.0f * r(); v[kLevel] = 0.0f; }
    v[kPadX] = v[kTargetParam[(int)v[kXTarget]]];
    v[kPadY] = v[kTargetParam[(int)v[kYTarget]]];
}

}  // namespace phz
