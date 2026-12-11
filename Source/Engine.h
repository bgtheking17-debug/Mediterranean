// Mediterranean: synth engine. Plain C++17, no dependencies.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include "Drums.h"
#include "Effects.h"
#include "Sounds.h"

namespace med {

using Drums = sharq::Drums;
constexpr int kTable = 2048, kLevels = 9, kBlock = 32;
const int kHarmonicsPerLevel[kLevels] = {40, 28, 20, 14, 10, 7, 4, 2, 1};

struct Rng {
    uint32_t s = 0x12345678u;
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) s / 2147483648.0f - 1.0f; }
};

// Musical context shared by the lead and bass instruments
struct Context {
    std::array<bool, 12> quarter {};  // true = pitch class plays 50 cents lower
    bool terca = false, silsul = false, roll = false;
    int key = 2, scale = 2;           // scale: 0 major, 1 minor, 2 hijaz
    float bpm = 100.0f, bend = 0, modWheel = 0;

    bool inScale(int note) const {
        static const int masks[3] = {0xAB5, 0x5AD, 0x5B3};
        return (masks[scale] >> ((note - key + 120) % 12)) & 1;
    }
    int stepUp(int note, int steps) const {
        while (steps > 0) { ++note; if (inScale(note)) --steps; }
        return note;
    }
    int snap(int note) const { return inScale(note) ? note : inScale(note - 1) ? note - 1 : note + 1; }
    double tuned(int note) const { return note - (quarter[(size_t) (note % 12)] ? 0.5 : 0.0); }
};

// One instrument: up to 8 voices reading band-limited sine-sum tables
class Instrument {
public:
    std::array<float, NumKnobs> k {};
    bool legato = true;

    void prepare(double sampleRate, uint32_t seed) {
        sr = sampleRate;
        rng.s = seed;
        for (auto& v : voices) {
            v = Voice();
            for (auto& o : v.osc) { o.phase = std::abs(rng.next()); o.vibPhase = std::abs(rng.next()); }
        }
        numHeld = 0; counter = 0; control = 0; builtSound = -1; builtHarm = -1; pedal = false;
        sound = -1;
        setSound(0);
    }

    void setSound(int s) {
        if (s == sound) return;
        sound = s;
        for (auto& v : voices) v.active = false;
        numHeld = 0;
        const Sound& d = kSounds[s];
        for (int i = 0; i < NumKnobs; ++i) k[(size_t) i] = d.k[i];
        legato = d.legato;
    }

    void noteOn(int note, float velocity, const Context& c) {
        release(note);
        if (numHeld < (int) held.size()) held[(size_t) numHeld++] = note;
        if (legato) {
            Voice& v = voices[0];
            for (size_t i = 1; i < voices.size(); ++i) voices[i].gate = voices[i].sustained = false;
            const bool joined = v.active && (v.gate || v.sustained);
            if (!joined) start(v, note, velocity);
            else {
                v.note = note; v.gate = true; v.sustained = false;
                if (kSounds[sound].kind == Pluck) v.pluckT = 0;
            }
            aim(v, c);
            return;
        }
        Voice* best = nullptr;
        for (auto& v : voices) if (v.active && v.note == note) { best = &v; break; }
        if (!best) for (auto& v : voices) if (!v.active) { best = &v; break; }
        if (!best) { best = &voices[0]; for (auto& v : voices) if (v.order < best->order) best = &v; }
        start(*best, note, velocity);
        aim(*best, c);
    }

    void noteOff(int note) {
        release(note);
        for (auto& v : voices) {
            if (!v.active || v.note != note || !v.gate) continue;
            if (legato && numHeld > 0) { v.note = held[(size_t) (numHeld - 1)]; continue; }
            v.gate = false;
            v.sustained = pedal;
        }
    }

    void setPedal(bool down) { pedal = down; if (!down) for (auto& v : voices) v.sustained = false; }
    void allOff() { numHeld = 0; pedal = false; for (auto& v : voices) v.gate = v.sustained = false; }

    // Adds into left/right
    void render(float* left, float* right, int n, const Context& c) {
        if (sound == kDrumSound) return;
        for (int pos = 0; pos < n;) {
            if (control == 0) {
                updateTables();
                for (auto& v : voices) if (v.active) update(v, c);
                control = kBlock;
            }
            const int len = std::min(control, n - pos);
            for (auto& v : voices) {
                if (!v.active) continue;
                if (v.fresh) { updateTables(); update(v, c); }
                for (int i = pos; i < pos + len; ++i) {
                    float l = 0, r = 0;
                    for (int j = 0; j < v.count; ++j) {
                        Osc& o = v.osc[(size_t) j];
                        o.phase += o.inc;
                        if (o.phase >= kTable) o.phase -= kTable;
                        const int idx = (int) o.phase;
                        const float frac = o.phase - (float) idx;
                        const float s = o.table[idx] + frac * (o.table[idx + 1] - o.table[idx]);
                        l += s * o.gainL;
                        r += s * o.gainR;
                    }
                    if (v.breath > 0) {
                        v.noiseLp += (rng.next() - v.noiseLp) * 0.3f;
                        l += v.noiseLp * v.breath;
                        r += v.noiseLp * v.breath;
                    }
                    v.amp += v.ampStep;
                    v.lpL += v.lpCoef * (l - v.lpL);
                    v.lpR += v.lpCoef * (r - v.lpR);
                    left[i]  += v.lpL * v.amp;
                    right[i] += v.lpR * v.amp;
                }
            }
            pos += len;
            control -= len;
        }
    }

    // Body resonances of the current instrument, applied to its own bus
    void filter(float* left, float* right, int n) {
        for (int i = 0; i < n; ++i) {
            for (auto& f : body[0]) left[i] = f.process(left[i]);
            for (auto& f : body[1]) right[i] = f.process(right[i]);
        }
        for (auto& chain : body) for (auto& f : chain) f.flush();   // avoid slow denormals in silence
    }

private:
    struct Osc {
        float phase = 0, inc = 0, vibPhase = 0, drift = 0, gainL = 0, gainR = 0;
        const float* table = nullptr;
    };
    struct Voice {
        bool active = false, gate = false, sustained = false, fresh = false;
        int note = 60, count = 0;
        float vel = 0.8f, env = 0, amp = 0, ampStep = 0, scoop = 0, breath = 0, noiseLp = 0;
        float lpL = 0, lpR = 0, lpCoef = 1;
        double pitch = 60, third = 64, age = 0, pluckT = 0;
        uint64_t order = 0;
        std::array<Osc, 12> osc;
    };

    double sr = 44100;
    int sound = -1, builtSound = -1, numHeld = 0, control = 0;
    float builtHarm = -1;
    bool pedal = false;
    uint64_t counter = 0;
    Rng rng;
    std::array<int, 32> held {};
    std::array<Voice, 8> voices;
    std::array<std::array<float, kTable + 1>, kLevels> tables {};
    std::array<std::array<Biquad, 3>, 2> body;

    void release(int note) {
        int w = 0;
        for (int i = 0; i < numHeld; ++i) if (held[(size_t) i] != note) held[(size_t) w++] = held[(size_t) i];
        numHeld = w;
    }

    void start(Voice& v, int note, float velocity) {
        const bool silent = !v.active;
        if (silent) { v.env = v.amp = v.lpL = v.lpR = 0; }
        v.active = v.gate = v.fresh = true;
        v.sustained = false;
        v.note = note;
        v.vel = velocity;
        v.pitch = -1;                       // aim() jumps straight to the note
        v.scoop = kSounds[sound].scoop * 0.5f;
        v.age = v.pluckT = 0;
        v.order = ++counter;
        if (silent && kSounds[sound].kind == BassKind) for (auto& o : v.osc) o.phase = 0;
    }

    void aim(Voice& v, const Context& c) {
        if (v.pitch < 0) { v.pitch = c.tuned(v.note); v.third = c.tuned(c.stepUp(v.note, 2)); }
    }

    void updateTables() {
        const float harm = k[Harmonics];
        if (builtSound == sound && std::abs(harm - builtHarm) < 0.004f) return;
        const bool changedSound = builtSound != sound;
        builtSound = sound; builtHarm = harm;
        const Sound& d = kSounds[sound];

        static const std::array<float, kTable> sine = [] {
            std::array<float, kTable> t {};
            for (int i = 0; i < kTable; ++i) t[(size_t) i] = (float) std::sin(2 * kPi * i / kTable);
            return t;
        }();
        float amp[40], power = 0;
        for (int h = 0; h < 40; ++h) {
            const float n = (float) (h + 1);
            float a = 1.0f;
            if (h > 0) {
                a = harm * std::pow(n, -1.15f) * std::exp(-(n - 2) * ((1.0f - harm) * 0.3f + d.roll));
                a *= (h % 2 == 0) ? d.odd : d.even;
                if (d.kind == Pluck) a *= 0.35f + std::abs((float) std::sin(kPi * n * 0.17));  // pick position
            }
            amp[h] = a;
            power += a * a;
        }
        const float norm = 1.0f / std::sqrt(power);
        std::array<float, kTable> sum {};
        int h = 0;
        for (int level = kLevels - 1; level >= 0; --level) {
            for (; h < kHarmonicsPerLevel[level]; ++h)
                for (int i = 0; i < kTable; ++i) sum[(size_t) i] += amp[h] * norm * sine[(size_t) ((i * (h + 1)) & (kTable - 1))];
            for (int i = 0; i < kTable; ++i) tables[(size_t) level][(size_t) i] = sum[(size_t) i];
            tables[(size_t) level][kTable] = sum[0];
        }
        if (changedSound)
            for (auto& chain : body) {
                chain[0].highpass(sr, d.highpass, 0.7);
                chain[1].peak(sr, d.f1, 2.5, d.db1);
                chain[2].peak(sr, d.f2, 1.8, d.db2);
            }
    }

    // Everything that does not need to run on every sample
    void update(Voice& v, const Context& c) {
        const Sound& d = kSounds[sound];
        const double dt = kBlock / sr;
        v.fresh = false;
        const bool on = v.gate || v.sustained;
        const float ms = on ? k[Attack] : k[Release];
        v.env += ((on ? 1.0f : 0.0f) - v.env) * (float) (1.0 - std::exp(-dt / (std::max(1.0f, ms) * 0.001 / 3.0)));
        if (!on && v.env < 0.0005f) { v.active = false; return; }

        const double glide = k[Glide] <= 0 ? 1.0 : 1.0 - std::exp(-dt / (k[Glide] * 0.001 / 3.0));
        v.pitch += (c.tuned(v.note) - v.pitch) * glide;
        v.third += (c.tuned(c.stepUp(v.note, 2)) - v.third) * glide;
        v.age += dt;
        v.pluckT += dt;
        v.scoop *= (float) std::exp(-14.0 * dt);
        if (c.roll && d.kind == Pluck && v.gate && v.pluckT >= 60.0 / std::max(40.0f, c.bpm) / 8.0) v.pluckT = 0;

        // silsul: a quick turn to the next note of the scale and back
        double ornament = 0;
        if (c.silsul && v.age > 0.05 && v.age < 0.11) ornament = c.tuned(c.stepUp(v.note, 1)) - c.tuned(v.note);

        const float vibIn = (float) std::min(1.0, std::max(0.0, (v.age - 0.25) / 0.4));
        const float vibDepth = k[VibDepth] * vibIn + c.modWheel * 35.0f;

        float level = v.env * (0.35f + 0.65f * v.vel) * 0.17f * d.gain;
        if (d.kind == Pluck) level *= (float) std::exp(-v.pluckT / d.decay);
        if (d.kind == BassKind) level *= (float) (0.7 + 0.5 * std::exp(-v.age / d.decay));
        v.ampStep = (level - v.amp) / (float) kBlock;

        double cutoff = 900.0 + 11000.0 * k[Bright] * k[Bright] * (0.6 + 0.4 * v.vel) * 1.6;
        if (d.kind == Pluck) cutoff = 500.0 + cutoff * std::exp(-v.pluckT / 0.28);
        if (d.kind == BassKind) cutoff = 150.0 + 2600.0 * k[Bright] * (0.6 + 0.4 * v.vel);
        v.lpCoef = (float) (1.0 - std::exp(-2 * kPi * std::min(cutoff, sr * 0.45) / sr));
        v.breath = k[Noise] * 0.12f;

        const float levels[3] = {k[Low], k[Mid], k[High]};
        const int unison = d.unison;
        int count = 0;
        auto add = [&](double pitch, double cents, float gain, float pan) {
            Osc& o = v.osc[(size_t) count];
            o.drift += (rng.next() * 3.0f - o.drift) * (float) (dt * 3.0);
            o.vibPhase += (float) (k[VibRate] * (1.0 + 0.03 * (count % 4)) * dt);
            o.vibPhase -= std::floor(o.vibPhase);
            const double total = cents + o.drift + vibDepth * std::sin(2 * kPi * o.vibPhase);
            const double f = 440.0 * std::exp2((pitch - 69 + total / 100.0) / 12.0);
            o.inc = (float) (std::min(f, sr * 0.45) * kTable / sr);
            const double top = std::min(11000.0, sr * 0.45);
            int lv = 0;
            while (lv < kLevels - 1 && kHarmonicsPerLevel[lv] * f > top) ++lv;
            o.table = tables[(size_t) lv].data();
            o.gainL = gain * std::sqrt(0.5f * (1 - pan));
            o.gainR = gain * std::sqrt(0.5f * (1 + pan));
            ++count;
        };
        const double base = v.pitch + c.bend + ornament - v.scoop;
        for (int oct = 0; oct < 3; ++oct) {
            if (levels[oct] <= 0.001f) continue;
            for (int u = 0; u < unison; ++u) {
                const float side = unison == 1 ? (float) (oct - 1) * 0.3f : (u == 0 ? -1.0f : 1.0f) * (0.35f + 0.1f * (float) oct);
                const double cents = unison == 1 ? 0.0 : (u == 0 ? -d.detune : d.detune) * 0.5;
                add(base + (oct - 1) * 12.0, cents, levels[oct] / std::sqrt((float) unison), side * k[Spread]);
            }
        }
        if (c.terca && d.kind != BassKind) add(v.third + c.bend - v.scoop, 3.0, 0.55f, 0.3f * k[Spread]);
        v.count = count;
    }
};

// The whole plugin: lead instrument, split bass, drums and effects
class Engine {
public:
    Context ctx;
    Instrument lead, bass;
    Drums drums;
    bool split = false, lock = false;
    int splitNote = 60, delayDiv = 1;
    float bassLevel = 0.8f;

    void prepare(double sampleRate) {
        sr = sampleRate;
        lead.prepare(sr, 12345u);
        bass.prepare(sr, 777u);
        bass.setSound(kBassSound);
        drums.prepare(sr);
        reverb.prepare(sr);
        delay.prepare(sr);
        sounding.fill(-1);
        current = 0; quiet = 0; asleep = false; expression = 1;
    }

    void setSound(int s) {
        if (s == current) return;
        current = s;
        sounding.fill(-1);
        lead.setSound(s);
    }
    int sound() const { return current; }

    void noteOn(int note, float velocity) {
        if (note < 0 || note > 127) return;
        if (current == kDrumSound) {   // C doum, C# crash, D tek, Eb fill, E ka, F kick, G clap, A hat, B riq
            using namespace sharq;
            static const int map[12] = {Doum, Crash, Tek, -1, Ka, Kick, -1, Clap, -1, Hat, -1, Riq};
            if (note % 12 == 3) drums.requestFill();
            else if (map[note % 12] >= 0) drums.hit((Hit) map[note % 12], velocity);
            return;
        }
        noteOff(note);
        const bool toBass = split && note < splitNote;
        int played = lock ? ctx.snap(note) : note;
        played = std::max(0, std::min(127, played));
        sounding[(size_t) note] = played + (toBass ? 1000 : 0);
        (toBass ? bass : lead).noteOn(played, velocity, ctx);
    }

    void noteOff(int note) {
        if (note < 0 || note > 127) return;
        const int s = sounding[(size_t) note];
        if (s < 0) return;
        sounding[(size_t) note] = -1;
        // another key may still be holding the same (locked) note
        for (int other : sounding) if (other == s) return;
        (s >= 1000 ? bass : lead).noteOff(s % 1000);
    }

    void setPedal(bool down) { lead.setPedal(down); }
    void setExpression(float x) { expression = x; }
    void allOff() { sounding.fill(-1); lead.allOff(); bass.allOff(); }

    void render(float* left, float* right, int numSamples) {
        for (int pos = 0; pos < numSamples; pos += 256)
            chunk(left + pos, right + pos, std::min(256, numSamples - pos));
    }

private:
    double sr = 44100;
    int current = 0, quiet = 0;
    bool asleep = false;
    float expression = 1;
    Reverb reverb;
    PingPong delay;
    std::array<int, 128> sounding {};

    void chunk(float* left, float* right, int n) {
        std::array<float, 256> l {}, r {}, bl {}, br {}, dl {}, dr {};
        lead.render(l.data(), r.data(), n, ctx);
        lead.filter(l.data(), r.data(), n);
        bass.render(bl.data(), br.data(), n, ctx);
        bass.filter(bl.data(), br.data(), n);
        drums.bright = lead.k[Bright];
        const double bpm = std::max(40.0f, ctx.bpm);
        for (int i = 0; i < n; ++i) drums.tick(dl[(size_t) i], dr[(size_t) i], bpm);

        const bool bassSound = kSounds[current].kind == BassKind;
        float input = 0;
        for (int i = 0; i < n; ++i) {
            const size_t j = (size_t) i;
            input = std::max(input, std::abs(l[j]) + std::abs(r[j]) + std::abs(dl[j]) + std::abs(bl[j]));
        }
        // sleep when there is nothing to play and the tails have died away
        if (input > 1.0e-5f) { asleep = false; quiet = 0; }
        if (asleep) { std::fill(left, left + n, 0.0f); std::fill(right, right + n, 0.0f); return; }

        const double beats = delayDiv == 0 ? 0.5 : delayDiv == 1 ? 0.75 : 1.0;
        const double delayTime = sr * beats * 60.0 / bpm;
        const float rev = lead.k[ReverbMix], dly = lead.k[DelayMix];
        const float fb = std::min(0.75f, lead.k[Feedback]);
        const float master = lead.k[Master] * expression;
        float output = 0;
        for (int i = 0; i < n; ++i) {
            const size_t j = (size_t) i;
            float x = l[j], y = r[j], wetL = 0, wetR = 0;
            if (bassSound) { x = std::tanh(x * 2.0f) * 0.6f; y = std::tanh(y * 2.0f) * 0.6f; }
            delay.tick(x, y, dly, fb, delayTime);
            reverb.tick(x + y + (dl[j] + dr[j]) * 0.6f, wetL, wetR);
            const float lowL = std::tanh(bl[j] * 2.0f) * 0.55f * bassLevel, lowR = std::tanh(br[j] * 2.0f) * 0.55f * bassLevel;
            left[i]  = std::tanh((x * (1 - 0.3f * rev) + wetL * rev + dl[j] + lowL) * master);
            right[i] = std::tanh((y * (1 - 0.3f * rev) + wetR * rev + dr[j] + lowR) * master);
            output = std::max(output, std::abs(left[i]) + std::abs(right[i]));
        }
        quiet = (output < 2.0e-5f && input <= 1.0e-5f) ? quiet + n : 0;
        if (quiet > (int) (sr * 3.0)) asleep = true;
    }
};

} // namespace med
