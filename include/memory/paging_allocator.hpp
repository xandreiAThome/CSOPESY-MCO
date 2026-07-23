#pragma once

#include "memory/imemory_allocator.hpp"
#include <vector>
#include <string>
#include <unordered_map>
#include <set>
#include <deque>
#include <cstdint>

// Demand-paging allocator with a flat backing store.
//
// Physical memory is a fixed array of equal-size frames. Each process gets a
// page table mapping its logical pages to physical frames (or to the backing
// store when evicted). Allocations need NOT be contiguous, which is what lets
// paging eliminate external fragmentation entirely. When no free frame is
// available, a FIFO victim page is written out to the backing store to make
// room, and it is paged back in on the next access() to its owner.
class PagingAllocator : public IMemoryAllocator {
public:
    PagingAllocator(size_t totalMem, size_t frameSize);

    void* allocate(size_t size) override;
    void deallocate(void* ptr) override;
    std::string visualizeMemory() override;

    void setOwner(void* ptr, const std::string& owner) override;
    bool access(void* ptr) override;

    size_t getProcessCount() override;
    size_t getTotalExternalFragmentation() override; // always 0 for paging
    size_t getTotalFreeMemory() override;
    size_t getNumPagedIn() override;
    size_t getNumPagedOut() override;

private:
    // One entry per logical page of a process.
    struct PageTableEntry {
        int frameNumber = -1;    // physical frame index, or -1 when not resident
        bool valid = false;      // resident in a physical frame
        bool onBackingStore = false; // currently swapped out to disk
    };

    // Reverse map for a physical frame: which page of which process it holds.
    struct Frame {
        uint64_t owner = 0;      // handle id, 0 = free
        size_t pageNumber = 0;
    };

    size_t frameSize;
    size_t numFrames;

    std::vector<Frame> frames;
    std::unordered_map<uint64_t, std::vector<PageTableEntry>> pageTables; // handle -> page table
    std::unordered_map<uint64_t, std::string> handleName;                 // handle -> process name
    std::deque<std::pair<uint64_t, size_t>> fifo;                         // (owner, page) load order for eviction

    // Backing store: the set of (owner, page) pairs currently swapped out. It is
    // mirrored to a file so the "disk" contents can be inspected.
    std::set<std::pair<uint64_t, size_t>> backingStore;

    size_t numPagedIn = 0;
    size_t numPagedOut = 0;

    uint64_t nextHandle = 1;

    int findFreeFrame() const;
    int evictOneFrame();                      // returns a now-free frame index, pages a victim out
    void writeBackingStoreFile();             // mirror backingStore set to disk

    static constexpr const char* kBackingStoreFile = "csopesy-backing-store.txt";
};
