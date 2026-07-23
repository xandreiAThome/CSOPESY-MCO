#pragma once

#include "memory/imemory_allocator.hpp"
#include <vector>
#include <string>
#include <unordered_map>
#include <cstdint>

// Contiguous, first-fit flat memory model. A single allocation occupies a run
// of adjacent frames; occupancy is tracked per-frame by owning handle. This is
// the original memory model, refactored behind the IMemoryAllocator interface.
class FlatMemoryAllocator : public IMemoryAllocator {
public:
    FlatMemoryAllocator(size_t totalMem, size_t frameSize);

    void* allocate(size_t size) override;
    void deallocate(void* ptr) override;
    std::string visualizeMemory() override;

    void setOwner(void* ptr, const std::string& owner) override;

    size_t getProcessCount() override;
    size_t getTotalExternalFragmentation() override;
    size_t getTotalFreeMemory() override;

private:
    size_t frameSize;
    std::vector<uint64_t> frameOwner;                    // handle id per frame, 0 = free
    std::unordered_map<uint64_t, std::string> handleName; // handle id -> process name
    uint64_t nextHandle = 1;
};
