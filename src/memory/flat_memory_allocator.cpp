#include "memory/flat_memory_allocator.hpp"
#include <algorithm>
#include <sstream>

namespace {
// The returned void* is a symbolic handle, not a real address. We stash the
// per-allocation id inside the pointer value so deallocate()/setOwner() can map
// back to it. Handle id 0 is reserved to mean "no allocation" (nullptr).
inline void* toHandle(uint64_t id) {
    return reinterpret_cast<void*>(static_cast<uintptr_t>(id));
}
inline uint64_t toId(void* p) {
    return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(p));
}
} // namespace

FlatMemoryAllocator::FlatMemoryAllocator(size_t totalMem, size_t frameSize)
    : frameSize(frameSize) {
    memoryAllocatorType = FLAT_MEMORY_ALLOCATOR;
    maximumSize = totalMem;
    currentAllocatedSize = 0;
    if (frameSize > 0) {
        frameOwner.assign(totalMem / frameSize, 0);
    }
}

void* FlatMemoryAllocator::allocate(size_t size) {
    if (frameSize == 0 || size == 0) {
        return nullptr;
    }

    // Round up to whole frames (fixes the original silent-truncation bug where
    // a non-frame-aligned size under-allocated by one frame).
    size_t neededFrames = (size + frameSize - 1) / frameSize;

    // First-fit search for a contiguous run of free frames.
    size_t contiguousFree = 0;
    size_t startIdx = 0;
    bool found = false;
    for (size_t i = 0; i < frameOwner.size(); ++i) {
        if (frameOwner[i] == 0) {
            if (contiguousFree == 0) {
                startIdx = i;
            }
            if (++contiguousFree == neededFrames) {
                found = true;
                break;
            }
        } else {
            contiguousFree = 0;
        }
    }

    if (!found) {
        return nullptr;
    }

    uint64_t id = nextHandle++;
    for (size_t i = startIdx; i < startIdx + neededFrames; ++i) {
        frameOwner[i] = id;
    }
    currentAllocatedSize += neededFrames * frameSize;
    return toHandle(id);
}

void FlatMemoryAllocator::deallocate(void* ptr) {
    uint64_t id = toId(ptr);
    if (id == 0) {
        return;
    }
    size_t freed = 0;
    for (auto& owner : frameOwner) {
        if (owner == id) {
            owner = 0;
            ++freed;
        }
    }
    currentAllocatedSize -= freed * frameSize;
    handleName.erase(id);
}

void FlatMemoryAllocator::setOwner(void* ptr, const std::string& owner) {
    uint64_t id = toId(ptr);
    if (id != 0) {
        handleName[id] = owner;
    }
}

size_t FlatMemoryAllocator::getProcessCount() {
    size_t count = 0;
    uint64_t last = 0;
    for (uint64_t owner : frameOwner) {
        if (owner != last) {
            if (owner != 0) {
                ++count;
            }
            last = owner;
        }
    }
    return count;
}

size_t FlatMemoryAllocator::getTotalExternalFragmentation() {
    if (frameSize == 0) {
        return 0;
    }
    bool hasAllocated =
        std::any_of(frameOwner.begin(), frameOwner.end(),
                    [](uint64_t o) { return o != 0; });
    if (!hasAllocated) {
        return 0;
    }

    size_t fragmentation = 0;
    for (uint64_t owner : frameOwner) {
        if (owner == 0) {
            fragmentation += frameSize;
        }
    }
    return fragmentation;
}

size_t FlatMemoryAllocator::getTotalFreeMemory() {
    size_t freeFrames = 0;
    for (uint64_t owner : frameOwner) {
        if (owner == 0) {
            ++freeFrames;
        }
    }
    return freeFrames * frameSize;
}

std::string FlatMemoryAllocator::visualizeMemory() {
    if (frameSize == 0 || frameOwner.empty()) {
        return "";
    }

    // Group contiguous same-owner frames into blocks.
    std::vector<MemoryBlock> blocks;
    std::vector<std::string> blockNames;
    uint64_t currentOwner = 0;
    size_t startIdx = 0;
    size_t count = 0;

    auto flush = [&]() {
        if (currentOwner != 0 && count > 0) {
            blocks.push_back({startIdx * frameSize, count * frameSize});
            auto it = handleName.find(currentOwner);
            blockNames.push_back(it != handleName.end() ? it->second : "?");
        }
    };

    for (size_t i = 0; i < frameOwner.size(); ++i) {
        if (frameOwner[i] != currentOwner) {
            flush();
            currentOwner = frameOwner[i];
            startIdx = i;
            count = 0;
        }
        if (currentOwner != 0) {
            ++count;
        }
    }
    flush();

    // Top-down memory map, high address first.
    std::ostringstream ss;
    ss << "----end = " << maximumSize << "\n";
    for (auto it = blocks.rbegin(); it != blocks.rend(); ++it) {
        size_t idx = static_cast<size_t>(std::distance(blocks.rbegin(), it));
        const MemoryBlock& b = *it;
        ss << (b.start + b.size) << "\n";
        ss << blockNames[blockNames.size() - 1 - idx] << "\n";
        ss << b.start << "\n\n";
    }
    ss << "----start = 0\n";
    return ss.str();
}
