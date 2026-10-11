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
    accent = 0;
    driftSemis = s.drift * rng.bipolar() * 0.12f;
    driftCutoff = s.drift * rng.bipolar() * 0.25f;
    targetPitch = float(k);
    pitch = glideFrom >= 0 ? glideFrom : targetPitch;
    glideStart = glideFrom >= 0;
    glideLeft = 0;
    noteAge = 0;
    releaseAge = 0;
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
        noiseToneR.reset();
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
    if (glide) glideStart = true;
    else pitch = targetPitch, glideLeft = 0;
    (void)vel;  // legato notes keep the first note's velocity, like a mono synth
}

void Voice::release() {
    held = false;
    releaseAge = 0;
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
    float dtBlock = float(n) / sr;
    noteAge += dtBlock;
    if (!held) releaseAge += dtBlock;

    // Per-voice matrix sum in two passes. The first gathers what shapes the modulators themselves
    // (LFO rates, LFO and mod-envelope depths) from the other sources; the second everything else.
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
    // over the first half of the amp release, eased out, so a release dive moves while the note is still loud
    float rel = held ? 0.0f : clampf(releaseAge / std::max(0.5f * s.ampR, 0.005f), 0.0f, 1.0f);
    src[SrcRelease] = 1.0f - (1.0f - rel) * (1.0f - rel);

    float rateMod[2] = {0, 0}, depth[3] = {1, 1, 1};  // LFO 1, LFO 2, mod env
    for (auto& slot : s.matrix) {
        if (slot.src == SrcNone || slot.src == SrcLfo1 || slot.src == SrcLfo2 || slot.src == SrcModEnv) continue;
        float v = slot.amount * src[slot.src];
        if (slot.dst == DstLfo1Rate || slot.dst == DstLfo2Rate) rateMod[slot.dst - DstLfo1Rate] += v;
        else if (slot.dst == DstLfo1Depth || slot.dst == DstLfo2Depth) depth[slot.dst - DstLfo1Depth] += v;
        else if (slot.dst == DstModEnvDepth) depth[2] += v;
    }
    src[SrcModEnv] *= clampf(depth[2], 0.0f, 4.0f);

    for (int i = 0; i < 2; ++i) {
        float v;
        if (s.lfo[i].retrig) {
            lfo[i].advance(double(s.lfo[i].hz * std::exp2(4.0f * rateMod[i]) * dtBlock));
            v = lfo[i].value(s.lfo[i].shape);
        } else {
            v = g.lfo[i];
        }
        if (s.lfo[i].delay > 0.0005f) v *= clampf(noteAge / s.lfo[i].delay, 0.0f, 1.0f);
        src[SrcLfo1 + i] = v * clampf(depth[i], 0.0f, 4.0f);
    }

    for (auto& slot : s.matrix) {
        if (slot.src == SrcNone || slot.dst == DstNone || slot.dst >= kFirstGlobalDst) continue;
        if (slot.dst == DstLfo1Rate || slot.dst == DstLfo2Rate || slot.dst == DstLfo1Depth ||
            slot.dst == DstLfo2Depth || slot.dst == DstModEnvDepth)
            continue;
        float a = slot.amount;
        if (slot.dst == DstPitch || slot.dst == DstOscAPitch || slot.dst == DstOscBPitch) a = pitchCurve(a);
        mods[slot.dst] += a * src[slot.src];
    }

    // envelope times can be modulated (seconds added, full amount = 2 s attack, 3 s decay, 4 s release)
    amp.set(std::max(0.0f, s.ampA + 2.0f * mods[DstAmpAttack]), std::max(0.0f, s.ampD + 3.0f * mods[DstAmpDecay]),
            s.ampS, std::max(0.0f, s.ampR + 4.0f * mods[DstAmpRelease]), sr);
    filtEnv.set(s.filtA, s.filtD, s.filtS, s.filtR, sr);
    modEnv.set(s.modA, s.modD, s.modS, s.modR, sr);

    // Glide: a straight line in pitch that arrives exactly after the glide time (an exponential
    // slide never quite gets there). Full amount adds 1 s.
    float glideTime = clampf(s.glide + mods[DstGlide], 0.0f, 3.0f);
    if (glideStart) {
        glideLeft = glideTime * sr;
        glideStart = false;
    }
    if (glideLeft > 0.0f && n > 0) {
        float frac = std::min(1.0f, float(n) / glideLeft);
        pitch += (targetPitch - pitch) * frac;
        glideLeft -= float(n);
        if (glideLeft <= 0.0f) pitch = targetPitch;
    } else if (glideLeft <= 0.0f) {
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
        float wid = clampf(o.width + mods[DstWidth], 0.0f, 1.0f);
        if (o.unison != lastUnison[i] || det != lastDetune[i] || o.blend != lastBlend[i] || wid != lastWidth[i]) {
            osc[i].configure(o.unison, det, o.blend, wid, mirror);
            lastUnison[i] = o.unison;
            lastDetune[i] = det;
            lastBlend[i] = o.blend;
            lastWidth[i] = wid;
        }
    }
    incA = inc[0];
    incB = inc[1];
    pwA = pulseWidth(s.osc[0].wave, s.osc[0].pw + pwDst[0]);
    pwB = pulseWidth(s.osc[1].wave, s.osc[1].pw + pwDst[1]);
    incSub = std::min(noteToHz(note - 12.0f * float(s.subOctave)) / sr, 0.49f);  // like the main oscillators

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
    noiseToneR.set(200.0f * std::pow(100.0f, s.noiseColor), sr);

    // filter
    float envAmt = clampf(s.envAmt + mods[DstEnvAmount] + 0.3f * accent, -1.0f, 1.0f);
    float semis = envAmt * filtEnv.level * 96.0f + s.keyTrack * (float(key) - 60.0f) +
                  s.velTrack * (velocity - 1.0f) * 48.0f + mods[DstCutoff] * 96.0f + driftCutoff * 12.0f;
    float cutoff = s.cutoff * std::exp2(semis / 12.0f);
    gPrev = gNext;
    gNext = filterG(cutoff, sr);
    resNow = clampf(s.res + mods[DstResonance], 0.0f, 1.0f);
    if (s.filterType == FltVowel) formants.set(Formants::position(cutoff), resNow, sr);
    float drv = clampf(s.drive + mods[DstDrive], 0.0f, 1.0f);
    driveNow = 1.0f + 7.0f * drv * std::sqrt(drv);
    hpCoef = 1.0f - std::exp(-kTwoPi * 140.0f / sr);

    // amp, pan
    velGain = (1.0f - s.velocitySens * (1.0f - velocity)) * dbToGain(7.0f * accent);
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
            // stereo noise: the right side half shares the left's, half its own (correlation 0.5)
            float noiseL = 0, noiseR = 0;
            if (nl > 0.0001f) {
                float n1 = rng.bipolar(), n2 = rng.bipolar();
                noiseL = noiseTone.lowpass(n1) * nl * 1.4f;
                noiseR = noiseToneR.lowpass(0.5f * n1 + 0.866f * n2) * nl * 1.4f;
            }
            const bool pre = !s.noisePost;
            float inL = (aL * la + bL * lb + sub + (pre ? noiseL : 0.0f)) * kMixHeadroom;
            float inR = (aR * la + bR * lb + sub + (pre ? noiseR : 0.0f)) * kMixHeadroom;

            float yL, yR;
            if (ftype == FltVowel) {
                yL = filterL.vowel(inL, formants, driveNow);
                yR = filterR.vowel(inR, formants, driveNow);
            } else {
                float gg = lerp(gPrev, gNext, t);
                yL = filterL.process(ftype, inL, gg, resNow, driveNow, hpCoef);
                yR = filterR.process(ftype, inR, gg, resNow, driveNow, hpCoef);
            }
            if (!pre) {
                yL += noiseL * kMixHeadroom;
                yR += noiseR * kMixHeadroom;
            }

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
