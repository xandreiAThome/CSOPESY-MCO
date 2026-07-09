#pragma once

#include <string>
#include <vector>
#include <mutex>

struct MemBlock {
    std::string processName;
    size_t startAddr;
    size_t size;
};

class MemoryManager {
private:
    std::vector<std::string> frames; // Flat memory model: frames[i] contains owner process name, or "" if free
    size_t totalMemory = 0;          // = maxOverallMem
    size_t procSize = 0;             // = memPerProc
    size_t frameSize = 0;            // = memPerFrame
    std::mutex mtx;

    // Private constructor for Singleton
    MemoryManager() = default;

public:
    // Delete copy/move constructors and assignment operators
    MemoryManager(const MemoryManager&) = delete;
    MemoryManager& operator=(const MemoryManager&) = delete;
    MemoryManager(MemoryManager&&) = delete;
    MemoryManager& operator=(MemoryManager&&) = delete;

    static MemoryManager& get();

    void init(size_t totalMem, size_t perFrame, size_t perProc);

    bool allocate(const std::string& processName, size_t size);
    void release(const std::string& processName);

    size_t getTotalExternalFragmentation();
    std::string visualize();

    size_t getProcessCount();
    size_t getTotalFreeMemory();
    std::vector<MemBlock> getProcessAddresses();
};
