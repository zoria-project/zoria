// pyrandom.hpp — Python's random.Random (CPython's _randommodule.c and random.py): the Mersenne Twister seeded from an
// int the way CPython seeds it, and the few draws the asset builders make (random, randrange, randint, uniform,
// choice), so a seeded picture comes out with the very same clouds, bubbles and windows.
#pragma once
#include <cstdint>
#include <stdexcept>
#include <vector>

class PyRandom {
public:
    explicit PyRandom(long long seed) {
        unsigned long long n = seed < 0 ? 0ULL - (unsigned long long)seed : (unsigned long long)seed;
        std::vector<uint32_t> key;
        while (n) { key.push_back(uint32_t(n & 0xffffffffu)); n >>= 32; }
        if (key.empty()) key.push_back(0);
        initByArray(key);
    }
    double random() {                                         // 53 random bits, as random_random() makes them
        uint32_t a = next() >> 5, b = next() >> 6;
        return (a * 67108864.0 + b) * (1.0 / 9007199254740992.0);
    }
    uint32_t getrandbits(int k) { return k <= 0 ? 0 : next() >> (32 - k); }   // k <= 32
    long long randbelow(long long n) {
        int k = 0;
        for (long long v = n; v; v >>= 1) k++;
        long long r = getrandbits(k);
        while (r >= n) r = getrandbits(k);
        return r;
    }
    long long randrange(long long stop) { return randbelow(stop); }
    long long randrange(long long start, long long stop, long long step = 1) {
        long long width = stop - start;
        if (step == 1) {
            if (width <= 0) throw std::invalid_argument("empty range for randrange");
            return start + randbelow(width);
        }
        long long n = step > 0 ? floordiv(width + step - 1, step) : floordiv(width + step + 1, step);
        if (n <= 0) throw std::invalid_argument("empty range for randrange");
        return start + step * randbelow(n);
    }
    long long randint(long long a, long long b) { return randrange(a, b + 1); }
    double uniform(double a, double b) { return a + (b - a) * random(); }
    template <class T> const T& choice(const std::vector<T>& seq) { return seq[size_t(randbelow((long long)seq.size()))]; }

private:
    static const int N = 624, M = 397;
    uint32_t mt[N];
    int mti = N + 1;

    static long long floordiv(long long a, long long b) { long long q = a / b; return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q; }
    void initGenrand(uint32_t s) {
        mt[0] = s;
        for (mti = 1; mti < N; mti++) mt[mti] = 1812433253U * (mt[mti - 1] ^ (mt[mti - 1] >> 30)) + uint32_t(mti);
    }
    void initByArray(const std::vector<uint32_t>& key) {
        initGenrand(19650218U);
        size_t i = 1, j = 0, len = key.size();
        for (size_t k = N > len ? N : len; k; k--) {
            mt[i] = (mt[i] ^ ((mt[i - 1] ^ (mt[i - 1] >> 30)) * 1664525U)) + key[j] + uint32_t(j);
            i++, j++;
            if (i >= N) { mt[0] = mt[N - 1]; i = 1; }
            if (j >= len) j = 0;
        }
        for (size_t k = N - 1; k; k--) {
            mt[i] = (mt[i] ^ ((mt[i - 1] ^ (mt[i - 1] >> 30)) * 1566083941U)) - uint32_t(i);
            i++;
            if (i >= N) { mt[0] = mt[N - 1]; i = 1; }
        }
        mt[0] = 0x80000000U;
    }
    uint32_t next() {
        static const uint32_t mag01[2] = {0x0U, 0x9908b0dfU};
        uint32_t y;
        if (mti >= N) {
            int kk;
            for (kk = 0; kk < N - M; kk++) {
                y = (mt[kk] & 0x80000000U) | (mt[kk + 1] & 0x7fffffffU);
                mt[kk] = mt[kk + M] ^ (y >> 1) ^ mag01[y & 0x1U];
            }
            for (; kk < N - 1; kk++) {
                y = (mt[kk] & 0x80000000U) | (mt[kk + 1] & 0x7fffffffU);
                mt[kk] = mt[kk + (M - N)] ^ (y >> 1) ^ mag01[y & 0x1U];
            }
            y = (mt[N - 1] & 0x80000000U) | (mt[0] & 0x7fffffffU);
            mt[N - 1] = mt[M - 1] ^ (y >> 1) ^ mag01[y & 0x1U];
            mti = 0;
        }
        y = mt[mti++];
        y ^= (y >> 11);
        y ^= (y << 7) & 0x9d2c5680U;
        y ^= (y << 15) & 0xefc60000U;
        y ^= (y >> 18);
        return y;
    }
};
