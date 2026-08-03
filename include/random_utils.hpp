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
inline uint32_t randPowerOfTwo(uint32_t cap) {
    constexpr uint32_t minValue = 1u << 6;   // 64
    constexpr uint32_t maxValue = 1u << 16;  // 65536

    if (cap < minValue) {
        throw std::invalid_argument(
            "randPowerOfTwo: cap must be at least 64"
        );
    }

    cap = std::min(cap, maxValue);

    uint32_t maxExponent = 6;

    while (
        maxExponent < 16 &&
        (1u << (maxExponent + 1)) <= cap
        )
    {
        ++maxExponent;
    }

    const uint32_t exponent =
        std::uniform_int_distribution<uint32_t>{ 6, maxExponent }(threadRng());

    return 1u << exponent;
}