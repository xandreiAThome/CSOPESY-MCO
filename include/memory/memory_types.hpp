#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Represents a physical memory frame
struct Frame {
    int ownerProcessId = -1;       // -1 = free
    uint32_t pageIndex = 0;        // Which page of the owner is in this frame
    bool occupied = false;
    bool dirty = false;            // Modified since last page-in
    std::vector<uint8_t> data;     // Frame contents (frameSize bytes)
};

// Page table entry for a single virtual page
struct PageTableEntry {
    int frameIndex = -1;           // -1 = not in physical memory
    bool valid = false;            // Is this page currently in a frame?
    bool inBackingStore = false;   // Has this page been paged out before?
};

// Per-process page table
struct PageTable {
    int processId = -1;
    std::string processName;
    uint32_t processMemorySize = 0;
    uint32_t numPages = 0;
    std::vector<PageTableEntry> entries;
};
