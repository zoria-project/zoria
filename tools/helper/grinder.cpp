// grinder.cpp — revish-helper grinder …: GRINDER, the scriptable drum machine (scripts/grinder.py's successor, PRESETS
// D32 phase two). This part reads the .gr language and answers the panel; the synth follows.
//
//   revish-helper grinder grid FILE     everything resolved, as JSON (the GRINDER panel reads it)
//   revish-helper grinder show FILE     the patterns, as text
//   revish-helper grinder demo          a starter song (assets/grinder/demo.gr)
//
// `rand(d)` patterns draw from the generator numpy's default_rng(seed) gives (SeedSequence, PCG64), so a song's
// random hits are the ones its Python forerunner drew.
#include "grinder.hpp"
#include "py.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <filesystem>
#include <chrono>
#include <csignal>
#include <memory>
#include <mutex>
#include <thread>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace helper;
namespace fs = std::filesystem;

namespace grinder {

static const int SR = 44100;
static const char* KINDS[] = {"kick", "snare", "hat", "clap", "bass", "tone", "pad", "noise", "sample"};

// --------------------------------------------------------------------------- numpy's default_rng: SeedSequence + PCG64
struct Pcg64 {
    unsigned __int128 state = 0, inc = 0;
    static unsigned __int128 mult() { return ((unsigned __int128)2549297995355413924ULL << 64) | 4865540595714422341ULL; }
    void step() { state = state * mult() + inc; }
    uint64_t next() {
        step();
        uint64_t hi = uint64_t(state >> 64), lo = uint64_t(state);
        unsigned rot = unsigned(state >> 122);
        uint64_t x = hi ^ lo;
        return (x >> rot) | (x << ((64 - rot) & 63));
    }
    double random() { return double(next() >> 11) * (1.0 / 9007199254740992.0); }

    explicit Pcg64(uint64_t seed) : Pcg64(std::vector<uint32_t>{uint32_t(seed), uint32_t(seed >> 32)}) {}
    explicit Pcg64(std::vector<uint32_t> entropy) {
        const uint32_t INIT_A = 0x43b0d7e5, MULT_A = 0x931e8875, INIT_B = 0x8b51f9dd, MULT_B = 0x58f38ded;
        const uint32_t MIX_MULT_L = 0xca01f9dd, MIX_MULT_R = 0x4973f715;
        while (entropy.size() > 1 && entropy.back() == 0) entropy.pop_back();       // the words of the number, low first
        if (entropy.empty()) entropy.push_back(0);
        uint32_t hc = INIT_A;
        auto hashmix = [&](uint32_t v) { v ^= hc; hc *= MULT_A; v *= hc; v ^= v >> 16; return v; };
        auto mix = [&](uint32_t x, uint32_t y) { uint32_t r = MIX_MULT_L * x - MIX_MULT_R * y; r ^= r >> 16; return r; };
        uint32_t pool[4];
        for (int i = 0; i < 4; i++) pool[i] = hashmix(i < (int)entropy.size() ? entropy[size_t(i)] : 0);
        for (int s = 0; s < 4; s++)
            for (int d = 0; d < 4; d++)
                if (s != d) pool[d] = mix(pool[d], hashmix(pool[s]));
        for (size_t s = 4; s < entropy.size(); s++)
            for (int d = 0; d < 4; d++) pool[d] = mix(pool[d], hashmix(entropy[s]));
        uint32_t words[8];
        uint32_t hb = INIT_B;
        for (int i = 0; i < 8; i++) {
            uint32_t v = pool[i % 4];
            v ^= hb; hb *= MULT_B; v *= hb; v ^= v >> 16;
            words[i] = v;
        }
        uint64_t s64[4];
        for (int i = 0; i < 4; i++) s64[i] = uint64_t(words[2 * i]) | (uint64_t(words[2 * i + 1]) << 32);
        unsigned __int128 initstate = ((unsigned __int128)s64[0] << 64) | s64[1], initseq = ((unsigned __int128)s64[2] << 64) | s64[3];
        state = 0;
        inc = (initseq << 1) | 1;
        step();
        state += initstate;
        step();
    }
};

// numpy Generator's methods on that stream: next_uint32 (half a 64-bit draw, the other half kept), standard_normal
// (the 256-step ziggurat), integers (Lemire's bounded draw), shuffle (random_interval), uniform
struct Rng {
    Pcg64 bits;
    bool hasHalf = false;
    uint32_t half = 0;
    explicit Rng(std::vector<uint32_t> seed) : bits(std::move(seed)) {}
    uint64_t next64() { return bits.next(); }
    uint32_t next32() {
        if (hasHalf) { hasHalf = false; return half; }
        uint64_t v = bits.next();
        hasHalf = true;
        half = uint32_t(v >> 32);
        return uint32_t(v & 0xffffffffu);
    }
    double random() { return double(next64() >> 11) * (1.0 / 9007199254740992.0); }
    double uniform(double lo, double hi) { return lo + (hi - lo) * random(); }

    struct Zig { uint64_t ki[256]; double wi[256], fi[256]; double r, invR; };
    static const Zig& zig() {
        static Zig z = [] {                                  // worked out in extended precision, as numpy's own tables were
            Zig t;
            const long double m = 4503599627370496.0L;            // 2^52
            long double dn = 3.6541528853610087963519472518L, tn = dn, vn = 0.00492867323399L;
            long double q = vn / expl(-0.5L * dn * dn);
            t.ki[0] = uint64_t((dn / q) * m);
            t.ki[1] = 0;
            t.wi[0] = double(q / m);
            t.wi[255] = double(dn / m);
            t.fi[0] = 1.0;
            t.fi[255] = double(expl(-0.5L * dn * dn));
            for (int i = 254; i >= 1; i--) {
                dn = sqrtl(-2.0L * logl(vn / dn + expl(-0.5L * dn * dn)));
                t.ki[i + 1] = uint64_t((dn / tn) * m);
                tn = dn;
                t.fi[i] = double(expl(-0.5L * dn * dn));
                t.wi[i] = double(dn / m);
            }
            t.r = 3.6541528853610087963519472518;
            t.invR = 1.0 / t.r;
            return t;
        }();
        return z;
    }
    double normal() {
        const Zig& z = zig();
        for (;;) {
            uint64_t r = next64();
            int idx = int(r & 0xff);
            r >>= 8;
            int sign = int(r & 1);
            uint64_t rabs = (r >> 1) & 0x000fffffffffffffULL;
            double x = double(rabs) * z.wi[idx];
            if (sign) x = -x;
            if (rabs < z.ki[idx]) return x;
            if (idx == 0) {
                for (;;) {
                    double xx = -z.invR * std::log1p(-random());
                    double yy = -std::log1p(-random());
                    if (yy + yy > xx * xx) return ((rabs >> 8) & 1) ? -(z.r + xx) : z.r + xx;
                }
            }
            if ((z.fi[idx - 1] - z.fi[idx]) * random() + z.fi[idx] < std::exp(-0.5 * x * x)) return x;
        }
    }
    // integers(0, n): one value in [0, n)
    long long integers(long long n) {
        uint64_t rng = uint64_t(n - 1);
        if (rng == 0) return 0;
        if (rng == 0xffffffffULL) return (long long)next32();
        uint32_t excl = uint32_t(rng) + 1;
        uint64_t m = uint64_t(next32()) * excl;
        uint32_t left = uint32_t(m & 0xffffffffu);
        if (left < excl) {
            uint32_t threshold = (0xffffffffu - uint32_t(rng)) % excl;
            while (left < threshold) { m = uint64_t(next32()) * excl; left = uint32_t(m & 0xffffffffu); }
        }
        return (long long)(m >> 32);
    }
    uint64_t interval(uint64_t max) {
        if (max == 0) return 0;
        uint64_t mask = max;
        for (int s : {1, 2, 4, 8, 16, 32}) mask |= mask >> s;
        uint64_t v;
        if (max <= 0xffffffffULL) { while ((v = (next32() & mask)) > max) {} }
        else { while ((v = (next64() & mask)) > max) {} }
        return v;
    }
    template <class T> void shuffle(std::vector<T>& x) {
        for (size_t i = x.size(); i-- > 1;) std::swap(x[i], x[size_t(interval(i))]);
    }
};

// --------------------------------------------------------------------------- Python's int(), float() and repr()
static std::string pyRepr(const std::string& s) {
    char q = s.find('\'') != std::string::npos && s.find('"') == std::string::npos ? '"' : '\'';
    std::string out(1, q);
    for (unsigned char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == (unsigned char)q) out += std::string("\\") + char(q);
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c < 0x20 || c == 0x7f) { char b[8]; snprintf(b, sizeof b, "\\x%02x", c); out += b; }
        else out += char(c);
    }
    return out + q;
}

struct PyError : std::runtime_error { using std::runtime_error::runtime_error; };     // ValueError
struct Unsupported : std::runtime_error { using std::runtime_error::runtime_error; }; // a RuntimeError of load_wav's own
struct Missing : std::runtime_error { Missing() : std::runtime_error("missing") {} };  // IndexError

static bool digitsWithUnderscores(const std::string& s, size_t from, size_t to) {
    if (from >= to) return false;
    for (size_t i = from; i < to; i++) {
        if (s[i] == '_') { if (i == from || i + 1 == to || s[i + 1] == '_' || !isdigit((unsigned char)s[i - 1])) return false; }
        else if (!isdigit((unsigned char)s[i])) return false;
    }
    return true;
}

static long long pyInt(const std::string& raw) {
    std::string s = trim(raw);
    size_t i = !s.empty() && (s[0] == '+' || s[0] == '-') ? 1 : 0;
    if (!digitsWithUnderscores(s, i, s.size())) throw PyError("invalid literal for int() with base 10: " + pyRepr(raw));
    std::string d;
    for (char c : s) if (c != '_') d += c;
    return strtoll(d.c_str(), nullptr, 10);
}

static double pyFloat(const std::string& raw) {
    std::string s = trim(raw), l = lower(s);
    size_t i = !l.empty() && (l[0] == '+' || l[0] == '-') ? 1 : 0;
    std::string body = l.substr(i);
    if (body == "inf" || body == "infinity") return l[0] == '-' ? -INFINITY : INFINITY;
    if (body == "nan") return NAN;
    // digits [. digits] [e [sign] digits], underscores only between digits
    std::string clean;
    size_t p = i;
    auto run = [&](bool allowEmpty) {
        size_t start = p;
        while (p < s.size() && (isdigit((unsigned char)s[p]) || s[p] == '_')) p++;
        if (p == start) return allowEmpty;
        if (!digitsWithUnderscores(s, start, p)) return false;
        for (size_t k = start; k < p; k++) if (s[k] != '_') clean += s[k];
        return true;
    };
    clean = s.substr(0, i);
    size_t before = p;
    bool ok = run(true);
    bool intDigits = p > before;
    bool frac = false;
    if (ok && p < s.size() && s[p] == '.') { clean += '.'; p++; size_t f0 = p; ok = run(true); frac = p > f0; }
    if (ok && !intDigits && !frac) ok = false;
    if (ok && p < s.size() && (s[p] == 'e' || s[p] == 'E')) {
        clean += 'e'; p++;
        if (p < s.size() && (s[p] == '+' || s[p] == '-')) clean += s[p++];
        size_t e0 = p;
        ok = run(false) && p > e0;
    }
    if (!ok || p != s.size()) throw PyError("could not convert string to float: " + pyRepr(raw));
    return strtod(clean.c_str(), nullptr);
}

// a decimal integer of any size as 32-bit words, low first (Python's int, as numpy's SeedSequence takes it)
static std::vector<uint32_t> bigWords(const std::string& digits) {
    std::vector<uint32_t> words;
    std::string n = digits;
    while (!(n.empty() || n == "0")) {                     // long division of the decimal string by 2^32
        std::string q;
        uint64_t rem = 0;
        for (char c : n) {
            rem = rem * 10 + uint64_t(c - '0');
            uint64_t d = rem / 4294967296ULL;
            rem %= 4294967296ULL;
            if (!q.empty() || d) q += char('0' + d);
        }
        words.push_back(uint32_t(rem));
        n = q;
    }
    if (words.empty()) words.push_back(0);
    return words;
}

// round(x, n) of a float: the correctly rounded decimal, read back
static double pyRound(double x, int n) {
    char b[64];
    snprintf(b, sizeof b, "%.*f", n, x);
    return strtod(b, nullptr);
}

// --------------------------------------------------------------------------- the song
struct Value { bool ramp = false; double a = 0, b = 0; };   // a number, or a ramp "from>to"
using KV = std::vector<std::pair<std::string, std::string>>;
static std::string kvGet(const KV& kv, const std::string& k, const std::string& def) {
    for (auto& [kk, v] : kv) if (kk == k) return v;
    return def;
}

struct Inst {
    std::string name, kind;
    KV params;
    int line = 0;
    std::vector<double> sample;              // mono, -1..1 (float32 or float64 values, as numpy left them)
    bool hasSample = false, broken = false;
};

struct Entry { std::string pattern; KV opts; int line = 0; std::string written; bool present = false; };
using Bars = std::vector<std::pair<int, Entry>>;           // bar (0 = every bar) -> entry, in the order written

struct Block {
    std::string name;
    int line = 0, end = 0;
    std::vector<std::pair<std::string, double>> values;    // bpm steps bars swing
    std::vector<std::pair<std::string, Bars>> pats;        // inst -> bars
    std::vector<std::pair<std::string, KV>> chops;
    std::vector<std::pair<std::string, std::vector<std::pair<std::string, Value>>>> fx;
    std::vector<std::pair<std::string, int>> fxLines;
    std::set<std::string> mute, solo, unmute;
};

template <class V> static V* find(std::vector<std::pair<std::string, V>>& v, const std::string& k) {
    for (auto& [kk, vv] : v) if (kk == k) return &vv;
    return nullptr;
}
template <class V> static const V* find(const std::vector<std::pair<std::string, V>>& v, const std::string& k) {
    for (auto& [kk, vv] : v) if (kk == k) return &vv;
    return nullptr;
}
template <class V> static V& setdefault(std::vector<std::pair<std::string, V>>& v, const std::string& k) {
    for (auto& [kk, vv] : v) if (kk == k) return vv;
    v.push_back({k, V()});
    return v.back().second;
}
static Entry* barGet(Bars& b, int k) { for (auto& [kk, e] : b) if (kk == k) return &e; return nullptr; }
[[maybe_unused]] static const Entry* barGet(const Bars& b, int k) { for (auto& [kk, e] : b) if (kk == k) return &e; return nullptr; }

struct Song {
    std::string seed = "1";                                 // as Python's int prints it
    std::vector<std::pair<std::string, Inst>> insts;
    std::vector<Block> blocks;
    std::vector<std::pair<std::string, int>> order;
    std::vector<int> songLines;
    std::vector<std::pair<int, std::string>> errors;
    Song() { blocks.emplace_back(); }
    Block* block(const std::string& name) {
        if (name.empty() || name == "main") return &blocks[0];
        for (size_t i = 1; i < blocks.size(); i++) if (blocks[i].name == name) return &blocks[i];
        return nullptr;
    }
    std::vector<std::string> arrangement() {
        std::vector<std::string> out;
        if (!order.empty()) { for (auto& [n, l] : order) if (block(n)) out.push_back(n); return out; }
        for (size_t i = 1; i < blocks.size(); i++) out.push_back(blocks[i].name);
        if (out.empty()) out.push_back("");
        return out;
    }
};

struct Part {
    double bpm = 180, swing = 0;
    long long steps = 16, bars = 4;
    std::vector<std::pair<std::string, Bars>> pats;
    std::vector<std::pair<std::string, std::vector<std::pair<int, bool>>>> local;
    std::set<std::string> mute, solo;
    std::vector<std::pair<std::string, std::vector<std::pair<std::string, Value>>>> fx;      // inst or "master" -> values
    std::vector<std::pair<std::string, KV>> chops;
    std::vector<std::pair<std::string, Value>> master;
    const Block* block = nullptr;
    std::string name;
    double stepSec() const { return 60.0 / bpm / (double(steps) / 4); }
    bool audible(const std::string& n) const { return !mute.count(n) && (solo.empty() || solo.count(n)); }
};

static Part partOf(Song& song, const Block& block) {
    const Block& main = song.blocks[0];
    Part p;
    std::map<std::string, double> vals = {{"bpm", 180.0}, {"steps", 16}, {"bars", 4}, {"swing", 0.0}};
    for (auto& [k, v] : main.values) vals[k] = v;
    for (auto& [k, v] : block.values) vals[k] = v;
    p.bpm = vals["bpm"], p.steps = (long long)vals["steps"], p.bars = (long long)vals["bars"], p.swing = vals["swing"];
    std::vector<const Block*> srcs = {&main};
    if (&block != &main) srcs.push_back(&block);
    for (auto* src : srcs)
        for (auto& [name, bars] : src->pats)
            for (auto& [key, entry] : bars) {
                Bars& mine = setdefault(p.pats, name);
                if (Entry* e = barGet(mine, key)) *e = entry; else mine.push_back({key, entry});
                auto& loc = setdefault(p.local, name);
                bool found = false;
                for (auto& [k, v] : loc) if (k == key) { v = src == &block; found = true; }
                if (!found) loc.push_back({key, src == &block});
            }
    for (auto& n : main.mute) if (!block.unmute.count(n)) p.mute.insert(n);
    for (auto& n : block.mute) p.mute.insert(n);
    p.solo = main.solo;
    for (auto& n : block.solo) p.solo.insert(n);
    for (const Block* src : {&main, &block})
        for (auto& [name, values] : src->fx) {
            auto& mine = setdefault(p.fx, name);
            for (auto& [k, v] : values) { if (Value* old = find(mine, k)) *old = v; else mine.push_back({k, v}); }
        }
    p.chops = main.chops;
    for (auto& [k, v] : block.chops) { if (KV* old = find(p.chops, k)) *old = v; else p.chops.push_back({k, v}); }
    p.master = {{"drive", {false, 0, 0}}, {"crush", {false, 0, 0}}, {"lowpass", {false, 0, 0}}, {"limit", {false, 1, 0}}, {"gain", {false, 0.9, 0}}};
    if (const auto* m = find(p.fx, "master"))
        for (auto& [k, v] : *m) { if (Value* old = find(p.master, k)) *old = v; else p.master.push_back({k, v}); }
    p.block = &block;
    p.name = block.name;
    return p;
}

// --------------------------------------------------------------------------- samples
static uint32_t le32(const std::string& d, size_t i) { return uint32_t((unsigned char)d[i]) | uint32_t((unsigned char)d[i + 1]) << 8 | uint32_t((unsigned char)d[i + 2]) << 16 | uint32_t((unsigned char)d[i + 3]) << 24; }
static uint16_t le16(const std::string& d, size_t i) { return uint16_t((unsigned char)d[i] | (unsigned char)d[i + 1] << 8); }

// np.interp(x, arange(n), fp): the line between the two neighbours
static double interp(double x, const std::vector<double>& fp) {
    size_t n = fp.size();
    if (x <= 0) return fp[0];
    if (x >= double(n - 1)) return fp[n - 1];
    size_t j = size_t(x);
    if (double(j) == x) return fp[j];
    double slope = (fp[j + 1] - fp[j]) / 1.0;
    return slope * (x - double(j)) + fp[j];
}

std::vector<double> loadWav(const std::string& pathIn) {
    std::string path = startsWith(pathIn, "~") ? env("HOME") + pathIn.substr(1) : pathIn, d;
    if (!readFile(path, d)) throw std::runtime_error(exists(path) ? "Permission denied" : "No such file or directory");
    if (d.size() < 12 || d.compare(0, 4, "RIFF") != 0) throw std::runtime_error("file does not start with RIFF id");
    if (d.compare(8, 4, "WAVE") != 0) throw std::runtime_error("not a WAVE file");
    int ch = 0, width = 0, format = 0;
    long rate = 0;
    std::string data;
    for (size_t at = 12; at + 8 <= d.size();) {
        std::string id = d.substr(at, 4);
        uint32_t size = le32(d, at + 4);
        if (id == "fmt ") { format = le16(d, at + 8); ch = le16(d, at + 10); rate = long(le32(d, at + 12)); width = (le16(d, at + 22) + 7) / 8; }
        else if (id == "data") data = d.substr(at + 8, std::min<size_t>(size, d.size() - at - 8));
        at += 8 + size + (size & 1);
    }
    if (!width || !ch) throw std::runtime_error("fmt chunk and/or data chunk missing");
    if (format != 1 && format != 0xFFFE) throw std::runtime_error("unknown format: " + std::to_string(format));
    if (width != 1 && width != 2 && width != 4) throw Unsupported(path + ": " + std::to_string(width * 8) + "-bit wav is not supported");
    size_t frames = data.size() / size_t(width * ch);
    std::vector<float> mono(frames);
    for (size_t f = 0; f < frames; f++) {
        float sum = 0;
        for (int c = 0; c < ch; c++) {
            size_t i = (f * size_t(ch) + size_t(c)) * size_t(width);
            float v;
            if (width == 1) v = (float((unsigned char)data[i]) - 128.0f) / 128.0f;
            else if (width == 2) v = float(int16_t(le16(data, i))) / 32767.0f;
            else v = float(int32_t(le32(data, i))) / float(2147483647);
            sum = c == 0 ? v : sum + v;
        }
        mono[f] = ch > 1 ? sum / float(ch) : sum;
    }
    std::vector<double> out(mono.begin(), mono.end());
    if (rate != SR && !out.empty()) {                         // linear resample (np.linspace + np.interp)
        size_t n = size_t(double(out.size()) * SR / double(rate));
        std::vector<double> res(n);
        double stop = double(out.size() - 1);
        for (size_t k = 0; k < n; k++) res[k] = interp(n > 1 ? double(k) * (stop / double(n - 1)) : 0.0, out);
        if (n > 1) res[n - 1] = interp(stop, out);
        out = res;
    }
    return out;
}

static std::vector<double> resample(const std::vector<double>& x, double ratio) {
    if (ratio == 1.0 || x.empty()) return x;
    std::vector<double> out;
    size_t n = size_t(std::ceil(double(x.size()) / ratio));
    for (size_t k = 0; k < n; k++) out.push_back(double(float(interp(double(k) * ratio, x))));
    return out;
}

// --------------------------------------------------------------------------- the parser
static std::string euclid(long long k, long long n) {
    if (n <= 0) return "";
    k = std::max(0LL, std::min(k, n));
    std::string out;
    for (long long i = 0; i < n; i++) out += (i * k) % n < k ? 'x' : '.';
    return out;
}

static bool allDigitsUnderscore(const std::string& raw) {   // what int() takes: a sign, digits, underscores between them
    std::string s = trim(raw);
    size_t i = !s.empty() && (s[0] == '+' || s[0] == '-') ? 1 : 0;
    return digitsWithUnderscores(s, i, s.size());
}

static bool allDigits(const std::string& s) { if (s.empty()) return false; for (char c : s) if (!isdigit((unsigned char)c)) return false; return true; }

// ^euclid\((\d+)\s*,\s*(\d+)\)$ and ^rand\(([\d.]+)\)$, as the Python one matched them
static bool euclidArgs(const std::string& text, long long& k, long long& n) {
    if (!startsWith(text, "euclid(") || !endsWith(text, ")")) return false;
    std::string in = text.substr(7, text.size() - 8);
    size_t i = 0;
    while (i < in.size() && isdigit((unsigned char)in[i])) i++;
    if (i == 0) return false;
    std::string a = in.substr(0, i);
    while (i < in.size() && isspace((unsigned char)in[i])) i++;
    if (i >= in.size() || in[i] != ',') return false;
    i++;
    while (i < in.size() && isspace((unsigned char)in[i])) i++;
    size_t j = i;
    while (j < in.size() && isdigit((unsigned char)in[j])) j++;
    if (j == i || j != in.size()) return false;
    k = strtoll(a.c_str(), nullptr, 10), n = strtoll(in.substr(i).c_str(), nullptr, 10);
    return true;
}

static std::string expandPattern(const std::string& textIn, long long steps, Pcg64& rng) {
    std::string text = trim(textIn);
    long long k, n;
    if (euclidArgs(text, k, n)) return euclid(k, n);
    if (startsWith(text, "rand(") && endsWith(text, ")")) {
        std::string d = text.substr(5, text.size() - 6);
        if (!d.empty() && d.find_first_not_of("0123456789.") == std::string::npos) {
            double dens = pyFloat(d);
            std::string out;
            for (long long i = 0; i < steps; i++) out += rng.random() < dens ? 'x' : '.';
            return out;
        }
    }
    return text;
}

static std::pair<KV, std::vector<std::string>> parseKv(const std::vector<std::string>& tokens) {
    KV kv;
    std::vector<std::string> rest;
    for (auto& t : tokens) {
        size_t eq = t.find('=');
        if (eq != std::string::npos && t[0] != '=') {
            std::string k = trim(t.substr(0, eq)), v = trim(t.substr(eq + 1));
            bool found = false;
            for (auto& [kk, vv] : kv) if (kk == k) { vv = v; found = true; }
            if (!found) kv.push_back({k, v});
        } else rest.push_back(t);
    }
    return {kv, rest};
}

static Value num(const std::string& v) {
    size_t gt = v.find('>');
    if (gt != std::string::npos) return {true, pyFloat(v.substr(0, gt)), pyFloat(v.substr(gt + 1))};
    return {false, pyFloat(v), 0};
}

static std::vector<std::string> splitLines(const std::string& text) {   // str.splitlines()
    std::vector<std::string> out;
    size_t i = 0;
    while (i < text.size()) {
        size_t j = text.find_first_of("\r\n\v\f\x1c\x1d\x1e", i);
        if (j == std::string::npos) { out.push_back(text.substr(i)); break; }
        out.push_back(text.substr(i, j - i));
        i = j + (text[j] == '\r' && j + 1 < text.size() && text[j + 1] == '\n' ? 2 : 1);
    }
    return out;
}

static Inst makeInst(const std::string& name, const std::string& kind, const KV& params, int line, bool load) {
    Inst in;
    in.name = name, in.kind = kind, in.params = params, in.line = line, in.broken = !load;
    if (kind == "sample" && load) {
        std::string path = kvGet(params, "path", "");
        if (path.empty()) throw std::runtime_error("sample '" + name + "' needs path=FILE.wav");
        try {
            in.sample = loadWav(path);
            in.hasSample = true;
        } catch (const Unsupported&) {
            throw;
        } catch (const std::exception& e) {
            throw std::runtime_error("sample '" + name + "': cannot read " + path + " (" + e.what() + ")");
        }
        double pitch = pyFloat(kvGet(params, "pitch", "1"));
        if (pitch != 1) in.sample = resample(in.sample, pitch);
    }
    return in;
}

Song parse(const std::string& pathIn) {
    Song song;
    Pcg64 rng(1);
    std::string path = startsWith(pathIn, "~") ? env("HOME") + pathIn.substr(1) : pathIn, text;
    if (!readFile(path, text)) throw std::runtime_error("cannot read " + pathIn);
    auto error = [&](int line, const std::string& msg) { song.errors.push_back({line, msg}); };
    size_t cur = 0;
    auto lines = splitLines(text);
    for (size_t idx = 0; idx < lines.size(); idx++) {
        int lineno = int(idx) + 1;
        std::string raw = lines[idx], line = trim(raw.substr(0, raw.find('#')));
        if (line.empty()) continue;
        auto tok = splitWs(line);
        std::string cmd = lower(tok[0]);
        std::vector<std::string> args(tok.begin() + 1, tok.end());
        auto parsed = parseKv(args);
        KV& kv = parsed.first;
        std::vector<std::string>& rest = parsed.second;
        auto at = [&](size_t i) -> const std::string& { if (i >= rest.size()) throw Missing(); return rest[i]; };
        try {
            Block* block = &song.blocks[cur];
            if (cmd == "section") {
                std::string name = at(0);
                if (name == "main") { error(lineno, "'main' is the groundwork's name; call the section something else"); continue; }
                Block* found = song.block(name);
                if (found) {
                    error(lineno, "section '" + name + "' is already declared on line " + std::to_string(found->line) + "; this continues it");
                    cur = size_t(found - &song.blocks[0]);
                } else {
                    Block b;
                    b.name = name, b.line = lineno, b.end = lineno;
                    song.blocks.push_back(b);
                    cur = song.blocks.size() - 1;
                }
            } else if (cmd == "song") {
                song.songLines.push_back(lineno);
                for (auto& t : rest) {
                    if (t.size() > 1 && (t[0] == 'x' || t[0] == '*') && allDigits(t.substr(1))) {
                        if (song.order.empty()) { error(lineno, "'" + t + "' repeats nothing"); continue; }
                        long long times = strtoll(t.substr(1).c_str(), nullptr, 10);
                        auto last = song.order.back();
                        for (long long k = 0; k < times - 1; k++) song.order.push_back(last);
                    } else song.order.push_back({t, lineno});
                }
            } else if (cmd == "bpm" || cmd == "swing") {
                double v = pyFloat(at(0));
                bool found = false;
                for (auto& [k, vv] : block->values) if (k == cmd) { vv = v; found = true; }
                if (!found) block->values.push_back({cmd, v});
            } else if (cmd == "steps" || cmd == "bars") {
                double v = double(std::max(1LL, pyInt(at(0))));
                bool found = false;
                for (auto& [k, vv] : block->values) if (k == cmd) { vv = v; found = true; }
                if (!found) block->values.push_back({cmd, v});
            } else if (cmd == "seed") {
                std::string raw = at(0);
                std::string t = trim(raw), digits;
                bool negative = !t.empty() && t[0] == '-';
                for (char c : t) if (isdigit((unsigned char)c)) digits += c;
                if (!allDigitsUnderscore(t)) throw PyError("invalid literal for int() with base 10: " + pyRepr(raw));
                size_t nz = digits.find_first_not_of('0');
                digits = nz == std::string::npos ? "0" : digits.substr(nz);
                song.seed = (negative && digits != "0" ? "-" : "") + digits;
                if (negative && digits != "0") throw PyError("expected non-negative integer");
                rng = Pcg64(bigWords(digits));
            } else if (cmd == "inst") {
                std::string name = at(0), kind = at(1);
                if (std::find(std::begin(KINDS), std::end(KINDS), kind) == std::end(KINDS)) {
                    error(lineno, "unknown instrument type '" + kind + "' (one of: kick, snare, hat, clap, bass, tone, pad, noise, sample)");
                    continue;
                }
                Inst in;
                try { in = makeInst(name, kind, kv, lineno, true); }
                catch (const PyError&) { throw; }
                catch (const std::exception& e) { error(lineno, e.what()); in = makeInst(name, kind, kv, lineno, false); }
                if (Inst* old = find(song.insts, name)) *old = in; else song.insts.push_back({name, in});
            } else if (cmd == "pat" || cmd == "pattern") {
                std::string name = at(0);
                int bar = 0;
                std::vector<std::string> body(rest.begin() + 1, rest.end());
                if (!body.empty() && allDigits(body[0]) && body.size() > 1) { bar = int(pyInt(body[0])); body.erase(body.begin()); }
                std::string written;
                for (auto& b : body) written += b;
                const double* sv = find(block->values, "steps");
                if (!sv) sv = find(song.blocks[0].values, "steps");
                long long steps = sv ? (long long)*sv : 16;
                Entry e;
                e.pattern = expandPattern(written, steps, rng), e.opts = kv, e.line = lineno, e.written = written, e.present = true;
                Bars& bars = setdefault(block->pats, name);
                if (Entry* old = barGet(bars, bar)) *old = e; else bars.push_back({bar, e});
            } else if (cmd == "mute" || cmd == "solo" || cmd == "unmute") {
                auto& s = cmd == "mute" ? block->mute : cmd == "solo" ? block->solo : block->unmute;
                for (auto& r : rest) s.insert(r);
            } else if (cmd == "chop") {
                std::string name = at(0);
                KV c = kv;
                std::string slices = std::to_string(rest.size() > 1 ? pyInt(rest[1]) : 16);
                bool found = false;
                for (auto& [k, v] : c) if (k == "slices") { v = slices; found = true; }
                if (!found) c.push_back({"slices", slices});
                setdefault(block->chops, name) = c;
            } else if (cmd == "fx") {
                std::string target = at(0);
                std::vector<std::pair<std::string, Value>> vals;
                for (auto& [k, v] : kv) vals.push_back({k, num(v)});
                auto& fx = setdefault(block->fx, target);
                for (auto& [k, v] : vals) { if (Value* old = find(fx, k)) *old = v; else fx.push_back({k, v}); }
                if (int* l = find(block->fxLines, target)) *l = lineno; else block->fxLines.push_back({target, lineno});
            } else {
                error(lineno, "unknown command '" + cmd + "'");
            }
        } catch (const Missing&) {
            error(lineno, "'" + cmd + "' is missing a value");
        } catch (const PyError& e) {
            error(lineno, e.what());
        }
        song.blocks[cur].end = lineno;
    }
    for (auto& b : song.blocks) {
        for (auto& [name, bars] : b.pats)
            if (!find(song.insts, name)) {
                int ln = bars.front().second.line;
                for (auto& [k, e] : bars) ln = std::min(ln, e.line);
                error(ln, "pattern for unknown instrument '" + name + "'");
            }
        for (auto& [target, ln] : b.fxLines)
            if (target != "master" && !find(song.insts, target)) error(ln, "fx for unknown instrument '" + target + "'");
    }
    for (auto& [name, ln] : song.order)
        if (!song.block(name)) error(ln, "the song plays '" + name + "', but there is no section of that name");
    return song;
}


static std::vector<std::string> codepoints(const std::string& s) {
    std::vector<std::string> out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
        out.push_back(s.substr(i, n));
        i += n;
    }
    return out;
}

// --------------------------------------------------------------------------- the synth
// Signals are doubles (numpy's float64); the mix buffers hold float32, as the Python one's did.
using Sig = std::vector<double>;
static const double TAIL = 0.6;

static double param(const KV& p, const std::string& k, double def) {
    for (auto& [kk, v] : p) if (kk == k) return pyFloat(v);
    return def;
}
static std::string paramS(const KV& p, const std::string& k, const std::string& def) { return kvGet(p, k, def); }
static double at(const Value* v, double t, double def) {
    if (!v) return def;
    return v->ramp ? v->a + (v->b - v->a) * std::min(1.0, std::max(0.0, t)) : v->a;
}

static double noteHz(const std::string& raw, double def = 55.0) {
    static const std::map<std::string, int> NOTES = {{"c", 0}, {"c#", 1}, {"db", 1}, {"d", 2}, {"d#", 3}, {"eb", 3}, {"e", 4}, {"f", 5}, {"f#", 6},
                                                    {"gb", 6}, {"g", 7}, {"g#", 8}, {"ab", 8}, {"a", 9}, {"a#", 10}, {"bb", 10}, {"b", 11}};
    std::string n = trim(raw);
    // ^([a-gA-G][#b]?)(-?\d)$
    size_t i = 0;
    if (!n.empty() && strchr("abcdefgABCDEFG", n[0])) {
        i = 1;
        if (i < n.size() && (n[i] == '#' || n[i] == 'b')) i++;
        std::string name = lower(n.substr(0, i)), rest = n.substr(i);
        bool neg = !rest.empty() && rest[0] == '-';
        std::string d = neg ? rest.substr(1) : rest;
        if (d.size() == 1 && isdigit((unsigned char)d[0])) {
            int octave = (d[0] - '0') * (neg ? -1 : 1);
            int semis = NOTES.at(name) + (octave + 1) * 12;
            return 440.0 * std::pow(2.0, (double(semis) - 69) / 12);
        }
    }
    try { return pyFloat(n); } catch (const PyError&) { return def; }
}

static std::vector<double> chord(const KV& p, const std::string& def) {
    std::vector<double> out;
    for (auto& n : split(paramS(p, "note", def), '+')) if (!trim(n).empty()) out.push_back(noteHz(n));
    if (out.empty()) out.push_back(noteHz(def));
    return out;
}

static Sig envExp(size_t n, double decay, double attack = 0.002) {
    size_t a = size_t(std::max(1LL, (long long)(attack * SR)));
    double tau = std::max(1e-4, decay * SR);
    Sig e(n);
    for (size_t i = 0; i < n; i++) e[i] = std::exp(-double(i) / tau);
    if (a < n) for (size_t i = 0; i < a; i++) e[i] *= a == 1 ? 0.0 : (i + 1 == a ? 1.0 : double(i) * (1.0 / double(a - 1)));
    return e;
}

static Sig drive(Sig x, double amount) {
    if (amount <= 0) return x;
    double norm = std::tanh(1 + amount);
    for (auto& v : x) v = std::tanh(v * (1 + amount)) / norm;
    return x;
}
static Sig driveRamp(Sig x, const Sig& amount) {
    for (size_t i = 0; i < x.size(); i++) {
        double a = std::max(amount[i], 0.0);
        if (a > 0) x[i] = std::tanh(x[i] * (1 + a)) / std::tanh(1 + std::max(a, 1e-9));
    }
    return x;
}
static Sig crush(Sig x, double bits, double rateDiv) {
    if (bits > 0) {
        double q = std::pow(2.0, double(std::max(1LL, (long long)bits)));
        for (auto& v : x) v = std::nearbyint(v * q) / q;
    }
    if (rateDiv > 1) {
        size_t d = size_t(rateDiv);
        for (size_t i = 0; i < x.size(); i++) x[i] = x[i - i % d];
    }
    return x;
}
static Sig lowpass(const Sig& x, double cutoff) {
    if (!(cutoff > 0) || cutoff >= SR / 2.0) return x;
    double a = std::exp(-2 * M_PI * cutoff / SR), acc = 0.0;
    Sig y(x.size());
    for (size_t i = 0; i < x.size(); i++) { acc = (1 - a) * x[i] + a * acc; y[i] = acc; }
    return y;
}
static Sig lowpassRamp(const Sig& x, const Sig& cutoff) {
    double acc = 0.0;
    Sig y(x.size());
    for (size_t i = 0; i < x.size(); i++) {
        double a = std::exp(-2 * M_PI * std::min(std::max(cutoff[i], 1.0), SR / 2.0 - 1) / SR);
        acc = (1 - a) * x[i] + a * acc;
        y[i] = acc;
    }
    return y;
}
template <class T> static std::vector<T> limit(std::vector<T> x, double ceiling = 0.99) {
    double peak = 0;
    for (auto v : x) peak = std::max(peak, std::fabs(double(v)));
    if (peak > ceiling) for (auto& v : x) v = T(double(v) / peak * ceiling);
    return x;
}

static Sig normals(Rng& rng, size_t n) { Sig x(n); for (auto& v : x) v = rng.normal(); return x; }
static double waveOf(const std::string& name, double ph) {
    if (name == "square") return ph < 0.5 ? 1.0 : -1.0;
    if (name == "sine") return std::sin(2 * M_PI * ph);
    return 2 * ph - 1;
}

static Sig voice(const std::string& kind, Rng& rng, double dur, const KV& p, double hold) {
    size_t n = size_t(dur * SR);
    if (kind == "kick") {
        double f0 = param(p, "tune", 55), bend = param(p, "bend", 7), dec = param(p, "decay", 0.18);
        Sig body(n), e = envExp(n, dec);
        double phase = 0;
        for (size_t i = 0; i < n; i++) {
            phase += 2 * M_PI * (f0 * (1 + bend * std::exp(-double(i) / (0.028 * SR)))) / SR;
            body[i] = std::sin(phase) * e[i];
        }
        Sig click = normals(rng, n), ce = envExp(n, 0.004);
        double amt = param(p, "click", 0.4);
        for (size_t i = 0; i < n; i++) body[i] = body[i] + click[i] * ce[i] * amt;
        Sig x = drive(body, param(p, "drive", 8));
        double g = param(p, "gain", 1.0);
        for (auto& v : x) v *= g;
        return x;
    }
    if (kind == "snare") {
        double dec = param(p, "decay", 0.13), tone = param(p, "tone", 0.55), tune = param(p, "tune", 190);
        Sig e1 = envExp(n, dec * 0.6), noise = normals(rng, n), e2 = envExp(n, dec), body(n);
        for (size_t i = 0; i < n; i++) { body[i] = std::sin(2 * M_PI * tune * double(i) / SR) * e1[i]; noise[i] *= e2[i]; }
        Sig lp = lowpass(noise, 400);
        Sig x(n);
        for (size_t i = 0; i < n; i++) x[i] = tone * body[i] + (1 - tone) * 1.4 * (noise[i] - lp[i]);
        x = drive(x, param(p, "drive", 2));
        double g = param(p, "gain", 1.0);
        for (auto& v : x) v *= g;
        return x;
    }
    if (kind == "hat") {
        Sig x = normals(rng, n), e = envExp(n, param(p, "decay", 0.04), 0.0005);
        for (size_t i = 0; i < n; i++) x[i] *= e[i];
        Sig lp = lowpass(x, 2000 + 6000 * param(p, "tone", 0.8));
        for (size_t i = 0; i < n; i++) x[i] -= lp[i];
        x = drive(x, param(p, "drive", 0));
        double g = param(p, "gain", 0.7);
        for (auto& v : x) v *= g;
        return x;
    }
    if (kind == "clap") {
        Sig out(n, 0.0);
        const double offs[4] = {0.0, 0.011, 0.021, 0.032};
        for (int i = 0; i < 4; i++) {
            size_t st = size_t(offs[i] * SR);
            if (st >= n) break;
            Sig seg = normals(rng, n - st), e = envExp(n - st, param(p, "decay", 0.2) * (i < 3 ? 0.25 : 1));
            for (size_t k = 0; k < seg.size(); k++) out[st + k] += seg[k] * e[k];
        }
        Sig lp = lowpass(out, 700);
        for (size_t i = 0; i < n; i++) out[i] = (out[i] - lp[i]) * 0.6;
        Sig x = drive(out, param(p, "drive", 1));
        double g = param(p, "gain", 1.0);
        for (auto& v : x) v *= g;
        return x;
    }
    if (kind == "bass" || kind == "tone") {
        std::string w = paramS(p, "wave", "saw");
        auto hzs = chord(p, kind == "bass" ? "e1" : "a3");
        Sig x(n);
        for (size_t i = 0; i < n; i++) {
            double t = double(i) / SR, v = waveOf(w, std::fmod(hzs[0] * t, 1.0));
            for (size_t h = 1; h < hzs.size(); h++) v = v + waveOf(w, std::fmod(hzs[h] * t, 1.0));
            x[i] = v;
        }
        if (hzs.size() > 1) for (auto& v : x) v = v / std::sqrt(double(hzs.size()));
        Sig e = envExp(n, param(p, "decay", 0.25));
        for (size_t i = 0; i < n; i++) x[i] *= e[i];
        x = lowpass(x, param(p, "cutoff", 900));
        x = drive(x, param(p, "drive", 3));
        double g = param(p, "gain", 0.9);
        for (auto& v : x) v *= g;
        return x;
    }
    if (kind == "pad") {
        std::string w = paramS(p, "wave", "saw");
        long long voices = std::max(1LL, (long long)param(p, "voices", 3));
        double detune = param(p, "detune", 0.12);
        auto hzs = chord(p, "e3");
        Sig x(n, 0.0);
        for (double hz : hzs)
            for (long long v = 0; v < voices; v++) {
                double off = (double(v) - double(voices - 1) / 2) * (detune / double(std::max(1LL, voices - 1)));
                double f = hz * std::pow(2.0, off / 12), ph0 = rng.random();
                for (size_t i = 0; i < n; i++) x[i] += waveOf(w, std::fmod(f * (double(i) / SR) + ph0, 1.0));
            }
        double norm = std::sqrt(double(hzs.size()) * double(voices));
        double attack = std::max(0.001, param(p, "attack", 0.2)), release = std::max(0.01, param(p, "release", 0.8));
        for (size_t i = 0; i < n; i++) {
            double t = double(i) / SR, env = std::min(1.0, t / attack);
            if (t > hold) env *= std::exp(-(t - hold) / (release / 3));
            x[i] = x[i] / norm * env;
        }
        x = lowpass(x, param(p, "cutoff", 2400));
        x = drive(x, param(p, "drive", 0));
        double g = param(p, "gain", 0.6);
        for (auto& v : x) v *= g;
        return x;
    }
    if (kind == "noise") {
        Sig x = normals(rng, n), e = envExp(n, param(p, "decay", 0.3));
        for (size_t i = 0; i < n; i++) x[i] *= e[i];
        x = lowpass(x, param(p, "cutoff", 6000));
        double g = param(p, "gain", 0.6);
        for (auto& v : x) v *= g;
        return x;
    }
    return {};
}

struct Mix { std::vector<float> buf; size_t total = 0; };

static Rng songRng(const Song& song) {
    if (!song.seed.empty() && song.seed[0] == '-') throw PyError("expected non-negative integer");
    return Rng(bigWords(song.seed));
}

// The instruments in `include`, summed, before the master chain, with the ring-out tail. Every instrument is still worked
// out (and draws its random numbers), so muting one never changes how the others sound.
static Mix mixPart(Song& song, const Part& part, const std::set<std::string>& include) {
    Rng rng = songRng(song);
    double stepSec = part.stepSec();
    size_t stepN = size_t(std::max(1LL, (long long)(stepSec * SR)));
    Mix m;
    m.total = stepN * size_t(part.steps) * size_t(part.bars);
    size_t tail = size_t(SR * TAIL);
    m.buf.assign(m.total + tail, 0.0f);
    for (auto& [name, bars] : part.pats) {
        Inst* inst = find(song.insts, name);
        if (!inst || inst->broken) continue;
        const auto* fxp = find(part.fx, name);
        const KV* chop = find(part.chops, name);
        std::vector<Sig> slices;
        std::string mode = chop ? kvGet(*chop, "mode", "rand") : "";
        if (inst->hasSample && chop) {
            size_t nsl = size_t(std::max(1LL, pyInt(kvGet(*chop, "slices", "16"))));
            size_t size = std::max<size_t>(1, inst->sample.size() / nsl);
            for (size_t i = 0; i < nsl; i++) {
                size_t a = std::min(inst->sample.size(), i * size), b = std::min(inst->sample.size(), (i + 1) * size);
                slices.emplace_back(inst->sample.begin() + long(a), inst->sample.begin() + long(b));
            }
            if (mode == "rand") {
                std::vector<size_t> order(nsl);
                for (size_t i = 0; i < nsl; i++) order[i] = i;
                rng.shuffle(order);
                std::vector<Sig> s2;
                for (auto i : order) s2.push_back(slices[i]);
                slices = s2;
            }
        }
        for (long long bar = 0; bar < part.bars; bar++) {
            const Entry* e = barGet(bars, int(bar + 1));
            if (!e) e = barGet(bars, 0);
            if (!e || e->pattern.empty()) continue;
            std::string notesRaw = kvGet(e->opts, "notes", "");
            std::replace(notesRaw.begin(), notesRaw.end(), ',', ' ');
            auto notes = splitWs(notesRaw);
            double patGain = pyFloat(kvGet(e->opts, "gain", "1"));
            size_t noteI = 0;
            auto cps = codepoints(e->pattern);
            for (long long step = 0; step < part.steps; step++) {
                const std::string& ch = cps[size_t(step % (long long)cps.size())];
                if (ch != "x" && ch != "X" && ch != "o" && ch != "O") continue;
                double accent = ch == "X" || ch == "O" ? 1.5 : 1.0;
                size_t pos = size_t(bar * part.steps + step) * stepN;
                if (part.swing != 0 && step % 2 == 1) pos += size_t((long long)(double(stepN) * part.swing * 0.5));
                KV params = inst->params;
                if (!notes.empty()) {
                    const std::string& nt = notes[noteI % notes.size()];
                    bool found = false;
                    for (auto& [k, v] : params) if (k == "note") { v = nt; found = true; }
                    if (!found) params.push_back({"note", nt});
                    noteI++;
                }
                Sig seg;
                if (inst->hasSample) {
                    if (!slices.empty()) {
                        const Sig& sl = mode != "jump" ? slices[size_t(step) % slices.size()] : slices[size_t(rng.integers((long long)slices.size()))];
                        seg = sl;
                        if (rng.random() < pyFloat(kvGet(*chop, "rev", "0"))) std::reverse(seg.begin(), seg.end());
                        double pitch = pyFloat(kvGet(*chop, "pitch", "0"));
                        if (pitch != 0) seg = resample(seg, std::exp(rng.uniform(-pitch, pitch)));
                        if (rng.random() < pyFloat(kvGet(*chop, "stut", "0"))) {
                            size_t cut = std::max<size_t>(1, seg.size() / 4), len = std::min(seg.size(), 4 * cut);
                            for (size_t i = 0; i < len; i++) seg[i] = seg[i % cut];
                            seg.resize(len);
                        }
                        double g = pyFloat(kvGet(*chop, "gain", "1"));
                        for (auto& v : seg) v = double(float(v * g));
                    } else {
                        double g = param(inst->params, "gain", 1);
                        seg = inst->sample;
                        for (auto& v : seg) v = double(float(v * g));
                    }
                } else {
                    double dur, hold = 0.5;
                    if (inst->kind == "pad") {
                        std::string len = kvGet(e->opts, "len", kvGet(inst->params, "len", "4"));
                        hold = pyFloat(len) * stepSec;
                        dur = std::min(16.0, hold + param(params, "release", 0.8) + 0.05);
                    } else {
                        dur = std::min(2.0, std::max(0.05, param(params, "decay", 0.2) * 3 + 0.05));
                    }
                    seg = voice(inst->kind, rng, dur, params, hold);
                }
                if (!include.count(name)) continue;
                for (auto& v : seg) v *= accent * patGain;
                if (fxp && !fxp->empty()) {
                    double t = double(pos) / double(std::max<size_t>(1, m.total));
                    seg = drive(seg, at(find(*fxp, "drive"), t, 0));
                    seg = crush(seg, at(find(*fxp, "crush"), t, 0), at(find(*fxp, "rate"), t, 1));
                    double lp = at(find(*fxp, "lowpass"), t, 0);
                    if (lp != 0) seg = lowpass(seg, lp);
                    double g = at(find(*fxp, "gain"), t, 1);
                    for (auto& v : seg) v *= g;
                }
                size_t end = std::min(m.buf.size(), pos + seg.size());
                for (size_t i = pos; i < end; i++) m.buf[i] += float(seg[i - pos]);
            }
        }
    }
    return m;
}

static Sig along(const Value* v, size_t n, size_t total, double def) {
    Sig out(n, v ? v->a : def);
    if (v && v->ramp)
        for (size_t i = 0; i < n; i++) out[i] = v->a + (v->b - v->a) * std::min(1.0, std::max(0.0, double(i) / double(std::max<size_t>(1, total))));
    return out;
}

// The master chain: normalised first (by the whole song's peak) so drive means colour, not a brick wall. Stems pass
// colour = false (drive, crush and the limiter do not add up), so they sit at the mix's levels.
static std::vector<float> master(const Part& part, const std::vector<float>& bufIn, size_t total, double peak, bool colour) {
    const auto& m = part.master;
    size_t n = bufIn.size();
    Sig buf(n);
    for (size_t i = 0; i < n; i++) buf[i] = peak > 0 ? double(float(double(bufIn[i]) / peak * 0.8)) : double(bufIn[i]);
    if (colour) {
        const Value* d = find(m, "drive");
        if (d && d->ramp) buf = driveRamp(buf, along(d, n, total, 0));
        else buf = drive(buf, d ? d->a : 0);
        buf = crush(buf, at(find(m, "crush"), 0, 0), at(find(m, "rate"), 0, 1));
        const Value* lp = find(m, "lowpass");
        if (lp && (lp->ramp || lp->a != 0)) buf = lp->ramp ? lowpassRamp(buf, along(lp, n, total, 0)) : lowpass(buf, lp->a);
    }
    Sig g = along(find(m, "gain"), n, total, 0.9);
    for (size_t i = 0; i < n; i++) buf[i] *= g[i];
    if (colour && at(find(m, "limit"), 0, 1) != 0) buf = limit(buf);
    return std::vector<float>(buf.begin(), buf.end());
}

struct BarAt { size_t frame; size_t index; std::string section; long long bar, bars; size_t frames; };
struct Program { std::vector<float> audio; std::vector<BarAt> bars; std::vector<std::string> names; bool looped = true; };

// Mixes each part once, normalises them all by one peak, then lays them end to end: each part's ring-out sounds over the
// start of the next; the last one's comes round to the start (a loop) or rings out at the end.
static std::pair<Program, double> assemble(Song& song, const std::vector<std::string>& names, const std::set<std::string>* include, bool loop,
                                           bool colour, double peak = -1) {
    std::vector<std::pair<std::string, Part>> parts;
    for (auto& n : names) if (!find(parts, n)) parts.push_back({n, partOf(song, *song.block(n))});
    std::set<std::string> every;
    for (auto& [n, p] : parts) for (auto& [i, b] : p.pats) every.insert(i);
    std::vector<std::pair<std::string, Mix>> mixes;
    for (auto& [n, part] : parts) {
        std::set<std::string> heard;
        if (include) heard = *include;
        else for (auto& i : every) if (part.audible(i)) heard.insert(i);
        mixes.push_back({n, mixPart(song, part, heard)});
    }
    if (peak < 0) {
        peak = 0;
        for (auto& [n, mx] : mixes) for (float v : mx.buf) peak = std::max(peak, double(std::fabs(v)));
    }
    std::vector<std::pair<std::string, std::vector<float>>> done;
    for (auto& [n, mx] : mixes) done.push_back({n, master(*find(parts, n), mx.buf, mx.total, peak, colour)});
    size_t length = 0;
    for (auto& n : names) length += find(mixes, n)->total;
    Program prog;
    prog.names = names, prog.looped = loop;
    std::vector<float> out(length + size_t(SR * TAIL), 0.0f);
    size_t pos = 0;
    for (size_t i = 0; i < names.size(); i++) {
        const Part& part = *find(parts, names[i]);
        const Mix& mx = *find(mixes, names[i]);
        const auto& d = *find(done, names[i]);
        for (size_t k = 0; k < d.size() && pos + k < out.size(); k++) out[pos + k] += d[k];
        size_t barFrames = mx.total / size_t(std::max(1LL, part.bars));
        for (long long b = 0; b < part.bars; b++) prog.bars.push_back({pos + size_t(b) * barFrames, i, names[i], b, part.bars, barFrames});
        pos += mx.total;
    }
    if (loop) {
        std::vector<float> over(out.begin() + long(length), out.end());
        out.resize(length);
        for (size_t k = 0; k < over.size() && k < out.size(); k++) out[k] += over[k];
    }
    if (colour) out = limit(out);
    prog.audio = out;
    return {prog, peak};
}

// 16-bit stereo frames; the right channel one sample late, for a little width
static std::string pcm(const std::vector<float>& mono) {
    std::string out(mono.size() * 4, '\0');
    auto s16 = [](float v) { double c = std::min(1.0, std::max(-1.0, double(v))) * 32767; return int16_t(c); };
    for (size_t i = 0; i < mono.size(); i++) {
        int16_t l = s16(mono[i]), r = i ? s16(mono[i - 1]) : 0;
        out[i * 4] = char(l & 0xff), out[i * 4 + 1] = char((l >> 8) & 0xff), out[i * 4 + 2] = char(r & 0xff), out[i * 4 + 3] = char((r >> 8) & 0xff);
    }
    return out;
}

static void writeWav(const std::string& path, const std::vector<float>& mono) {
    std::string data = pcm(mono), h = "RIFF";
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; i++) h += char((v >> (8 * i)) & 0xff); };
    auto u16 = [&](uint16_t v) { h += char(v & 0xff); h += char(v >> 8); };
    u32(uint32_t(36 + data.size()));
    h += "WAVEfmt ";
    u32(16); u16(1); u16(2); u32(SR); u32(SR * 4); u16(4); u16(16);
    h += "data";
    u32(uint32_t(data.size()));
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) throw std::runtime_error("[Errno 2] No such file or directory: " + pyRepr(path));
    fwrite(h.data(), 1, h.size(), f);
    fwrite(data.data(), 1, data.size(), f);
    fclose(f);
}

static std::string expand(const std::string& p) { return startsWith(p, "~") ? env("HOME") + p.substr(1) : p; }
static std::string twoPlaces(double v) { char b[64]; snprintf(b, sizeof b, "%.2f", v); return b; }

static int renderCmd(const std::string& file, const std::string& outIn, const std::string* section) {
    std::string path = expand(file);
    std::string out = outIn;
    if (out.empty()) { size_t dot = path.rfind('.'), slash = path.rfind('/'); out = (dot != std::string::npos && (slash == std::string::npos || dot > slash) ? path.substr(0, dot) : path) + ".wav"; }
    Song song = parse(file);
    for (auto& [ln, t] : song.errors) fprintf(stderr, "grinder: %s:%d: %s\n", file.c_str(), ln, t.c_str());
    std::vector<std::string> names;
    bool loop;
    if (section) names = {*section == "main" ? std::string() : *section}, loop = true;
    else names = song.arrangement(), loop = !(song.blocks.size() > 1);
    if (section && !song.block(names[0])) throw std::runtime_error("'NoneType' object has no attribute 'name'");
    auto [prog, peak] = assemble(song, names, nullptr, loop, true);
    writeWav(out, prog.audio);
    std::string tail;
    if (!loop) { tail = "song:"; for (auto& n : names) tail += " " + (n.empty() ? std::string("main") : n); }
    else tail = std::to_string(prog.bars.size()) + " bars";
    printf("%s  ·  %s s  ·  %s\n", out.c_str(), twoPlaces(double(prog.audio.size()) / SR).c_str(), tail.c_str());
    return 0;
}

static std::string safeName(const std::string& name) {          // re.sub(r"[^\w.-]", "_", name)
    std::string out;
    for (auto& c : codepoints(name)) {
        bool word = c.size() > 1 || isalnum((unsigned char)c[0]) || c[0] == '_' || c[0] == '.' || c[0] == '-';
        out += word ? c : "_";
    }
    return out;
}

static int stemsCmd(const std::string& file, const std::string& outIn) {
    std::string path = expand(file), out = outIn;
    if (out.empty()) {
        fs::path p(path);
        out = (p.parent_path() / (p.stem().string() + "-stems")).string();
    }
    Song song = parse(file);
    for (auto& [ln, t] : song.errors) fprintf(stderr, "grinder: %s:%d: %s\n", file.c_str(), ln, t.c_str());
    auto names = song.arrangement();
    std::vector<std::string> played, seen;
    for (auto& n : names) {
        if (std::find(seen.begin(), seen.end(), n) != seen.end()) continue;
        seen.push_back(n);
        for (auto& [i, b] : partOf(song, *song.block(n)).pats) {
            Inst* inst = find(song.insts, i);
            if (inst && !inst->broken && std::find(played.begin(), played.end(), i) == played.end()) played.push_back(i);
        }
    }
    bool loop = !(song.blocks.size() > 1);
    std::set<std::string> all(played.begin(), played.end());
    double peak = assemble(song, names, &all, loop, false).second;
    std::error_code ec;
    fs::create_directories(out, ec);
    for (auto& name : played) {
        std::set<std::string> one = {name};
        auto prog = assemble(song, names, &one, loop, false, peak).first;
        std::string p = (fs::path(out) / (safeName(name) + ".wav")).string();
        writeWav(p, prog.audio);
        printf("%s\n", p.c_str());
    }
    return 0;
}


// --------------------------------------------------------------------------- playback
// One player fed from here: a save (watch) or a switch read from stdin (control) is rendered on the side and takes over
// at the next bar line, at the same bar of the same section where it can, so editing never stops the music. With
// `ticks`, a line `bar N BARS AT_MS BAR_MS RUN_INDEX SECTION` for every bar as it is queued (AT_MS: when it is heard).
static volatile sig_atomic_t interrupted = 0;
static void onInterrupt(int) { interrupted = 1; }

static double nowSec() { return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(); }

static std::vector<std::string> streamCmd() {
    std::string custom = env("GRINDER_PLAYER");          // the tests send the sound to a file
    if (!custom.empty()) return {"sh", "-c", custom};
    std::string rate = std::to_string(SR);
    std::vector<std::vector<std::string>> cmds = {
        {"pw-play", "--raw", "--rate", rate, "--channels", "2", "--format", "s16", "--latency", "60ms", "-"},
        {"paplay", "--raw", "--rate=" + rate, "--channels=2", "--format=s16le", "--latency-msec=60"},
        {"aplay", "-q", "-t", "raw", "-f", "S16_LE", "-r", rate, "-c", "2", "-"},
        {"ffplay", "-nodisp", "-loglevel", "quiet", "-f", "s16le", "-ar", rate, "-ch_layout", "stereo", "-i", "-"}};
    for (auto& c : cmds)
        for (auto& d : split(env("PATH"), ':'))
            if (!d.empty() && access((d + "/" + c[0]).c_str(), X_OK) == 0) return c;
    return {};
}

static size_t landing(const Program& prog, const BarAt* old, size_t k) {
    if (!old) return 0;
    long best = -1;
    size_t bestDist = 0;
    for (size_t i = 0; i < prog.bars.size(); i++) {
        const BarAt& e = prog.bars[i];
        if (e.section != old->section || e.bar != old->bar % e.bars) continue;
        size_t d = e.index > old->index ? e.index - old->index : old->index - e.index;
        if (best < 0 || d < bestDist) best = long(i), bestDist = d;
    }
    if (best >= 0) return size_t(best);
    return k % std::max<size_t>(1, prog.bars.size());
}

struct Builder {
    std::string file;
    std::mutex lock;
    bool hasSection = false;
    std::string section;                                  // "" = the groundwork
    Program build() {
        Song song = parse(file);
        std::vector<std::string> names;
        bool has;
        std::string sec;
        { std::lock_guard<std::mutex> g(lock); has = hasSection; sec = section; }
        if (has) {
            if (!song.block(sec)) throw std::runtime_error("no section '" + sec + "'");
            names = {sec};
        } else names = song.arrangement();
        return assemble(song, names, nullptr, true, true).first;
    }
};

static double mtimeOf(const std::string& path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return -1;
    return double(st.st_mtim.tv_sec) + double(st.st_mtim.tv_nsec) * 1e-9;
}

static int streamPlay(Builder& b, bool watch, long long loops, bool ticks, bool control, const std::vector<std::string>& cmd) {
    const double LEAD = 0.2, LATENCY = 0.08;
    Program prog = b.build();
    std::string data = pcm(prog.audio);
    int fds[2];
    if (pipe(fds)) throw std::runtime_error("no pipe");
    pid_t player = fork();
    if (player == 0) {
        dup2(fds[0], 0);
        close(fds[0]); close(fds[1]);
        std::vector<char*> a;
        for (auto& c : cmd) a.push_back(const_cast<char*>(c.c_str()));
        a.push_back(nullptr);
        execvp(a[0], a.data());
        _exit(127);
    }
    close(fds[0]);
    int out = fds[1];
    std::mutex pendingLock;
    std::shared_ptr<Program> pending;
    auto rebuild = [&]() {
        try {
            auto fresh = std::make_shared<Program>(b.build());
            std::lock_guard<std::mutex> g(pendingLock);
            pending = fresh;
        } catch (const std::exception& e) {              // a half-typed script: keep playing the last good one
            fprintf(stderr, "grinder: %s\n", e.what());
            fflush(stderr);
        }
    };
    if (control)
        std::thread([&]() {
            char line[4096];
            while (fgets(line, sizeof line, stdin)) {
                auto words = splitWs(line);
                if (words.empty()) continue;
                if (words[0] == "song") { std::lock_guard<std::mutex> g(b.lock); b.hasSection = false; }
                else if (words[0] == "section" && words.size() > 1) { std::lock_guard<std::mutex> g(b.lock); b.hasSection = true; b.section = words[1] == "main" ? "" : words[1]; }
                else continue;
                std::thread(rebuild).detach();
            }
        }).detach();
    double mtime = mtimeOf(b.file), start = nowSec();
    size_t k = 0, pos = 0, written = 0, frames = prog.audio.size();
    long long rounds = 0;
    signal(SIGINT, onInterrupt);
    signal(SIGTERM, onInterrupt);
    bool broken = false;
    while (!interrupted) {
        int st;
        if (waitpid(player, &st, WNOHANG) == player) { player = -1; break; }
        if (watch) {
            double now = mtimeOf(b.file);
            if (now < 0) now = mtime;
            if (now != mtime) { mtime = now; std::thread(rebuild).detach(); }
        }
        double ahead = double(written) / SR - (nowSec() - start);
        if (ahead > LEAD) { usleep(useconds_t(std::min(0.02, ahead - LEAD) * 1e6)); continue; }
        if (k < prog.bars.size() && pos == prog.bars[k].frame) {
            std::shared_ptr<Program> fresh;
            { std::lock_guard<std::mutex> g(pendingLock); fresh = pending; pending.reset(); }
            if (fresh) {
                BarAt old = prog.bars[k];
                k = landing(*fresh, &old, k);
                prog = *fresh;
                data = pcm(prog.audio);
                frames = prog.audio.size();
                pos = prog.bars[k].frame;
                bool has;
                std::string sec;
                { std::lock_guard<std::mutex> g(b.lock); has = b.hasSection; sec = b.section; }
                printf("grinder: now %s · %zu bars · %s s\n", has ? ("looping " + (sec.empty() ? std::string("main") : sec)).c_str() : "the song",
                       prog.bars.size(), twoPlaces(double(frames) / SR).c_str());
                fflush(stdout);
            }
            if (ticks) {
                const BarAt& e = prog.bars[k];
                double atMs = (start + LATENCY + double(written) / SR) * 1000;
                printf("bar %lld %lld %.0f %.1f %zu %s\n", e.bar + 1, e.bars, atMs, double(e.frames) / SR * 1000, e.index, e.section.empty() ? "main" : e.section.c_str());
                fflush(stdout);
            }
            k++;
        }
        size_t nxt = k < prog.bars.size() ? prog.bars[k].frame : frames;
        size_t n = std::min<size_t>(2048, nxt > pos ? nxt - pos : 0);
        if (n > 0) {
            const char* p = data.data() + pos * 4;
            size_t left = n * 4;
            while (left > 0) {
                ssize_t w = ::write(out, p, left);
                if (w < 0) { if (errno == EINTR) continue; broken = true; break; }
                p += w, left -= size_t(w);
            }
            if (broken) break;
            pos += n, written += n;
        }
        if (pos >= frames) {
            rounds++;
            if ((loops && rounds >= loops) || !prog.looped) break;
            pos = 0, k = 0;
        }
    }
    close(out);
    bool finished = (loops && rounds >= loops) || !prog.looped;
    if (player > 0) {
        if (!finished || interrupted) kill(player, SIGTERM);
        int st;
        waitpid(player, &st, 0);                              // the last round plays out
    }
    if (interrupted) printf("\n");
    return 0;
}

static int playCmd(const std::string& file, bool watch, long long loops, bool ticks, bool control, const std::string* section) {
    Builder b;
    b.file = file;
    if (section) b.hasSection = true, b.section = *section == "main" ? "" : *section;
    Song song = parse(file);
    std::string what = "loop";
    if (song.blocks.size() > 1 && !section) {
        what = "song:";
        for (auto& n : song.arrangement()) what += " " + (n.empty() ? std::string("main") : n);
    }
    printf("grinder: %s · %s · ctrl-c to stop\n", file.c_str(), what.c_str());
    fflush(stdout);
    auto cmd = streamCmd();
    if (!cmd.empty()) return streamPlay(b, watch, loops, ticks, control, cmd);
    // no player that streams: one file, played again and again (a short gap between rounds)
    std::string runtime = env("XDG_RUNTIME_DIR");
    std::string out = (runtime.empty() ? std::string("/tmp") : runtime) + "/grinder-loop.wav";
    writeWav(out, b.build().audio);
    std::vector<std::vector<std::string>> players = {{"pw-play"}, {"paplay"}, {"ffplay", "-autoexit", "-nodisp", "-loglevel", "quiet"}, {"aplay", "-q"}};
    std::vector<std::string> pc;
    for (auto& c : players)
        for (auto& d : split(env("PATH"), ':'))
            if (pc.empty() && !d.empty() && access((d + "/" + c[0]).c_str(), X_OK) == 0) { pc = c; pc.push_back(out); }
    if (pc.empty()) { fprintf(stderr, "grinder: no player found (pw-play / paplay / ffplay / aplay)\n"); return 1; }
    signal(SIGINT, onInterrupt);
    double mtime = mtimeOf(file);
    long long plays = 0;
    while (!interrupted) {
        int child = spawn(pc, false);
        int st;
        while (waitpid(child, &st, WNOHANG) == 0 && !interrupted) {
            usleep(50000);
            if (watch && mtimeOf(file) != mtime) {
                mtime = mtimeOf(file);
                kill(child, SIGTERM);
                waitpid(child, &st, 0);
                try { writeWav(out, b.build().audio); printf("grinder: reloaded\n"); fflush(stdout); }
                catch (const std::exception& e) { fprintf(stderr, "grinder: %s\n", e.what()); }
                break;
            }
        }
        if (interrupted) { kill(child, SIGTERM); waitpid(child, &st, 0); printf("\n"); return 0; }
        plays++;
        if (loops && plays >= loops) return 0;
    }
    return 0;
}

// --------------------------------------------------------------------------- grid and show

static std::string hits(const std::string& pattern, long long steps) {
    auto cps = codepoints(pattern);
    std::string out;
    for (long long s = 0; s < steps; s++) {
        std::string c = cps.empty() ? "." : cps[size_t(s % (long long)cps.size())];
        out += c == "-" ? "." : c == "o" ? "x" : c == "O" ? "X" : c;
    }
    return out;
}

static js::Value real(double v) { js::Value x(v); return x; }

js::Value grid(Song& song) {
    js::Value sections = js::Value::array();
    for (auto& block : song.blocks) {
        Part part = partOf(song, block);
        js::Value rows = js::Value::array();
        for (auto& [name, bars] : part.pats) {
            const Inst* inst = find(song.insts, name);
            const auto* local = find(part.local, name);
            auto isLocal = [&](int key) { if (local) for (auto& [k, v] : *local) if (k == key) return v; return false; };
            js::Value cells = js::Value::array();
            Entry none;
            const Entry* base = barGet(bars, 0);
            if (!base) base = &none;
            for (long long b = 0; b < part.bars; b++) {
                int key = barGet(bars, int(b + 1)) ? int(b + 1) : 0;
                const Entry* e = barGet(bars, key);
                if (!e) e = &none;
                cells.push(js::Value::object().set("pattern", hits(e->pattern, part.steps)).set("line", e->line).set("own", key != 0)
                               .set("local", e->line ? isLocal(key) : false).set("computed", e->written != e->pattern));
            }
            const auto* mainFx = find(song.blocks[0].fx, name);
            double gain = 1.0;
            if (mainFx) if (const Value* g = find(*mainFx, "gain")) gain = g->ramp ? g->b : g->a;
            const int* fxLine = find(song.blocks[0].fxLines, name);
            rows.push(js::Value::object()
                          .set("name", name).set("kind", inst ? inst->kind : "").set("broken", !inst || inst->broken).set("bars", cells)
                          .set("base", base->line).set("baseLocal", base->line ? isLocal(0) : false)
                          .set("basePattern", hits(base->pattern, part.steps)).set("gain", real(gain)).set("fxLine", fxLine ? *fxLine : 0)
                          .set("muted", part.mute.count(name) > 0).set("mutedHere", block.mute.count(name) > 0)
                          .set("unmutedHere", block.unmute.count(name) > 0).set("solo", part.solo.count(name) > 0)
                          .set("soloHere", block.solo.count(name) > 0).set("audible", part.audible(name)));
        }
        std::vector<std::string> own;
        for (auto& [k, v] : block.values) own.push_back(k);
        std::sort(own.begin(), own.end());
        js::Value ownArr = js::Value::array();
        for (auto& k : own) ownArr.push(k);
        sections.push(js::Value::object()
                          .set("name", block.name).set("line", block.line).set("end", block.end).set("bpm", real(part.bpm))
                          .set("steps", part.steps).set("bars", part.bars).set("swing", real(part.swing))
                          .set("barSeconds", real(pyRound(part.stepSec() * double(part.steps), 4))).set("own", ownArr).set("rows", rows));
    }
    js::Value order = js::Value::array();
    double total = 0;
    for (auto& n : song.arrangement()) {
        std::string want = n == "main" ? "" : n;
        size_t i = 0;
        for (; i < song.blocks.size(); i++) if (song.blocks[i].name == want) break;
        const js::Value& s = sections[i];
        double seconds = pyRound(s["barSeconds"].n * s["bars"].n, 3);
        total = total + seconds;
        order.push(js::Value::object().set("name", n.empty() ? "main" : n).set("index", (long long)i).set("bars", s["bars"]).set("seconds", real(seconds)));
    }
    js::Value samples = js::Value::object();
    for (auto& [name, inst] : song.insts) {
        if (!inst.hasSample || inst.sample.empty()) continue;
        size_t len = inst.sample.size(), each = len / 160, extra = len % 160, at = 0;
        js::Value peaks = js::Value::array();
        for (size_t c = 0; c < 160; c++) {
            size_t n = each + (c < extra ? 1 : 0);
            double m = 0;
            bool any = n > 0;
            for (size_t k = 0; k < n; k++) m = k == 0 ? std::fabs(inst.sample[at + k]) : std::max(m, std::fabs(inst.sample[at + k]));
            at += n;
            peaks.push(real(any ? pyRound(m, 3) : 0.0));
        }
        const KV* chop = nullptr;
        for (auto b = song.blocks.rbegin(); b != song.blocks.rend() && !chop; ++b) chop = find(b->chops, name);
        samples.set(name, js::Value::object().set("peaks", peaks).set("seconds", real(pyRound(double(len) / SR, 3)))
                              .set("slices", chop ? pyInt(kvGet(*chop, "slices", "16")) : 0LL).set("mode", chop ? kvGet(*chop, "mode", "rand") : ""));
    }
    js::Value instruments = js::Value::array();
    for (auto& [n, i] : song.insts) instruments.push(js::Value::object().set("name", n).set("kind", i.kind).set("line", i.line));
    auto errs = song.errors;
    std::sort(errs.begin(), errs.end());
    js::Value errors = js::Value::array();
    for (auto& [ln, t] : errs) errors.push(js::Value::object().set("line", ln).set("text", t));
    js::Value songLines = js::Value::array();
    for (int l : song.songLines) songLines.push(l);
    const js::Value& main = sections[0];
    return js::Value::object()
        .set("seed", "\x01seed\x01").set("bpm", main["bpm"]).set("steps", main["steps"]).set("bars", main["bars"]).set("swing", main["swing"])
        .set("barSeconds", main["barSeconds"]).set("rows", main["rows"]).set("sections", sections).set("song", order)
        .set("songLines", songLines).set("isSong", song.blocks.size() > 1).set("songSeconds", real(pyRound(total, 3)))
        .set("samples", samples).set("instruments", instruments).set("errors", errors);
}

static std::string g(double v) { char b[64]; snprintf(b, sizeof b, "%g", v); return b; }
static std::string rjust(const std::string& s, size_t w) { size_t n = codepoints(s).size(); return n >= w ? s : std::string(w - n, ' ') + s; }

void show(Song& song) {
    for (auto& block : song.blocks) {
        Part part = partOf(song, block);
        printf("%s · bpm %s · %lld steps · %lld bars · swing %s\n", block.name.empty() ? "groundwork" : ("section " + block.name).c_str(),
               g(part.bpm).c_str(), part.steps, part.bars, g(part.swing).c_str());
        for (auto& [name, bars] : part.pats) {
            const Entry* base = barGet(bars, 0);
            std::string b = base ? base->pattern : "", dots;
            for (long long i = 0; i < part.steps; i++) dots += "·";
            printf("%s |%s|%s\n", rjust(name, 10).c_str(), (b.empty() ? dots : b).c_str(), part.audible(name) ? "" : "  (muted)");
            std::vector<std::pair<int, const Entry*>> sorted;
            for (auto& [k, e] : bars) sorted.push_back({k, &e});
            std::sort(sorted.begin(), sorted.end(), [](auto& x, auto& y) { return x.first < y.first; });
            for (auto& [k, e] : sorted) if (k) printf("%s |%s|\n", rjust("bar " + std::to_string(k), 10).c_str(), e->pattern.c_str());
        }
    }
    if (song.blocks.size() > 1) {
        std::string list;
        for (auto& n : song.arrangement()) list += (list.empty() ? "" : " ") + (n.empty() ? std::string("main") : n);
        printf("song: %s\n", list.c_str());
    }
}

int main(const std::vector<std::string>& args) {
    try {
        std::string action = args.empty() ? "" : args[0];
        if (action == "demo") { fputs(readFile(g_root + "/assets/grinder/demo.gr").c_str(), stdout); return 0; }
        if (action == "rng-test" && args.size() > 3) {      // a test hook: one of numpy's streams, for the parity check
            Rng r(bigWords(args[1]));
            long long n = strtoll(args[3].c_str(), nullptr, 10);
            if (args[2] == "shuffle") { std::vector<int> v; for (int i = 0; i < n; i++) v.push_back(i); r.shuffle(v); for (int x : v) printf("%d\n", x); return 0; }
            for (long long i = 0; i < n; i++) {
                if (args[2] == "normal") printf("%.17g\n", r.normal());
                else if (args[2] == "random") printf("%.17g\n", r.random());
                else if (args[2] == "integers") printf("%lld\n", r.integers(7 + i % 50));
                else if (args[2] == "mixed") { double a = r.normal(); long long b = r.integers(13); double c = r.uniform(-0.3, 0.3); printf("%.17g %lld %.17g\n", a, b, c); }
            }
            return 0;
        }
        if ((action == "play" || action == "watch") && args.size() > 1) {
            long long loops = 0;
            bool ticks = false, control = false, haveSection = false;
            std::string section;
            for (size_t i = 2; i < args.size(); i++) {
                if (args[i] == "--loops" && i + 1 < args.size()) loops = pyInt(args[++i]);
                else if (args[i] == "--section" && i + 1 < args.size()) { section = args[++i]; haveSection = true; }
                else if (args[i] == "--ticks") ticks = true;
                else if (args[i] == "--control") control = true;
            }
            return playCmd(args[1], action == "watch", loops, ticks, control, haveSection ? &section : nullptr);
        }
        if ((action == "render" || action == "stems") && args.size() > 1) {
            std::string out, section;
            bool haveSection = false;
            for (size_t i = 2; i < args.size(); i++) {
                if ((args[i] == "-o" || args[i] == "--out") && i + 1 < args.size()) out = args[++i];
                else if (args[i] == "--section" && i + 1 < args.size()) { section = args[++i]; haveSection = true; }
            }
            return action == "render" ? renderCmd(args[1], out, haveSection ? &section : nullptr) : stemsCmd(args[1], out);
        }
        if ((action == "grid" || action == "show") && args.size() > 1) {
            Song song = parse(args[1]);
            if (action == "grid") {                         // the seed is Python's int, of any size: written as digits
                std::string out = py::dumps(grid(song));
                const std::string mark = "\"\\u0001seed\\u0001\"";
                size_t at = out.find(mark);
                if (at != std::string::npos) out.replace(at, mark.size(), song.seed);
                printf("%s\n", out.c_str());
            }
            else {
                for (auto& [ln, t] : song.errors) fprintf(stderr, "grinder: %s:%d: %s\n", args[1].c_str(), ln, t.c_str());
                show(song);
            }
            return 0;
        }
    } catch (const std::exception& e) {
        fprintf(stderr, "grinder: %s\n", e.what());
        return 1;
    }
    fprintf(stderr, "usage: revish-helper grinder play|watch FILE [--section NAME] [--loops N] [--ticks] [--control] | render FILE [-o OUT]"
                    " [--section NAME] | stems FILE [-o DIR] | show|grid FILE | demo\n");
    return 2;
}

}  // namespace grinder
