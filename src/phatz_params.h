// phatz_params.h - Phatz parameter list.
//
// SPDX-License-Identifier: MIT
//
// PARAMETER ORDER IS FROZEN once released (saved projects, the skin, the Q-Links and the MPC Sample Knob FX mapping
// depend on it). Only ever append.
//
// The original's controls come first, module by module in signal order. Knobs run 0..100 %, the scale the original stores
// its patches in, so its factory patches are exact numbers here (phatz_factory.h).

#pragma once

namespace phz {

enum P
{
    kLevel,                                                 // ours: output trim, +-12 dB. Parameter 0 is nudged by the host on load.
    // --- BP FILTER: a low and a high cut, what falls outside can be mixed back (BR Mix), Link moves both cuts together
    kBpOn, kLow, kHigh, kLowRes, kHighRes, kBrMix, kLink,
    // --- DISTORTION: four in a row, each with its own amount
    kDistOn, kCrush, kMech, kTube, kExcite,
    // --- MM FILTER: 33 types, with an envelope follower on the cutoff
    kMmOn, kType, kCutoff, kRes, kAttack, kRelease, kEnv, kMmMix,
    // --- FLANGER, MAGIC EQ, COMPRESSOR, MASTER
    kFlgOn, kFlgAmt, kFlgRate,
    kEqOn, kEqAmt, kEqTune, kEqPhat,
    kCompOn, kAmount, kCompRel, kCompPhat,
    kMaster, kVolume, kMix,
    // --- the two LFOs
    kL1On, kL1Target, kL1Shape, kL1Depth, kL1Rate, kL1Sync,
    kL2On, kL2Target, kL2Shape, kL2Depth, kL2Rate, kL2Sync,
    // --- the X/Y pad: which knob each axis turns, and where the finger is
    kXTarget, kYTarget, kPadX, kPadY,
    // --- ours
    kInput, kLowKeep, kWidth,
    // --- the window: which LFO the face shows, which pick-list is open, the patch, the shelf the PATCH page shows, one-shot keys
    kLfoView, kList, kPatch, kShelf, kPrev, kNext, kRandom,
    // --- BENT page: circuit bends, all inert while Bend is down
    kBDrunk, kBStuck, kBGrowl, kBRegen, kBGulp, kBDroop, kBChain, kBend,
    kNumParams
};

// What the LFOs and the X/Y pad can turn, in the original's order (its patches store these numbers).
enum T
{
    tLow, tHigh, tLowRes, tHighRes, tBrMix, tCrush, tMech, tTube, tExcite, tMmMix, tAttack, tRelease, tEnv, tCutoff, tRes,
    tFlgAmt, tFlgRate, tEqAmt, tEqTune, tAmount, tCompRel, tMix, tVolume,
    kNumLfoTargets,
    tL1Depth = kNumLfoTargets, tL1Rate, tL2Depth, tL2Rate,      // X/Y pad only
    kNumPadTargets
};
constexpr int kTargetParam[kNumPadTargets] = {
    kLow, kHigh, kLowRes, kHighRes, kBrMix, kCrush, kMech, kTube, kExcite, kMmMix, kAttack, kRelease, kEnv, kCutoff, kRes,
    kFlgAmt, kFlgRate, kEqAmt, kEqTune, kAmount, kCompRel, kMix, kVolume, kL1Depth, kL1Rate, kL2Depth, kL2Rate };

// The pick-lists (kList): 0 = closed, i + 1 = the list that sets kListParam[i].
constexpr int kNumLists = 7;
constexpr int kListParam[kNumLists] = { kType, kL1Target, kL1Shape, kL2Target, kL2Shape, kXTarget, kYTarget };

}  // namespace phz
