// Factory presets, written in real units (Hz, seconds, dB, labels). Anything not listed takes its
// default. Every preset wires its four macros through the mod matrix.
#include <cmath>
#include <string>

#include "presets.hpp"

namespace wt {

namespace {

using V = std::vector<PresetValue>;

V operator+(V a, const V& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

const char* const kModKeys[kModSlots][3] = {
    {"mod1.src", "mod1.dst", "mod1.amt"}, {"mod2.src", "mod2.dst", "mod2.amt"}, {"mod3.src", "mod3.dst", "mod3.amt"},
    {"mod4.src", "mod4.dst", "mod4.amt"}, {"mod5.src", "mod5.dst", "mod5.amt"}, {"mod6.src", "mod6.dst", "mod6.amt"},
    {"mod7.src", "mod7.dst", "mod7.amt"}, {"mod8.src", "mod8.dst", "mod8.amt"}};
const char* const kStepKeys[kGateSteps] = {"gate.step1",  "gate.step2",  "gate.step3",  "gate.step4",
                                           "gate.step5",  "gate.step6",  "gate.step7",  "gate.step8",
                                           "gate.step9",  "gate.step10", "gate.step11", "gate.step12",
                                           "gate.step13", "gate.step14", "gate.step15", "gate.step16"};

V mod(int slot, const char* src, const char* dst, double amount) {
    auto& k = kModKeys[slot - 1];
    return {{k[0], src}, {k[1], dst}, {k[2], amount}};
}

// The usual macro set: 1 brightness, 2 space (reverb + delay sends).
V brightSpace(int firstSlot, double cutoffAmt = 0.4) {
    return mod(firstSlot, "Macro 1", "Cutoff", cutoffAmt) + mod(firstSlot + 1, "Macro 2", "Reverb Mix", 0.4) +
           mod(firstSlot + 2, "Macro 2", "Delay Mix", 0.3);
}

V gatePattern(const char* steps) {  // "x" = open, "." = closed
    V v;
    for (int i = 0; i < kGateSteps && steps[i]; ++i) v.push_back({kStepKeys[i], steps[i] == 'x' ? "On" : "Off"});
    return v;
}

V pingPong(const char* div, double feedback, double mix, double duck = 0.3, double highCut = 5000, double lowCut = 250) {
    return {{"delay.on", "On"},       {"delay.mode", "Ping-Pong"}, {"delay.sync", "On"},     {"delay.divL", div},
            {"delay.divR", div},      {"delay.feedback", feedback}, {"delay.mix", mix},      {"delay.duck", duck},
            {"delay.highCut", highCut}, {"delay.lowCut", lowCut}};
}

V stereoDelay(const char* divL, const char* divR, double feedback, double mix, double duck = 0.3) {
    return {{"delay.on", "On"},       {"delay.mode", "Stereo"},     {"delay.sync", "On"}, {"delay.divL", divL},
            {"delay.divR", divR},     {"delay.feedback", feedback}, {"delay.mix", mix},   {"delay.duck", duck},
            {"delay.highCut", 4500.0}, {"delay.lowCut", 300.0}};
}

V hall(double size, double decay, double mix, double damp = 0.4, double lowCut = 200) {
    return {{"reverb.on", "On"}, {"reverb.size", size},  {"reverb.decay", decay},  {"reverb.mix", mix},
            {"reverb.damp", damp}, {"reverb.lowCut", lowCut}, {"reverb.predelay", 25.0}};
}

V chorus(double rate, double depth, double mix) {
    return {{"chorus.on", "On"}, {"chorus.rate", rate}, {"chorus.depth", depth}, {"chorus.mix", mix}};
}

V supersaw(const char* osc, int voices, double detune, double blend, double width = 0.9) {
    std::string p = osc;
    bool a = p == "oscA";
    return {{a ? "oscA.on" : "oscB.on", "On"},           {a ? "oscA.wave" : "oscB.wave", "Saw"},
            {a ? "oscA.unison" : "oscB.unison", double(voices)}, {a ? "oscA.detune" : "oscB.detune", detune},
            {a ? "oscA.blend" : "oscB.blend", blend},     {a ? "oscA.width" : "oscB.width", width}};
}

V amp(double a, double d, double s, double r) {
    return {{"ampEnv.attack", a}, {"ampEnv.decay", d}, {"ampEnv.sustain", s}, {"ampEnv.release", r}};
}
V fenv(double a, double d, double s, double r) {
    return {{"filtEnv.attack", a}, {"filtEnv.decay", d}, {"filtEnv.sustain", s}, {"filtEnv.release", r}};
}
V menv(double a, double d, double s, double r) {
    return {{"modEnv.attack", a}, {"modEnv.decay", d}, {"modEnv.sustain", s}, {"modEnv.release", r}};
}
V filter(const char* type, double cutoff, double res, double envAmt = 0, double key = 0.3, double drive = 0) {
    return {{"filter.type", type}, {"filter.cutoff", cutoff}, {"filter.res", res},
            {"filter.envAmt", envAmt}, {"filter.key", key},  {"filter.drive", drive}};
}
V vibrato(int slot, double rateHz = 5.5, double delaySec = 0.35, double amount = 0.09) {
    return V{{"lfo1.shape", "Sine"}, {"lfo1.sync", "Off"}, {"lfo1.rate", rateHz}, {"lfo1.retrig", "On"},
             {"lfo1.delay", delaySec}} +
           mod(slot, "LFO 1", "Pitch", amount);
}
V mono(const char* mode, double glide, const char* glideMode = "Legato") {
    return {{"voice.mode", mode}, {"voice.glide", glide}, {"voice.glideMode", glideMode}};
}

std::vector<FactoryPresetDef> build() {
    std::vector<FactoryPresetDef> p;

    // Leads -----------------------------------------------------------------------------------
    p.push_back({"Anthem Supersaw", "Lead", {"Brightness", "Space", "Detune", "Drive"},
                 supersaw("oscA", 7, 0.42, 0.75, 0.85) + supersaw("oscB", 5, 0.35, 0.6, 0.8) +
                     V{{"oscB.octave", 1.0}, {"oscB.level", 0.35}} + filter("LP 24", 7000, 0.12, 0.15, 0.4) +
                     fenv(0, 0.4, 0.5, 0.4) + amp(0.003, 0.5, 0.9, 0.35) + vibrato(4) +
                     pingPong("1/8 D", 0.35, 0.22, 0.35) + hall(0.75, 3.5, 0.2) + brightSpace(1) +
                     mod(5, "Macro 3", "Osc A Detune", 0.5) + mod(6, "Macro 3", "Osc B Detune", 0.5) +
                     mod(7, "Macro 4", "Filter Drive", 0.7) + mod(8, "Mod Wheel", "LFO 1 Depth", 2.0)});

    p.push_back({"Euphoria Lead", "Lead", {"Brightness", "Space", "Detune", "Octave Layer"},
                 supersaw("oscA", 9, 0.5, 0.8, 1.0) + V{{"oscB.on", "On"}, {"oscB.wave", "Square"}, {"oscB.unison", 3.0},
                                                       {"oscB.octave", 1.0}, {"oscB.level", 0.22}, {"oscB.pw", 0.2}} +
                     filter("LP 12", 9000, 0.1, 0.1, 0.3) + amp(0.004, 0.6, 0.85, 0.45) + vibrato(4, 5.2, 0.4, 0.08) +
                     stereoDelay("1/8 D", "1/4", 0.4, 0.25, 0.4) + hall(0.85, 5.0, 0.28) + brightSpace(1) +
                     mod(5, "Macro 3", "Osc A Detune", 0.45) + mod(6, "Macro 4", "Osc B Level", 0.3) +
                     mod(7, "Mod Wheel", "LFO 1 Depth", 2.0) + mod(8, "Aftertouch", "Cutoff", 0.2)});

    p.push_back({"Hoover Lead", "Lead", {"Brightness", "Space", "Swoop", "Grit"},
                 V{{"oscA.wave", "Dual Saw"}, {"oscA.unison", 5.0}, {"oscA.detune", 0.55}, {"oscA.blend", 0.8},
                   {"oscA.pw", 0.3}, {"oscB.on", "On"}, {"oscB.wave", "Dual Saw"}, {"oscB.octave", -1.0},
                   {"oscB.level", 0.6}, {"oscB.unison", 3.0}, {"oscB.detune", 0.4}} +
                     mono("Legato", 0.07, "Legato") + filter("LP 24", 3500, 0.15, 0, 0.3, 0.3) +
                     amp(0.005, 0.4, 0.9, 0.7) + menv(0, 0.25, 0, 0.2) +
                     V{{"lfo1.shape", "Triangle"}, {"lfo1.sync", "Off"}, {"lfo1.rate", 0.7}, {"lfo1.retrig", "On"}} +
                     mod(3, "LFO 1", "Osc A PW", 0.5) + mod(4, "LFO 1", "Osc B PW", 0.45) +
                     mod(5, "Mod Env", "Pitch", -0.35) + chorus(0.6, 0.6, 0.45) + hall(0.7, 2.5, 0.18) +
                     mod(1, "Macro 1", "Cutoff", 0.3) + mod(2, "Macro 2", "Reverb Mix", 0.4) +
                     mod(6, "Macro 3", "Mod Env Depth", 1.5) + mod(7, "Macro 4", "Filter Drive", 0.6) +
                     mod(8, "Release", "Pitch", -0.7)});  // the classic dive when the key lets go

    p.push_back({"Mono Saw Lead", "Lead", {"Brightness", "Space", "Resonance", "Drive"},
                 supersaw("oscA", 3, 0.2, 0.5, 0.5) +
                     V{{"oscB.on", "On"}, {"oscB.wave", "Saw"}, {"oscB.fine", 8.0}, {"oscB.level", 0.7},
                       {"sub.level", 0.08}} +
                     mono("Legato", 0.07) + filter("LP 24", 2600, 0.3, 0.25, 0.4, 0.25) + fenv(0, 0.35, 0.4, 0.3) +
                     amp(0.002, 0.4, 0.9, 0.2) + vibrato(4, 5.8, 0.4, 0.1) + pingPong("1/8 D", 0.3, 0.2, 0.5) +
                     hall(0.6, 2.2, 0.15) + brightSpace(1) + mod(5, "Macro 3", "Resonance", 0.5) +
                     mod(6, "Macro 4", "Filter Drive", 0.7) + mod(7, "Mod Wheel", "LFO 1 Depth", 2.0) +
                     mod(8, "Aftertouch", "Cutoff", 0.25)});

    p.push_back({"Psy Lead", "Lead", {"Brightness", "Space", "FM", "Grit"},
                 V{{"oscA.wave", "Sine"}, {"oscA.octave", 1.0}, {"oscA.level", 0.0}, {"oscB.on", "On"},
                   {"oscB.wave", "Square"}, {"oscB.pw", 0.1}, {"oscB.level", 0.9}, {"oscB.fm", 0.35}} +
                     mono("Legato", 0.04) + filter("LP 24", 3000, 0.35, 0.35, 0.3) + fenv(0, 0.2, 0.3, 0.2) +
                     amp(0.001, 0.3, 0.85, 0.15) + menv(0, 0.18, 0.2, 0.2) + mod(4, "Mod Env", "FM Amount", 0.5) +
                     pingPong("1/8 D", 0.4, 0.22, 0.4) + V{{"dist.on", "On"}, {"dist.type", "Tube"}, {"dist.drive", 0.3},
                                                           {"dist.mix", 0.6}} +
                     brightSpace(1) + mod(5, "Macro 3", "FM Amount", 0.4) + mod(6, "Macro 4", "Dist Drive", 0.5) +
                     V{{"lfo2.shape", "Triangle"}, {"lfo2.sync", "On"}, {"lfo2.div", "1/2"}, {"lfo2.retrig", "Off"},
                       {"filter.key", 0.1}, {"eq.highGain", -3.0}} +
                     mod(7, "LFO 2", "FM Amount", 0.12) + mod(8, "LFO 2", "Cutoff", 0.06)});

    p.push_back({"Plucky Lead", "Lead", {"Brightness", "Space", "Detune", "Snap"},
                 supersaw("oscA", 7, 0.3, 0.6, 0.8) + V{{"oscA.retrig", "On"}} +
                     filter("LP 24", 1500, 0.25, 0.45, 0.4) + fenv(0, 0.3, 0.35, 0.3) + amp(0.001, 0.6, 0.7, 0.3) +
                     pingPong("1/8 D", 0.4, 0.25, 0.3) + hall(0.7, 2.8, 0.2) + brightSpace(1) +
                     mod(4, "Macro 3", "Osc A Detune", 0.5) + mod(5, "Macro 4", "Env Amount", 0.35)});

    p.push_back({"Siren Square", "Lead", {"Brightness", "Space", "PWM", "Octave"},
                 V{{"oscA.wave", "Square"}, {"oscA.pw", 0.35}, {"oscA.unison", 3.0}, {"oscA.detune", 0.15},
                   {"oscB.on", "On"}, {"oscB.wave", "Square"}, {"oscB.octave", 1.0}, {"oscB.level", 0.4},
                   {"oscB.pw", 0.3}} +
                     mono("Legato", 0.05) + filter("LP 12", 1800, 0.2, 0.25, 0.3) + fenv(0, 0.3, 0.5, 0.3) +
                     amp(0.003, 0.5, 0.9, 0.3) +
                     V{{"lfo2.shape", "Sine"}, {"lfo2.sync", "Off"}, {"lfo2.rate", 0.5}, {"lfo2.retrig", "Off"}} +
                     mod(4, "LFO 2", "Osc A PW", 0.25) + vibrato(5, 5.5, 0.3, 0.08) + pingPong("1/8 D", 0.35, 0.22) +
                     hall(0.6, 2.5, 0.18) + brightSpace(1) + mod(6, "Macro 3", "Osc A PW", 0.6) +
                     mod(7, "Macro 4", "Osc B Level", 0.5) + mod(8, "Mod Wheel", "LFO 1 Depth", 2.0)});

    p.push_back({"Vox Lead", "Lead", {"Vowel", "Space", "Breath", "Motion"},
                 supersaw("oscA", 3, 0.2, 0.5, 0.35) + V{{"noise.level", 0.08}, {"noise.color", 0.5}} +
                     filter("Vowel", 894, 0.5, 0, 0) + amp(0.02, 0.5, 0.9, 0.4) + vibrato(4, 5.0, 0.3, 0.1) +
                     V{{"lfo2.shape", "Smooth"}, {"lfo2.sync", "Off"}, {"lfo2.rate", 1.5}, {"lfo2.retrig", "Off"}} +
                     mod(5, "LFO 2", "Cutoff", 0.06) + chorus(0.5, 0.35, 0.2) + hall(0.8, 3.5, 0.3) +
                     brightSpace(1, 0.55) + mod(6, "Macro 3", "Noise Level", 0.3) + mod(7, "Macro 4", "LFO 2 Depth", 2.5) +
                     // fixed formants pass more of a high note: even the level out across the register
                     // (this slot was Space -> Delay Mix, and the preset has no delay)
                     mod(3, "Key", "Amp", -1.2) +
                     mod(8, "Mod Wheel", "LFO 1 Depth", 2.0)});

    p.push_back({"Stadium Lead", "Lead", {"Brightness", "Space", "Detune", "Drive"},
                 supersaw("oscA", 9, 0.6, 0.85, 1.0) + supersaw("oscB", 9, 0.45, 0.7, 1.0) +
                     V{{"oscB.octave", -1.0}, {"oscB.level", 0.5}} + filter("LP 24", 6500, 0.1, 0.1, 0.3) +
                     amp(0.005, 0.6, 0.9, 0.5) + vibrato(4, 5.3, 0.45, 0.08) +
                     V{{"dist.on", "On"}, {"dist.type", "Soft"}, {"dist.drive", 0.2}, {"dist.tone", 0.6},
                       {"dist.mix", 0.35}} +
                     pingPong("1/8 D", 0.35, 0.25, 0.35) + hall(0.9, 6.0, 0.3) + V{{"eq.highGain", 2.0}} +
                     brightSpace(1) + mod(5, "Macro 3", "Osc B Detune", 0.4) + mod(6, "Macro 4", "Dist Drive", 0.5) +
                     mod(7, "Mod Wheel", "LFO 1 Depth", 2.0)});

    // Plucks ----------------------------------------------------------------------------------
    p.push_back({"Classic Trance Pluck", "Pluck", {"Brightness", "Space", "Resonance", "Detune"},
                 supersaw("oscA", 5, 0.3, 0.55, 0.8) +
                     V{{"oscA.retrig", "On"}, {"oscB.on", "On"}, {"oscB.wave", "Square"}, {"oscB.octave", 1.0},
                       {"oscB.level", 0.25}, {"oscB.retrig", "On"}} +
                     filter("LP 24", 400, 0.25, 0.55, 0.5) + fenv(0, 0.22, 0, 0.2) + amp(0.001, 0.45, 0, 0.3) +
                     pingPong("1/8 D", 0.45, 0.3, 0.25, 4500) + hall(0.7, 2.5, 0.22) + brightSpace(1) +
                     mod(4, "Macro 3", "Resonance", 0.5) + mod(5, "Macro 4", "Osc A Detune", 0.5)});

    p.push_back({"Glass Pluck", "Pluck", {"Brightness", "Space", "Shine", "Tail"},
                 V{{"oscA.wave", "Sine"}, {"oscA.octave", 2.0}, {"oscA.level", 0.0}, {"oscB.on", "On"},
                   {"oscB.wave", "Sine"}, {"oscB.level", 1.0}, {"oscB.fm", 0.35}, {"oscB.retrig", "On"},
                   {"oscA.retrig", "On"}} +
                     menv(0, 0.3, 0, 0.3) + mod(1, "Mod Env", "FM Amount", 0.3) + filter("LP 12", 7000, 0.05, 0, 0) +
                     amp(0.001, 0.7, 0, 0.5) + stereoDelay("1/4", "1/8 D", 0.4, 0.28, 0.2) + hall(0.8, 3.0, 0.3) +
                     brightSpace(2, 0.2) + mod(5, "Macro 3", "FM Amount", 0.4) + mod(6, "Macro 4", "Delay Feedback", 0.4)});

    p.push_back({"Detuned Pluck", "Pluck", {"Brightness", "Space", "Detune", "Body"},
                 supersaw("oscA", 9, 0.55, 0.8, 1.0) + V{{"oscA.retrig", "On"}} + filter("LP 24", 300, 0.2, 0.6, 0.5) +
                     fenv(0, 0.3, 0, 0.25) + amp(0.001, 0.55, 0, 0.35) + chorus(0.4, 0.4, 0.3) +
                     pingPong("1/8 D", 0.4, 0.25, 0.3) + hall(0.75, 3.0, 0.3) + brightSpace(1) +
                     mod(4, "Macro 3", "Osc A Detune", 0.45) + mod(5, "Macro 4", "Sub Level", 0.5) +
                     V{{"sub.level", 0.0}}});

    p.push_back({"Square Pluck", "Pluck", {"Brightness", "Space", "Resonance", "Width"},
                 V{{"oscA.wave", "Square"}, {"oscA.pw", 0.25}, {"oscA.retrig", "On"}, {"oscB.on", "On"},
                   {"oscB.wave", "Square"}, {"oscB.octave", 1.0}, {"oscB.level", 0.3}, {"oscB.retrig", "On"}} +
                     filter("LP 24", 600, 0.35, 0.45, 0.5) + fenv(0, 0.15, 0, 0.15) + amp(0.001, 0.3, 0, 0.2) +
                     pingPong("1/16", 0.3, 0.22, 0.2) + hall(0.6, 2.0, 0.18) + brightSpace(1) +
                     mod(4, "Macro 3", "Resonance", 0.45) + mod(5, "Macro 4", "Osc B Level", 0.4)});

    p.push_back({"Bubble Pluck", "Pluck", {"Brightness", "Space", "Squelch", "Tail"},
                 V{{"oscA.wave", "Saw"}, {"oscA.retrig", "On"}, {"oscB.on", "On"}, {"oscB.wave", "Triangle"},
                   {"oscB.octave", 1.0}, {"oscB.level", 0.4}} +
                     filter("LP 12", 350, 0.65, 0.5, 0.5) + fenv(0, 0.12, 0, 0.1) + amp(0.001, 0.35, 0, 0.25) +
                     pingPong("1/8 D", 0.45, 0.28, 0.3) + hall(0.7, 2.5, 0.22) + brightSpace(1) +
                     mod(4, "Macro 3", "Resonance", 0.35) + mod(5, "Macro 4", "Delay Feedback", 0.4)});

    p.push_back({"Echo Pluck", "Pluck", {"Brightness", "Space", "Feedback", "Octave"},
                 supersaw("oscA", 3, 0.25, 0.5, 0.7) + V{{"oscA.octave", 1.0}, {"oscA.retrig", "On"}} +
                     filter("LP 24", 500, 0.2, 0.5, 0.4) + fenv(0, 0.2, 0, 0.2) + amp(0.001, 0.4, 0, 0.3) +
                     pingPong("1/8 D", 0.6, 0.35, 0.55, 3000) + hall(0.8, 4.0, 0.25) + brightSpace(1) +
                     mod(4, "Macro 3", "Delay Feedback", 0.35) + mod(5, "Macro 4", "Osc A Pitch", -0.5)});

    p.push_back({"Soft Pluck", "Pluck", {"Brightness", "Space", "Warmth", "Detune"},
                 V{{"oscA.wave", "Triangle"}, {"oscA.retrig", "On"}, {"oscB.on", "On"}, {"oscB.wave", "Saw"},
                   {"oscB.level", 0.35}, {"oscB.unison", 3.0}, {"oscB.detune", 0.25}} +
                     filter("LP 24", 700, 0.1, 0.35, 0.4) + fenv(0, 0.3, 0.1, 0.3) + amp(0.004, 0.8, 0, 0.6) +
                     chorus(0.35, 0.5, 0.4) + pingPong("1/4", 0.35, 0.22, 0.3) + hall(0.85, 4.5, 0.35) +
                     brightSpace(1) + mod(4, "Macro 3", "Sub Level", 0.4) + mod(5, "Macro 4", "Osc B Detune", 0.5)});

    // Pads ------------------------------------------------------------------------------------
    p.push_back({"Supersaw Pad", "Pad", {"Brightness", "Space", "Detune", "Drive"},
                 supersaw("oscA", 9, 0.45, 0.75, 1.0) + supersaw("oscB", 7, 0.4, 0.7, 1.0) +
                     V{{"oscB.octave", -1.0}, {"oscB.level", 0.5}} + filter("LP 24", 3500, 0.1, 0, 0.2) +
                     amp(0.6, 1.0, 1.0, 1.8) +
                     V{{"lfo2.shape", "Sine"}, {"lfo2.sync", "On"}, {"lfo2.div", "4 bars"}, {"lfo2.retrig", "Off"}} +
                     mod(4, "LFO 2", "Cutoff", 0.08) + chorus(0.3, 0.5, 0.35) + hall(0.85, 6.0, 0.35) +
                     brightSpace(1) + mod(5, "Macro 3", "Osc A Detune", 0.4) + mod(6, "Macro 4", "Filter Drive", 0.6) +
                     V{{"voice.polyphony", 10.0}}});

    p.push_back({"Trance Strings", "Pad", {"Brightness", "Space", "Ensemble", "Attack"},
                 supersaw("oscA", 5, 0.25, 0.6, 0.45) +
                     V{{"oscB.on", "On"}, {"oscB.wave", "Saw"}, {"oscB.fine", -12.0}, {"oscB.unison", 3.0},
                       {"oscB.detune", 0.2}, {"oscB.level", 0.6}, {"oscB.width", 0.4}} +
                     filter("LP 12", 2200, 0.05, 0, 0.3) + amp(0.35, 1.0, 1.0, 1.2) + vibrato(4, 5.0, 0.6, 0.06) +
                     chorus(0.3, 0.6, 0.35) + hall(0.85, 5.0, 0.3) + brightSpace(1) +
                     mod(5, "Macro 3", "Chorus Mix", 0.5) + mod(6, "Macro 4", "Amp Attack", 0.5) +
                     mod(7, "Mod Wheel", "LFO 1 Depth", 2.0)});

    p.push_back({"Angel Choir", "Pad", {"Vowel", "Space", "Air", "Motion"},
                 supersaw("oscA", 5, 0.3, 0.6, 0.8) +
                     V{{"oscB.on", "On"}, {"oscB.wave", "Square"}, {"oscB.pw", 0.2}, {"oscB.level", 0.4},
                       {"noise.level", 0.06}, {"noise.color", 0.6}} +
                     filter("Vowel", 894, 0.45, 0, 0) + amp(0.5, 1.0, 1.0, 1.6) +
                     V{{"lfo2.shape", "Smooth"}, {"lfo2.sync", "Off"}, {"lfo2.rate", 0.2}, {"lfo2.retrig", "Off"}} +
                     mod(4, "LFO 2", "Cutoff", 0.1) + vibrato(5, 4.8, 0.5, 0.06) + chorus(0.25, 0.6, 0.45) +
                     hall(0.9, 7.0, 0.45) + brightSpace(1, 0.4) + mod(6, "Macro 3", "Noise Level", 0.3) +
                     mod(7, "Macro 4", "Resonance", 0.3) + mod(8, "Mod Wheel", "LFO 1 Depth", 2.0)});

    p.push_back({"Sky Pad", "Pad", {"Brightness", "Space", "Air", "Phase"},
                 supersaw("oscA", 7, 0.35, 0.7, 1.0) + V{{"noise.level", 0.15}, {"noise.color", 0.6}} +
                     filter("LP 24", 1800, 0.2, 0, 0.2) + amp(1.5, 1.0, 1.0, 3.0) +
                     V{{"phaser.on", "On"}, {"phaser.rate", 0.1}, {"phaser.depth", 0.6}, {"phaser.feedback", 0.5},
                       {"phaser.mix", 0.35}} +
                     hall(0.95, 8.0, 0.45) + brightSpace(1) + mod(4, "Macro 3", "Noise Level", 0.3) +
                     mod(5, "Macro 4", "Phaser Mix", 0.4)});

    p.push_back({"Warm Analog Pad", "Pad", {"Brightness", "Space", "PWM", "Drift"},
                 V{{"oscA.unison", 3.0}, {"oscA.detune", 0.2}, {"oscB.on", "On"}, {"oscB.wave", "Square"},
                   {"oscB.pw", 0.3}, {"oscB.unison", 3.0}, {"oscB.detune", 0.2}, {"oscB.level", 0.6},
                   {"voice.drift", 0.5}} +
                     filter("LP 24", 900, 0.2, 0.2, 0.3) + fenv(0.8, 2.0, 0.6, 1.0) + amp(0.4, 1.0, 1.0, 1.5) +
                     V{{"lfo2.shape", "Triangle"}, {"lfo2.sync", "Off"}, {"lfo2.rate", 0.15}, {"lfo2.retrig", "Off"}} +
                     mod(4, "LFO 2", "Osc B PW", 0.3) + chorus(0.5, 0.8, 0.5) + V{{"chorus.mode", "Ensemble"}} +
                     hall(0.75, 4.0, 0.3) + brightSpace(1) +
                     mod(5, "Macro 3", "Osc B PW", 0.5) + mod(6, "Macro 4", "Osc A Detune", 0.4)});

    p.push_back({"Midnight Pad", "Pad", {"Brightness", "Space", "Sub", "Resonance"},
                 supersaw("oscA", 5, 0.3, 0.6, 0.9) + V{{"sub.level", 0.15}} + filter("LP 24", 500, 0.3, 0.1, 0.3) +
                     fenv(1.0, 2.0, 0.5, 1.5) + amp(0.8, 1.0, 1.0, 2.0) +
                     V{{"lfo2.shape", "Sine"}, {"lfo2.sync", "On"}, {"lfo2.div", "2 bars"}, {"lfo2.retrig", "Off"}} +
                     mod(4, "LFO 2", "Cutoff", 0.06) + hall(0.85, 6.0, 0.35, 0.6) + brightSpace(1, 0.4) +
                     mod(5, "Macro 3", "Sub Level", 0.5) + mod(6, "Macro 4", "Resonance", 0.4)});

    p.push_back({"Swell Pad", "Pad", {"Brightness", "Space", "Detune", "Speed"},
                 supersaw("oscA", 7, 0.4, 0.75, 1.0) + supersaw("oscB", 5, 0.3, 0.6, 1.0) +
                     V{{"oscB.octave", 1.0}, {"oscB.level", 0.3}} + filter("LP 24", 300, 0.25, 0.55, 0.2) +
                     fenv(5.0, 2.0, 1.0, 2.0) + amp(1.2, 1.0, 1.0, 2.5) + hall(0.9, 7.0, 0.4) + brightSpace(1) +
                     mod(4, "Macro 3", "Osc A Detune", 0.4) + mod(5, "Macro 4", "Cutoff", 0.25)});

    // Basses ----------------------------------------------------------------------------------
    p.push_back({"Offbeat Bass", "Bass", {"Brightness", "Punch", "Sub", "Drive"},
                 V{{"oscA.unison", 3.0}, {"oscA.detune", 0.12}, {"oscA.blend", 0.4}, {"oscA.width", 0.3},
                   {"oscA.retrig", "On"}, {"sub.level", 0.6}} +
                     mono("Mono", 0) + filter("LP 24", 500, 0.2, 0.35, 0.3) + fenv(0, 0.12, 0.1, 0.1) +
                     amp(0.001, 0.2, 0.6, 0.06) + V{{"eq.lowCut", 30.0}} + mod(1, "Macro 1", "Cutoff", 0.3) +
                     mod(2, "Macro 2", "Env Amount", 0.3) + mod(3, "Macro 3", "Sub Level", 0.4) +
                     mod(4, "Macro 4", "Filter Drive", 0.6)});

    p.push_back({"Rolling Bass", "Bass", {"Brightness", "Punch", "Sub", "Grit"},
                 V{{"oscA.retrig", "On"}, {"oscA.level", 1.0}, {"sub.level", 0.7}} + mono("Mono", 0) +
                     filter("LP 24", 380, 0.25, 0.45, 0.3) + fenv(0, 0.11, 0, 0.05) + amp(0.001, 0.25, 0.35, 0.012) +
                     V{{"dist.on", "On"}, {"dist.type", "Soft"}, {"dist.drive", 0.2}, {"dist.mix", 0.6},
                       {"eq.lowCut", 30.0}} +
                     mod(1, "Macro 1", "Cutoff", 0.3) + mod(2, "Macro 2", "Env Amount", 0.3) +
                     mod(3, "Macro 3", "Sub Level", 0.4) + mod(4, "Macro 4", "Dist Drive", 0.5)});

    p.push_back({"Sub Bass", "Bass", {"Harmonics", "Warmth", "Drive", "Glide"},
                 V{{"oscA.wave", "Sine"}, {"oscA.level", 0.9}, {"oscA.retrig", "On"}, {"oscB.on", "On"},
                   {"oscB.wave", "Triangle"}, {"oscB.level", 0.3}} +
                     mono("Mono", 0) + filter("LP 24", 400, 0.0, 0, 0) + amp(0.003, 0.3, 1.0, 0.1) +
                     mod(1, "Macro 1", "Osc B Level", 0.5) + mod(2, "Macro 2", "Cutoff", 0.25) +
                     mod(3, "Macro 3", "Filter Drive", 0.5) + mod(4, "Macro 4", "Glide", 0.3)});

    p.push_back({"Reese Bass", "Bass", {"Brightness", "Resonance", "Detune", "Grit"},
                 V{{"oscA.fine", -14.0}, {"oscB.on", "On"}, {"oscB.wave", "Saw"}, {"oscB.fine", 14.0},
                   {"oscB.level", 0.9}, {"sub.level", 0.3}} +
                     mono("Legato", 0.03) + filter("LP 24", 900, 0.15, 0, 0.2) + amp(0.003, 0.3, 1.0, 0.12) +
                     V{{"dist.on", "On"}, {"dist.type", "Tube"}, {"dist.drive", 0.3}, {"dist.mix", 0.5}} +
                     mod(1, "Macro 1", "Cutoff", 0.3) + mod(2, "Macro 2", "Resonance", 0.4) +
                     mod(3, "Macro 3", "Osc B Pitch", 0.15) + mod(4, "Macro 4", "Dist Drive", 0.5)});

    p.push_back({"Driven Bass", "Bass", {"Brightness", "Punch", "Sub", "Drive"},
                 V{{"oscA.wave", "Square"}, {"oscA.pw", 0.2}, {"oscB.on", "On"}, {"oscB.wave", "Saw"},
                   {"oscB.level", 0.6}, {"oscB.fine", 6.0}, {"sub.level", 0.4}} +
                     mono("Mono", 0) + filter("LP 24", 800, 0.25, 0.15, 0.3) + fenv(0, 0.2, 0.2, 0.1) +
                     amp(0.001, 0.25, 0.7, 0.08) + V{{"macro2", 0.5}} +
                     V{{"dist.on", "On"}, {"dist.type", "Hard"}, {"dist.drive", 0.4}, {"dist.mix", 0.5},
                       {"eq.lowCut", 30.0}} +
                     mod(1, "Macro 1", "Cutoff", 0.3) + mod(2, "Macro 2", "Env Amount", 0.6) +
                     mod(3, "Macro 3", "Sub Level", 0.4) + mod(4, "Macro 4", "Dist Drive", 0.5)});

    p.push_back({"Anthem Bass", "Bass", {"Brightness", "Space", "Sub", "Glide"},
                 supersaw("oscA", 3, 0.2, 0.5, 0.3) + V{{"sub.level", 0.5}} + mono("Legato", 0.06) +
                     filter("LP 24", 1200, 0.15, 0.15, 0.3) + fenv(0, 0.3, 0.5, 0.2) + amp(0.002, 0.4, 0.9, 0.2) +
                     V{{"eq.lowCut", 30.0}} + mod(1, "Macro 1", "Cutoff", 0.3) + mod(2, "Macro 2", "Reverb Mix", 0.3) +
                     mod(3, "Macro 3", "Sub Level", 0.4) + mod(4, "Macro 4", "Glide", 0.3) + hall(0.5, 1.5, 0.0)});

    // Acid ------------------------------------------------------------------------------------
    auto acidCore = [](const char* wave, double cutoff, double res, double env, double drive) {
        return V{{"oscA.wave", wave}, {"oscA.level", 1.0}, {"oscA.retrig", "On"}} + mono("Legato", 0.06) +
               filter("Acid", cutoff, res, env, 0.3, drive) + fenv(0, 0.25, 0, 0.05) + amp(0.001, 0.3, 0.85, 0.02) +
               V{{"filter.vel", 0.4}} + mod(1, "Velocity", "Env Amount", 0.25);
    };
    p.push_back({"Acid Line", "Acid", {"Cutoff", "Space", "Resonance", "Drive"},
                 acidCore("Saw", 350, 0.78, 0.55, 0.35) + pingPong("1/8 D", 0.3, 0.15, 0.3) +
                     V{{"dist.on", "On"}, {"dist.type", "Soft"}, {"dist.drive", 0.35}, {"dist.mix", 0.5}} +
                     mod(2, "Macro 1", "Cutoff", 0.35) + mod(3, "Macro 2", "Delay Mix", 0.35) +
                     mod(4, "Macro 3", "Resonance", 0.2) + mod(5, "Macro 4", "Dist Drive", 0.5)});

    p.push_back({"Acid Square", "Acid", {"Cutoff", "Space", "Resonance", "Drive"},
                 acidCore("Square", 400, 0.75, 0.5, 0.3) + pingPong("1/8 D", 0.3, 0.15, 0.3) +
                     mod(2, "Macro 1", "Cutoff", 0.35) + mod(3, "Macro 2", "Delay Mix", 0.35) +
                     mod(4, "Macro 3", "Resonance", 0.2) + mod(5, "Macro 4", "Filter Drive", 0.5)});

    p.push_back({"Acid Screamer", "Acid", {"Cutoff", "Space", "Scream", "Drive"},
                 acidCore("Saw", 450, 0.9, 0.45, 0.5) + pingPong("1/8 D", 0.45, 0.22, 0.35) +
                     V{{"dist.on", "On"}, {"dist.type", "Tube"}, {"dist.drive", 0.55}, {"dist.mix", 0.7}} +
                     mod(2, "Macro 1", "Cutoff", 0.35) + mod(3, "Macro 2", "Delay Mix", 0.35) +
                     mod(4, "Macro 3", "Env Amount", 0.3) + mod(5, "Macro 4", "Dist Drive", 0.4)});

    p.push_back({"Acid Sweep", "Acid", {"Cutoff", "Space", "Sweep Depth", "Drive"},
                 acidCore("Saw", 300, 0.8, 0.4, 0.3) +
                     V{{"lfo2.shape", "Triangle"}, {"lfo2.sync", "On"}, {"lfo2.div", "2 bars"}, {"lfo2.retrig", "Off"}} +
                     mod(2, "LFO 2", "Cutoff", 0.2) + mod(3, "Macro 1", "Cutoff", 0.35) +
                     mod(4, "Macro 2", "Delay Mix", 0.35) + mod(5, "Macro 3", "LFO 2 Depth", 1.5) +
                     mod(6, "Macro 4", "Dist Drive", 0.5) + pingPong("1/8 D", 0.35, 0.18, 0.3) +
                     V{{"dist.on", "On"}, {"dist.type", "Soft"}, {"dist.drive", 0.3}, {"dist.mix", 0.5}}});

    // Arps (the preset's own arpeggiator plays held chords) ----------------------------------
    auto arpOn = [](const char* mode, const char* div, int octaves, double gate) {
        return V{{"arp.on", "On"}, {"arp.mode", mode}, {"arp.div", div}, {"arp.octaves", double(octaves)},
                 {"arp.gate", gate}};
    };
    p.push_back({"Trance Arp", "Arp", {"Brightness", "Space", "Octaves", "Gate"},
                 supersaw("oscA", 3, 0.2, 0.5, 0.6) + V{{"oscA.retrig", "On"}} + filter("LP 24", 900, 0.3, 0.4, 0.4) +
                     fenv(0, 0.15, 0.1, 0.1) + amp(0.001, 0.25, 0.3, 0.1) + arpOn("Up", "1/16", 2, 0.5) +
                     pingPong("1/8 D", 0.4, 0.28, 0.3) + hall(0.7, 2.5, 0.2) + brightSpace(1) +
                     mod(4, "Macro 3", "Arp Octaves", 0.67) + mod(5, "Macro 4", "Env Amount", 0.3)});

    p.push_back({"Up-Down Arp", "Arp", {"Brightness", "Space", "Resonance", "Snap"},
                 V{{"oscA.wave", "Square"}, {"oscA.pw", 0.15}, {"oscA.retrig", "On"}, {"oscB.on", "On"},
                   {"oscB.wave", "Saw"}, {"oscB.level", 0.5}, {"oscB.fine", 7.0}} +
                     filter("LP 24", 700, 0.4, 0.45, 0.4) + fenv(0, 0.12, 0, 0.1) + amp(0.001, 0.2, 0.2, 0.08) +
                     arpOn("Up/Down", "1/16", 3, 0.4) + pingPong("1/8 D", 0.4, 0.25, 0.3) + hall(0.7, 2.5, 0.2) +
                     brightSpace(1) + mod(4, "Macro 3", "Resonance", 0.4) + mod(5, "Macro 4", "Env Amount", 0.3)});

    p.push_back({"Triplet Bells", "Arp", {"Brightness", "Space", "Shine", "Feedback"},
                 V{{"oscA.wave", "Sine"}, {"oscA.octave", 1.0}, {"oscA.level", 0.0}, {"oscA.retrig", "On"},
                   {"oscB.on", "On"}, {"oscB.wave", "Sine"}, {"oscB.fm", 0.4}, {"oscB.retrig", "On"},
                   {"oscB.octave", 1.0}} +
                     menv(0, 0.25, 0, 0.2) + mod(1, "Mod Env", "FM Amount", 0.35) + filter("LP 12", 10000, 0.05, 0, 0) +
                     amp(0.001, 0.5, 0, 0.4) + arpOn("Up", "1/8 T", 2, 0.6) +
                     stereoDelay("1/4 T", "1/8 D", 0.45, 0.3, 0.25) + hall(0.8, 3.5, 0.3) + brightSpace(2, 0.2) +
                     mod(5, "Macro 3", "FM Amount", 0.4) + mod(6, "Macro 4", "Delay Feedback", 0.35)});

    p.push_back({"Starfield", "Arp", {"Brightness", "Space", "Sparkle", "Tail"},
                 V{{"oscA.wave", "Triangle"}, {"oscA.octave", 1.0}, {"oscA.retrig", "On"}, {"oscB.on", "On"},
                   {"oscB.wave", "Sine"}, {"oscB.octave", 2.0}, {"oscB.level", 0.3}} +
                     filter("LP 12", 6000, 0.1, 0, 0.2) + amp(0.001, 0.4, 0, 0.4) + arpOn("Random", "1/16", 3, 0.5) +
                     pingPong("1/8 D", 0.55, 0.35, 0.3, 6000) + hall(0.95, 8.0, 0.4) + brightSpace(1, 0.2) +
                     mod(4, "Macro 3", "Osc B Level", 0.5) + mod(5, "Macro 4", "Delay Feedback", 0.3)});

    p.push_back({"Acid Arp", "Arp", {"Cutoff", "Space", "Resonance", "Drive"},
                 V{{"oscA.wave", "Saw"}, {"oscA.retrig", "On"}} + filter("Acid", 400, 0.75, 0.5, 0.3, 0.3) +
                     fenv(0, 0.18, 0, 0.05) + amp(0.001, 0.2, 0.7, 0.03) + arpOn("Up/Down", "1/16", 2, 0.6) +
                     pingPong("1/8 D", 0.35, 0.18, 0.3) +
                     V{{"dist.on", "On"}, {"dist.type", "Soft"}, {"dist.drive", 0.3}, {"dist.mix", 0.5}} +
                     mod(1, "Macro 1", "Cutoff", 0.35) + mod(2, "Macro 2", "Delay Mix", 0.35) +
                     mod(3, "Macro 3", "Resonance", 0.2) + mod(4, "Macro 4", "Dist Drive", 0.5)});

    p.push_back({"Chord Pulse", "Arp", {"Brightness", "Space", "Detune", "Gate"},
                 supersaw("oscA", 7, 0.35, 0.7, 0.9) + filter("LP 24", 2200, 0.15, 0.25, 0.3) +
                     fenv(0, 0.15, 0.3, 0.1) + amp(0.002, 0.2, 0.6, 0.08) + arpOn("Chord", "1/8", 1, 0.35) +
                     pingPong("1/8 D", 0.3, 0.2, 0.3) + hall(0.7, 3.0, 0.22) + brightSpace(1) +
                     mod(4, "Macro 3", "Osc A Detune", 0.4) + mod(5, "Macro 4", "Arp Gate", 0.6)});

    // Stabs -----------------------------------------------------------------------------------
    p.push_back({"Rave Stab", "Stab", {"Brightness", "Space", "Detune", "Drive"},
                 supersaw("oscA", 7, 0.4, 0.7, 0.9) +
                     V{{"oscB.on", "On"}, {"oscB.wave", "Square"}, {"oscB.octave", 1.0}, {"oscB.level", 0.3}} +
                     filter("LP 24", 2500, 0.2, 0.3, 0.3) + fenv(0, 0.2, 0.4, 0.15) + amp(0.003, 0.35, 0, 0.15) +
                     hall(0.7, 2.5, 0.25) + pingPong("1/8 D", 0.3, 0.15, 0.3) + brightSpace(1) +
                     mod(4, "Macro 3", "Osc A Detune", 0.4) + mod(5, "Macro 4", "Filter Drive", 0.6)});

    p.push_back({"Chord Stab", "Stab", {"Brightness", "Space", "Ensemble", "Length"},
                 V{{"oscA.wave", "Square"}, {"oscA.pw", 0.1}, {"oscB.on", "On"}, {"oscB.wave", "Saw"},
                   {"oscB.level", 0.6}, {"oscB.fine", 9.0}} +
                     filter("LP 24", 1600, 0.25, 0.35, 0.3) + fenv(0, 0.18, 0.2, 0.15) + amp(0.001, 0.3, 0, 0.2) +
                     chorus(0.5, 0.5, 0.45) + stereoDelay("1/8 D", "1/4", 0.35, 0.22, 0.3) + hall(0.7, 2.5, 0.22) +
                     brightSpace(1) + mod(4, "Macro 3", "Chorus Mix", 0.5) + mod(5, "Macro 4", "Amp Decay", 0.4)});

    p.push_back({"Hoover Stab", "Stab", {"Brightness", "Space", "Dive", "Grit"},
                 V{{"oscA.wave", "Dual Saw"}, {"oscA.unison", 5.0}, {"oscA.detune", 0.55}, {"oscA.blend", 0.8},
                   {"oscA.pw", 0.35}, {"oscB.on", "On"}, {"oscB.wave", "Dual Saw"}, {"oscB.octave", -1.0},
                   {"oscB.level", 0.5}} +
                     filter("LP 24", 3000, 0.15, 0, 0.3, 0.3) + amp(0.003, 0.6, 0.2, 0.25) + menv(0, 0.15, 0, 0.2) +
                     mod(4, "Mod Env", "Pitch", 0.4) + chorus(0.6, 0.6, 0.4) + hall(0.6, 2.0, 0.2) + brightSpace(1) +
                     mod(5, "Macro 3", "Mod Env Depth", 1.5) + mod(6, "Macro 4", "Filter Drive", 0.6)});

    // Gated -----------------------------------------------------------------------------------
    p.push_back({"Gated Supersaw", "Gate", {"Brightness", "Space", "Smooth", "Pump"},
                 supersaw("oscA", 9, 0.45, 0.75, 1.0) + supersaw("oscB", 5, 0.35, 0.6, 1.0) +
                     V{{"oscB.octave", 1.0}, {"oscB.level", 0.3}} + filter("LP 24", 4000, 0.1, 0, 0.2) +
                     amp(0.05, 1.0, 1.0, 0.8) +
                     V{{"gate.on", "On"}, {"gate.div", "1/16"}, {"gate.length", 0.6}, {"gate.depth", 1.0}} +
                     gatePattern("x.xx.xx.x.xx.x.x") + pingPong("1/8 D", 0.3, 0.18, 0.2) + hall(0.8, 4.0, 0.25) +
                     brightSpace(1) + mod(4, "Macro 3", "Gate Depth", -0.6) + mod(5, "Macro 4", "Pump Depth", 0.6) +
                     V{{"pump.on", "On"}, {"pump.depth", 0.0}}});

    p.push_back({"Gated Strings", "Gate", {"Brightness", "Space", "Smooth", "Ensemble"},
                 supersaw("oscA", 5, 0.25, 0.6, 0.55) +
                     V{{"oscB.on", "On"}, {"oscB.wave", "Saw"}, {"oscB.fine", -12.0}, {"oscB.unison", 3.0},
                       {"oscB.level", 0.6}} +
                     filter("LP 12", 2400, 0.05, 0, 0.3) + amp(0.05, 1.0, 1.0, 0.8) + chorus(0.3, 0.7, 0.5) +
                     V{{"gate.on", "On"}, {"gate.div", "1/16"}, {"gate.length", 0.75}, {"gate.depth", 0.9}} +
                     gatePattern("xx.xx.x.xx.xx.x.") + hall(0.85, 4.5, 0.3) + brightSpace(1) +
                     mod(4, "Macro 3", "Gate Depth", -0.6) + mod(5, "Macro 4", "Chorus Mix", 0.5)});

    p.push_back({"Sidechain Pad", "Gate", {"Brightness", "Space", "Pump Depth", "Detune"},
                 supersaw("oscA", 9, 0.4, 0.75, 1.0) + filter("LP 24", 3000, 0.1, 0, 0.2) + amp(0.2, 1.0, 1.0, 1.0) +
                     V{{"pump.on", "On"}, {"pump.div", "1/4"}, {"pump.depth", 0.75}, {"pump.release", 0.6}} +
                     hall(0.85, 5.0, 0.3) + brightSpace(1) + mod(4, "Macro 3", "Pump Depth", 0.25) +
                     mod(5, "Macro 4", "Osc A Detune", 0.4)});

    p.push_back({"Eighth Chop", "Gate", {"Brightness", "Space", "Smooth", "Drive"},
                 supersaw("oscA", 7, 0.35, 0.7, 0.9) +
                     V{{"oscB.on", "On"}, {"oscB.wave", "Square"}, {"oscB.octave", -1.0}, {"oscB.level", 0.35}} +
                     filter("LP 24", 3000, 0.15, 0, 0.3) + amp(0.02, 1.0, 1.0, 0.6) +
                     V{{"gate.on", "On"}, {"gate.div", "1/8"}, {"gate.length", 0.5}, {"gate.depth", 1.0},
                       {"gate.steps", 8.0}} +
                     gatePattern("xxxxxxxx........") + pingPong("1/8 D", 0.3, 0.15, 0.2) + hall(0.7, 3.0, 0.22) +
                     brightSpace(1) + mod(4, "Macro 3", "Gate Depth", -0.6) + mod(5, "Macro 4", "Filter Drive", 0.6)});

    // FX --------------------------------------------------------------------------------------
    // Risers follow the tempo: LFO 2 is a saw retriggered by the note, one cycle per LFO 2 Division
    // (8 bars up / 4 bars down by default), so the sweep peaks on the drop whatever the BPM.
    auto sweep = [](const char* shape, const char* div) {
        return V{{"lfo2.shape", shape}, {"lfo2.sync", "On"}, {"lfo2.div", div}, {"lfo2.retrig", "On"}};
    };
    p.push_back({"Noise Riser", "FX", {"Brightness", "Space", "Rise Depth", "Noise"},
                 V{{"oscA.unison", 5.0}, {"oscA.detune", 0.5}, {"oscA.level", 0.4}, {"noise.level", 0.7},
                   {"noise.color", 0.8}} +
                     filter("LP 24", 1500, 0.35, 0, 0) + amp(0.5, 1.0, 1.0, 2.0) + sweep("Saw Up", "8 bars") +
                     mod(1, "LFO 2", "Cutoff", 0.35) + mod(2, "LFO 2", "Pitch", 0.4) + mod(7, "LFO 2", "Amp", 0.5) +
                     pingPong("1/8 D", 0.5, 0.3, 0) + hall(0.95, 8.0, 0.4) + mod(3, "Macro 1", "Cutoff", 0.3) +
                     mod(4, "Macro 2", "Reverb Mix", 0.4) + mod(5, "Macro 3", "LFO 2 Depth", 1.0) +
                     mod(6, "Macro 4", "Noise Level", 0.3)});

    p.push_back({"Downlifter", "FX", {"Brightness", "Space", "Drop Depth", "Noise"},
                 V{{"oscA.unison", 5.0}, {"oscA.detune", 0.5}, {"oscA.level", 0.5}, {"noise.level", 0.5}} +
                     filter("LP 24", 1500, 0.3, 0, 0) + amp(0.01, 1.0, 1.0, 2.0) + sweep("Saw Down", "4 bars") +
                     mod(1, "LFO 2", "Cutoff", 0.35) + mod(2, "LFO 2", "Pitch", 0.5) + mod(7, "LFO 2", "Amp", 0.5) +
                     pingPong("1/8 D", 0.5, 0.3, 0) + hall(0.95, 8.0, 0.4) + mod(3, "Macro 1", "Cutoff", 0.3) +
                     mod(4, "Macro 2", "Reverb Mix", 0.4) + mod(5, "Macro 3", "LFO 2 Depth", 1.0) +
                     mod(6, "Macro 4", "Noise Level", 0.3)});

    p.push_back({"Laser Zap", "FX", {"Brightness", "Space", "Dive", "Grit"},
                 V{{"oscA.wave", "Square"}, {"oscA.retrig", "On"}, {"oscB.on", "On"}, {"oscB.wave", "Saw"},
                   {"oscB.level", 0.5}, {"oscB.fine", 10.0}} +
                     filter("LP 24", 5000, 0.3, 0, 0.3) + amp(0.001, 0.45, 0, 0.2) + menv(0, 0.18, 0, 0.1) +
                     mod(1, "Mod Env", "Pitch", 0.8) + pingPong("1/8 D", 0.45, 0.3, 0) + hall(0.7, 2.5, 0.2) +
                     mod(2, "Macro 1", "Cutoff", 0.3) + mod(3, "Macro 2", "Reverb Mix", 0.4) +
                     mod(4, "Macro 3", "Pitch", 0.3) + mod(5, "Macro 4", "Filter Drive", 0.6)});

    p.push_back({"Wind Sweep", "FX", {"Brightness", "Space", "Sweep", "Tone"},
                 V{{"oscA.on", "Off"}, {"noise.level", 1.0}, {"noise.color", 0.7}} + filter("BP 12", 700, 0.6, 0, 0) +
                     amp(0.8, 1.0, 1.0, 2.0) +
                     V{{"lfo2.shape", "Sine"}, {"lfo2.sync", "On"}, {"lfo2.div", "2 bars"}, {"lfo2.retrig", "Off"}} +
                     mod(1, "LFO 2", "Cutoff", 0.35) + hall(0.95, 8.0, 0.45) + pingPong("1/4 D", 0.4, 0.25, 0) +
                     mod(2, "Macro 1", "Cutoff", 0.3) + mod(3, "Macro 2", "Reverb Mix", 0.4) +
                     mod(4, "Macro 3", "Resonance", 0.3) + mod(5, "Macro 4", "Cutoff", -0.3)});

    // Keys ------------------------------------------------------------------------------------
    p.push_back({"Trance Piano", "Keys", {"Brightness", "Space", "Hammer", "Chorus"},
                 V{{"oscA.wave", "Sine"}, {"oscA.octave", 1.0}, {"oscA.level", 0.0}, {"oscA.retrig", "On"},
                   {"oscB.on", "On"}, {"oscB.wave", "Sine"}, {"oscB.fm", 0.3}, {"oscB.retrig", "On"},
                   {"sub.level", 0.0}} +
                     menv(0, 0.6, 0.1, 0.4) + mod(1, "Mod Env", "FM Amount", 0.3) + mod(2, "Velocity", "FM Amount", 0.2) +
                     filter("LP 12", 6000, 0.05, 0, 0.3) + amp(0.001, 1.8, 0.2, 0.6) + chorus(0.4, 0.35, 0.3) +
                     hall(0.8, 3.5, 0.3) + brightSpace(3, 0.2) + mod(6, "Macro 3", "FM Amount", 0.3) +
                     mod(7, "Macro 4", "Chorus Mix", 0.5)});

    p.push_back({"Crystal Keys", "Keys", {"Brightness", "Space", "Shine", "Tail"},
                 V{{"oscA.wave", "Sine"}, {"oscA.octave", 2.0}, {"oscA.semi", 7.0}, {"oscA.level", 0.0},
                   {"oscA.retrig", "On"}, {"oscB.on", "On"}, {"oscB.wave", "Sine"}, {"oscB.fm", 0.35},
                   {"oscB.retrig", "On"}} +
                     menv(0, 1.0, 0.15, 0.6) + mod(1, "Mod Env", "FM Amount", 0.25) +
                     filter("LP 12", 6500, 0.05, 0, 0.2) + amp(0.001, 2.5, 0, 1.2) +
                     stereoDelay("1/4", "1/8 D", 0.35, 0.22, 0.3) + hall(0.85, 5.0, 0.35) + brightSpace(2, 0.2) +
                     mod(5, "Macro 3", "FM Amount", 0.3) + mod(6, "Macro 4", "Delay Feedback", 0.35)});

    p.push_back({"M1 Organ", "Keys", {"Brightness", "Space", "Octave", "Drive"},
                 V{{"oscA.wave", "Square"}, {"oscA.pw", 0.0}, {"oscB.on", "On"}, {"oscB.wave", "Sine"},
                   {"oscB.octave", 1.0}, {"oscB.level", 0.6}} +
                     filter("LP 12", 4000, 0.1, 0.15, 0.3) + fenv(0, 0.2, 0.3, 0.2) + amp(0.001, 0.4, 0.3, 0.15) +
                     hall(0.7, 2.5, 0.22) + brightSpace(1) + mod(4, "Macro 3", "Osc B Level", 0.5) +
                     mod(5, "Macro 4", "Filter Drive", 0.6)});

    // Added after the first release of the bank: append new presets here so earlier indices stay put.
    p.push_back({"Night Drive Pad", "Pad", {"Brightness", "Space", "PWM", "Ensemble"},
                 V{{"oscA.wave", "Saw"}, {"oscB.on", "On"}, {"oscB.wave", "Square"}, {"oscB.pw", 0.3},
                   {"oscB.level", 0.7}, {"oscB.fine", -7.0}, {"voice.drift", 0.2}} +
                     filter("LP 24", 1600, 0.15, 0.15, 0.3) + fenv(0.6, 1.5, 0.6, 1.2) + amp(0.3, 1.0, 1.0, 1.6) +
                     V{{"lfo2.shape", "Triangle"}, {"lfo2.sync", "Off"}, {"lfo2.rate", 0.3}, {"lfo2.retrig", "Off"}} +
                     mod(4, "LFO 2", "Osc B PW", 0.35) + chorus(0.5, 0.85, 0.5) + V{{"chorus.mode", "Ensemble"}} +
                     hall(0.85, 5.0, 0.3) + brightSpace(1) + mod(5, "Macro 3", "Osc B PW", 0.5) +
                     mod(6, "Macro 4", "Chorus Mix", 0.5) + mod(7, "Mod Wheel", "Cutoff", 0.3)});

    return p;
}

// Output level per preset, measured with tools/render (each category's test pattern at 140 BPM)
// so browsing presets doesn't jump in loudness. Re-measure after changing a sound. (A function, not
// a global: presets can be built during another file's static initialization.)
const std::vector<std::pair<const char*, double>>& levels() {
    static const std::vector<std::pair<const char*, double>> table = {
        {"Anthem Supersaw", -5.5},
        {"Euphoria Lead", -7.5},
        {"Hoover Lead", -6.5},
        {"Mono Saw Lead", -7.0},
        {"Psy Lead", -4.0},
        {"Plucky Lead", -0.5},
        {"Siren Square", -11.0},
        {"Vox Lead", -1.5},
        {"Stadium Lead", -6.0},
        {"Classic Trance Pluck", 2.5},
        {"Glass Pluck", -10.0},
        {"Detuned Pluck", -1.5},
        {"Square Pluck", -3.5},
        {"Bubble Pluck", -6.5},
        {"Echo Pluck", 3.0},
        {"Soft Pluck", -7.0},
        {"Supersaw Pad", -12.5},
        {"Trance Strings", -14.5},
        {"Angel Choir", -12.5},
        {"Sky Pad", -9.0},
        {"Warm Analog Pad", -15.5},
        {"Midnight Pad", -8.5},
        {"Swell Pad", -8.0},
        {"Offbeat Bass", 4.5},
        {"Rolling Bass", 1.0},
        {"Sub Bass", -3.5},
        {"Reese Bass", -1.0},
        {"Driven Bass", -0.5},
        {"Anthem Bass", 0.0},
        {"Acid Line", 0.0},
        {"Acid Square", -4.5},
        {"Acid Screamer", 3.0},
        {"Acid Sweep", 0.5},
        {"Trance Arp", 3.5},
        {"Up-Down Arp", -2.0},
        {"Triplet Bells", -4.5},
        {"Starfield", -5.5},
        {"Acid Arp", -1.0},
        {"Chord Pulse", -4.0},
        {"Rave Stab", -6.0},
        {"Chord Stab", -8.5},
        {"Hoover Stab", -6.0},
        {"Gated Supersaw", -6.0},
        {"Gated Strings", -12.0},
        {"Sidechain Pad", -8.5},
        {"Eighth Chop", -8.0},
        {"Noise Riser", -5.5},
        {"Downlifter", -5.0},
        {"Laser Zap", -5.5},
        {"Wind Sweep", -8.5},
        {"Trance Piano", -7.5},
        {"Crystal Keys", -7.5},
        {"Night Drive Pad", -16.0},
        {"M1 Organ", -8.5},
    };
    return table;
}

// Brightness macros start centred: where Macro 1 drives the cutoff, the preset loads with the macro at
// 50% and its cutoff lowered by exactly what that adds, so it sounds as designed and the macro can
// darken as well as brighten.
void centreBrightness(FactoryPresetDef& preset) {
    auto label = [&](const std::string& key) -> std::string {
        for (auto it = preset.values.rbegin(); it != preset.values.rend(); ++it)
            if (key == it->key && it->label) return it->label;
        return {};
    };
    auto number = [&](const std::string& key, double fallback) {
        for (auto it = preset.values.rbegin(); it != preset.values.rend(); ++it)
            if (key == it->key && !it->label) return it->number;
        return fallback;
    };
    double amount = 0;
    for (int slot = 1; slot <= kModSlots; ++slot) {
        std::string p = "mod" + std::to_string(slot);
        if (label(p + ".src") == "Macro 1" && label(p + ".dst") == "Cutoff") amount += number(p + ".amt", 0);
    }
    if (amount <= 0) return;
    double cutoff = number("filter.cutoff", 6000);
    // the matrix adds amount * macro * 96 semitones; at 0.5 that is amount * 48
    preset.values.push_back({"filter.cutoff", std::max(20.0, cutoff / std::exp2(amount * 4.0))});
    preset.values.push_back({"macro1", 0.5});
}

}  // namespace

const std::vector<FactoryPresetDef>& factoryPresetDefs() {
    static const std::vector<FactoryPresetDef> defs = [] {
        auto d = build();
        for (auto& preset : d) {
            centreBrightness(preset);
            for (auto& [name, db] : levels())
                if (std::string_view(name) == preset.name) preset.values.push_back({"master.volume", db});
        }
        return d;
    }();
    return defs;
}

}  // namespace wt
