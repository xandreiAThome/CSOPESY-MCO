#pragma once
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

// Random power of two from 2^6 to 2^16
inline uint32_t randPowerOfTwo(uint32_t minCap, uint32_t maxCap) {
    constexpr uint32_t absoluteMin = 1u << 6;   // 64
    constexpr uint32_t absoluteMax = 1u << 16;  // 65536

    minCap = std::max(minCap, absoluteMin);
    maxCap = std::min(maxCap, absoluteMax);

    if (minCap > maxCap) {
        throw std::invalid_argument(
            "randPowerOfTwo: minCap must not exceed maxCap"
        );
    }

    uint32_t minExponent = 6;
    while ((1u << minExponent) < minCap) {
        ++minExponent;
    }

    uint32_t maxExponent = 16;
    while ((1u << maxExponent) > maxCap) {
        --maxExponent;
    }

    if (minExponent > maxExponent) {
        throw std::invalid_argument(
            "randPowerOfTwo: no power of two exists within the given range"
        );
    }

    const uint32_t exponent =
        std::uniform_int_distribution<uint32_t>{
            minExponent,
            maxExponent
    }(threadRng());

    return 1u << exponent;
}