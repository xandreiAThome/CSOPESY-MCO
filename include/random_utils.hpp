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