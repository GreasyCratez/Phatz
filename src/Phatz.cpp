// Phatz.cpp - Phatz: band-pass, four distortions, a 33-type filter, flanger, bass EQ and compressor in a row, two LFOs and
// an envelope follower, an insert effect for standalone MPCs, modelled on a well-loved "phattening" multi-effect of the
// 2000s - its factory patches included.
//
// SPDX-License-Identifier: MIT
//
// The DSP lives in src/phatz_engine.h (signal flow in its header), the parameter list in src/phatz_params.h, the defaults /
// settings map / patches / RANDOMIZE in src/phatz_map.h (shared with the tests). This file feeds the engine, formats the
// values for the screen and runs the parts of the panel that write other parameters:
//
// The patch window: PATCH says which patch is loaded and loads one when it moves; < > and RANDOMIZE are one-shot keys.
//   * the work is done at the start of a block on the audio thread, and the host is then told every parameter once (the
//     same short burst gc_preset_report.h sends after a pick in the MPC's PRESET menu);
//   * a project load also moves PATCH. The SDK calls reset() right after a load, and a moved PATCH only counts once it has
//     stood still for kSettle samples with no reset: so a load never overwrites the knobs it has just restored;
//   * the keys let go by themselves (value 0), and the host's echo of our report writes back the same values: no loop.
// LINK (the two BP FILTER cuts keep their distance) and the X/Y PAD (each axis turns the knob it is pointed at) work the
// same way: a move counts after kFollow samples without a reset, so a load passes them by. The sound follows at once; the
// host hears about the one or two knobs concerned about twelve times a second, only while the finger moves.
//
// Threads (the MoodRing 0.1.3 way): no threads of our own; prepare() / reset() can arrive on the UI thread while
// process() runs, so they only raise a flag. MIDI: effects get none on the MPC.

#include "mpc_plugin.h"
#include "gc_preset_report.h"   // the MPC's knobs follow a preset pick
#include "phatz_engine.h"
#include "phatz_map.h"
#include "phatz_params.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace phz;

class Phatz : public mpc::Plugin
{
public:
    Phatz() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        // values are written out by formatValue(), unit and all, so the unit is left empty here
        auto knob = [&](const char* id, const char* name, int i) { addParam(floatParam(id, name, 0.0f, 100.0f, kDef[i], "", 1)); };
        auto trim = [&](const char* id, const char* name, int i) { addParam(floatParam(id, name, -12.0f, 12.0f, kDef[i], "", 1)); };
        auto sw = [&](const char* id, const char* name, int i) { addParam(boolParam(id, name, kDef[i] >= 0.5f)); };
        auto key = [&](const char* id, const char* name) { Param p = boolParam(id, name, false); p.automatable = false; addParam(p); };
        auto choice = [&](const char* id, const char* name, const std::vector<std::string>& n, int i) { addParam(choiceParam(id, name, n, (int)kDef[i])); };
        const std::vector<std::string> types = {
            "LP Clean", "LP Fat", "LP SVF", "LP K", "LP X", "LP M", "LP 4-Pole X", "LP 4-Pole M",
            "BP Clean", "BP Fat", "BP SVF", "BP K", "BP X", "BP M", "BP 4-Pole X", "BP 4-Pole M",
            "HP Clean", "HP Fat", "HP SVF", "HP K", "HP X", "HP M", "HP 4-Pole X", "HP 4-Pole M",
            "Peak", "Notch", "Formant", "Comb +", "Comb -", "Ring Mod", "Tube Dist", "Mech Dist", "Bit Reduce" };
        std::vector<std::string> targets = {
            "BP Low", "BP High", "Low Res", "High Res", "BR Mix", "Crush", "Mech", "Tube", "Excite", "MMF Mix", "MMF Attack", "MMF Release",
            "MMF Env", "Cutoff", "Res", "Flg Amount", "Flg Rate", "EQ Amount", "EQ Tune", "Comp Amount", "Comp Release", "Mix", "Volume" };
        const std::vector<std::string> shapes = { "Sine", "Triangle", "Square", "Saw Down", "Saw Up", "Random", "Drift", "Inv Sine", "Inv Triangle", "Inv Square" };

        trim("level", "Level", kLevel);
        sw("bp_on", "BP On", kBpOn);
        knob("bp_low", "Low", kLow);
        knob("bp_high", "High", kHigh);
        knob("bp_low_res", "Low Res", kLowRes);
        knob("bp_high_res", "High Res", kHighRes);
        knob("br_mix", "BR Mix", kBrMix);
        sw("bp_link", "Link", kLink);
        sw("dist_on", "Dist On", kDistOn);
        knob("crush", "Crush", kCrush);
        knob("mech", "Mech", kMech);
        knob("tube", "Tube", kTube);
        knob("excite", "Excite", kExcite);
        sw("mmf_on", "MMF On", kMmOn);
        choice("mmf_type", "Type", types, kType);
        knob("cutoff", "Cutoff", kCutoff);
        knob("res", "Res", kRes);
        knob("mmf_attack", "Attack", kAttack);
        knob("mmf_release", "Release", kRelease);
        knob("mmf_env", "Env", kEnv);
        knob("mmf_mix", "MMF Mix", kMmMix);
        sw("flg_on", "Flanger On", kFlgOn);
        knob("flg_amount", "Flg Amount", kFlgAmt);
        knob("flg_rate", "Flg Rate", kFlgRate);
        sw("eq_on", "EQ On", kEqOn);
        knob("eq_amount", "EQ Amount", kEqAmt);
        knob("eq_tune", "EQ Tune", kEqTune);
        sw("eq_phat", "EQ Phat", kEqPhat);
        sw("comp_on", "Comp On", kCompOn);
        knob("amount", "Amount", kAmount);
        knob("comp_release", "Comp Release", kCompRel);
        sw("comp_phat", "Comp Phat", kCompPhat);
        sw("master", "Master On", kMaster);
        knob("volume", "Volume", kVolume);
        knob("mix", "Mix", kMix);
        sw("lfo1_on", "LFO1 On", kL1On);
        choice("lfo1_target", "LFO1 Target", targets, kL1Target);
        choice("lfo1_shape", "LFO1 Shape", shapes, kL1Shape);
        knob("lfo1_depth", "LFO1 Depth", kL1Depth);
        knob("lfo1_rate", "LFO1 Rate", kL1Rate);
        sw("lfo1_sync", "LFO1 Sync", kL1Sync);
        sw("lfo2_on", "LFO2 On", kL2On);
        choice("lfo2_target", "LFO2 Target", targets, kL2Target);
        choice("lfo2_shape", "LFO2 Shape", shapes, kL2Shape);
        knob("lfo2_depth", "LFO2 Depth", kL2Depth);
        knob("lfo2_rate", "LFO2 Rate", kL2Rate);
        sw("lfo2_sync", "LFO2 Sync", kL2Sync);
        for (const char* t : { "LFO1 Depth", "LFO1 Rate", "LFO2 Depth", "LFO2 Rate" }) targets.push_back(t);
        choice("pad_x_target", "X Target", targets, kXTarget);
        choice("pad_y_target", "Y Target", targets, kYTarget);
        knob("pad_x", "Pad X", kPadX);
        knob("pad_y", "Pad Y", kPadY);
        // ours
        trim("input", "Input", kInput);
        knob("low_keep", "Low Keep", kLowKeep);
        addParam(floatParam("width", "Width", 0.0f, 200.0f, kDef[kWidth], "", 0));
        // the window
        { Param p = choiceParam("lfo_view", "LFO View", { "LFO 1", "LFO 2" }, 0); p.automatable = false; addParam(p); }
        { Param p = choiceParam("list", "Open List", { "Closed", "Type", "LFO1 Target", "LFO1 Shape", "LFO2 Target", "LFO2 Shape", "X Target", "Y Target" }, 0); p.automatable = false; addParam(p); }
        std::vector<std::string> names;
        for (int i = 0; i < numPatches(); ++i) names.push_back(patchName(i));
        { Param p = choiceParam("patch", "Patch", names, 0); p.automatable = false; addParam(p); }
        { Param p = choiceParam("shelf", "Shelf", std::vector<std::string>(kShelfNames, kShelfNames + kNumShelves), 0); p.automatable = false; addParam(p); }
        key("patch_prev", "Patch Prev");
        key("patch_next", "Patch Next");
        key("randomize", "Randomize");
        // BENT page: circuit bends. Plugin-only; inert while Bend is down.
        knob("b_drunk", "Drunk", kBDrunk);          // the LFO clock and the cutoff wander
        knob("b_stuck", "Stuck", kBStuck);          // two data lines of the crusher soldered high
        knob("b_growl", "Growl", kBGrowl);          // the filter's output wired to its own volume
        knob("b_regen", "Regen", kBRegen);          // flanger feedback past the panel's limit
        knob("b_gulp", "Gulp", kBGulp);             // the compressor hears its own past
        knob("b_droop", "Droop", kBDroop);          // a supply with a dying cap
        addParam(choiceParam("b_chain", "Chain", { "Stock", "Reverse", "EQ 1st" }, 0));
        addParam(boolParam("b_bend", "Bend", false));                              // the master toggle: down = stock
        if (numParams() != kNumParams) mpc::log("Phatz: parameter count mismatch");

        float v[kNumParams];
        for (int i = 0; i < numPatches(); ++i)
        {
            patchValues(i, v);
            addProgram(patchName(i), std::vector<float>(v, v + kNumParams));
        }
        rng_ = (uint32_t)std::chrono::steady_clock::now().time_since_epoch().count() | 1u;
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        pendingFs_.store(sampleRate > 1000.0 ? sampleRate : 48000.0, std::memory_order_release);
        resetPending_.store(true, std::memory_order_release);
    }

    void reset() override { resetPending_.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override
    {
        const double newFs = pendingFs_.exchange(0.0, std::memory_order_acq_rel);
        if (newFs > 0.0) engine_.prepare((float)newFs);
        if (resetPending_.exchange(false, std::memory_order_acq_rel))
        {
            engine_.reset();
            loaded_ = seen_ = getInt(kPatch);          // a load (or a start): the knobs are right as they are
            still_ = 0;
            resync();
            listWas_ = -1;
            if (getInt(kList) != 0) set(kList, 0.0f);
        }
        patchWindow(ctx.numFrames);
        followHands(ctx.numFrames);
        pickList();

        float v[kNumParams];
        for (int i = 0; i < kNumParams; ++i) v[i] = get(i);
        engine_.set(toSettings(v));

        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : ctx.inputs[0];
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        const auto& t = ctx.transport;
        engine_.process(inL, inR, outL, outR, ctx.numFrames, t.valid && t.tempoValid ? t.bpm : 120.0,
                        t.valid && t.playing && t.ppqValid ? t.ppqPos : -1.0);
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char buf[40];
        const float n = v * 0.01f;
        auto hz = [&](float f) {
            if (f >= 1000.0f) std::snprintf(buf, sizeof buf, "%.1f kHz", (double)f / 1000.0);
            else if (f >= 10.0f) std::snprintf(buf, sizeof buf, "%d Hz", (int)std::lround(f));
            else std::snprintf(buf, sizeof buf, "%.2f Hz", (double)f);
        };
        auto ms = [&](float t) {
            if (t >= 1000.0f) std::snprintf(buf, sizeof buf, "%.2f s", (double)t / 1000.0);
            else std::snprintf(buf, sizeof buf, t < 10.0f ? "%.1f ms" : "%.0f ms", (double)t);
        };
        switch (index)
        {
            case kLevel: case kInput: std::snprintf(buf, sizeof buf, "%+.1f dB", (double)v); break;
            case kLow: case kHigh: case kCutoff: hz(bandHz(n)); break;
            case kCrush: if (v < 0.05f) { out = "Off"; return true; } std::snprintf(buf, sizeof buf, "%.1f bit", (double)crushBits(n)); break;
            case kAttack: ms(attackMs(n)); break;
            case kRelease: ms(releaseMs(n)); break;
            case kFlgRate: hz(flangeHz(n)); break;
            case kEqTune: hz(tuneHz(n)); break;
            case kCompRel: ms(compRelMs(n)); break;
            case kVolume:
                if (v < 0.5f) { out = "Off"; return true; }
                std::snprintf(buf, sizeof buf, "%+.1f dB", 20.0 * std::log10((double)volumeGain(n))); break;
            case kL1Rate: case kL2Rate:
                if (getBool(index + 1))
                {
                    const int s = syncStep(n), p = 5 - s / 3;                        // 2^p bars
                    const char* tail = s % 3 == 0 ? " D" : s % 3 == 2 ? " T" : "";
                    if (p > 0) std::snprintf(buf, sizeof buf, "%d Bars%s", 1 << p, tail);
                    else if (p == 0) std::snprintf(buf, sizeof buf, "1 Bar%s", tail);
                    else std::snprintf(buf, sizeof buf, "1/%d%s", 1 << -p, tail);
                }
                else hz(lfoHz(n));
                break;
            case kBDrunk: case kBStuck: case kBGrowl: case kBRegen: case kBGulp: case kBDroop:
                if (v < 0.5f) { out = "Off"; return true; }
                std::snprintf(buf, sizeof buf, "%d %%", (int)std::lround(v)); break;
            default:
                if (isSwitch(index) || choicesOf(index) > 0 || index == kLfoView || index == kList || index == kPatch || index == kShelf) return false;
                std::snprintf(buf, sizeof buf, "%d %%", (int)std::lround(v)); break;
        }
        out = buf;
        return true;
    }

private:
    static constexpr int kSettle = 1024;               // ~20 ms: a moved PATCH must stand still this long
    static constexpr int kFollow = 256;                // ~5 ms before LINK and the pad act on a move
    static constexpr int kTell = 4096;                 // ~85 ms between two reports while a finger moves
    static constexpr int kGuard = 16384;               // ~340 ms: late echoes of a knob we have just moved count for nothing
    static constexpr float kMoved = 0.04f;             // %: smaller differences are the host rounding our own values

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Phatz";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('P', 'h', 't', 'z');   // == "uid" in plugin.json
        i.version = 100;
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.sendsMidi = false;
        i.wantsMidi = false;
        i.tailSamples = 0;
        return i;
    }

    float rnd() { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return (float)(rng_ >> 8) * (1.0f / 16777216.0f); }

    bool isPatch(const float* v) const { for (int i = 0; i < kNumParams; ++i) if (std::fabs(get(i) - v[i]) >= 0.02f) return false; return true; }

    void patchWindow(int frames)
    {
        const int n = numPatches();
        int want = getInt(kPatch);
        bool dirty = false;
        float v[kNumParams];
        const bool prev = getBool(kPrev), next = getBool(kNext), dice = getBool(kRandom);
        if (prev || next || dice)
        {
            set(kPrev, 0.0f); set(kNext, 0.0f); set(kRandom, 0.0f);
            dirty = true;
            if (prev != next) { want = (want + (next ? 1 : n - 1)) % n; loaded_ = -1; seen_ = want; still_ = kSettle; }
            if (dice)
            {
                for (int i = 0; i < kNumParams; ++i) v[i] = get(i);
                randomize(v, [this] { return rnd(); });
                for (int i = 0; i <= kPadY; ++i) set(i, v[i]);
            }
        }
        if (want != seen_) { seen_ = want; still_ = 0; }
        else if (want != loaded_)
        {
            still_ += frames;
            if (still_ >= kSettle)
            {
                patchValues(want, v);                  // a pick in the PRESET menu has already set (and reports) them
                if (!isPatch(v)) { for (int i = 0; i < kNumParams; ++i) set(i, v[i]); dirty = true; }
                loaded_ = want;
                resync();
            }
        }
        if (dirty)
        {
            resync();
            for (int i = 0; i < kNumParams; ++i) notifyHostParameterChanged(i);
            requestDisplayUpdate();
        }
    }

    // ---- LINK and the X/Y pad -----------------------------------------------------------------------------------------
    static constexpr int kNumHands = 6;
    static constexpr int kHand[kNumHands] = { kLow, kHigh, kPadX, kPadY, kXTarget, kYTarget };

    void resync()
    {
        for (int i = 0; i < kNumHands; ++i) { was_[i] = get(kHand[i]); guard_[i] = 0; }
        age_ = 0;
        for (int& t : tell_) t = -1;
    }
    void move(int param, float value)                  // writes a knob for the user, and queues the report
    {
        set(param, value);
        for (int i = 0; i < kNumHands; ++i) if (kHand[i] == param) { was_[i] = value; guard_[i] = kGuard; }
        queue(param);
    }

    void followHands(int frames)
    {
        if (getInt(kPatch) != loaded_) { resync(); return; }      // a patch is on its way
        bool moved = false;
        for (int i = 0; i < kNumHands; ++i)
        {
            if (guard_[i] > 0) { guard_[i] -= frames; was_[i] = get(kHand[i]); }
            moved = moved || std::fabs(get(kHand[i]) - was_[i]) > kMoved;
        }
        age_ = moved ? age_ + frames : 0;
        if (moved && age_ >= kFollow)
        {
            age_ = 0;
            float v[kNumParams];
            patchValues(loaded_, v);
            if (isPatch(v)) { resync(); return; }                 // the same patch picked again
            float now[kNumHands], d[kNumHands];
            for (int i = 0; i < kNumHands; ++i) { now[i] = get(kHand[i]); d[i] = now[i] - was_[i]; was_[i] = now[i]; }
            const bool lo = std::fabs(d[0]) > kMoved, hi = std::fabs(d[1]) > kMoved;
            if (getBool(kLink) && lo != hi) move(lo ? kHigh : kLow, std::clamp(now[lo ? 1 : 0] + d[lo ? 0 : 1], 0.0f, 100.0f));
            for (int a = 0; a < 2; ++a)
            {
                const int knob = kTargetParam[std::clamp((int)std::lround(now[4 + a]), 0, (int)kNumPadTargets - 1)];
                if (std::fabs(d[4 + a]) > kMoved) move(a ? kPadY : kPadX, get(knob));       // pointed elsewhere: the puck goes there
                else if (std::fabs(d[2 + a]) > kMoved) set(knob, now[2 + a]), queue(knob);
            }
        }
        tellIn_ -= frames;
        if (tellIn_ <= 0)
        {
            for (int& t : tell_) if (t >= 0) { notifyHostParameterChanged(t); t = -1; tellIn_ = kTell; }
            if (tellIn_ < 0) tellIn_ = 0;
        }
    }
    // An open pick-list closes as soon as its choice has changed (a tap beside the list closes it too: the skin writes 0).
    void pickList()
    {
        const int l = getInt(kList);
        if (l <= 0 || l > kNumLists) { listWas_ = -1; return; }
        const int now = getInt(kListParam[l - 1]);
        if (listWas_ < 0 || listOpen_ != l) { listWas_ = now; listOpen_ = l; }
        else if (now != listWas_) { set(kList, 0.0f); queue(kList); listWas_ = -1; }
    }
    void queue(int param)
    {
        for (int& t : tell_) if (t == param) return;
        for (int& t : tell_) if (t < 0) { t = param; return; }
    }

    phz::Engine engine_;
    std::atomic<double> pendingFs_{ 48000.0 };
    std::atomic<bool> resetPending_{ true };
    int loaded_ = 0, seen_ = 0, still_ = 0;            // audio thread: the patch the knobs came from, the last PATCH seen
    float was_[kNumHands] = {};                        // the last values LINK and the pad have dealt with
    int guard_[kNumHands] = {}, age_ = 0, tell_[4] = { -1, -1, -1, -1 }, tellIn_ = 0;
    int listWas_ = -1, listOpen_ = 0;                  // the open pick-list and the choice it opened on
    uint32_t rng_ = 1;
};

GC_PLUGIN_ENTRY(Phatz)
