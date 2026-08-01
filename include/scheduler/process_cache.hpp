#pragma once

#include <string>
#include <vector>
struct ProcessCache {
  int pid;
  std::string name;
  int coreId;
  int executedInstructions;
  int totalInstructions;
  std::vector<std::string> logs;

  // Access violation tracking
  bool accessViolation = false;
  std::string violationAddress;
  std::string violationTimestamp;
};