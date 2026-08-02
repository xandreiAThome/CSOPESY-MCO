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
      sleep(1);
      continue;
    }

    // process only allocates when needed

    /*
    // Attempt memory allocation before executing
    // Use process's own memory size, fall back to minMemPerProc
    size_t procMem = process->getMemorySize();
    if (procMem == 0) procMem = Globals::get().minMemPerProc;
    bool allocated = MemoryManager::get().allocate(
        process->getName(), procMem);

    if (!allocated) {
      // Memory full — put process back at end of ready queue
      GlobalScheduler::get().requeueProcess(process, coreId);
      sleep(1);   // avoid busy-spin while memory is full
      continue;
    }
    */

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
    process->executeInstruction();
    GlobalScheduler::get().getCoreStats(coreId).activeTicks.fetch_add(1);

    // Break immediately when process state is set to finished (preempt will revert the state)
    if (process->hasFinished()) {
        break;
    }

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