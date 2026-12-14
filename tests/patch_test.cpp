// patch_test.cpp - the panel against the real plugin class: PATCH, < >, RANDOMIZE, LINK, the X/Y pad, and that a project
// load never has its knobs overwritten by any of them. Built and run by tools/run_tests.py.
//
// SPDX-License-Identifier: MIT

#define GC_PLUGIN_ENTRY(x)
#include "Phatz.cpp"

#include <memory>

static int gFail = 0, gAuto = 0;
static void check(bool ok, const char* what) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what); if (!ok) ++gFail; }

static VstIntPtr VSTCALLBACK_STUB(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float) { if (op == audioMasterAutomate) ++gAuto; return 0; }

struct Rig
{
    std::unique_ptr<Phatz> p = std::make_unique<Phatz>();
    AEffect fx{};
    float buf[2][128] = {};
    Rig() { p->effect_ = &fx; p->host_ = VSTCALLBACK_STUB; p->prepare(48000, 128); run(4); }
    void run(int blocks)
    {
        for (int i = 0; i < blocks; ++i)
        {
            const float* in[2] = { buf[0], buf[1] }; float* out[2] = { buf[0], buf[1] };
            mpc::ProcessContext c; c.inputs = in; c.outputs = out; c.numInputs = c.numOutputs = 2; c.numFrames = 128; c.sampleRate = 48000;
            p->process(c);
        }
    }
    bool isAt(int k, float v) const { return std::fabs(p->get(k) - v) < 0.02f; }
    bool is(int patch) const
    {
        float v[kNumParams]; patchValues(patch, v);
        for (int i = 0; i < kNumParams; ++i) if (!isAt(i, v[i])) return false;
        return true;
    }
};

int main()
{
    Rig r;
    const int n = numPatches();
    check(r.is(0), "starts on Init");
    r.p->set(kPatch, 60); r.run(2);
    check(!r.is(60), "PATCH has to stand still before it loads");
    gAuto = 0; r.run(10);
    check(r.is(60) && gAuto == kNumParams, "PATCH moved: the patch is loaded and every knob reported once");
    check(r.p->getInt(kShelf) == patchShelf(60), "... and the PATCH page shows its shelf");
    gAuto = 0; r.run(200);
    check(gAuto == 0 && r.is(60), "then silence: no report loop");
    r.p->set(kTube, 12); r.run(50);
    check(r.isAt(kTube, 12), "a knob turned afterwards stays where it was put");
    r.p->set(kShelf, 3); r.run(50); check(r.p->getInt(kShelf) == 3 && r.isAt(kTube, 12), "SHELF only turns the page");
    r.p->set(kNext, 1); r.run(3);
    check(r.is(61) && !r.p->getBool(kNext), "> loads the next patch at once and lets go");
    r.p->set(kPrev, 1); r.run(3); check(r.is(60), "< goes back");
    r.p->set(kPatch, 0); r.run(12); r.p->set(kPrev, 1); r.run(3); check(r.is(n - 1), "< on the first patch wraps to the last");
    r.p->set(kPatch, 0); r.run(12); r.p->set(kMmOn, 0); gAuto = 0; r.p->set(kRandom, 1); r.run(2);
    check(!r.p->getBool(kRandom) && gAuto == kNumParams && !r.isAt(kAmount, 35) && r.isAt(kCutoff, 100), "RANDOMIZE: new values, a module that is off is left alone, reported, lets go");
    const float t1 = r.p->get(kTube); r.run(60);
    check(r.p->get(kTube) == t1, "the thrown values stay");

    // LINK
    r.p->set(kPatch, 1); r.run(12); r.p->set(kPatch, 0); r.run(12);
    r.p->set(kLow, 20); r.p->set(kHigh, 70); r.run(50);
    check(r.isAt(kLow, 20) && r.isAt(kHigh, 70), "LINK off: the cuts move alone");
    r.p->set(kLink, 1); r.run(5); gAuto = 0;
    for (int i = 1; i <= 10; ++i) { r.p->set(kLow, 20.0f + (float)i); r.run(4); }
    r.run(150);
    check(r.isAt(kHigh, 80) && r.isAt(kLow, 30), "LINK on: HIGH keeps its distance while LOW moves");
    std::printf("      %d reports for that sweep\n", gAuto);
    check(gAuto > 0 && gAuto < 12, "... the host is told, sparingly");
    r.p->set(kHigh, r.p->get(kHigh) + 0.01f); r.run(200);
    check(r.isAt(kLow, 30), "a rounded echo of HIGH does not push LOW");
    r.p->set(kHigh, 60); r.run(200); check(r.isAt(kLow, 10), "and the other way round");

    // the pad
    r.p->set(kPatch, 1); r.run(12); r.p->set(kPatch, 0); r.run(12);
    r.p->set(kPadX, 42); r.run(6); check(r.isAt(kCutoff, 42), "pad X turns the knob it points at");
    r.p->set(kPadY, 33); r.run(6); check(r.isAt(kRes, 33) && r.isAt(kCutoff, 42), "pad Y too, X stays");
    r.p->set(kXTarget, tTube); r.run(6);
    check(r.isAt(kPadX, 30) && r.isAt(kTube, 30) && r.isAt(kCutoff, 42), "a new X target: the puck goes to that knob, nothing else moves");
    r.run(200); r.p->set(kPadX, 77); r.run(6); check(r.isAt(kTube, 77), "... and turns it from there");
    gAuto = 0; r.run(300); check(gAuto <= 1, "the pad falls silent");

    // pick-lists
    r.p->set(kList, 1); r.run(50); check(r.p->getInt(kList) == 1, "a pick-list stays open until something is picked");
    r.p->set(kType, 12); r.run(40); check(r.p->getInt(kList) == 0 && r.p->getInt(kType) == 12, "a pick closes it");

    // a project load: the SDK writes every parameter, then calls reset()
    Rig q;
    q.p->set(kPatch, 211); q.run(1); q.p->set(kLink, 1); q.p->set(kLow, 33); q.p->set(kPadX, 5); q.p->set(kVolume, 50); q.p->reset();
    gAuto = 0; q.run(200);
    check(q.isAt(kLow, 33) && q.isAt(kHigh, 100) && q.isAt(kVolume, 50) && q.isAt(kCutoff, 100) && gAuto == 0, "a project load keeps its own knobs, LINK and pad included");
    q.p->set(kNext, 1); q.run(3); check(q.is(212), "... and > goes on from the loaded patch");
    // a pick in the PRESET menu writes every parameter without a reset
    q.p->set(kPatch, 0); q.run(12); q.p->setProgram(300); q.run(200); check(q.is(300), "a PRESET menu pick lands exactly");
    q.p->set(kLink, 1); q.p->set(kLow, 12); q.run(200); q.p->setProgram(300); q.run(200); check(q.is(300), "... also the same one again");

    std::string s;
    r.p->set(kL1Sync, 1);
    auto say = [&](int k, float v) { r.p->formatValue(k, v, s); return s; };
    check(say(kL1Rate, 68.75f) == "1/4" && say(kL1Rate, 81.25f) == "1/8 T" && say(kL1Rate, 50) == "1 Bar" && say(kL1Rate, 0) == "32 Bars D" && say(kL1Rate, 100) == "1/32 T", "synced rates read as note values");
    std::printf("\n%s: %d failure(s)\n", gFail ? "FAILED" : "ALL PASS", gFail);
    return gFail;
}
