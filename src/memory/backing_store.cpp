#include "memory/backing_store.hpp"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <sstream>

BackingStore& BackingStore::get() {
    static BackingStore instance;
    return instance;
}

void BackingStore::initialize() {
    std::lock_guard<std::mutex> lock(storeMutex);
    store.clear();

    // Create/clear the backing store file
    std::ofstream file(filePath, std::ios::trunc);
    if (file.is_open()) {
        file << "# CSOPESY Backing Store\n";
        file << "# Format: [processId-pageIndex] hex_data\n";
        file.close();
    }
}

void BackingStore::writePage(int processId, uint32_t pageIndex,
                             const std::vector<uint8_t>& data) {
    std::lock_guard<std::mutex> lock(storeMutex);
    std::string key = makeKey(processId, pageIndex);
    store[key] = data;
    flushToFile();
}

std::vector<uint8_t> BackingStore::readPage(int processId, uint32_t pageIndex) {
    std::lock_guard<std::mutex> lock(storeMutex);
    std::string key = makeKey(processId, pageIndex);

    auto it = store.find(key);
    if (it != store.end()) {
        return it->second;
    }

    return {}; // Page not in backing store — caller should zero-initialize
}

bool BackingStore::hasPage(int processId, uint32_t pageIndex) const {
    std::lock_guard<std::mutex> lock(storeMutex);
    return store.find(makeKey(processId, pageIndex)) != store.end();
}

void BackingStore::removeProcess(int processId) {
    std::lock_guard<std::mutex> lock(storeMutex);

    std::string prefix = std::to_string(processId) + "-";

    for (auto it = store.begin(); it != store.end(); ) {
        if (it->first.substr(0, prefix.size()) == prefix) {
            it = store.erase(it);
        } else {
            ++it;
        }
    }

    flushToFile();
}

void BackingStore::clear() {
    std::lock_guard<std::mutex> lock(storeMutex);
    store.clear();
    flushToFile();
}

std::string BackingStore::makeKey(int processId, uint32_t pageIndex) {
    return std::to_string(processId) + "-" + std::to_string(pageIndex);
}

void BackingStore::flushToFile() {
    // Caller must already hold storeMutex
    std::ofstream file(filePath, std::ios::trunc);
    if (!file.is_open()) return;

    file << "# CSOPESY Backing Store\n";
    file << "# Format: [processId-pageIndex] hex_data\n\n";

    // Sort keys for deterministic output
    std::vector<std::string> keys;
    keys.reserve(store.size());
    for (const auto& pair : store) {
        keys.push_back(pair.first);
    }
    std::sort(keys.begin(), keys.end());

    for (const auto& key : keys) {
        const auto& data = store.at(key);
        file << "[" << key << "] ";

        // Write as hex dump
        for (size_t i = 0; i < data.size(); ++i) {
            file << std::hex << std::setw(2) << std::setfill('0')
                 << static_cast<int>(data[i]);
            if (i + 1 < data.size()) file << " ";
        }
        file << "\n";
    }

    file.close();
}
