#pragma once

#include <string>
#include <cstddef>

// Abstract memory-allocation strategy. The three pure-virtual methods below are
// the core contract (as specified by the exercise). Everything else is a
// non-pure "simulator support" hook with a sensible default so that a concrete
// allocator only overrides what is relevant to it (e.g. the flat allocator has
// no notion of paging in/out, so it inherits the 0 defaults).
class IMemoryAllocator {
public:
    enum MemoryAllocatorType {
        FLAT_MEMORY_ALLOCATOR,
        PAGING,
    };

    virtual ~IMemoryAllocator() = default;

    // ---- Core contract ----
    // Reserve `size` bytes and return an opaque handle identifying the
    // allocation, or nullptr on failure. deallocate() frees a handle returned
    // by allocate(). visualizeMemory() renders the current memory layout.
    virtual void* allocate(size_t size) = 0;
    virtual void deallocate(void* ptr) = 0;
    virtual std::string visualizeMemory() = 0;

    // ---- Simulator support hooks (non-pure; default no-op) ----
    // Associate a human-readable owner (process name) with a returned handle so
    // the visualization can label frames/blocks by process.
    virtual void setOwner(void* /*ptr*/, const std::string& /*owner*/) {}

    // Ensure a previously-allocated handle is fully resident, paging back in any
    // pages that were evicted to the backing store while the process was idle.
    // Returns false only if it cannot be made resident. Flat memory is always
    // resident, so the default just reports success.
    virtual bool access(void* /*ptr*/) { return true; }

    // ---- Reporting hooks ----
    virtual size_t getProcessCount() { return 0; }
    virtual size_t getTotalExternalFragmentation() { return 0; }
    virtual size_t getTotalFreeMemory() { return maximumSize - currentAllocatedSize; }
    virtual size_t getNumPagedIn() { return 0; }
    virtual size_t getNumPagedOut() { return 0; }

    MemoryAllocatorType getType() const { return memoryAllocatorType; }

protected:
    MemoryAllocatorType memoryAllocatorType;

    // A contiguous, variable-length region [start, start + size). This is the
    // right abstraction for the flat allocator (see FlatMemoryAllocator), but is
    // deliberately unused by PagingAllocator, which tracks fixed-size,
    // non-contiguous frames via a page table instead.
    struct MemoryBlock {
        size_t start;
        size_t size;

        bool operator<(const MemoryBlock& other) const {
            return start < other.start;
        }
    };

    size_t maximumSize = 0;
    size_t currentAllocatedSize = 0;
};
