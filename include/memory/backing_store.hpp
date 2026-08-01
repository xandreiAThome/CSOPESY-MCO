#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

// MO2: Backing store for demand paging
// Represents the on-disk swap area as "csopesy-backing-store.txt"
class BackingStore {
public:
    // Delete copy/move
    BackingStore(const BackingStore&) = delete;
    BackingStore& operator=(const BackingStore&) = delete;
    BackingStore(BackingStore&&) = delete;
    BackingStore& operator=(BackingStore&&) = delete;

    static BackingStore& get();

    void initialize();

    // Write a page's data to the backing store
    void writePage(int processId, uint32_t pageIndex,
                   const std::vector<uint8_t>& data);

    // Read a page's data from the backing store
    // Returns empty vector if page not found (will be zero-initialized by caller)
    std::vector<uint8_t> readPage(int processId, uint32_t pageIndex);

    // Check if a page exists in the backing store
    bool hasPage(int processId, uint32_t pageIndex) const;

    // Remove all pages belonging to a process
    void removeProcess(int processId);

    // Clear entire backing store
    void clear();

private:
    BackingStore() = default;

    std::string filePath = "csopesy-backing-store.txt";
    mutable std::mutex storeMutex;

    // Key: "processId-pageIndex", Value: page data bytes
    std::unordered_map<std::string, std::vector<uint8_t>> store;

    // Build key from processId and pageIndex
    static std::string makeKey(int processId, uint32_t pageIndex);

    // Serialize current in-memory store to the text file
    void flushToFile();
};
