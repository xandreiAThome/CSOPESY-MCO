#pragma once

#include "memory/imemory_allocator.hpp"
#include <string>
#include <memory>
#include <mutex>
#include <unordered_map>

// Facade over a concrete IMemoryAllocator. The scheduler talks to memory in
// terms of process names; this class owns the name <-> allocator-handle mapping
// and forwards the actual work to the selected allocation strategy (flat or
// paging). It never implements allocation policy itself.
class MemoryManager {
private:
    std::unique_ptr<IMemoryAllocator> allocator;
    std::unordered_map<std::string, void*> handles; // process name -> allocator handle
    size_t totalMemory = 0;
    size_t frameSize = 0;
    size_t procSize = 0;
    std::mutex mtx;

    MemoryManager() = default;

public:
    MemoryManager(const MemoryManager&) = delete;
    MemoryManager& operator=(const MemoryManager&) = delete;
    MemoryManager(MemoryManager&&) = delete;
    MemoryManager& operator=(MemoryManager&&) = delete;

    static MemoryManager& get();

    void init(size_t totalMem, size_t perFrame, size_t perProc,
              IMemoryAllocator::MemoryAllocatorType type =
                  IMemoryAllocator::PAGING);

    // Ensure `processName` has `size` bytes resident. Returns false only if the
    // request cannot be satisfied (memory full with nothing evictable).
    bool allocate(const std::string& processName, size_t size);
    void release(const std::string& processName);

    // A single coherent view of memory, captured under one lock so the numbers
    // and the visualization all describe the same instant (the scheduler runs
    // on other threads and mutates memory continuously).
    struct MemorySnapshot {
        size_t processCount = 0;
        size_t externalFragmentation = 0;
        size_t numPagedIn = 0;
        size_t numPagedOut = 0;
        std::string visualization;
    };
    MemorySnapshot snapshot();

    // Reporting pass-throughs (each takes the lock independently — prefer
    // snapshot() when several values must agree).
    std::string visualize();
    size_t getProcessCount();
    size_t getTotalExternalFragmentation();
    size_t getTotalFreeMemory();
    size_t getNumPagedIn();
    size_t getNumPagedOut();
};
