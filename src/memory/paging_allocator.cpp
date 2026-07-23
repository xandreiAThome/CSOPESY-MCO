#include "memory/paging_allocator.hpp"
#include <fstream>
#include <sstream>

namespace {
inline void* toHandle(uint64_t id) {
    return reinterpret_cast<void*>(static_cast<uintptr_t>(id));
}
inline uint64_t toId(void* p) {
    return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(p));
}
} // namespace

PagingAllocator::PagingAllocator(size_t totalMem, size_t frameSize)
    : frameSize(frameSize) {
    memoryAllocatorType = PAGING;
    maximumSize = totalMem;
    currentAllocatedSize = 0;
    numFrames = (frameSize > 0) ? (totalMem / frameSize) : 0;
    frames.assign(numFrames, Frame{});
    // Start the simulated disk empty.
    std::ofstream(kBackingStoreFile, std::ios::trunc).close();
}

int PagingAllocator::findFreeFrame() const {
    for (size_t i = 0; i < frames.size(); ++i) {
        if (frames[i].owner == 0) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// FIFO page replacement: the oldest-loaded resident page is written out to the
// backing store, and its frame is returned free for reuse.
int PagingAllocator::evictOneFrame() {
    while (!fifo.empty()) {
        auto victim = fifo.front();
        fifo.pop_front();

        uint64_t owner = victim.first;
        size_t page = victim.second;

        auto ptIt = pageTables.find(owner);
        if (ptIt == pageTables.end() || page >= ptIt->second.size()) {
            continue; // stale entry (process freed) — skip
        }
        PageTableEntry& pte = ptIt->second[page];
        if (!pte.valid) {
            continue; // already evicted/freed — skip
        }

        int frame = pte.frameNumber;
        // Swap the victim out to disk.
        pte.valid = false;
        pte.frameNumber = -1;
        pte.onBackingStore = true;
        backingStore.insert({owner, page});
        writeBackingStoreFile();
        ++numPagedOut;

        frames[frame] = Frame{};
        return frame;
    }
    return -1; // nothing evictable (should not happen while frames exist)
}

void* PagingAllocator::allocate(size_t size) {
    if (frameSize == 0 || numFrames == 0 || size == 0) {
        return nullptr;
    }

    size_t numPages = (size + frameSize - 1) / frameSize;
    // A single process cannot be more than fully resident than physical memory.
    if (numPages > numFrames) {
        return nullptr;
    }

    uint64_t id = nextHandle++;
    std::vector<PageTableEntry> pt(numPages);

    for (size_t p = 0; p < numPages; ++p) {
        int frame = findFreeFrame();
        if (frame < 0) {
            frame = evictOneFrame(); // make room by paging a victim out
        }
        frames[frame] = Frame{id, p};
        pt[p].frameNumber = frame;
        pt[p].valid = true;
        pt[p].onBackingStore = false;
        fifo.push_back({id, p});
    }

    pageTables[id] = std::move(pt);
    currentAllocatedSize += numPages * frameSize;
    return toHandle(id);
}

// Called when a previously-allocated process is scheduled again. Any of its
// pages that were evicted while it was idle are demanded back into frames,
// evicting other victims as needed.
bool PagingAllocator::access(void* ptr) {
    uint64_t id = toId(ptr);
    auto ptIt = pageTables.find(id);
    if (ptIt == pageTables.end()) {
        return false;
    }

    std::vector<PageTableEntry>& pt = ptIt->second;
    for (size_t p = 0; p < pt.size(); ++p) {
        PageTableEntry& pte = pt[p];
        if (pte.valid) {
            continue; // already resident
        }
        // Page fault: bring this page back from the backing store.
        int frame = findFreeFrame();
        if (frame < 0) {
            frame = evictOneFrame();
        }
        frames[frame] = Frame{id, p};
        pte.frameNumber = frame;
        pte.valid = true;
        pte.onBackingStore = false;
        backingStore.erase({id, p});
        writeBackingStoreFile();
        ++numPagedIn;
        fifo.push_back({id, p});
    }
    return true;
}

void PagingAllocator::deallocate(void* ptr) {
    uint64_t id = toId(ptr);
    auto ptIt = pageTables.find(id);
    if (ptIt == pageTables.end()) {
        return;
    }

    std::vector<PageTableEntry>& pt = ptIt->second;
    for (size_t p = 0; p < pt.size(); ++p) {
        PageTableEntry& pte = pt[p];
        if (pte.valid && pte.frameNumber >= 0) {
            frames[pte.frameNumber] = Frame{}; // release the physical frame
        }
        if (pte.onBackingStore) {
            backingStore.erase({id, p});      // drop its slot on disk
        }
    }
    currentAllocatedSize -= pt.size() * frameSize;

    // Drop any FIFO entries still referencing this process.
    for (auto it = fifo.begin(); it != fifo.end();) {
        it = (it->first == id) ? fifo.erase(it) : std::next(it);
    }

    pageTables.erase(ptIt);
    handleName.erase(id);
    writeBackingStoreFile();
}

void PagingAllocator::setOwner(void* ptr, const std::string& owner) {
    uint64_t id = toId(ptr);
    if (id != 0) {
        handleName[id] = owner;
    }
}

void PagingAllocator::writeBackingStoreFile() {
    std::ofstream out(kBackingStoreFile, std::ios::trunc);
    if (!out.is_open()) {
        return;
    }
    out << "==== CSOPESY Backing Store (swapped-out pages) ====\n";
    for (const auto& entry : backingStore) {
        auto it = handleName.find(entry.first);
        std::string name = (it != handleName.end()) ? it->second : "?";
        out << name << " page " << entry.second << "\n";
    }
}

size_t PagingAllocator::getProcessCount() {
    return pageTables.size();
}

size_t PagingAllocator::getTotalExternalFragmentation() {
    // Paging has no external fragmentation: any free frame can satisfy any page.
    return 0;
}

size_t PagingAllocator::getTotalFreeMemory() {
    size_t freeFrames = 0;
    for (const auto& f : frames) {
        if (f.owner == 0) {
            ++freeFrames;
        }
    }
    return freeFrames * frameSize;
}

size_t PagingAllocator::getNumPagedIn() { return numPagedIn; }
size_t PagingAllocator::getNumPagedOut() { return numPagedOut; }

std::string PagingAllocator::visualizeMemory() {
    std::ostringstream ss;

    size_t usedFrames = 0;
    for (const auto& f : frames) {
        if (f.owner != 0) {
            ++usedFrames;
        }
    }

    ss << "Paging: " << numFrames << " frames of " << frameSize << " bytes each\n";
    ss << "Frames in use: " << usedFrames << " / " << numFrames << "\n";
    ss << "Pages on backing store: " << backingStore.size() << "\n\n";

    // Per-process residency summary (resident pages vs. swapped-out pages).
    ss << "Per-process pages (resident / swapped-out):\n";
    for (const auto& kv : pageTables) {
        auto nameIt = handleName.find(kv.first);
        std::string name = (nameIt != handleName.end()) ? nameIt->second : "?";
        size_t resident = 0, swapped = 0;
        for (const auto& pte : kv.second) {
            if (pte.valid) {
                ++resident;
            } else if (pte.onBackingStore) {
                ++swapped;
            }
        }
        ss << "  " << name << ": " << resident << " / " << swapped << "\n";
    }

    return ss.str();
}
