#include "memory/memory_manager.hpp"
#include "memory/backing_store.hpp"
#include <sstream>
#include <iostream>
#include <algorithm>

MemoryManager& MemoryManager::get() {
    static MemoryManager instance;
    return instance;
}

void MemoryManager::init(size_t totalMem, size_t perFrame, size_t perProc) {
    std::lock_guard<std::mutex> lock(mtx);
    totalMemory = totalMem;
    frameSize = perFrame;
    defaultProcSize = perProc;

    size_t numFrames = frameSize > 0 ? totalMemory / frameSize : 0;
    frameTable.resize(numFrames);
    for (size_t i = 0; i < numFrames; ++i) {
        frameTable[i].occupied = false;
        frameTable[i].ownerProcessId = -1;
        frameTable[i].pageIndex = 0;
        frameTable[i].dirty = false;
        frameTable[i].data.resize(frameSize, 0);
    }
    
    pageTables.clear();
    nameToId.clear();
    fifoQueue = std::queue<int>();
    pagedInCount = 0;
    pagedOutCount = 0;
}

int MemoryManager::findFreeFrame() {
    for (size_t i = 0; i < frameTable.size(); ++i) {
        if (!frameTable[i].occupied) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int MemoryManager::selectVictimFrame() {
    if (fifoQueue.empty()) {
        return -1;
    }
    int victim = fifoQueue.front();
    fifoQueue.pop();
    return victim;
}

void MemoryManager::pageOut(int frameIndex) {
    if (frameIndex < 0 || frameIndex >= static_cast<int>(frameTable.size())) return;
    
    Frame& frame = frameTable[frameIndex];
    if (!frame.occupied) return;

    int ownerProcessId = frame.ownerProcessId;
    uint32_t pageIndex = frame.pageIndex;

    // Write to backing store
    BackingStore::get().writePage(ownerProcessId, pageIndex, frame.data);
    pagedOutCount++;

    // Update page table
    auto it = pageTables.find(ownerProcessId);
    if (it != pageTables.end()) {
        if (pageIndex < it->second.entries.size()) {
            it->second.entries[pageIndex].valid = false;
            it->second.entries[pageIndex].inBackingStore = true;
            it->second.entries[pageIndex].frameIndex = -1;
        }
    }

    // Mark frame as free
    frame.occupied = false;
    frame.ownerProcessId = -1;
    frame.dirty = false;
}

void MemoryManager::pageIn(int processId, uint32_t pageIndex, int frameIndex) {
    if (frameIndex < 0 || frameIndex >= static_cast<int>(frameTable.size())) return;
    
    Frame& frame = frameTable[frameIndex];
    
    if (BackingStore::get().hasPage(processId, pageIndex)) {
        frame.data = BackingStore::get().readPage(processId, pageIndex);
    } else {
        std::fill(frame.data.begin(), frame.data.end(), 0);
    }
    
    frame.occupied = true;
    frame.ownerProcessId = processId;
    frame.pageIndex = pageIndex;
    frame.dirty = false;
    
    auto it = pageTables.find(processId);
    if (it != pageTables.end()) {
        if (pageIndex < it->second.entries.size()) {
            it->second.entries[pageIndex].valid = true;
            it->second.entries[pageIndex].frameIndex = frameIndex;
        }
    }
    
    fifoQueue.push(frameIndex);
    pagedInCount++;
}

void MemoryManager::registerProcess(int processId, const std::string& name, uint32_t memSize) {
    std::lock_guard<std::mutex> lock(mtx);
    registerProcessInternal(processId, name, memSize);
}

void MemoryManager::registerProcessInternal(int processId, const std::string& name, uint32_t memSize) {
    if (pageTables.find(processId) != pageTables.end()) return;
    
    PageTable pt;
    pt.processId = processId;
    pt.processName = name;
    pt.processMemorySize = memSize;
    pt.numPages = frameSize > 0 ? (memSize + static_cast<uint32_t>(frameSize) - 1) / static_cast<uint32_t>(frameSize) : 0;
    pt.entries.resize(pt.numPages);
    
    pageTables[processId] = pt;
    nameToId[name] = processId;
}

void MemoryManager::accessPage(int processId, uint32_t pageIndex) {
    std::lock_guard<std::mutex> lock(mtx);
    accessPageInternal(processId, pageIndex);
}

void MemoryManager::accessPageInternal(int processId, uint32_t pageIndex) {
  //  std::cout << "accessed page: " << pageIndex << "| process: " << processId << "\n";
    auto it = pageTables.find(processId);
    if (it == pageTables.end()) return;
    if (pageIndex >= it->second.entries.size()) return;
    
    if (it->second.entries[pageIndex].valid) {
        return; // Already in memory
    }
    
    
    int targetFrame = findFreeFrame();

    // Page fault
    while (targetFrame == -1) { // ensure target frame is found before proceeding.
        targetFrame = selectVictimFrame();

        if (targetFrame != -1) {
            pageOut(targetFrame);
            break;
        }

        targetFrame = findFreeFrame();
    }
    
    if (targetFrame != -1) {
        pageIn(processId, pageIndex, targetFrame);
    }
    

}

uint16_t MemoryManager::readMemory(int processId, uint32_t address) {
    std::lock_guard<std::mutex> lock(mtx);
    if (!isValidAddressInternal(processId, address) || !isValidAddressInternal(processId, address + 1)) {
        return 0;
    }
    
    uint32_t pageIndex1 = static_cast<uint32_t>(address / frameSize);
    uint32_t offset1 = static_cast<uint32_t>(address % frameSize);
    
    accessPageInternal(processId, 0); // load symbol table page
    accessPageInternal(processId, pageIndex1);
    int frameIndex1 = pageTables[processId].entries[pageIndex1].frameIndex;
    
    if (offset1 + 1 < frameSize) {
        uint8_t byte0 = frameTable[frameIndex1].data[offset1];
        uint8_t byte1 = frameTable[frameIndex1].data[offset1 + 1];
        return static_cast<uint16_t>(byte0) | (static_cast<uint16_t>(byte1) << 8);
    } else {
        uint8_t byte0 = frameTable[frameIndex1].data[offset1];
        
        uint32_t pageIndex2 = static_cast<uint32_t>((address + 1) / frameSize);
        uint32_t offset2 = static_cast<uint32_t>((address + 1) % frameSize);
        accessPageInternal(processId, pageIndex2);
        
        int frameIndex2 = pageTables[processId].entries[pageIndex2].frameIndex;
        uint8_t byte1 = frameTable[frameIndex2].data[offset2];
        return static_cast<uint16_t>(byte0) | (static_cast<uint16_t>(byte1) << 8);
    }
}

void MemoryManager::writeMemory(int processId, uint32_t address, uint16_t value, bool varVal) {
    std::lock_guard<std::mutex> lock(mtx);
    if (!isValidAddressInternal(processId, address) || !isValidAddressInternal(processId, address + 1)) {
        return;
    }
    
    uint32_t pageIndex1 = static_cast<uint32_t>(address / frameSize);
    uint32_t offset1 = static_cast<uint32_t>(address % frameSize);
    
    uint8_t byte0 = static_cast<uint8_t>(value & 0xFF);
    uint8_t byte1 = static_cast<uint8_t>((value >> 8) & 0xFF);
    
    if (varVal) {   // load symbol table page if value comes from variable
        accessPageInternal(processId, 0);
    }

    if (offset1 + 1 < frameSize) {
        accessPageInternal(processId, pageIndex1);
        int frameIndex = pageTables[processId].entries[pageIndex1].frameIndex;
        frameTable[frameIndex].data[offset1] = byte0;
        frameTable[frameIndex].data[offset1 + 1] = byte1;
        frameTable[frameIndex].dirty = true;
    } else {
        accessPageInternal(processId, pageIndex1);
        int frameIndex1 = pageTables[processId].entries[pageIndex1].frameIndex;
        frameTable[frameIndex1].data[offset1] = byte0;
        frameTable[frameIndex1].dirty = true;
        
        uint32_t pageIndex2 = static_cast<uint32_t>((address + 1) / frameSize);
        uint32_t offset2 = static_cast<uint32_t>((address + 1) % frameSize);
        accessPageInternal(processId, pageIndex2);
        int frameIndex2 = pageTables[processId].entries[pageIndex2].frameIndex;
        frameTable[frameIndex2].data[offset2] = byte1;
        frameTable[frameIndex2].dirty = true;
    }
}

bool MemoryManager::isValidAddress(int processId, uint32_t address) const {
    std::lock_guard<std::mutex> lock(mtx);
    return isValidAddressInternal(processId, address);
}

bool MemoryManager::isValidAddressInternal(int processId, uint32_t address) const {
    auto it = pageTables.find(processId);
    if (it == pageTables.end()) return false;
    return address < it->second.processMemorySize;
}

void MemoryManager::releaseProcess(int processId) {
    std::lock_guard<std::mutex> lock(mtx);
    releaseProcessInternal(processId);
}

void MemoryManager::releaseProcessInternal(int processId) {
    auto it = pageTables.find(processId);
    if (it == pageTables.end()) return;
    
    for (size_t i = 0; i < frameTable.size(); ++i) {
        if (frameTable[i].occupied && frameTable[i].ownerProcessId == processId) {
            frameTable[i].occupied = false;
            frameTable[i].ownerProcessId = -1;
            frameTable[i].dirty = false;
        }
    }
    
    // Rebuild FIFO queue excluding this process's frames
    std::queue<int> newFifo;
    while (!fifoQueue.empty()) {
        int frameIdx = fifoQueue.front();
        fifoQueue.pop();
        if (frameTable[frameIdx].occupied) {
            newFifo.push(frameIdx);
        }
    }
    fifoQueue = std::move(newFifo);
    
    nameToId.erase(it->second.processName);
    pageTables.erase(it);
    
    BackingStore::get().removeProcess(processId);
}

// Backward-compatible allocate — registers process for demand paging
bool MemoryManager::allocate(const std::string& processName, size_t size) {
    std::lock_guard<std::mutex> lock(mtx);
    if (nameToId.find(processName) != nameToId.end()) {
        return true; // Already registered
    }
    // Generate a synthetic ID for backward-compat callers
    static int nextId = 10000;
    int pid = nextId++;
    
    registerProcessInternal(pid, processName, size == 0 ? static_cast<uint32_t>(defaultProcSize) : static_cast<uint32_t>(size));
    return true;
}

// Backward-compatible release — finds process by name
void MemoryManager::release(const std::string& processName) {
    std::lock_guard<std::mutex> lock(mtx);
    auto it = nameToId.find(processName);
    if (it != nameToId.end()) {
        releaseProcessInternal(it->second);
    }
}

size_t MemoryManager::getTotalExternalFragmentation() {
    return 0; // No external fragmentation with paging
}

std::string MemoryManager::visualize() {
    std::lock_guard<std::mutex> lock(mtx);

    // Collect process memory blocks for the old-style visualization
    std::unordered_map<std::string, std::pair<size_t, size_t>> processFrames; // name -> (minFrame, count)
    for (size_t i = 0; i < frameTable.size(); ++i) {
        if (frameTable[i].occupied) {
            auto ptIt = pageTables.find(frameTable[i].ownerProcessId);
            std::string name = ptIt != pageTables.end() ? ptIt->second.processName : "Unknown";
            auto& pf = processFrames[name];
            if (processFrames.count(name) == 1 && pf.second == 0) {
                pf.first = i;
            }
            pf.second++;
        }
    }

    std::ostringstream ss;
    ss << "----end = " << totalMemory << "\n";

    // Build a simplified memory map (show contiguous blocks per process)
    std::string currentOwner;
    size_t blockStart = 0;
    size_t blockCount = 0;

    struct Block {
        std::string name;
        size_t startAddr;
        size_t endAddr;
    };
    std::vector<Block> blocks;

    for (size_t i = 0; i < frameTable.size(); ++i) {
        std::string owner;
        if (frameTable[i].occupied) {
            auto ptIt = pageTables.find(frameTable[i].ownerProcessId);
            owner = ptIt != pageTables.end() ? ptIt->second.processName : "";
        }

        if (owner != currentOwner) {
            if (!currentOwner.empty() && blockCount > 0) {
                blocks.push_back({currentOwner, blockStart * frameSize, (blockStart + blockCount) * frameSize});
            }
            currentOwner = owner;
            blockStart = i;
            blockCount = 0;
        }
        if (!owner.empty()) {
            blockCount++;
        } else {
            currentOwner.clear();
            blockCount = 0;
        }
    }
    if (!currentOwner.empty() && blockCount > 0) {
        blocks.push_back({currentOwner, blockStart * frameSize, (blockStart + blockCount) * frameSize});
    }

    // Print blocks top-down (high to low addresses)
    for (int i = static_cast<int>(blocks.size()) - 1; i >= 0; --i) {
        ss << blocks[i].endAddr << "\n\n" << blocks[i].name << "\n\n" << blocks[i].startAddr << "\n";
    }

    ss << "---start = 0\n";
    return ss.str();
}

size_t MemoryManager::getProcessCount() {
    std::lock_guard<std::mutex> lock(mtx);
    return pageTables.size();
}

size_t MemoryManager::getTotalFreeMemory() {
    std::lock_guard<std::mutex> lock(mtx);
    size_t freeFrames = 0;
    for (const auto& frame : frameTable) {
        if (!frame.occupied) {
            freeFrames++;
        }
    }
    return freeFrames * frameSize;
}

std::vector<MemBlock> MemoryManager::getProcessAddresses() {
    std::lock_guard<std::mutex> lock(mtx);
    std::vector<MemBlock> blocks;
    
    for (const auto& pair : pageTables) {
        size_t memSize = 0;
        for (const auto& entry : pair.second.entries) {
            if (entry.valid) {
                memSize += frameSize;
            }
        }

        if (memSize > 0) {
            blocks.push_back({ pair.second.processName, 0, memSize });
        }
    }
    return blocks;
}

uint64_t MemoryManager::getPagedInCount() const {
    std::lock_guard<std::mutex> lock(mtx);
    return pagedInCount;
}

uint64_t MemoryManager::getPagedOutCount() const {
    std::lock_guard<std::mutex> lock(mtx);
    return pagedOutCount;
}
