#include <algorithm>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>
#include "memory/backing_store.hpp"
#include "memory/memory_types.hpp"
#include "globals.hpp"


class PagingAllocator {
public:

    static PagingAllocator& get() {
        static PagingAllocator instance;
        return instance;
    }


    void initialize(std::size_t totalMemory, std::size_t memPerFrame)
    {
        std::lock_guard<std::mutex> lock(memoryMutex);
        pageSize = memPerFrame;
        frames.assign(totalMemory / pageSize, Frame{});
      
    }


    bool registerProcess(int processId, std::size_t pageCount) {
        if (pageCount == 0) {
            return false;
        }

        std::lock_guard<std::mutex> lock(memoryMutex);

        auto [it, inserted] = pageTables.emplace(
            processId,
            std::vector<PageTableEntry>(pageCount)
        );

        return inserted;
    }

	bool allocate(int processId, uint32_t pageIdx) {
        std::lock_guard<std::mutex> lock(memoryMutex);
        auto processIt = pageTables.find(processId);

        if (processIt == pageTables.end()) {
            return false;
        }

        auto& pageTable = processIt->second;

        if (pageIdx >= pageTable.size()) {
            return false;
        }

        PageTableEntry& entry = pageTable[pageIdx];

		if (entry.valid) {
			return true;
		}

		int frameIdx = findFreeFrame();

		if (frameIdx == -1) {
			frameIdx = evictOneFrame();
		}

		if (frameIdx == -1) {
			return false;
		}

		
		std::vector<uint8_t> pageData = BackingStore::get().readPage(processId, pageIdx);

		size_t pageSize = Globals::get().memPerFrame;

		if (pageData.empty()) {	// 0 initializes if not in bs
			pageData.assign(pageSize, 0);
		}

		// Reject malformed backing-store data.
		if (pageData.size() != pageSize) {
			return false;
		}
		

		

		
		Frame& frame = frames.at(frameIdx);

		frame.ownerProcessId = processId;
		frame.pageIndex = pageIdx;
		frame.occupied = true;
		frame.dirty = false;
		frame.data = std::move(pageData);

        entry.valid = true;
        entry.frameIndex = frameIdx;
        //entry.inBackingStore = false;

		fifo.emplace_back(processId, pageIdx);

        ++numPagedIn;
		return true;
	}

    void deallocate(int processId)
    {
        std::lock_guard<std::mutex> lock(memoryMutex);

        auto processIt = pageTables.find(processId);

        if (processIt == pageTables.end()) {
            return;
        }

        for (size_t pageIdx = 0;
            pageIdx < processIt->second.size();
            ++pageIdx) {

            PageTableEntry& entry = processIt->second[pageIdx];

            if (!entry.valid) {
                continue;
            }

            Frame& frame = frames.at(entry.frameIndex);

            frame.ownerProcessId = -1;
            frame.pageIndex = 0;
            frame.occupied = false;
            frame.dirty = false;
            frame.data.clear();

            entry.valid = false;
            entry.frameIndex = -1;
            entry.inBackingStore = false;
        }

        BackingStore::get().removeProcess(processId);
        pageTables.erase(processIt);
    }

    bool writeUint16(int processId, uint32_t address, uint16_t value)
    {
        

        const uint32_t firstPage = address / pageSize;
        const uint32_t secondPage = (address + 1) / pageSize;

        if (!allocate(processId, firstPage)) {
            return false;
        }

        if (secondPage != firstPage &&
            !allocate(processId, secondPage)) {
            return false;
        }

        std::lock_guard<std::mutex> lock(memoryMutex);

        auto processIt = pageTables.find(processId);
        if (processIt == pageTables.end()) {
            return false;
        }

        auto& pageTable = processIt->second;

        const uint8_t lowByte =
            static_cast<uint8_t>(value & 0xFF);

        const uint8_t highByte =
            static_cast<uint8_t>((value >> 8) & 0xFF);

        // Write the first byte.
        {
            const uint32_t pageIdx = address / pageSize;
            const std::size_t offset = address % pageSize;

            PageTableEntry& entry = pageTable.at(pageIdx);
            Frame& frame = frames.at(entry.frameIndex);

            frame.data.at(offset) = lowByte;
            frame.dirty = true;
        }

        // Write the second byte.
        {
            const uint32_t secondAddress = address + 1;
            const uint32_t pageIdx = secondAddress / pageSize;
            const std::size_t offset = secondAddress % pageSize;

            PageTableEntry& entry = pageTable.at(pageIdx);
            Frame& frame = frames.at(entry.frameIndex);

            frame.data.at(offset) = highByte;
            frame.dirty = true;
        }

        return true;
    }

    bool readUint16(int processId, uint32_t address, uint16_t& value)
    {
        if (pageSize == 0) {
            return false;
        }

        const uint32_t firstPage = address / pageSize;
        const uint32_t secondPage = (address + 1) / pageSize;

        // allocate() handles locking itself
        if (!allocate(processId, firstPage)) {
            return false;
        }

        if (secondPage != firstPage &&
            !allocate(processId, secondPage)) {
            return false;
        }

        // Lock only after allocation is finished
        std::lock_guard<std::mutex> lock(memoryMutex);

        auto processIt = pageTables.find(processId);
        if (processIt == pageTables.end()) {
            return false;
        }

        auto& pageTable = processIt->second;

        const uint32_t firstOffset = address % pageSize;
        const uint32_t secondAddress = address + 1;
        const uint32_t secondOffset = secondAddress % pageSize;

        PageTableEntry& firstEntry = pageTable.at(firstPage);
        PageTableEntry& secondEntry = pageTable.at(secondPage);

        if (!firstEntry.valid || !secondEntry.valid) {
            return false;
        }

        Frame& firstFrame = frames.at(firstEntry.frameIndex);
        Frame& secondFrame = frames.at(secondEntry.frameIndex);

        const uint8_t lowByte = firstFrame.data.at(firstOffset);
        const uint8_t highByte = secondFrame.data.at(secondOffset);

        value =
            static_cast<uint16_t>(lowByte) |
            (static_cast<uint16_t>(highByte) << 8);

        return true;
    }
private:
    PagingAllocator() = default;
	int findFreeFrame() const {	
		for (size_t i = 0; i < frames.size(); ++i) {
			if (!frames[i].occupied) {
				return static_cast<int>(i);
			}
		}
		return -1;	
	};

    int evictOneFrame()
    {
        while (!fifo.empty()) {
            const auto [processId, pageIdx] = fifo.front();
            fifo.pop_front();

            auto processIt = pageTables.find(processId);

            // Process may have already finished.
            if (processIt == pageTables.end()) {
                continue;
            }

            std::vector<PageTableEntry>& pageTable =
                processIt->second;

            if (pageIdx >= pageTable.size()) {
                continue;
            }

            PageTableEntry& victimEntry = pageTable[pageIdx];

            // This FIFO entry may be stale.
            if (!victimEntry.valid) {
                continue;
            }

            const int frameIdx = victimEntry.frameIndex;

            if (frameIdx < 0 ||
                static_cast<size_t>(frameIdx) >= frames.size()) {
                victimEntry.valid = false;
                victimEntry.frameIndex = -1;
                continue;
            }

            Frame& victimFrame = frames[frameIdx];

            // Confirm that the frame still contains this exact page.
            if (!victimFrame.occupied ||
                victimFrame.ownerProcessId != processId ||
                victimFrame.pageIndex != pageIdx) {
                victimEntry.valid = false;
                victimEntry.frameIndex = -1;
                continue;
            }

            if (victimFrame.dirty) {
                BackingStore::get().writePage(
                    processId,
                    pageIdx,
                    victimFrame.data
                );
            }

            victimEntry.valid = false;
            victimEntry.frameIndex = -1;

            victimFrame.ownerProcessId = -1;
            victimFrame.pageIndex = 0;
            victimFrame.occupied = false;
            victimFrame.dirty = false;
            victimFrame.data.clear();

            ++numPagedOut;
            return frameIdx;
        }

        return -1;
    }

	std::vector<Frame> frames;

    uint64_t numPagedIn = 0;
    uint64_t numPagedOut = 0;

    size_t pageSize;
    mutable std::mutex memoryMutex;
	std::unordered_map<int, std::vector<PageTableEntry>> pageTables;
	std::deque<std::pair<int, uint32_t>> fifo; // (owner, page) load order for eviction
};