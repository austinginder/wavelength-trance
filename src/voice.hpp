// One synth voice: two unison oscillators, sub, noise, filter, three envelopes, two LFOs and the
// per-voice half of the mod matrix.
#pragma once

#include <array>

#include "dsp/envelope.hpp"
#include "dsp/filter.hpp"
#include "dsp/lfo.hpp"
#include "dsp/osc.hpp"
#include "params.hpp"

namespace wt {

constexpr int kControlBlock = 32;  // samples between modulation updates

struct OscSettings {
    bool on = true;
    int wave = WaveSaw, unison = 1;
    float pitch = 0;  // semitones: octave*12 + semi + fine/100
    float level = 0.8f, pw = 0, detune = 0.25f, blend = 0.6f, width = 0.7f;
    bool retrig = false;
};

struct ModSlot {
    int src = SrcNone, dst = DstNone;
    float amount = 0;
};

// Every value a voice needs, in real units, read once per engine block.
struct VoiceSettings {
    float sampleRate = 48000;
    OscSettings osc[2];
    float fm = 0;
    float subLevel = 0, noiseLevel = 0, noiseColor = 0.7f;
    bool noisePost = false;  // noise skips the filter
    int subWave = SubSine, subOctave = 1;
    int filterType = FltLP24;
    float cutoff = 6000, res = 0.1f, drive = 0, envAmt = 0, keyTrack = 0.3f, velTrack = 0;
    float ampA = 0.002f, ampD = 0.6f, ampS = 1, ampR = 0.25f;
    float filtA = 0, filtD = 0.5f, filtS = 0.3f, filtR = 0.3f;
    float modA = 0, modD = 0.5f, modS = 0, modR = 0.3f;
    struct Lfo {
        int shape = LfoSine;
        bool retrig = true;
        float hz = 5;  // already tempo-resolved when synced
        float delay = 0;
    } lfo[2];
    std::array<ModSlot, kModSlots> matrix{};
    float velocitySens = 0.5f, drift = 0.15f;
    float glide = 0;
    int glideMode = GlideLegato;
    float transpose = 0;
};

// Values shared by all voices this block (global modulation sources).
struct GlobalMod {
    float lfo[2] = {0, 0};  // free-running global LFO values (-1..1)
    float wheel = 0, aftertouch = 0, bend = 0;  // bend in semitones
    float macros[kMacros] = {0, 0, 0, 0};
};

class Voice {
public:
    void prepare(float sampleRate, uint32_t seed);

    // Starts a note. `glideFrom` is the pitch (semitones) to slide from, or < 0 for none.
    void start(int key, int channel, int32_t noteId, float velocity, float glideFrom, const VoiceSettings& s,
               const GlobalMod& g, uint64_t order);
    // Legato: change pitch without retriggering envelopes.
    void legato(int key, int32_t noteId, float velocity, bool glide);
    void release();
    void fastRelease();  // stolen: fade out in a few ms
    void kill() { active = false; }
    void setPressure(float p) { pressure = p; }
    void setAccent(float a) { accent = a; }  // the arp's accent steps (0..1): louder, with a filter kick
    // Alternate notes mirror the unison stereo layout (set before start()), so retriggered unisons, whose
    // fixed start phases put the same small imbalance on one side, average out across a phrase.
    void setMirror(bool m) { mirror = m; }

    // Adds n samples into outL/outR. Returns false when the voice finished.
    bool render(float* outL, float* outR, int n, const VoiceSettings& s, const GlobalMod& g);

    bool active = false;
    bool held = false;      // key is down (or sustained)
    bool stolen = false;
    int key = -1, channel = 0;
    int32_t noteId = -1;
    uint64_t order = 0;
    float currentPitch() const { return pitch; }
    float loudness() const { return amp.level; }

private:
    void controlUpdate(const VoiceSettings& s, const GlobalMod& g, int n);

    float sr = 48000;
    UnisonOsc osc[2];
    VoiceFilter filterL, filterR;
    Formants formants;
    Adsr amp, filtEnv, modEnv;
    Lfo lfo[2];
    Rng rng;
    OnePole noiseTone, noiseToneR;
    float subPhase = 0;

    float velocity = 1, pressure = 0, random = 0;
    float accent = 0;
    bool mirror = false;
    float pitch = 60, targetPitch = 60;
    float glideLeft = 0;      // samples until the glide arrives
    bool glideStart = false;  // a glide was requested; it starts at the next control update
    float releaseAge = 0;     // seconds since note-off, for the Release source
    float driftSemis = 0, driftCutoff = 0;
    float noteAge = 0;  // seconds since start, for LFO fade-in
    float fadeGain = 1, fadeStep = 0;

    // control-rate values, ramped across each control block
    float gPrev = 0, gNext = 0;
    float ampModPrev = 1, ampModNext = 1;
    float panL = 1, panR = 1, panLPrev = 1, panRPrev = 1;
    float levelA = 0, levelB = 0, levelAPrev = 0, levelBPrev = 0;
    float subLvl = 0, subLvlPrev = 0, noiseLvl = 0, noiseLvlPrev = 0;
    float fmAmt = 0, fmPrev = 0;
    float incA = 0, incB = 0, incSub = 0;
    float pwA = 0.5f, pwB = 0.5f;
    float resNow = 0, driveNow = 1, hpCoef = 0;
    float velGain = 1;
    int lastUnison[2] = {-1, -1};
    float lastDetune[2] = {-1, -1}, lastBlend[2] = {-1, -1}, lastWidth[2] = {-1, -1};
    int counter = 0;  // samples left in the current control block
};

}  // namespace wt
