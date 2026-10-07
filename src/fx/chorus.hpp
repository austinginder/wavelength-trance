// Stereo chorus: two modulated taps per channel (quadrature LFO phases across L/R, slightly detuned rates so
// the movement never repeats exactly). The wet path is high-passed so the low end stays mono and focused.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "dsp/util.hpp"

namespace wt {

struct Chorus {
    void prepare(float sampleRate) {
        sr = sampleRate;
        size_t need = size_t(std::ceil((kCentreMs + kSweepMs) * 0.001f * sr)) + 8, size = 1;
        while (size < need) size <<= 1;
        bufL.assign(size, 0.0f);
        bufR.assign(size, 0.0f);
        mask = uint32_t(size - 1);
        centre = kCentreMs * 0.001f * sr;
        sweep = kSweepMs * 0.001f * sr;
        hpL.set(kWetLowCut, 0.7071f, sr);
        hpR.set(kWetLowCut, 0.7071f, sr);
        rate.setTime(0.05f, sr / kCtrl);
        depth.setTime(0.05f, sr / kCtrl);
        mix.setTime(0.02f, sr);
        reset();
    }

    void reset() {
        std::fill(bufL.begin(), bufL.end(), 0.0f);
        std::fill(bufR.begin(), bufR.end(), 0.0f);
        pos = 0;
        hpL.reset();
        hpR.reset();
        for (int k = 0; k < kTaps; ++k) phase[k] = kPhase[k];
        primed = false;
    }

    void set(float rateHz, float depthAmt, float mixAmt) {
        rate.set(std::log2(sane(rateHz, 0.01f, 20.0f, 0.4f)));
        depth.set(sane(depthAmt, 0, 1, 0.5f));
        mix.set(sane(mixAmt, 0, 1, 0));
        if (!primed) {
            // First set after a reset lands exactly, except mix, which fades in from dry (no step on enable).
            rate.reset(rate.target);
            depth.reset(depth.target);
            mix.value = 0;
            for (int k = 0; k < kTaps; ++k) tapEnd[k] = tapDelay(k);
            primed = true;
        }
    }

    void process(float* L, float* R, int n) {
        if (bufL.empty()) return;
        float* bl = bufL.data();
        float* br = bufR.data();
        for (int start = 0; start < n; start += kCtrl) {
            const int count = std::min(kCtrl, n - start);
            control(count);
            for (int i = start; i < start + count; ++i) {
                bl[pos] = clean(L[i]);
                br[pos] = clean(R[i]);
                for (int k = 0; k < kTaps; ++k) tap[k] += tapInc[k];
                // Two taps per side at opposite LFO phases; 1/sqrt(2) keeps the wet near unity power.
                const float wl = hpL.highpass(0.70710678f * (read(bl, tap[0]) + read(bl, tap[1])));
                const float wr = hpR.highpass(0.70710678f * (read(br, tap[2]) + read(br, tap[3])));
                pos = (pos + 1) & mask;
                const float mx = mix.next();
                const float dry = std::min(1.0f, 2.0f * (1.0f - mx)), wet = std::min(1.0f, 2.0f * mx);
                L[i] = dry * L[i] + wet * wl;
                R[i] = dry * R[i] + wet * wr;
            }
        }
        if (mix.settled()) mix.value = mix.target;
    }

private:
    static constexpr int kTaps = 4;  // L: 0, 1; R: 2, 3
    static constexpr int kCtrl = 16;
    static constexpr float kCentreMs = 9.0f;
    static constexpr float kSweepMs = 5.5f;   // peak-to-peak at depth 1: 6.25..11.75 ms
    static constexpr float kWetLowCut = 120.0f;
    static constexpr float kPhase[kTaps] = {0.0f, 0.5f, 0.25f, 0.75f};
    static constexpr float kRateMul[kTaps] = {1.0f, 1.037f, 0.968f, 1.021f};

    static float sane(float v, float lo, float hi, float def) { return std::isfinite(v) ? clampf(v, lo, hi) : def; }
    static float clean(float v) { return std::fabs(v) < 1e6f ? v : 0.0f; }

    float tapDelay(int k) const { return centre + 0.5f * sweep * depth.value * std::sin(kTwoPi * phase[k]); }

    void control(int count) {
        rate.next();
        depth.next();
        const float inc = std::exp2(rate.value) * float(count) / sr;
        for (int k = 0; k < kTaps; ++k) {
            phase[k] += inc * kRateMul[k];
            phase[k] -= std::floor(phase[k]);
            tap[k] = tapEnd[k];
            tapEnd[k] = tapDelay(k);
            tapInc[k] = (tapEnd[k] - tap[k]) / float(count);
        }
    }

    // 4-point Hermite read; the current sample is already written, so delay must be >= 2.
    float read(const float* b, float delay) const {
        const float rp = float(pos) - delay;
        const float fl = std::floor(rp);
        const float t = rp - fl;
        const uint32_t i = uint32_t(int32_t(fl)) & mask;
        const float xm1 = b[(i - 1) & mask], x0 = b[i], x1 = b[(i + 1) & mask], x2 = b[(i + 2) & mask];
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * t + c2) * t + c1) * t + x0;
    }

    float sr = 48000;
    std::vector<float> bufL, bufR;
    uint32_t mask = 0, pos = 0;
    float centre = 0, sweep = 0;
    float phase[kTaps] = {}, tap[kTaps] = {}, tapEnd[kTaps] = {}, tapInc[kTaps] = {};
    Smoother rate, depth, mix;  // rate smooths in log2(Hz); rate and depth tick at control rate
    Svf hpL, hpR;
    bool primed = false;
};

}  // namespace wt
