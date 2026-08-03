#pragma once

#include <string>
#include <vector>
#include <mutex>
#include <unordered_map>
#include <queue>
#include "memory/memory_types.hpp"

struct MemBlock {
    std::string processName;
    size_t startAddr;
    size_t size;
};

class MemoryManager {
private:
    std::vector<Frame> frameTable;
    std::unordered_map<int, PageTable> pageTables;
    std::unordered_map<std::string, int> nameToId;
    std::queue<int> fifoQueue;
    
    uint64_t pagedInCount = 0;
    uint64_t pagedOutCount = 0;
    
    size_t totalMemory = 0;
    size_t frameSize = 0;
    size_t defaultProcSize = 0;
    
    mutable std::mutex mtx;

    MemoryManager() = default;

    int findFreeFrame();
    int selectVictimFrame();
    void pageOut(int frameIndex);
    void pageIn(int processId, uint32_t pageIndex, int frameIndex);

    void registerProcessInternal(int processId, const std::string& name, uint32_t memSize);
    void accessPageInternal(int processId, uint32_t pageIndex);
    bool isValidAddressInternal(int processId, uint32_t address) const;
    void releaseProcessInternal(int processId);

public:
    MemoryManager(const MemoryManager&) = delete;
    MemoryManager& operator=(const MemoryManager&) = delete;
    MemoryManager(MemoryManager&&) = delete;
    MemoryManager& operator=(MemoryManager&&) = delete;

    static MemoryManager& get();

    void init(size_t totalMem, size_t perFrame, size_t perProc);

    void registerProcess(int processId, const std::string& name, uint32_t memSize);
    void accessPage(int processId, uint32_t pageIndex);
    uint16_t readMemory(int processId, uint32_t address);
    void writeMemory(int processId, uint32_t address, uint16_t value, bool varVal = false);
    bool isValidAddress(int processId, uint32_t address) const;
    void releaseProcess(int processId);

    bool allocate(const std::string& processName, size_t size);
    void release(const std::string& processName);

    size_t getTotalExternalFragmentation();
    std::string visualize();
    size_t getProcessCount();
    size_t getTotalFreeMemory();
    std::vector<MemBlock> getProcessAddresses();

    uint64_t getPagedInCount() const;
    uint64_t getPagedOutCount() const;
};
