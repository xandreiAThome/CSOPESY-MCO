#include "memory/memory_manager.hpp"
#include <algorithm>
#include <sstream>

MemoryManager &MemoryManager::get() {
  static MemoryManager instance;
  return instance;
}

void MemoryManager::init(size_t totalMem, size_t perFrame, size_t perProc) {
  std::lock_guard<std::mutex> lock(mtx);
  totalMemory = totalMem;
  frameSize = perFrame;
  procSize = perProc;
  if (frameSize > 0) {
    frames.assign(totalMemory / frameSize, "");
  } else {
    frames.clear();
  }
}

bool MemoryManager::allocate(const std::string &processName, size_t size) {
  std::lock_guard<std::mutex> lock(mtx);
  if (frameSize == 0)
    return false;

  // Check if process is already allocated to prevent duplicate allocation
  for (const auto &owner : frames) {
    if (owner == processName) {
      return true;
    }
  }

  size_t neededFrames = size / frameSize;
  if (neededFrames == 0)
    return false;

  size_t contiguousFree = 0;
  size_t startIdx = 0;
  bool found = false;

  // Find the first-fit run of free frames
  for (size_t i = 0; i < frames.size(); ++i) {
    if (frames[i].empty()) {
      if (contiguousFree == 0) {
        startIdx = i;
      }
      contiguousFree++;
      if (contiguousFree == neededFrames) {
        found = true;
        break;
      }
    } else {
      contiguousFree = 0;
    }
  }

  if (found) {
    for (size_t i = startIdx; i < startIdx + neededFrames; ++i) {
      frames[i] = processName;
    }
    return true;
  }

  return false;
}

void MemoryManager::release(const std::string &processName) {
  std::lock_guard<std::mutex> lock(mtx);
  for (auto &owner : frames) {
    if (owner == processName) {
      owner.clear();
    }
  }
}

size_t MemoryManager::getTotalExternalFragmentation() {
  std::lock_guard<std::mutex> lock(mtx);
  if (frameSize == 0)
    return 0;

  bool hasAllocated = false;
  for (const auto &owner : frames) {
    if (!owner.empty()) {
      hasAllocated = true;
      break;
    }
  }

  // Gaps only count if there is at least one active allocation in memory
  if (!hasAllocated)
    return 0;

  size_t fragmentation = 0;
  size_t contiguousFree = 0;

  for (const auto &owner : frames) {
    if (owner.empty()) {
      contiguousFree++;
    } else {
      if (contiguousFree > 0) {
        fragmentation += contiguousFree * frameSize;
        contiguousFree = 0;
      }
    }
  }

  if (contiguousFree > 0) {
    fragmentation += contiguousFree * frameSize;
  }

  return fragmentation;
}

std::string MemoryManager::visualize() {
  std::lock_guard<std::mutex> lock(mtx);
  if (frameSize == 0 || frames.empty())
    return "";

  // 1. Group frames into contiguous blocks
  std::vector<MemBlock> blocks;
  std::string currentOwner = "";
  size_t startIdx = 0;
  size_t count = 0;

  for (size_t i = 0; i < frames.size(); ++i) {
    if (frames[i] != currentOwner) {
      if (!currentOwner.empty() && count > 0) {
        blocks.push_back(
            {currentOwner, startIdx * frameSize, count * frameSize});
      }
      currentOwner = frames[i];
      startIdx = i;
      count = 0;
    }
    if (!currentOwner.empty()) {
      count++;
    }
  }
  if (!currentOwner.empty() && count > 0) {
    blocks.push_back({currentOwner, startIdx * frameSize, count * frameSize});
  }

  // 2. Collect and sort all unique boundary addresses
  std::vector<size_t> boundaries;
  boundaries.push_back(totalMemory);
  for (const auto &block : blocks) {
    boundaries.push_back(block.startAddr);
    boundaries.push_back(block.startAddr + block.size);
  }
  boundaries.push_back(0);

  std::sort(boundaries.begin(), boundaries.end(), std::greater<size_t>());
  boundaries.erase(std::unique(boundaries.begin(), boundaries.end()),
                   boundaries.end());

  // 3. Generate top-down visualization
  std::ostringstream ss;
  ss << "----end = " << totalMemory << "\n";

  for (size_t i = 0; i < boundaries.size(); ++i) {
    size_t addr = boundaries[i];
    if (addr == 0) {
      ss << "---start = 0\n";
    } else {
      if (addr != totalMemory) {
        ss << addr << "\n";
      }

      size_t nextAddr = boundaries[i + 1];
      std::string occupiedBy = "";
      for (const auto &block : blocks) {
        if (block.startAddr == nextAddr &&
            (block.startAddr + block.size) == addr) {
          occupiedBy = block.processName;
          break;
        }
      }

      if (!occupiedBy.empty()) {
        ss << "\n" << occupiedBy << "\n\n";
      } else {
        ss << "\n";
        if (nextAddr > 0) {
          ss << "\n";
        }
      }
    }
  }

  return ss.str();
}

size_t MemoryManager::getProcessCount() {
  std::lock_guard<std::mutex> lock(mtx);
  size_t count = 0;
  std::string lastOwner = "";
  for (const auto &owner : frames) {
    if (owner != lastOwner) {
      if (!owner.empty()) {
        count++;
      }
      lastOwner = owner;
    }
  }
  return count;
}

size_t MemoryManager::getTotalFreeMemory() {
  std::lock_guard<std::mutex> lock(mtx);
  size_t freeFrames = 0;
  for (const auto &owner : frames) {
    if (owner.empty()) {
      freeFrames++;
    }
  }
  return freeFrames * frameSize;
}

std::vector<MemBlock> MemoryManager::getProcessAddresses() {
  std::lock_guard<std::mutex> lock(mtx);
  std::vector<MemBlock> blocks;
  if (frameSize == 0)
    return blocks;

  std::string currentOwner = "";
  size_t startIdx = 0;
  size_t count = 0;

  for (size_t i = 0; i < frames.size(); ++i) {
    if (frames[i] != currentOwner) {
      if (!currentOwner.empty() && count > 0) {
        blocks.push_back(
            {currentOwner, startIdx * frameSize, count * frameSize});
      }
      currentOwner = frames[i];
      startIdx = i;
      count = 0;
    }
    if (!currentOwner.empty()) {
      count++;
    }
  }

  if (!currentOwner.empty() && count > 0) {
    blocks.push_back({currentOwner, startIdx * frameSize, count * frameSize});
  }

  return blocks;
}
