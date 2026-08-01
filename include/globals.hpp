#pragma once
#include <atomic>
#include <cstddef>

enum SchedulerType { FCFS, RR };

struct Globals {
  // config.txt
  int numCpu;
  SchedulerType scheduler;
  int quantumCycles;
  int batchProcessFreq;
  int minIns;
  int maxIns;
  int delayPerExec;
  size_t maxOverallMem;
  size_t memPerFrame;
  size_t minMemPerProc;
  size_t maxMemPerProc;

  std::atomic<bool> running{true};

  // updates per frame
  std::atomic<unsigned long long> cpuCycles = 0;

  static Globals &get();
  bool init();
};