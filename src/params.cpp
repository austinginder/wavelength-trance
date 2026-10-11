#include "params.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <clocale>
#include <cstdlib>
#include <deque>
#include <unordered_map>

namespace wt {

const double kDivBeats[kDivCount] = {128, 64, 32, 16, 8, 4, 3, 2, 4.0 / 3, 1.5, 1, 2.0 / 3, 0.75, 0.5, 1.0 / 3,
                                     0.375, 0.25, 1.0 / 6, 0.125, 1.0 / 12, 0.0625};
const char* const kDivNames[kDivCount] = {"32 bars", "16 bars", "8 bars", "4 bars", "2 bars", "1 bar", "1/2 D", "1/2",  "1/2 T",
                                          "1/4 D",  "1/4",    "1/4 T",  "1/8 D", "1/8",   "1/8 T", "1/16 D",
                                          "1/16",   "1/16 T", "1/32",   "1/32 T", "1/64"};

namespace {

std::vector<std::string> divLabels() { return std::vector<std::string>(kDivNames, kDivNames + kDivCount); }

// Label lists live in functions, not globals: the table can be built during another file's static
// initialization (the AU wrapper does this), before globals here would exist.
const std::vector<std::string>& waveLabels() {
    static const std::vector<std::string> labels = {"Saw", "Square", "Triangle", "Sine", "Dual Saw"};
    return labels;
}
const std::vector<std::string>& srcLabels() {
    static const std::vector<std::string> labels = {
        "None",    "LFO 1",    "LFO 2",      "Mod Env", "Filter Env", "Amp Env", "Velocity", "Key",
        "Mod Wheel", "Aftertouch", "Random", "Macro 1", "Macro 2",    "Macro 3", "Macro 4", "Release"};
    return labels;
}
const std::vector<std::string>& dstLabels() {
    static const std::vector<std::string> labels = {
        "None",        "Pitch",       "Osc A Pitch",  "Osc B Pitch",  "Osc A Level",    "Osc B Level",
        "Osc A PW",    "Osc B PW",    "Osc A Detune", "Osc B Detune", "FM Amount",      "Sub Level",
        "Noise Level", "Cutoff",      "Resonance",    "Filter Drive", "Amp",            "Pan",
        "LFO 1 Rate",  "LFO 2 Rate",  "Env Amount",   "Glide",        "Amp Attack",     "Amp Decay",
        "Amp Release", "LFO 1 Depth", "LFO 2 Depth",  "Mod Env Depth", "Unison Width",
        "Delay Mix",   "Delay Feedback", "Reverb Mix", "Reverb Size",  "Dist Drive",     "Chorus Mix",
        "Phaser Mix",  "Gate Depth",  "Pump Depth",   "Arp Gate",     "Arp Octaves",    "Gate Length"};
    return labels;
}

struct Builder {
    std::vector<ParamDef> defs;

    void lin(uint32_t id, const char* key, const char* name, const char* group, double mn, double mx, double def,
             Unit unit = Unit::None) {
        defs.push_back({id, key, name, group, Kind::Float, mn, mx, def, Map::Lin, mn, mx, 1, unit, {}});
    }
    void pct(uint32_t id, const char* key, const char* name, const char* group, double def) {
        lin(id, key, name, group, 0, 1, def, Unit::Percent);
    }
    void bip(uint32_t id, const char* key, const char* name, const char* group, double def = 0) {
        lin(id, key, name, group, -1, 1, def, Unit::Bipolar);
    }
    void exp(uint32_t id, const char* key, const char* name, const char* group, double lo, double hi, double defReal,
             Unit unit) {
        double v = std::log(defReal / lo) / std::log(hi / lo);
        defs.push_back({id, key, name, group, Kind::Float, 0, 1, v, Map::Exp, lo, hi, 1, unit, {}});
    }
    void pw(uint32_t id, const char* key, const char* name, const char* group, double lo, double hi, double curve,
            double defReal, Unit unit) {
        double v = std::pow(std::max(0.0, (defReal - lo) / (hi - lo)), 1.0 / curve);
        defs.push_back({id, key, name, group, Kind::Float, 0, 1, v, Map::Pow, lo, hi, curve, unit, {}});
    }
    void in(uint32_t id, const char* key, const char* name, const char* group, int mn, int mx, int def,
            Unit unit = Unit::None) {
        defs.push_back({id, key, name, group, Kind::Int, double(mn), double(mx), double(def), Map::Lin, double(mn),
                        double(mx), 1, unit, {}});
    }
    void en(uint32_t id, const char* key, const char* name, const char* group, std::vector<std::string> labels,
            int def) {
        double mx = double(labels.size() - 1);
        defs.push_back({id, key, name, group, Kind::Enum, 0, mx, double(def), Map::Lin, 0, mx, 1, Unit::None,
                        std::move(labels)});
    }
    void bo(uint32_t id, const char* key, const char* name, const char* group, bool def) {
        defs.push_back({id, key, name, group, Kind::Bool, 0, 1, def ? 1.0 : 0.0, Map::Lin, 0, 1, 1, Unit::None, {}});
    }
    // Envelope stage times: 0..20 s on a 4th-power curve (half way = 1.25 s).
    void envTime(uint32_t id, const char* key, const char* name, const char* group, double defSec) {
        pw(id, key, name, group, 0, 20, 4, defSec, Unit::Sec);
    }
};

// Keys must outlive the table: matrix and gate-step keys are generated, so they live here.
// (a deque never moves its elements, so the c_str() pointers stay valid).
std::deque<std::string>& generatedKeys() {
    static std::deque<std::string> keys;
    return keys;
}
const char* keep(std::string s) {
    auto& keys = generatedKeys();
    keys.push_back(std::move(s));
    return keys.back().c_str();
}

std::vector<ParamDef> build() {
    Builder b;
    using namespace P;

    b.lin(MasterVolume, "master.volume", "Volume", "Master", -48, 12, -6, Unit::Db);
    b.lin(MasterWidth, "master.width", "Width", "Master", 0, 2, 1, Unit::Percent);

    b.en(VoiceMode_, "voice.mode", "Mode", "Voice", {"Poly", "Mono", "Legato"}, ModePoly);
    b.in(VoicePolyphony, "voice.polyphony", "Voices", "Voice", 1, 16, 12);
    b.pw(VoiceGlide, "voice.glide", "Glide", "Voice", 0, 2, 3, 0, Unit::Sec);
    b.en(VoiceGlideMode, "voice.glideMode", "Glide Mode", "Voice", {"Always", "Legato"}, GlideLegato);
    b.in(VoiceBend, "voice.bend", "Bend", "Voice", 0, 24, 2, Unit::Semi);
    b.pct(VoiceVelocity, "voice.velocity", "Velocity", "Voice", 0.5);
    b.in(VoiceTranspose, "voice.transpose", "Transpose", "Voice", -24, 24, 0, Unit::Semi);
    b.pct(VoiceDrift, "voice.drift", "Drift", "Voice", 0.15);

    auto osc = [&](uint32_t base, const char* p, const char* group, bool on) {
        auto k = [&](const char* s) { return keep(std::string(p) + "." + s); };
        b.bo(base + 0, k("on"), "On", group, on);
        b.en(base + 1, k("wave"), "Wave", group, waveLabels(), WaveSaw);
        b.in(base + 2, k("octave"), "Octave", group, -3, 3, 0);
        b.in(base + 3, k("semi"), "Semi", group, -12, 12, 0, Unit::Semi);
        b.lin(base + 4, k("fine"), "Fine", group, -100, 100, 0, Unit::Cents);
        b.pct(base + 5, k("level"), "Level", group, 0.8);
        b.pct(base + 6, k("pw"), "PW", group, 0);
        b.in(base + 7, k("unison"), "Unison", group, 1, 9, 1);
        b.pct(base + 8, k("detune"), "Detune", group, 0.25);
        b.pct(base + 9, k("blend"), "Blend", group, 0.6);
        b.pct(base + 10, k("width"), "Width", group, 0.7);
        b.bo(base + 11, k("retrig"), "Retrig", group, false);
    };
    osc(OscAOn, "oscA", "Osc A", true);
    osc(OscBOn, "oscB", "Osc B", false);
    b.pct(OscBFM, "oscB.fm", "FM", "Osc B", 0);

    b.pct(SubLevel, "sub.level", "Level", "Sub", 0);
    b.en(SubWave_, "sub.wave", "Wave", "Sub", {"Sine", "Square", "Triangle"}, SubSine);
    b.en(SubOctave, "sub.octave", "Octave", "Sub", {"-1", "-2"}, 0);
    b.pct(NoiseLevel, "noise.level", "Level", "Noise", 0);
    b.pct(NoiseColor, "noise.color", "Color", "Noise", 0.7);
    // after the filter, noise is a click or a hat whatever the cutoff (synth kicks, percussion)
    b.bo(NoisePostFilter, "noise.postFilter", "Post Filter", "Noise", false);

    b.en(FilterType_, "filter.type", "Type", "Filter", {"LP 24", "LP 12", "BP 12", "HP 12", "Notch", "Acid", "Vowel"},
         FltLP24);
    b.exp(FilterCutoff, "filter.cutoff", "Cutoff", "Filter", 20, 20000, 6000, Unit::Hz);
    b.pct(FilterRes, "filter.res", "Resonance", "Filter", 0.1);
    b.pct(FilterDrive, "filter.drive", "Drive", "Filter", 0);
    b.bip(FilterEnvAmt, "filter.envAmt", "Env Amt", "Filter", 0);
    b.pct(FilterKey, "filter.key", "Key Track", "Filter", 0.3);
    b.pct(FilterVel, "filter.vel", "Velocity", "Filter", 0);

    b.envTime(AmpA, "ampEnv.attack", "Attack", "Amp Env", 0.002);
    b.envTime(AmpD, "ampEnv.decay", "Decay", "Amp Env", 0.6);
    b.pct(AmpS, "ampEnv.sustain", "Sustain", "Amp Env", 1.0);
    b.envTime(AmpR, "ampEnv.release", "Release", "Amp Env", 0.25);
    b.envTime(FiltA, "filtEnv.attack", "Attack", "Filter Env", 0.0);
    b.envTime(FiltD, "filtEnv.decay", "Decay", "Filter Env", 0.5);
    b.pct(FiltS, "filtEnv.sustain", "Sustain", "Filter Env", 0.3);
    b.envTime(FiltR, "filtEnv.release", "Release", "Filter Env", 0.3);
    b.envTime(ModA, "modEnv.attack", "Attack", "Mod Env", 0.0);
    b.envTime(ModD, "modEnv.decay", "Decay", "Mod Env", 0.5);
    b.pct(ModS, "modEnv.sustain", "Sustain", "Mod Env", 0.0);
    b.envTime(ModR, "modEnv.release", "Release", "Mod Env", 0.3);

    const std::vector<std::string> lfoShapes = {"Sine", "Triangle", "Saw Up", "Saw Down", "Square", "S&H", "Smooth"};
    auto lfo = [&](uint32_t base, const char* p, const char* group, bool sync, double hz, int div, bool retrig) {
        auto k = [&](const char* s) { return keep(std::string(p) + "." + s); };
        b.en(base + 0, k("shape"), "Shape", group, lfoShapes, LfoSine);
        b.bo(base + 1, k("sync"), "Sync", group, sync);
        b.exp(base + 2, k("rate"), "Rate", group, 0.02, 40, hz, Unit::Hz);
        b.en(base + 3, k("div"), "Division", group, divLabels(), div);
        b.bo(base + 4, k("retrig"), "Retrig", group, retrig);
        b.pw(base + 5, k("delay"), "Delay", group, 0, 5, 2, 0, Unit::Sec);
    };
    lfo(Lfo1Shape, "lfo1", "LFO 1", false, 5.0, kDiv1_4, true);
    lfo(Lfo2Shape, "lfo2", "LFO 2", true, 1.0, kDiv1_2, false);

    for (int i = 0; i < kMacros; ++i)
        b.pct(Macro1 + i, keep("macro" + std::to_string(i + 1)), keep("Macro " + std::to_string(i + 1)), "Macros", 0);

    for (int i = 0; i < kModSlots; ++i) {
        std::string p = "mod" + std::to_string(i + 1);
        uint32_t base = MatrixBase + 3 * i;
        b.en(base + 0, keep(p + ".src"), "Source", "Matrix", srcLabels(), SrcNone);
        b.en(base + 1, keep(p + ".dst"), "Destination", "Matrix", dstLabels(), DstNone);
        b.bip(base + 2, keep(p + ".amt"), "Amount", "Matrix", 0);
    }

    b.bo(ArpOn, "arp.on", "Arp", "Arp", false);
    b.en(ArpMode_, "arp.mode", "Mode", "Arp", {"Up", "Down", "Up/Down", "Down/Up", "Played", "Random", "Chord"}, ArpUp);
    b.en(ArpDiv, "arp.div", "Rate", "Arp", divLabels(), kDiv1_16);
    b.in(ArpOctaves, "arp.octaves", "Octaves", "Arp", 1, 4, 1);
    b.lin(ArpGate, "arp.gate", "Gate", "Arp", 0.05, 1, 0.5, Unit::Percent);
    b.pct(ArpSwing, "arp.swing", "Swing", "Arp", 0);
    b.bo(ArpLatch, "arp.latch", "Latch", "Arp", false);
    // A rhythm under the note order: rests skip a step (the order waits), accents play louder.
    b.in(ArpPatternLength, "arp.patternLength", "Pattern", "Arp", 1, kArpSteps, 16);
    // how hard accent steps hit: up to +7 dB and a filter kick at 100%
    b.pct(ArpAccent, "arp.accent", "Accent", "Arp", 0.65);
    for (int i = 0; i < kArpSteps; ++i)
        b.en(ArpStepBase + i, keep("arp.step" + std::to_string(i + 1)), keep("Step " + std::to_string(i + 1)), "Arp",
             {"Rest", "On", "Accent"}, ArpStepOn);

    b.bo(GateOn, "gate.on", "Gate", "Trance Gate", false);
    b.en(GateDiv, "gate.div", "Rate", "Trance Gate", divLabels(), kDiv1_16);
    b.in(GateSteps, "gate.steps", "Steps", "Trance Gate", 1, kGateSteps, 16);
    b.lin(GateLength, "gate.length", "Length", "Trance Gate", 0.05, 1, 0.75, Unit::Percent);
    b.pw(GateAttack, "gate.attack", "Attack", "Trance Gate", 0, 0.05, 2, 0.002, Unit::Sec);
    b.pw(GateRelease, "gate.release", "Release", "Trance Gate", 0, 0.25, 2, 0.005, Unit::Sec);
    b.pct(GateDepth, "gate.depth", "Depth", "Trance Gate", 1);
    // After the delay and reverb the chop stays crisp; before them the echoes fill the gaps.
    b.bo(GatePostFx, "gate.postFx", "Post FX", "Trance Gate", true);
    const bool pattern[kGateSteps] = {1, 0, 1, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1};
    for (int i = 0; i < kGateSteps; ++i)
        b.bo(GateStepBase + i, keep("gate.step" + std::to_string(i + 1)), keep("Step " + std::to_string(i + 1)),
             "Trance Gate", pattern[i]);

    b.bo(PumpOn, "pump.on", "Pump", "Pump", false);
    b.en(PumpDiv, "pump.div", "Rate", "Pump", divLabels(), kDiv1_4);
    b.pct(PumpDepth, "pump.depth", "Depth", "Pump", 0.6);
    b.lin(PumpRelease, "pump.release", "Release", "Pump", 0.05, 1, 0.55, Unit::Percent);

    b.bo(DistOn, "dist.on", "Distortion", "Distortion", false);
    b.en(DistType_, "dist.type", "Type", "Distortion", {"Soft", "Hard", "Tube", "Fold", "Crush"}, DistSoft);
    b.pct(DistDrive, "dist.drive", "Drive", "Distortion", 0.3);
    b.pct(DistTone, "dist.tone", "Tone", "Distortion", 0.5);
    b.pct(DistMix, "dist.mix", "Mix", "Distortion", 1);

    b.bo(ChorusOn, "chorus.on", "Chorus", "Chorus", false);
    b.exp(ChorusRate, "chorus.rate", "Rate", "Chorus", 0.05, 5, 0.4, Unit::Hz);
    b.pct(ChorusDepth, "chorus.depth", "Depth", "Chorus", 0.5);
    b.pct(ChorusMix, "chorus.mix", "Mix", "Chorus", 0.5);
    b.en(ChorusMode, "chorus.mode", "Mode", "Chorus", {"Classic", "Ensemble"}, 0);

    b.bo(PhaserOn, "phaser.on", "Phaser", "Phaser", false);
    b.exp(PhaserRate, "phaser.rate", "Rate", "Phaser", 0.02, 5, 0.2, Unit::Hz);
    b.pct(PhaserDepth, "phaser.depth", "Depth", "Phaser", 0.6);
    b.pct(PhaserFeedback, "phaser.feedback", "Feedback", "Phaser", 0.5);
    b.pct(PhaserMix, "phaser.mix", "Mix", "Phaser", 0.5);

    b.bo(DelayOn, "delay.on", "Delay", "Delay", false);
    b.en(DelayMode_, "delay.mode", "Mode", "Delay", {"Ping-Pong", "Stereo", "Mono"}, DelayPingPong);
    b.bo(DelaySync, "delay.sync", "Sync", "Delay", true);
    b.en(DelayDivL, "delay.divL", "Division L", "Delay", divLabels(), kDiv1_8D);
    b.en(DelayDivR, "delay.divR", "Division R", "Delay", divLabels(), kDiv1_8D);
    b.exp(DelayTimeL, "delay.timeL", "Time L", "Delay", 1, 2000, 375, Unit::Ms);
    b.exp(DelayTimeR, "delay.timeR", "Time R", "Delay", 1, 2000, 375, Unit::Ms);
    b.pct(DelayFeedback, "delay.feedback", "Feedback", "Delay", 0.4);
    b.exp(DelayLowCut, "delay.lowCut", "Low Cut", "Delay", 20, 2000, 200, Unit::Hz);
    b.exp(DelayHighCut, "delay.highCut", "High Cut", "Delay", 1000, 20000, 6000, Unit::Hz);
    b.pct(DelayMix, "delay.mix", "Mix", "Delay", 0.25);
    b.pct(DelayWidth, "delay.width", "Width", "Delay", 1);
    b.pct(DelayMod, "delay.mod", "Mod", "Delay", 0.1);
    b.pct(DelayDuck, "delay.duck", "Duck", "Delay", 0);

    b.bo(ReverbOn, "reverb.on", "Reverb", "Reverb", false);
    b.pct(ReverbSize, "reverb.size", "Size", "Reverb", 0.6);
    b.exp(ReverbDecay, "reverb.decay", "Decay", "Reverb", 0.3, 30, 3, Unit::Sec);
    b.lin(ReverbPredelay, "reverb.predelay", "Pre-delay", "Reverb", 0, 250, 20, Unit::Ms);
    b.pct(ReverbDamp, "reverb.damp", "Damping", "Reverb", 0.4);
    b.exp(ReverbLowCut, "reverb.lowCut", "Low Cut", "Reverb", 20, 1000, 150, Unit::Hz);
    b.pct(ReverbMix, "reverb.mix", "Mix", "Reverb", 0.25);
    b.pct(ReverbWidth, "reverb.width", "Width", "Reverb", 1);

    b.exp(EqLowCut, "eq.lowCut", "Low Cut", "EQ", 10, 1000, 10, Unit::Hz);
    b.lin(EqLowGain, "eq.lowGain", "Low", "EQ", -12, 12, 0, Unit::Db);
    b.lin(EqHighGain, "eq.highGain", "High", "EQ", -12, 12, 0, Unit::Db);
    b.exp(EqHighCut, "eq.highCut", "High Cut", "EQ", 1000, 22000, 22000, Unit::Hz);

    return std::move(b.defs);
}

struct Registry {
    std::vector<ParamDef> defs = build();
    std::vector<int> byId;  // indexed by parameter ID (IDs are small), -1 for gaps
    std::unordered_map<std::string, int> byKey;
    Registry() {
        uint32_t maxId = 0;
        for (auto& d : defs) maxId = std::max(maxId, d.id);
        byId.assign(maxId + 1, -1);
        for (int i = 0; i < int(defs.size()); ++i) {
            byId[defs[i].id] = i;
            byKey[defs[i].key] = i;
        }
    }
};

const Registry& registry() {
    static Registry r;
    return r;
}

std::string fmt(const char* f, double v) {
    char buf[64];
    std::snprintf(buf, sizeof buf, f, v);
    cDecimal(buf);
    return buf;
}

// strtod with a '.' or ',' decimal point whatever the C locale is (a host may set one that uses ',').
double parseNumber(const std::string& text, size_t& used) {
    std::string t = text;
    const char point = *std::localeconv()->decimal_point;
    for (auto& c : t)
        if (c == '.' || c == ',') c = point;
    char* end = nullptr;
    double v = std::strtod(t.c_str(), &end);
    used = size_t(end - t.c_str());
    return v;
}

std::string trimNumber(double v, int maxDecimals) {
    // 3 significant figures, up to maxDecimals decimals. Round first, so 99.996 prints as "100", not
    // "100.0" (a text that parses back must print the same again).
    if (v != 0.0) {
        double mag = std::pow(10.0, std::floor(std::log10(std::fabs(v))) - 2.0);
        v = std::round(v / mag) * mag;
    }
    double a = std::fabs(v);
    int dec = a >= 100 ? 0 : a >= 10 ? 1 : 2;
    dec = std::min(dec, maxDecimals);
    char f[8];
    std::snprintf(f, sizeof f, "%%.%df", dec);
    return fmt(f, v);
}

}  // namespace

const std::vector<ParamDef>& paramDefs() { return registry().defs; }

int paramIndex(uint32_t id) {
    auto& table = registry().byId;
    return id < table.size() ? table[id] : -1;
}

int paramIndexByKey(std::string_view key) {
    auto& m = registry().byKey;
    auto it = m.find(std::string(key));
    return it == m.end() ? -1 : it->second;
}

double toReal(const ParamDef& d, double v) {
    switch (d.map) {
        case Map::Lin: return v;
        case Map::Exp: return d.lo * std::pow(d.hi / d.lo, std::clamp(v, 0.0, 1.0));
        case Map::Pow: return d.lo + (d.hi - d.lo) * std::pow(std::clamp(v, 0.0, 1.0), d.curve);
    }
    return v;
}

double fromReal(const ParamDef& d, double r) {
    double v = r;
    switch (d.map) {
        case Map::Lin: break;
        case Map::Exp: v = r <= d.lo ? 0 : std::log(r / d.lo) / std::log(d.hi / d.lo); break;
        case Map::Pow: v = std::pow(std::clamp((r - d.lo) / (d.hi - d.lo), 0.0, 1.0), 1.0 / d.curve); break;
    }
    return clampValue(d, v);
}

double clampValue(const ParamDef& d, double v) {
    if (!std::isfinite(v)) return d.def;
    v = std::clamp(v, d.min, d.max);
    if (d.kind != Kind::Float) v = std::round(v);
    return v;
}

std::string valueText(const ParamDef& d, double v) {
    if (d.kind == Kind::Bool) return v >= 0.5 ? "On" : "Off";
    if (d.kind == Kind::Enum) {
        int i = std::clamp(int(std::lround(v)), 0, int(d.labels.size()) - 1);
        return d.labels.empty() ? std::to_string(i) : d.labels[i];
    }
    if (d.id == P::VoiceGlide && toReal(d, v) < 0.0005) return "Off";  // under half a millisecond
    if (d.id == P::OscAPW || d.id == P::OscBPW) return fmt("%.0f%%", 50.0 - 46.0 * v);  // pulse duty
    double r = toReal(d, v);
    if (r != 0.0 && (d.unit == Unit::Hz || d.unit == Unit::Sec || d.unit == Unit::Ms)) {
        // round to 3 significant figures before picking Hz/kHz or ms/s, so the text reads back the same
        double mag = std::pow(10.0, std::floor(std::log10(std::fabs(r))) - 2.0);
        r = std::round(r / mag) * mag;
    }
    // the EQ cuts read "Off" at their end stops (judged on the rounded value, so the text reads back)
    if (d.id == P::EqLowCut && r <= 10.0) return "Off";
    if (d.id == P::EqHighCut && r >= 21950.0) return "Off";
    switch (d.unit) {
        case Unit::Percent: return fmt("%.0f%%", r * 100);
        case Unit::Bipolar: return fmt("%+.0f%%", r * 100);
        case Unit::Db: return fmt("%+.1f dB", r);
        case Unit::Hz: return r >= 1000 ? trimNumber(r / 1000, 2) + " kHz" : trimNumber(r, 2) + " Hz";
        case Unit::Sec: return r < 1 ? trimNumber(r * 1000, 2) + " ms" : trimNumber(r, 2) + " s";
        case Unit::Ms: return r >= 1000 ? trimNumber(r / 1000, 2) + " s" : trimNumber(r, 1) + " ms";
        case Unit::Semi: return fmt("%+.0f st", r);
        case Unit::Cents: return fmt("%+.0f ct", r);
        case Unit::Oct: return fmt("%+.2f oct", r);
        case Unit::None: break;
    }
    if (d.kind == Kind::Int) return std::to_string(int(std::lround(r)));
    return trimNumber(r, 2);
}

bool textToValue(const ParamDef& d, const std::string& text, double& out) {
    if (d.kind == Kind::Bool) {
        std::string t = text;
        for (auto& c : t) c = char(std::tolower(c));
        if (t == "on" || t == "1" || t == "true") return out = 1, true;
        if (t == "off" || t == "0" || t == "false") return out = 0, true;
        return false;
    }
    if (d.kind == Kind::Enum) {
        for (size_t i = 0; i < d.labels.size(); ++i)
            if (d.labels[i] == text) return out = double(i), true;
    }
    if (d.id == P::OscAPW || d.id == P::OscBPW) {  // typed as a pulse duty, 50% (square) .. 4%
        size_t used = 0;
        double duty = parseNumber(text, used);
        if (!used) return false;
        return out = clampValue(d, (50.0 - duty) / 46.0), true;
    }
    if (text == "Off") {  // the display text of glide and the EQ cuts at their end stops
        if (d.id == P::VoiceGlide || d.id == P::EqLowCut) return out = d.min, true;
        if (d.id == P::EqHighCut) return out = d.max, true;
    }
    size_t used = 0;
    double r = parseNumber(text, used);
    if (!used) return false;
    std::string rest = text.substr(used);
    for (auto& c : rest) c = char(std::tolower(static_cast<unsigned char>(c)));
    auto has = [&](const char* s) { return rest.find(s) != std::string::npos; };
    switch (d.unit) {
        case Unit::Percent:
        case Unit::Bipolar: r /= 100; break;
        case Unit::Hz:
            if (has("k")) r *= 1000;
            break;
        case Unit::Sec:
            if (has("ms")) r /= 1000;
            break;
        case Unit::Ms:
            if (has("s") && !has("ms")) r *= 1000;
            break;
        default: break;
    }
    out = fromReal(d, r);
    return true;
}

const char* unitName(Unit u) {
    switch (u) {
        case Unit::Percent: return "pct";
        case Unit::Bipolar: return "bip";
        case Unit::Db: return "db";
        case Unit::Hz: return "hz";
        case Unit::Sec: return "sec";
        case Unit::Ms: return "ms";
        case Unit::Semi: return "st";
        case Unit::Cents: return "ct";
        case Unit::Oct: return "oct";
        case Unit::None: break;
    }
    return "";
}

std::string jsonEscape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 2);
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", c);
                    out += buf;
                } else {
                    out += c;
                }
        }
    }
    return out;
}

void cDecimal(char* s) {
    for (; *s; ++s)
        if (*s == ',') *s = '.';
}

std::string paramsJson(const ParamStore* store) {
    static const char* kinds[] = {"float", "int", "enum", "bool"};
    auto& defs = paramDefs();
    std::string out = "[";
    char num[64];
    auto n = [&](double v) {
        std::snprintf(num, sizeof num, "%.17g", v);
        cDecimal(num);
        return std::string(num);
    };
    for (size_t i = 0; i < defs.size(); ++i) {
        auto& d = defs[i];
        double v = store ? store->get(int(i)) : d.def;
        if (i) out += ",";
        out += "{\"id\":" + std::to_string(d.id) + ",\"key\":\"" + jsonEscape(d.key) + "\",\"name\":\"" +
               jsonEscape(d.name) + "\",\"group\":\"" + jsonEscape(d.group) + "\",\"kind\":\"" +
               kinds[int(d.kind)] + "\",\"min\":" + n(d.min) + ",\"max\":" + n(d.max) + ",\"def\":" + n(d.def) +
               ",\"unit\":\"" + unitName(d.unit) + "\",\"value\":" + n(v) + ",\"text\":\"" +
               jsonEscape(valueText(d, v)) + "\"";
        if (!d.labels.empty()) {
            out += ",\"labels\":[";
            for (size_t j = 0; j < d.labels.size(); ++j) out += (j ? ",\"" : "\"") + jsonEscape(d.labels[j]) + "\"";
            out += "]";
        }
        out += "}";
    }
    return out + "]";
}

ParamStore::ParamStore() : values(new std::atomic<double>[paramCount()]) { resetToDefaults(); }

void ParamStore::resetToDefaults() {
    auto& defs = paramDefs();
    for (size_t i = 0; i < defs.size(); ++i) values[i].store(defs[i].def, std::memory_order_relaxed);
}

}  // namespace wt
