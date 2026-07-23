#include "memory/memory_manager.hpp"
#include "memory/flat_memory_allocator.hpp"
#include "memory/paging_allocator.hpp"

MemoryManager &MemoryManager::get() {
  static MemoryManager instance;
  return instance;
}

void MemoryManager::init(size_t totalMem, size_t perFrame, size_t perProc,
                         IMemoryAllocator::MemoryAllocatorType type) {
  std::lock_guard<std::mutex> lock(mtx);
  totalMemory = totalMem;
  frameSize = perFrame;
  procSize = perProc;
  handles.clear();

  if (type == IMemoryAllocator::FLAT_MEMORY_ALLOCATOR) {
    allocator = std::make_unique<FlatMemoryAllocator>(totalMem, perFrame);
  } else {
    allocator = std::make_unique<PagingAllocator>(totalMem, perFrame);
  }
}

bool MemoryManager::allocate(const std::string &processName, size_t size) {
  std::lock_guard<std::mutex> lock(mtx);
  if (!allocator) {
    return false;
  }

  // Already allocated: make sure it is resident again (paging may have evicted
  // some of its pages while it waited), then reuse the existing handle.
  auto it = handles.find(processName);
  if (it != handles.end()) {
    return allocator->access(it->second);
  }

  void *handle = allocator->allocate(size);
  if (handle == nullptr) {
    return false; // memory full
  }
  allocator->setOwner(handle, processName);
  handles[processName] = handle;
  return true;
}

void MemoryManager::release(const std::string &processName) {
  std::lock_guard<std::mutex> lock(mtx);
  if (!allocator) {
    return;
  }
  auto it = handles.find(processName);
  if (it == handles.end()) {
    return;
  }
  allocator->deallocate(it->second);
  handles.erase(it);
}

MemoryManager::MemorySnapshot MemoryManager::snapshot() {
  std::lock_guard<std::mutex> lock(mtx);
  MemorySnapshot snap;
  if (allocator) {
    // All read under the single lock so they describe one consistent instant.
    snap.processCount = allocator->getProcessCount();
    snap.externalFragmentation = allocator->getTotalExternalFragmentation();
    snap.numPagedIn = allocator->getNumPagedIn();
    snap.numPagedOut = allocator->getNumPagedOut();
    snap.visualization = allocator->visualizeMemory();
  }
  return snap;
}

std::string MemoryManager::visualize() {
  std::lock_guard<std::mutex> lock(mtx);
  return allocator ? allocator->visualizeMemory() : "";
}

size_t MemoryManager::getProcessCount() {
  std::lock_guard<std::mutex> lock(mtx);
  return allocator ? allocator->getProcessCount() : 0;
}

size_t MemoryManager::getTotalExternalFragmentation() {
  std::lock_guard<std::mutex> lock(mtx);
  return allocator ? allocator->getTotalExternalFragmentation() : 0;
}

size_t MemoryManager::getTotalFreeMemory() {
  std::lock_guard<std::mutex> lock(mtx);
  return allocator ? allocator->getTotalFreeMemory() : 0;
}

size_t MemoryManager::getNumPagedIn() {
  std::lock_guard<std::mutex> lock(mtx);
  return allocator ? allocator->getNumPagedIn() : 0;
}

size_t MemoryManager::getNumPagedOut() {
  std::lock_guard<std::mutex> lock(mtx);
  return allocator ? allocator->getNumPagedOut() : 0;
}
