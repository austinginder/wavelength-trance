#include "voice.hpp"

namespace wt {

namespace {

constexpr float kMixHeadroom = 0.5f;  // oscillator sum into the filter

inline float subWaveToWave(int w) { return w == SubSquare ? WaveSquare : w == SubTriangle ? WaveTriangle : WaveSine; }

// Pitch destinations get a squared amount curve so small vibrato depths are easy to dial in.
inline float pitchCurve(float a) { return a * std::fabs(a); }

}  // namespace

void Voice::prepare(float sampleRate, uint32_t seed) {
    sr = sampleRate;
    rng = Rng(seed);
    lfo[0] = Lfo(seed * 31u + 7u);
    lfo[1] = Lfo(seed * 17u + 3u);
    active = false;
}

void Voice::start(int k, int ch, int32_t id, float vel, float glideFrom, const VoiceSettings& s, const GlobalMod& g,
                  uint64_t ord) {
    bool wasActive = active && !stolen;
    key = k;
    channel = ch;
    noteId = id;
    velocity = clampf(vel, 0.0f, 1.0f);
    order = ord;
    active = true;
    held = true;
    stolen = false;
    fadeGain = 1;
    fadeStep = 0;
    pressure = 0;
    random = rng.bipolar();
    driftSemis = s.drift * rng.bipolar() * 0.12f;
    driftCutoff = s.drift * rng.bipolar() * 0.25f;
    targetPitch = float(k);
    pitch = (glideFrom >= 0 && s.glide > 0.0005f) ? glideFrom : targetPitch;
    noteAge = 0;
    for (int i = 0; i < 2; ++i) {
        // a retriggered voice that is still sounding keeps its phases and filter memory (no click)
        if (!wasActive) osc[i].start(s.osc[i].retrig, rng);
        lastUnison[i] = -1;
        if (s.lfo[i].retrig) lfo[i].restart(0);
    }
    if (!wasActive) {
        subPhase = 0;
        filterL.reset();
        filterR.reset();
        noiseTone.reset();
    }
    amp.gate(true);
    filtEnv.gate(true);
    modEnv.gate(true);
    counter = 0;
    controlUpdate(s, g, 0);
    // first block starts from its own values rather than ramping in from stale ones
    gPrev = gNext;
    ampModPrev = ampModNext;
    panLPrev = panL;
    panRPrev = panR;
    levelAPrev = levelA;
    levelBPrev = levelB;
    subLvlPrev = subLvl;
    noiseLvlPrev = noiseLvl;
    fmPrev = fmAmt;
    counter = 0;
}

void Voice::legato(int k, int32_t id, float vel, bool glide) {
    key = k;
    noteId = id;
    held = true;
    targetPitch = float(k);
    if (!glide) pitch = targetPitch;
    (void)vel;  // legato notes keep the first note's velocity, like a mono synth
}

void Voice::release() {
    held = false;
    amp.gate(false);
    filtEnv.gate(false);
    modEnv.gate(false);
}

void Voice::fastRelease() {
    stolen = true;
    held = false;
    fadeStep = 1.0f / (0.004f * sr);
}

void Voice::controlUpdate(const VoiceSettings& s, const GlobalMod& g, int n) {
    amp.set(s.ampA, s.ampD, s.ampS, s.ampR, sr);
    filtEnv.set(s.filtA, s.filtD, s.filtS, s.filtR, sr);
    modEnv.set(s.modA, s.modD, s.modS, s.modR, sr);

    float dtBlock = float(n) / sr;
    noteAge += dtBlock;

    // per-voice matrix sum, gathered in two passes: LFO rates first, then everything else
    float src[SrcCount] = {};
    float mods[DstCount] = {};
    src[SrcModEnv] = modEnv.level;
    src[SrcFiltEnv] = filtEnv.level;
    src[SrcAmpEnv] = amp.level;
    src[SrcVelocity] = velocity;
    src[SrcKey] = (float(key) - 60.0f) / 48.0f;
    src[SrcModWheel] = g.wheel;
    src[SrcAftertouch] = std::max(g.aftertouch, pressure);
    src[SrcRandom] = random;
    for (int m = 0; m < kMacros; ++m) src[SrcMacro1 + m] = g.macros[m];

    float rateMod[2] = {0, 0};
    for (auto& slot : s.matrix)
        if (slot.src != SrcNone && slot.src != SrcLfo1 && slot.src != SrcLfo2 &&
            (slot.dst == DstLfo1Rate || slot.dst == DstLfo2Rate))
            rateMod[slot.dst - DstLfo1Rate] += slot.amount * src[slot.src];

    for (int i = 0; i < 2; ++i) {
        float v;
        if (s.lfo[i].retrig) {
            lfo[i].advance(double(s.lfo[i].hz * std::exp2(4.0f * rateMod[i]) * dtBlock));
            v = lfo[i].value(s.lfo[i].shape);
        } else {
            v = g.lfo[i];
        }
        if (s.lfo[i].delay > 0.0005f) v *= clampf(noteAge / s.lfo[i].delay, 0.0f, 1.0f);
        src[SrcLfo1 + i] = v;
    }

    for (auto& slot : s.matrix) {
        if (slot.src == SrcNone || slot.dst == DstNone || slot.dst >= kFirstGlobalDst) continue;
        if (slot.dst == DstLfo1Rate || slot.dst == DstLfo2Rate) continue;
        float a = slot.amount;
        if (slot.dst == DstPitch || slot.dst == DstOscAPitch || slot.dst == DstOscBPitch) a = pitchCurve(a);
        mods[slot.dst] += a * src[slot.src];
    }

    // pitch and glide
    if (s.glide > 0.0005f && n > 0) {
        float tau = s.glide / 3.0f;
        float k = std::exp(-float(n) / (tau * sr));
        pitch = targetPitch + (pitch - targetPitch) * k;
        if (std::fabs(pitch - targetPitch) < 0.001f) pitch = targetPitch;
    } else {
        pitch = targetPitch;
    }
    float note = pitch + s.transpose + g.bend + driftSemis + mods[DstPitch] * 24.0f;

    const float pitchDst[2] = {mods[DstOscAPitch], mods[DstOscBPitch]};
    const float pwDst[2] = {mods[DstOscAPW], mods[DstOscBPW]};
    const float detDst[2] = {mods[DstOscADetune], mods[DstOscBDetune]};
    float inc[2];
    for (int i = 0; i < 2; ++i) {
        const auto& o = s.osc[i];
        inc[i] = noteToHz(note + o.pitch + pitchDst[i] * 24.0f) / sr;
        float det = clampf(o.detune + detDst[i], 0.0f, 1.0f);
        if (o.unison != lastUnison[i] || det != lastDetune[i] || o.blend != lastBlend[i] || o.width != lastWidth[i]) {
            osc[i].configure(o.unison, det, o.blend, o.width);
            lastUnison[i] = o.unison;
            lastDetune[i] = det;
            lastBlend[i] = o.blend;
            lastWidth[i] = o.width;
        }
    }
    incA = inc[0];
    incB = inc[1];
    pwA = pulseWidth(s.osc[0].wave, s.osc[0].pw + pwDst[0]);
    pwB = pulseWidth(s.osc[1].wave, s.osc[1].pw + pwDst[1]);
    incSub = noteToHz(note - 12.0f * float(s.subOctave)) / sr;

    levelAPrev = levelA;
    levelBPrev = levelB;
    subLvlPrev = subLvl;
    noiseLvlPrev = noiseLvl;
    fmPrev = fmAmt;
    levelA = s.osc[0].on ? clampf(s.osc[0].level + mods[DstOscALevel], 0.0f, 1.0f) : 0.0f;
    levelB = s.osc[1].on ? clampf(s.osc[1].level + mods[DstOscBLevel], 0.0f, 1.0f) : 0.0f;
    subLvl = clampf(s.subLevel + mods[DstSubLevel], 0.0f, 1.0f);
    noiseLvl = clampf(s.noiseLevel + mods[DstNoiseLevel], 0.0f, 1.0f);
    float fm = clampf(s.fm + mods[DstFM], 0.0f, 1.0f);
    fmAmt = s.osc[0].on && s.osc[1].on ? fm * fm * 1.2f : 0.0f;  // up to ~7.5 rad of phase deviation
    noiseTone.set(200.0f * std::pow(100.0f, s.noiseColor), sr);

    // filter
    float envAmt = clampf(s.envAmt + mods[DstEnvAmount], -1.0f, 1.0f);
    float semis = envAmt * filtEnv.level * 96.0f + s.keyTrack * (float(key) - 60.0f) +
                  s.velTrack * (velocity - 1.0f) * 48.0f + mods[DstCutoff] * 96.0f + driftCutoff * 12.0f;
    float cutoff = s.cutoff * std::exp2(semis / 12.0f);
    gPrev = gNext;
    gNext = filterG(cutoff, sr);
    resNow = clampf(s.res + mods[DstResonance], 0.0f, 1.0f);
    float drv = clampf(s.drive + mods[DstDrive], 0.0f, 1.0f);
    driveNow = 1.0f + 7.0f * drv * std::sqrt(drv);
    hpCoef = 1.0f - std::exp(-kTwoPi * 140.0f / sr);

    // amp, pan
    velGain = 1.0f - s.velocitySens * (1.0f - velocity);
    ampModPrev = ampModNext;
    ampModNext = clampf(1.0f + mods[DstAmp], 0.0f, 2.0f);
    panLPrev = panL;
    panRPrev = panR;
    float pan = clampf(mods[DstPan], -1.0f, 1.0f);
    float angle = (pan + 1.0f) * kPi * 0.25f;
    panL = std::cos(angle) * 1.41421356f;
    panR = std::sin(angle) * 1.41421356f;
}

bool Voice::render(float* outL, float* outR, int n, const VoiceSettings& s, const GlobalMod& g) {
    if (!active) return false;
    const int waveA = s.osc[0].wave, waveB = s.osc[1].wave;
    const bool useA = s.osc[0].on, useB = s.osc[1].on;
    const int subW = int(subWaveToWave(s.subWave));
    const int ftype = s.filterType;
    const float inv = 1.0f / float(kControlBlock);

    int i = 0;
    while (i < n) {
        if (counter == 0) {
            controlUpdate(s, g, kControlBlock);
            counter = kControlBlock;
        }
        int len = std::min(counter, n - i);
        int pos = kControlBlock - counter;  // position inside the control block
        for (int j = 0; j < len; ++j, ++pos) {
            float t = float(pos + 1) * inv;
            float aL = 0, aR = 0, bL = 0, bR = 0, mono = 0;
            if (useA) mono = osc[0].tick(waveA, incA, pwA, 0.0f, aL, aR);
            if (useB) osc[1].tick(waveB, incB, pwB, lerp(fmPrev, fmAmt, t) * mono, bL, bR);
            float la = lerp(levelAPrev, levelA, t), lb = lerp(levelBPrev, levelB, t);
            float sl = lerp(subLvlPrev, subLvl, t), nl = lerp(noiseLvlPrev, noiseLvl, t);
            float sub = 0;
            if (sl > 0.0001f) {
                sub = waveSample(subW, subPhase, incSub, 0.5f) * sl;
                subPhase += incSub;
                if (subPhase >= 1.0f) subPhase -= 1.0f;
            }
            float noise = nl > 0.0001f ? noiseTone.lowpass(rng.bipolar()) * nl * 1.4f : 0.0f;
            float inL = (aL * la + bL * lb + sub + noise) * kMixHeadroom;
            float inR = (aR * la + bR * lb + sub + noise) * kMixHeadroom;

            float gg = lerp(gPrev, gNext, t);
            float yL = filterL.process(ftype, inL, gg, resNow, driveNow, hpCoef);
            float yR = filterR.process(ftype, inR, gg, resNow, driveNow, hpCoef);

            float e = amp.next();
            filtEnv.next();
            modEnv.next();
            if (fadeStep > 0) fadeGain = std::max(0.0f, fadeGain - fadeStep);
            float gain = e * velGain * lerp(ampModPrev, ampModNext, t) * fadeGain;
            outL[i + j] += yL * gain * lerp(panLPrev, panL, t);
            outR[i + j] += yR * gain * lerp(panRPrev, panR, t);
        }
        counter -= len;
        i += len;
    }

    bool silentSustain = amp.stage == Adsr::Sustain && amp.sustain < 0.0001f && amp.level < 0.00001f;
    if (!amp.active() || (stolen && fadeGain <= 0.0f) || silentSustain) {
        active = false;
        amp.reset();
        filtEnv.reset();
        modEnv.reset();
        return false;
    }
    return true;
}

}  // namespace wt
