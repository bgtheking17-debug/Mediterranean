// Synthesised darbuka and percussion with a rhythm sequencer. Included by Engine.h.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace sharq {

enum Hit { Doum, Tek, Ka, Kick, Clap, Hat, Riq, Crash, NumHits };

// One character per 16th note. Darbuka: D = doum, T = tek, K = ka (lowercase = soft).
// Other lines: x = hit, o = soft hit.
struct Rhythm { const char* name; const char* darbuka; const char* kick; const char* clap; const char* hat; const char* riq; };

constexpr int kNumRhythms = 9;
const Rhythm kRhythms[kNumRhythms] = {
    {"Maqsum",        "D.TkkkTkD.kkTkk.", "x.......x.......", "................", "..o...o...o...o.", "x.o.x.o.x.o.x.o."},
    {"Baladi",        "D.D.kkTkD.kkTkkk", "x.......x.......", "....x.......x...", "..o...o...o...o.", "o...o...o...o..."},
    {"Saidi",         "D.TkkkD.D.kkTkk.", "x.....x.x.......", "....x.......x...", "..o...o...o...o.", "x.o.x.o.x.o.x.o."},
    {"Malfuf",        "D..T..T.D..T..Tk", "x.......x.......", "......x.......x.", "o.o.o.o.o.o.o.o.", "..x...x...x...x."},
    {"Ayoub",         "D..kD.T.D..kD.Tk", "x...x...x...x...", "................", "..o...o...o...o.", "o.o.o.o.o.o.o.o."},
    {"Wahda",         "D..kk.T.k.kkT.k.", "x...............", "........x.......", "................", "o...o...o...o..."},
    {"Mizrahi Pop",   "D.kTkkD.k.TkD.Tk", "x...x...x...x...", "....x.......x...", "..x...x...x...x.", "ooooooooooooooo."},
    {"Balkan Cocek",  "D..T..T.D.kkT.Tk", "x..x..x.x..x..x.", "....x.......x...", "..x...x...x...x.", "o.o.o.o.o.o.o.o."},
    {"Karsilama 9/8", "D.kkT.kkD.kkT.T.T.", "x.......x.........", "....x.......x.....", "..o...o...o...o...", "x.o.x.o.x.o.x.o.o."},
};

// Transitions. Each is 16 steps; the 9/8 rhythm repeats the last two.
constexpr int kNumFills = 4;
const char* const kFills[kNumFills][2] = {   // darbuka, kick
    {"D.TkTkD.TkTkTTTT", "x.....x.....x.x."},
    {"TTkkTTkkD.D.TkTk", "x...x...x.x.x..."},
    {"D...TkTkTkTkD.D.", "x.......x...x.x."},
    {"DkkDkkD.tkTkTKTT", "x..x..x.....xxxx"},
};

class Drums {
public:
    // settings
    int rhythm = 0, autoFill = 4;   // autoFill: bars between fills, 0 = never
    bool play = false;
    float swing = 0.0f, bright = 0.5f;
    std::array<float, 4> level {{0.9f, 1.0f, 0.7f, 0.6f}};   // darbuka, kick, clap, percussion

    void prepare(double sampleRate) {
        sr = sampleRate;
        for (auto& v : voices) v.on = false;
        pos = 0; lastStep = -1; fillBar = crashBar = -1000000; fillPending = false;
    }
    void stopAll() { for (auto& v : voices) v.on = false; }
    void requestFill() { fillPending = true; }
    // Follow the DAW: quarter-note position at the start of a block
    void sync(double quarterNotes) { pos = quarterNotes * 4.0; }

    void hit(Hit type, float vel) {
        Voice* v = &voices[0];
        for (auto& c : voices) { if (!c.on) { v = &c; break; } if (c.t > v->t) v = &c; }
        *v = Voice();
        v->on = true; v->type = type; v->vel = vel;
        v->seed = (noise = noise * 1664525u + 1013904223u) | 1u;
    }

    void tick(float& l, float& r, double bpm) {
        if (play) {
            advance();
            pos += bpm / 60.0 * 4.0 / sr;
        } else { pos = 0; lastStep = -1; fillBar = crashBar = -1000000; fillPending = false; }

        for (auto& v : voices) {
            if (!v.on) continue;
            const float s = synth(v) * v.vel;
            static const int group[NumHits] = {0, 0, 0, 1, 2, 3, 3, 3};
            static const float pan[NumHits] = {0, 0.12f, -0.15f, 0, 0.05f, 0.35f, -0.35f, 0.1f};
            const float x = s * level[(size_t) group[v.type]];
            l += x * std::sqrt(0.5f * (1 - pan[v.type]));
            r += x * std::sqrt(0.5f * (1 + pan[v.type]));
        }
    }

private:
    struct Voice {
        bool on = false; Hit type = Doum; float vel = 1;
        double t = 0, ph1 = 0, ph2 = 0;
        float lp = 0, lp2 = 0;
        uint32_t seed = 1;
        float rnd() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (float) seed / 2147483648.0f - 1.0f; }
    };
    std::array<Voice, 40> voices;
    double sr = 44100, pos = 0;
    long lastStep = -1, fillBar = -1000000, crashBar = -1000000;
    bool fillPending = false;
    uint32_t noise = 99;

    void advance() {
        long step = (long) std::floor(pos + 1e-6);
        if ((step & 1) && pos - (double) step < swing * 0.33) --step;   // swing delays off-beats
        if (step == lastStep || step == lastStep - 1) return;
        lastStep = step;
        if (step < 0) return;
        const Rhythm& R = kRhythms[rhythm];
        const int len = (int) std::char_traits<char>::length(R.darbuka);
        const long bar = step / len;
        const int i = (int) (step % len);
        if (fillPending) { fillBar = bar; fillPending = false; }
        const bool filling = bar == fillBar || (autoFill > 0 && bar % autoFill == autoFill - 1);
        if (i == 0 && crashBar == bar) hit(Crash, 0.55f);
        if (filling) {
            crashBar = bar + 1;
            const int f = (int) ((bar / (autoFill > 0 ? autoFill : 1)) % kNumFills);
            const int j = i < 16 ? i : i - 2;
            drum(kFills[f][0][j], 0.75f + 0.25f * (float) i / (float) len);
            if (kFills[f][1][j] == 'x') hit(Kick, 0.9f);
        } else {
            drum(R.darbuka[i], 1.0f);
            other(R.kick[i], Kick); other(R.clap[i], Clap);
        }
        other(R.hat[i], Hat); other(R.riq[i], Riq);
    }
    void drum(char c, float scale) {
        if (c == 'D' || c == 'd') hit(Doum, (c == 'D' ? 1.0f : 0.5f) * scale);
        if (c == 'T' || c == 't') hit(Tek,  (c == 'T' ? 0.9f : 0.45f) * scale);
        if (c == 'K' || c == 'k') hit(Ka,   (c == 'K' ? 0.75f : 0.4f) * scale);
    }
    void other(char c, Hit h) { if (c == 'x') hit(h, 0.9f); else if (c == 'o') hit(h, 0.45f); }

    float sine(double& ph, double f) { ph += f / sr; ph -= std::floor(ph); return (float) std::sin(6.283185307179586 * ph); }
    float highpass(float& state, float x, double f) { state += (x - state) * (float) (1 - std::exp(-6.283185307179586 * f / sr)); return x - state; }
    float lowpass(float& state, float x, double f)  { state += (x - state) * (float) (1 - std::exp(-6.283185307179586 * f / sr)); return state; }

    float synth(Voice& v) {
        const double t = v.t;
        v.t += 1.0 / sr;
        auto e = [t](double tau) { return (float) std::exp(-t / tau); };
        const float attack = (float) std::min(1.0, t / 0.0006);
        const double tone = 0.85 + 0.3 * bright;
        float s = 0; double length = 0.5;
        switch (v.type) {
            case Doum:  s = sine(v.ph1, 82 + 75 * std::exp(-t / 0.018)) * e(0.14) * 0.85f + sine(v.ph2, 168) * e(0.05) * 0.2f
                          + lowpass(v.lp, v.rnd(), 1800) * e(0.006) * 0.5f; length = 0.8; break;
            case Tek:   s = sine(v.ph1, 1120 * tone) * e(0.045) * 0.28f + sine(v.ph2, 2710 * tone) * e(0.028) * 0.18f
                          + highpass(v.lp, v.rnd(), 3200) * e(0.022) * 0.42f; break;
            case Ka:    s = sine(v.ph1, 880 * tone) * e(0.025) * 0.22f + sine(v.ph2, 2230 * tone) * e(0.018) * 0.14f
                          + highpass(v.lp, v.rnd(), 2600) * e(0.015) * 0.34f; length = 0.25; break;
            case Kick:  s = sine(v.ph1, 49 + 120 * std::exp(-t / 0.028)) * e(0.16) * 0.95f; length = 0.9; break;
            case Clap: { const float env = t < 0.027 ? (float) std::exp(-std::fmod(t, 0.009) / 0.003) : (float) std::exp(-(t - 0.027) / 0.07);
                         s = lowpass(v.lp2, highpass(v.lp, v.rnd(), 900), 3500 * tone) * env * 0.9f; break; }
            case Hat:   s = highpass(v.lp2, highpass(v.lp, v.rnd(), 7000), 7000) * e(0.025) * 0.5f; length = 0.2; break;
            case Riq:   s = (highpass(v.lp, v.rnd(), 5500) * 0.34f + (sine(v.ph1, 6300) + sine(v.ph2, 8150)) * 0.045f) * e(0.06); break;
            case Crash: s = highpass(v.lp, v.rnd(), 3800) * e(0.5) * 0.32f; length = 2.2; break;
            default: break;
        }
        if (t > length) v.on = false;
        return s * attack;
    }
};

} // namespace sharq
