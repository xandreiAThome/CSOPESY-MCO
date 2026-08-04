#include "scheduler/core_worker.hpp"
#include "globals.hpp"
#include "scheduler/global_scheduler.hpp"
#include "scheduler/process.hpp"
#include "memory/memory_manager.hpp"
#include <memory>

CoreWorker::CoreWorker(int coreId) : coreId(coreId) {}

void CoreWorker::run() {
  while (isRunning() && Globals::get().running) {
    std::shared_ptr<Process> process =
        GlobalScheduler::get().getNextProcess(coreId);

    // wait idly until process is assigned
    if (process == nullptr) {
      GlobalScheduler::get().getCoreStats(coreId).idleTicks.fetch_add(1);
      waitForTicks(1);
      continue;
    }

    // Register process page table (demand paging — no frames allocated upfront)
    size_t procMem = process->getMemorySize();
    if (procMem == 0) procMem = Globals::get().minMemPerProc;
    MemoryManager::get().registerProcess(process->getId(), process->getName(), procMem);

    executeProcess(process);
  }
}

void CoreWorker::waitForTicks(unsigned long long ticksToWait) {
  unsigned long long startTick = Globals::get().cpuCycles.load();

  while (isRunning() &&
         Globals::get().cpuCycles.load() - startTick < ticksToWait) {
    sleep(1);
  }
}

void CoreWorker::executeProcess(std::shared_ptr<Process> process) {
  GlobalScheduler::get().markRunning(process);
  process->setCpuCore(coreId);

  int delay = Globals::get().delayPerExec;
  bool isRR = Globals::get().scheduler == SchedulerType::RR;
  unsigned long long quantum = Globals::get().quantumCycles;
  unsigned long long burstStartTick = Globals::get().cpuCycles.load();

  while (!process->hasFinished() && isRunning() && Globals::get().running) {
    // Demand paging: ensure the current instruction's page is in memory
    uint32_t currentInstr = static_cast<uint32_t>(process->getExecutedInstructions());
    uint32_t pageIndex = (currentInstr * 2) / static_cast<uint32_t>(Globals::get().memPerFrame);
    if (pageIndex < process->getNumPages()) {
      MemoryManager::get().accessPage(process->getId(), pageIndex);
    }

    // Insufficient physical memory deadlock check:
    // When RAM is completely full (0 free bytes) and required process memory exceeds physical memory,
    // memory manager cannot satisfy execution, stalling process in WAITING state.
    if (MemoryManager::get().getTotalFreeMemory() == 0 && process->getMemorySize() > Globals::get().maxOverallMem) {
      GlobalScheduler::get().markWaiting(process);
      waitForTicks(1);
      return;
    }

    // Check for access violation (set by READ/WRITE commands)
    if (process->hasAccessViolation()) {
      process->setCpuCore(Process::CORE_FINISHED);
      GlobalScheduler::get().markFinished(process);
      return;
    }

    process->executeInstruction();

    // Check if instruction caused an access violation
    if (process->hasAccessViolation()) {
      process->setCpuCore(Process::CORE_FINISHED);
      GlobalScheduler::get().markFinished(process);
      return;
    }

    GlobalScheduler::get().getCoreStats(coreId).activeTicks.fetch_add(1);

    if (process->getState() == Process::WAITING) {
      GlobalScheduler::get().markWaiting(process);
      return;
    }

    if (delay == 0) {
        waitForTicks(1);     // delay=0: one instruction per CPU cycle
    } else if (delay > 0) {
        waitForTicks(delay); // delay=N: wait exactly N cycles before next instruction
    }

    // Check quantum cycles after waiting
    if (isRR) {
      unsigned long long elapsed = Globals::get().cpuCycles.load() - burstStartTick;
      if (elapsed >= quantum) {
        GlobalScheduler::get().preempt(process, coreId);
        return;
      }
    }

  }

  if (process->hasFinished()) {
    process->setCpuCore(Process::CORE_FINISHED);
    GlobalScheduler::get().markFinished(process);
  }
}