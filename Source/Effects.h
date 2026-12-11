// Filters, reverb and delay
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace med {

constexpr double kPi = 3.14159265358979323846;

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void flush() { if (std::abs(z1) < 1.0e-15f) z1 = 0; if (std::abs(z2) < 1.0e-15f) z2 = 0; }
    float process(float x) {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void set(double B0, double B1, double B2, double A0, double A1, double A2) {
        b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0);
        a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
    }
    void peak(double sr, double f, double q, double db) {
        const double A = std::pow(10.0, db / 40.0), w = 2 * kPi * f / sr, al = std::sin(w) / (2 * q), c = std::cos(w);
        set(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void lowpass(double sr, double f, double q) {
        const double w = 2 * kPi * std::min(f, sr * 0.45) / sr, al = std::sin(w) / (2 * q), c = std::cos(w);
        set((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highpass(double sr, double f, double q) {
        const double w = 2 * kPi * f / sr, al = std::sin(w) / (2 * q), c = std::cos(w);
        set((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
};

// Pre-delay, damped comb network and allpass diffusion. Returns the wet signal only.
class Reverb {
    struct Line {
        std::vector<float> b; size_t i = 0; float lp = 0;
        void size(double n) { b.assign((size_t) std::max(1.0, n), 0.0f); i = 0; lp = 0; }
        void step() { if (++i >= b.size()) i = 0; }
    };
    Line c[2][6], a[2][3], pre;
    float hp = 0;
public:
    void prepare(double sr) {
        const int ct[6] = {1116, 1188, 1277, 1422, 1491, 1617}, at[3] = {556, 441, 341};
        for (int ch = 0; ch < 2; ++ch) {
            for (int k = 0; k < 6; ++k) c[ch][k].size((ct[k] + ch * 31) * 1.2 * sr / 44100.0);
            for (int k = 0; k < 3; ++k) a[ch][k].size((at[k] + ch * 31) * sr / 44100.0);
        }
        pre.size(sr * 0.028);
        hp = 0;
    }
    void tick(float input, float& wetL, float& wetR) {
        float in = input * 0.018f + 1.0e-18f;
        hp += (in - hp) * 0.03f;
        in -= hp;
        const float delayed = pre.b[pre.i]; pre.b[pre.i] = in; pre.step();
        float out[2] = {0, 0};
        for (int ch = 0; ch < 2; ++ch) {
            for (auto& x : c[ch]) {
                const float y = x.b[x.i];
                x.lp = y * 0.55f + x.lp * 0.45f;
                x.b[x.i] = delayed + x.lp * 0.87f;
                out[ch] += y; x.step();
            }
            for (auto& x : a[ch]) {
                const float y = x.b[x.i];
                x.b[x.i] = out[ch] + y * 0.5f;
                out[ch] = y - out[ch]; x.step();
            }
        }
        wetL = out[0] * 1.35f;
        wetR = out[1] * 1.35f;
    }
};

// Tempo-synced ping-pong delay with darkening repeats
class PingPong {
    std::vector<float> b[2];
    size_t w = 0;
    float lp[2] = {0, 0}, hp[2] = {0, 0};
    double time = 0;
public:
    void prepare(double sr) {
        for (auto& x : b) x.assign((size_t) (sr * 2.0) + 4, 0.0f);
        w = 0; time = 0; lp[0] = lp[1] = hp[0] = hp[1] = 0;
    }
    void tick(float& l, float& r, float mix, float fb, double target) {
        const size_t n = b[0].size();
        target = std::min(target, (double) n - 3);
        if (time <= 0) time = target;
        time += (target - time) * 0.0002;
        double pos = (double) w - time;
        if (pos < 0) pos += (double) n;
        const size_t i = (size_t) pos;
        const float frac = (float) (pos - (double) i);
        float tap[2];
        for (int ch = 0; ch < 2; ++ch) {
            const float y = b[ch][i % n] * (1 - frac) + b[ch][(i + 1) % n] * frac;
            lp[ch] += (y - lp[ch]) * 0.35f;
            hp[ch] += (lp[ch] - hp[ch]) * 0.03f;
            tap[ch] = lp[ch] - hp[ch];
        }
        b[0][w] = (l + r) * 0.5f + tap[1] * fb + 1.0e-18f;
        b[1][w] = tap[0] * fb + 1.0e-18f;
        if (++w >= n) w = 0;
        l += tap[0] * mix;
        r += tap[1] * mix;
    }
};

} // namespace med
