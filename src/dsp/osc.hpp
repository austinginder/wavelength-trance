// Band-limited unison oscillator: up to 9 detuned, panned copies of one waveform.
// Saw-based waves use polyBLEP; the supersaw spread follows the JP-8000's uneven voice offsets.
#pragma once

#include <array>

#include "dsp/util.hpp"
#include "params.hpp"

namespace wt {

constexpr int kMaxUnison = 9;

inline float polyBlep(float t, float dt) {
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

inline float wrap01(float p) { return p - std::floor(p); }

// Band-limited saw at phase p (0..1) with increment dt.
inline float blepSaw(float p, float dt) { return 2.0f * p - 1.0f - polyBlep(p, dt); }

// One sample of `wave` at phase p. w is the pulse width (square) or the second saw's offset
// (dual saw); both are DC-free.
inline float waveSample(int wave, float p, float dt, float w) {
    switch (wave) {
        case WaveSaw: return blepSaw(p, dt);
        case WaveSquare: return blepSaw(p, dt) - blepSaw(wrap01(p + w), dt);
        case WaveTriangle: return 1.0f - 4.0f * std::fabs(p - 0.5f);
        case WaveSine: return std::sin(kTwoPi * p);
        case WaveDualSaw: return 0.5f * (blepSaw(p, dt) + blepSaw(wrap01(p + w), dt));
    }
    return 0.0f;
}

// Pulse width / dual-saw offset from the 0..1 PW knob.
inline float pulseWidth(int wave, float pw) {
    pw = clampf(pw, 0.0f, 1.0f);
    if (wave == WaveDualSaw) return 0.08f + 0.42f * pw;
    return 0.5f - 0.46f * pw;
}

// Spread position (-1..1) of unison voice i of n. Seven voices use the JP-8000's measured offsets
// (normalised), which are slightly uneven and give the supersaw its shimmer.
inline float unisonPosition(int i, int n) {
    static const float jp[7] = {-1.0f, -0.5716f, -0.1775f, 0.0f, 0.1810f, 0.5650f, 0.9767f};
    if (n <= 1) return 0.0f;
    if (n == 7) return jp[i];
    float x = -1.0f + 2.0f * float(i) / float(n - 1);
    // a touch of fixed unevenness so the beating never lines up
    static const float jitter[kMaxUnison] = {0.0f, 0.06f, -0.04f, 0.03f, 0.0f, -0.05f, 0.04f, -0.02f, 0.0f};
    return clampf(x + (std::fabs(x) < 1.0f ? jitter[i] * (1.0f - std::fabs(x)) : 0.0f), -1.0f, 1.0f);
}

// Outer-voice detune in semitones for the 0..1 knob: gentle at first, wide at the top.
inline float detuneSemis(float d) { return 0.6f * d + 1.4f * d * d * d; }

struct UnisonOsc {
    std::array<float, kMaxUnison> phase{}, ratio{}, gainL{}, gainR{};
    int count = 1;
    int centre = 0;  // index of the voice that carries the fundamental at full level

    // Start phases: retrigged notes start from fixed spread phases (punchy, repeatable);
    // free-running notes start anywhere.
    void start(bool retrig, Rng& rng) {
        static const float fixed[kMaxUnison] = {0.0f, 0.37f, 0.71f, 0.13f, 0.52f, 0.89f, 0.26f, 0.64f, 0.08f};
        for (int i = 0; i < kMaxUnison; ++i) phase[i] = retrig ? fixed[i] : rng.unipolar();
    }

    // Recomputes the per-voice pitch ratios and pan/level gains. blend = level of the side voices.
    // mirror swaps the stereo layout: alternate notes use it, so retriggered unisons (whose fixed start
    // phases put the same small imbalance on the same side every note) average out across a phrase.
    void configure(int n, float detune, float blend, float width, bool mirror = false) {
        count = std::clamp(n, 1, kMaxUnison);
        centre = count / 2;
        float spread = detuneSemis(clampf(detune, 0.0f, 1.0f));
        float sideLevel = clampf(blend, 0.0f, 1.0f);
        // the centre voice (odd counts) or the innermost pair (even counts) at full level, the rest at blend
        const int full = count == 1 ? 1 : (count & 1) ? 1 : 2;
        // power-normalise: unison voices are uncorrelated, so they sum by power
        float norm = 1.0f / std::sqrt(float(full) + float(count - full) * sideLevel * sideLevel);
        for (int i = 0; i < count; ++i) {
            float x = unisonPosition(i, count);
            ratio[i] = std::exp2(spread * x / 12.0f);
            bool inner = (count & 1) ? i == centre : (i == count / 2 - 1 || i == count / 2);
            float level = (count == 1 || inner) ? 1.0f : sideLevel;
            // voices pair up with their mirror (same |detune|) and each pair splits left/right, alternating
            // which side gets the flat one, so both sides carry the same spread and the same power
            int partner = count - 1 - i;
            float side = (std::min(i, partner) & 1) ? 1.0f : -1.0f;
            if (i > partner) side = -side;
            float pan = (count == 1 || i == partner) ? 0.0f : clampf(width, 0.0f, 1.0f) * std::fabs(x) * side;
            if (mirror) pan = -pan;
            float angle = (pan + 1.0f) * kPi * 0.25f;
            gainL[i] = level * norm * std::cos(angle) * 1.41421356f;
            gainR[i] = level * norm * std::sin(angle) * 1.41421356f;
        }
    }

    // Renders one sample. baseInc = cycles per sample of the unshifted pitch; pm = phase
    // modulation in cycles (FM). Returns the mono centre signal (used as the FM source).
    inline float tick(int wave, float baseInc, float w, float pm, float& outL, float& outR) {
        float sumL = 0, sumR = 0, mono = 0;
        for (int i = 0; i < count; ++i) {
            float dt = std::min(baseInc * ratio[i], 0.49f);
            float p = phase[i];
            float s = waveSample(wave, pm != 0.0f ? wrap01(p + pm) : p, dt, w);
            sumL += s * gainL[i];
            sumR += s * gainR[i];
            if (i == centre) mono = s;
            p += dt;
            if (p >= 1.0f) p -= 1.0f;
            phase[i] = p;
        }
        outL = sumL;
        outR = sumR;
        return mono;
    }
};

}  // namespace wt
