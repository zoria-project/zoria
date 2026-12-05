// sounds.hpp — ReviSH's interface sounds (services/Sounds.qml), synthesised from nothing: no sample of anyone's. The
// user's pick (PRESETS D37): "A, the terminal keyboard", slower and heavier — a key is a low, dry clack with a thock as it
// bottoms out, not a tick. 48 kHz, 16-bit, mono WAV.
#pragma once
#include <cmath>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace sounds {

static const int RATE = 48000;
using Buf = std::vector<double>;

// a two-pole band-pass (RBJ cookbook), run over a buffer
inline Buf bandpass(const Buf& in, double centre, double q) {
    double w = 2 * M_PI * centre / RATE, alpha = std::sin(w) / (2 * q), a0 = 1 + alpha;
    double b0 = alpha / a0, b2 = -alpha / a0, a1 = -2 * std::cos(w) / a0, a2 = (1 - alpha) / a0;
    Buf out(in.size());
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (size_t i = 0; i < in.size(); i++) {
        double y = b0 * in[i] + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1, x1 = in[i], y2 = y1, y1 = y;
        out[i] = y;
    }
    return out;
}

struct Voice {
    std::mt19937 rng;
    explicit Voice(uint32_t seed) : rng(seed) {}
    double noise() { return double(rng()) / 2147483648.0 - 1.0; }   // [-1, 1), the same on every build

    // filtered noise with a fast attack and an exponential fall (tau in seconds)
    Buf click(double seconds, double centre, double q, double tau, double attack = 0.0008) {
        Buf b(size_t(seconds * RATE));
        for (auto& x : b) x = noise();
        b = bandpass(b, centre, q);
        double sum = 0;                                             // a narrow band of noise is quiet: bring it to a level
        for (double x : b) sum += x * x;                            // the gains below can be read against (RMS 0.35)
        double rms = std::sqrt(sum / std::max<size_t>(1, b.size()));
        for (auto& x : b) x *= rms > 0 ? 0.35 / rms : 0;
        for (size_t i = 0; i < b.size(); i++) {
            double t = double(i) / RATE;
            b[i] *= std::min(1.0, t / attack) * std::exp(-t / tau);
        }
        return b;
    }
    // the case's thock: a sine that drops in pitch as it dies away
    Buf body(double seconds, double hz, double drop, double tau) {
        Buf b(size_t(seconds * RATE));
        double phase = 0;
        for (size_t i = 0; i < b.size(); i++) {
            double t = double(i) / RATE;
            phase += 2 * M_PI * hz * (1 - drop * (1 - std::exp(-t / 0.03))) / RATE;
            b[i] = std::sin(phase) * std::min(1.0, t / 0.0015) * std::exp(-t / tau);
        }
        return b;
    }
};

inline void mix(Buf& into, const Buf& b, double at, double gain) {
    size_t off = size_t(at * RATE);
    if (into.size() < off + b.size()) into.resize(off + b.size(), 0.0);
    for (size_t i = 0; i < b.size(); i++) into[off + i] += b[i] * gain;
}
inline Buf normalised(Buf b, double peak) {
    double m = 1e-9;
    for (double x : b) m = std::max(m, std::fabs(x));
    for (double& x : b) x *= peak / m;
    size_t fade = std::min<size_t>(b.size(), RATE / 200);           // 5 ms to silence: no click at the end
    for (size_t i = 0; i < fade; i++) b[b.size() - 1 - i] *= double(i) / fade;
    return b;
}

// one key: the clack, the thock under it, and the small second tick of the switch bottoming out
inline Buf key(uint32_t seed, double clackHz, double bodyHz, double weight, double peak) {
    Voice v(seed);
    Buf out;
    mix(out, v.click(0.14, clackHz, 1.3, 0.024), 0, 1.0);
    mix(out, v.body(0.14, bodyHz, 0.32, 0.028), 0.002, weight);
    mix(out, v.click(0.04, clackHz * 1.7, 2.2, 0.006), 0.016, 0.32);
    return normalised(out, peak);
}

inline std::vector<std::pair<std::string, Buf>> all() {
    std::vector<std::pair<std::string, Buf>> s;
    for (int i = 0; i < 4; i++) s.push_back({"key" + std::to_string(i + 1), key(11 + i, 1450 + i * 85, 150 - i * 7, 0.7, 0.55)});
    s.push_back({"space", key(21, 1150, 112, 1.0, 0.62)});
    s.push_back({"enter", [] {                                     // the heaviest key: two stages, a long thock
        Voice v(31);
        Buf out;
        mix(out, v.click(0.16, 1250, 1.2, 0.03), 0, 1.0);
        mix(out, v.body(0.2, 96, 0.35, 0.045), 0.002, 1.2);
        mix(out, v.click(0.05, 2300, 2.0, 0.008), 0.024, 0.4);
        return normalised(out, 0.7);
    }()});
    s.push_back({"back", key(41, 1900, 172, 0.4, 0.45)});
    s.push_back({"open", [] {                                      // a tick, then the clack lands
        Buf out;
        mix(out, Voice(51).click(0.03, 2700, 2.5, 0.006), 0, 0.5);
        mix(out, key(52, 1350, 130, 0.9, 1.0), 0.045, 1.0);
        return normalised(out, 0.5);
    }()});
    s.push_back({"close", [] {                                     // the clack, then a tick as it lets go
        Buf out;
        mix(out, key(61, 1250, 120, 0.9, 1.0), 0, 1.0);
        mix(out, Voice(62).click(0.03, 2500, 2.5, 0.006), 0.07, 0.45);
        return normalised(out, 0.45);
    }()});
    s.push_back({"notify", [] {                                    // two keys, the second a little higher
        Buf out;
        mix(out, key(71, 1400, 140, 0.8, 1.0), 0, 1.0);
        mix(out, key(72, 1750, 165, 0.7, 1.0), 0.13, 0.85);
        return normalised(out, 0.55);
    }()});
    s.push_back({"alert", [] {                                     // three heavy, low clacks
        Buf out;
        for (int i = 0; i < 3; i++) mix(out, key(81 + i, 1050, 92, 1.2, 1.0), i * 0.16, 1.0);
        return normalised(out, 0.75);
    }()});
    s.push_back({"workspace", [] {                                 // a carriage sliding over, then it stops
        Voice v(91);
        Buf slide(size_t(0.11 * RATE));
        for (size_t i = 0; i < slide.size(); i++) {
            double t = double(i) / RATE;
            slide[i] = v.noise() * std::sin(M_PI * t / 0.11) * 0.6;
        }
        slide = bandpass(slide, 1700, 0.9);
        Buf out;
        mix(out, slide, 0, 1.0);
        mix(out, key(92, 1500, 140, 0.6, 1.0), 0.1, 0.7);
        return normalised(out, 0.4);
    }()});
    s.push_back({"shutter", [] {                                   // a latch, then the mechanism falls
        Buf out;
        mix(out, Voice(101).click(0.03, 3200, 2.5, 0.005), 0, 0.6);
        mix(out, key(102, 1200, 105, 1.0, 1.0), 0.06, 1.0);
        return normalised(out, 0.55);
    }()});
    s.push_back({"toggle-on", key(111, 2050, 185, 0.6, 0.45)});
    s.push_back({"toggle-off", key(112, 1300, 118, 0.8, 0.45)});
    return s;
}

inline std::string wav(const Buf& b) {
    auto put32 = [](std::string& s, uint32_t v) { for (int i = 0; i < 4; i++) s += char((v >> (8 * i)) & 0xff); };
    auto put16 = [](std::string& s, uint16_t v) { s += char(v & 0xff); s += char(v >> 8); };
    std::string out = "RIFF";
    put32(out, uint32_t(36 + b.size() * 2));
    out += "WAVEfmt ";
    put32(out, 16), put16(out, 1), put16(out, 1), put32(out, RATE), put32(out, RATE * 2), put16(out, 2), put16(out, 16);
    out += "data";
    put32(out, uint32_t(b.size() * 2));
    for (double x : b) put16(out, uint16_t(int16_t(std::lround(std::max(-1.0, std::min(1.0, x)) * 32767))));
    return out;
}

// a listening sample: someone typing a line in the launcher, then the other sounds, a second apart
inline Buf demo() {
    auto s = all();
    auto get = [&](const std::string& n) { for (auto& [k, b] : s) if (k == n) return b; return Buf(); };
    Buf out;
    double t = 0.3;
    mix(out, get("open"), t, 1), t += 0.5;
    const std::string line = "uname -a";
    std::mt19937 rng(7);
    for (size_t i = 0; i < line.size(); i++) {
        mix(out, line[i] == ' ' ? get("space") : get("key" + std::to_string(1 + rng() % 4)), t, 1);
        t += 0.13 + (rng() % 80) / 1000.0;
    }
    mix(out, get("back"), t, 1), t += 0.18;
    mix(out, get("key2"), t, 1), t += 0.3;
    mix(out, get("enter"), t, 1), t += 1.0;
    for (const char* n : {"close", "toggle-on", "toggle-off", "notify", "workspace", "shutter", "alert"}) mix(out, get(n), t, 1), t += 1.0;
    return out;
}

}  // namespace sounds
