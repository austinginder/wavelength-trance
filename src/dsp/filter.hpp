// The voice filter: a zero-delay-feedback 4-pole ladder (LP 24 and the Acid variant) and a TPT
// state-variable filter (LP 12, BP 12, HP 12, Notch). One instance per channel.
#pragma once

#include "dsp/util.hpp"
#include "params.hpp"

namespace wt {

// Vowel: three formant band-passes (alto formants, Csound's table) morphing u -> o -> a -> e -> i as the
// cutoff rises from 200 Hz to 4 kHz, so a sweep "says" the vowels and calls sound sung, not filtered.
struct Formants {
    static constexpr int kVowels = 5;
    // per vowel: F1..F3 in Hz, gains in dB, bandwidths in Hz
    static constexpr float freq[kVowels][3] = {
        {325, 700, 2530}, {450, 800, 2830}, {800, 1150, 2800}, {400, 1600, 2700}, {350, 1700, 2700}};
    static constexpr float gainDb[kVowels][3] = {{0, -12, -30}, {0, -9, -16}, {0, -4, -20}, {0, -24, -30}, {0, -20, -30}};
    static constexpr float width[kVowels][3] = {{50, 60, 170}, {70, 80, 100}, {80, 90, 120}, {60, 80, 120}, {50, 100, 120}};

    float a1[3] = {}, a2[3] = {}, a3[3] = {}, k[3] = {}, gain[3] = {};

    // position 0..4 between the vowels; res 0..1 sharpens the formants
    void set(float position, float res, float sampleRate) {
        position = clampf(position, 0.0f, float(kVowels - 1));
        int i = std::min(int(position), kVowels - 2);
        float t = position - float(i);
        float sharpen = 0.6f + 1.2f * res;
        for (int b = 0; b < 3; ++b) {
            float f = lerp(freq[i][b], freq[i + 1][b], t);
            float bw = lerp(width[i][b], width[i + 1][b], t);
            float g = std::tan(kPi * clampf(f, 20.0f, sampleRate * 0.45f) / sampleRate);
            k[b] = bw / (f * sharpen);
            a1[b] = 1.0f / (1.0f + g * (g + k[b]));
            a2[b] = g * a1[b];
            a3[b] = g * a2[b];
            gain[b] = dbToGain(lerp(gainDb[i][b], gainDb[i + 1][b], t));
        }
    }
    // cutoff 200 Hz .. 4 kHz -> vowel position 0..4
    static float position(float cutoffHz) { return 4.0f * std::log2(std::max(cutoffHz, 1.0f) / 200.0f) / std::log2(20.0f); }
};

struct VoiceFilter {
    // ladder state
    float s1 = 0, s2 = 0, s3 = 0, s4 = 0, fbHp = 0;
    // svf state
    float ic1 = 0, ic2 = 0;
    // formant states
    float f1[3] = {}, f2[3] = {};

    void reset() {
        s1 = s2 = s3 = s4 = fbHp = ic1 = ic2 = 0;
        for (int b = 0; b < 3; ++b) f1[b] = f2[b] = 0;
    }

    inline float vowel(float x, const Formants& fm, float drive) {
        float in = drive > 1.0f ? fastTanh(x * drive) / std::sqrt(drive) * 1.2f : x;
        float out = 0;
        for (int b = 0; b < 3; ++b) {
            float v3 = in - f2[b];
            float v1 = fm.a1[b] * f1[b] + fm.a2[b] * v3;
            float v2 = f2[b] + fm.a2[b] * f1[b] + fm.a3[b] * v3;
            f1[b] = undenorm(2.0f * v1 - f1[b]);
            f2[b] = undenorm(2.0f * v2 - f2[b]);
            out += fm.k[b] * v1 * fm.gain[b];  // k * band = unity gain at the formant
        }
        return out * 3.2f;  // narrow formants pass less energy than a low-pass: keep the level comparable
    }

    // g = tan(pi * fc / fs), interpolated per sample by the caller. res 0..1, drive = linear pre-gain.
    inline float process(int type, float x, float g, float res, float drive, float hpCoef) {
        switch (type) {
            case FltLP24: return ladder(x, g, res, drive, false, hpCoef);
            case FltAcid: return ladder(x, g, res, drive, true, hpCoef);
            default: return svf(type, x, g, res, drive);
        }
    }

    // Moog-style ladder solved with zero-delay feedback (Zavalishin), saturation on the loop input.
    // Acid: a high-pass in the feedback path (the 303's resonance thins out down low and squelches
    // up high), a harder-driven loop and a little more resonance headroom.
    inline float ladder(float x, float g, float res, float drive, bool acid, float hpCoef) {
        float G = g / (1.0f + g);
        float b = 1.0f / (1.0f + g);
        float k = acid ? res * 4.6f : res * 4.1f;
        float S = (G * G * G * s1 + G * G * s2 + G * s3 + s4) * b;
        float G4 = G * G * G * G;
        float in = x * drive * (1.0f + (acid ? 0.2f : 0.45f) * k);  // passband loss compensation
        float y4est = (G4 * in + S) / (1.0f + k * G4);
        float fb = y4est;
        if (acid) {
            // one-pole high-pass on the feedback signal
            fbHp += hpCoef * (fb - fbHp);
            fb = fb - fbHp;
        }
        float u = fastTanh(in - k * fb);
        float v = (u - s1) * G, y1 = v + s1; s1 = undenorm(y1 + v);
        v = (y1 - s2) * G; float y2 = v + s2; s2 = undenorm(y2 + v);
        v = (y2 - s3) * G; float y3 = v + s3; s3 = undenorm(y3 + v);
        v = (y3 - s4) * G; float y4 = v + s4; s4 = undenorm(y4 + v);
        // the loop saturates, so the output doesn't grow with drive: compensate by its square root
        return (acid ? (0.25f * y3 + 0.95f * y4) : y4) / std::sqrt(std::max(drive, 1.0f));
    }

    inline float svf(int type, float x, float g, float res, float drive) {
        // res 0..1 -> Q 0.5..~22 (self-resonant at the top)
        float q = 0.5f + res * res * 21.5f;
        float k = 1.0f / q;
        float a1 = 1.0f / (1.0f + g * (g + k));
        float a2 = g * a1, a3 = g * a2;
        float in = drive > 1.0f ? fastTanh(x * drive) / std::sqrt(drive) * 1.2f : x;
        float v3 = in - ic2;
        float v1 = a1 * ic1 + a2 * v3;
        float v2 = ic2 + a2 * ic1 + a3 * v3;
        // soft-limit the band state so high resonance growls instead of exploding
        ic1 = undenorm(2.0f * fastTanh(v1 * 0.5f) * 2.0f - ic1);
        ic2 = undenorm(2.0f * v2 - ic2);
        switch (type) {
            case FltLP12: return v2;
            case FltBP12: return v1 * (0.6f + k * 0.8f);
            case FltHP12: return in - k * v1 - v2;
            case FltNotch: return in - k * v1;
        }
        return v2;
    }
};

// tan() for the cutoff, clamped below Nyquist.
inline float filterG(float cutoffHz, float sampleRate) {
    cutoffHz = clampf(cutoffHz, 8.0f, sampleRate * 0.46f);
    return std::tan(kPi * cutoffHz / sampleRate);
}

}  // namespace wt
