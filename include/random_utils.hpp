#pragma once
#include <algorithm>
#include <random>

inline std::mt19937 &threadRng() {
  thread_local std::mt19937 rng{std::random_device{}()};
  return rng;
}

// Drop-in replacement for (std::rand() % n)
inline int randInt(int n) {
  return std::uniform_int_distribution<int>{0, n - 1}(threadRng());
}

// Random even memory address
inline uint32_t randAddr(uint32_t max) {
    if (max < 2) {
        return 0; // no positive even value below max
    }

    return std::uniform_int_distribution<uint32_t>{
        0, (max - 1) / 2
    }(threadRng()) * 2;
}

// Random power of two within range [minCap, maxCap]
inline uint32_t randPowerOfTwo(uint32_t minCap, uint32_t maxCap) {
    if (minCap > maxCap) {
        std::swap(minCap, maxCap);
    }

    if (minCap == 0) minCap = 1;
    if (maxCap == 0) maxCap = 1;

    uint32_t minExponent = 0;
    while (minExponent < 31 && (1u << minExponent) < minCap) {
        ++minExponent;
    }

    uint32_t maxExponent = 31;
    while (maxExponent > 0 && (1u << maxExponent) > maxCap) {
        --maxExponent;
    }

    if (minExponent > maxExponent) {
        minExponent = maxExponent;
    }

    const uint32_t exponent =
        std::uniform_int_distribution<uint32_t>{
            minExponent,
            maxExponent
    }(threadRng());

    return 1u << exponent;
}