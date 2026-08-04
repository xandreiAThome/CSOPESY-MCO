#include "scheduler/global_scheduler.hpp"
#include "globals.hpp"
#include "scheduler/fcfsscheduler.hpp"
#include "scheduler/rrscheduler.hpp"
#include "scheduler/process_factory.hpp"
#include "memory/memory_manager.hpp"
#include <fstream>
#include <iomanip>
#include <ctime>
#include <chrono>
#include <sstream>
#include <filesystem>
#include "random_utils.hpp"

GlobalScheduler::GlobalScheduler(int cores)
    : scheduler(Globals::get().scheduler == SchedulerType::RR
                  ? std::unique_ptr<IScheduler>(std::make_unique<RRScheduler>(cores))
                  : std::unique_ptr<IScheduler>(std::make_unique<FCFSScheduler>(cores))),
      numCores(cores),
      coreStats(cores) {
  for (int i = 0; i < numCores; i++) {
    workers.push_back(std::make_unique<CoreWorker>(i));
  }
}

GlobalScheduler &GlobalScheduler::get() {
  static GlobalScheduler instance(Globals::get().numCpu);
  return instance;
}

void GlobalScheduler::start() {
  for (auto &worker : workers) {
    worker->start();
  }
  IETThread::start();
}

void GlobalScheduler::toggleProcessGeneration(bool enable) {
  generateProcesses.store(enable);
}

void GlobalScheduler::addProcess(std::shared_ptr<Process> process) {
  int assignedCore;

  process->setArrivalTime(Globals::get().cpuCycles);

  size_t procMem = process->getMemorySize();
  if (procMem == 0) procMem = Globals::get().minMemPerProc;
  MemoryManager::get().registerProcess(process->getId(), process->getName(), procMem);

  {
    std::lock_guard<std::mutex> lock(mutex);

    const std::string name = process->getName();

    if (processExistsNoLock(name)) {
      return;
    }

    readyProcesses[name] = process;

    assignedCore = nextCore;
    nextCore = (nextCore + 1) % numCores;
  }

  scheduler->enqueue(process, assignedCore);
}

std::shared_ptr<Process> GlobalScheduler::getNextProcess(int coreId) {
  auto process = scheduler->getNextProcess(coreId);

  if (process != nullptr) {
    markRunning(process);
  }

  return process;
}

bool GlobalScheduler::getProcessCache(const std::string &name,
                                      ProcessCache &outCache) {
  std::lock_guard<std::mutex> lock(mutex);

  auto readyIt = readyProcesses.find(name);
  if (readyIt != readyProcesses.end()) {
    outCache = createCacheFromProcess(readyIt->second);
    return true;
  }

  auto waitingIt = waitingProcesses.find(name);
  if (waitingIt != waitingProcesses.end()) {
    outCache = createCacheFromProcess(waitingIt->second);
    return true;
  }

  auto runningIt = runningProcesses.find(name);
  if (runningIt != runningProcesses.end()) {
    outCache = createCacheFromProcess(runningIt->second);
    return true;
  }

  auto finishedIt = finishedProcessCache.find(name);
  if (finishedIt != finishedProcessCache.end()) {
    outCache = finishedIt->second;
    return true;
  }

  return false;
}

void GlobalScheduler::markWaiting(std::shared_ptr<Process> process) {
  std::lock_guard<std::mutex> lock(mutex);

  std::string name = process->getName();

  readyProcesses.erase(name);
  runningProcesses.erase(name);

  waitingProcesses[name] = process;
  process->setState(Process::ProcessState::WAITING);
}

void GlobalScheduler::markRunning(std::shared_ptr<Process> process) {
  std::lock_guard<std::mutex> lock(mutex);

  std::string name = process->getName();

  readyProcesses.erase(name);
  waitingProcesses.erase(name);

  runningProcesses[name] = process;
  process->setState(Process::ProcessState::RUNNING);
}

void GlobalScheduler::markFinished(std::shared_ptr<Process> process) {
  MemoryManager::get().release(process->getName());

  std::lock_guard<std::mutex> lock(mutex);

  std::string name = process->getName();

  ProcessCache info = createCacheFromProcess(process);

  readyProcesses.erase(name);
  waitingProcesses.erase(name);
  runningProcesses.erase(name);

  finishedProcessCache[name] = info;
  process->setState(Process::ProcessState::FINISHED);
}

std::string GlobalScheduler::buildProcessReport() {
  std::lock_guard<std::mutex> lock(mutex);

  std::ostringstream out;

  writeCpuStatus(out);

  out << "-----------------------------\n";
  out << "Running:\n";

  for (const auto &pair : runningProcesses) {
      if (pair.second->getCpuCore() != Process::CORE_UNASSIGNED &&
          pair.second->getCpuCore() != Process::CORE_FINISHED) {
          writeProcessInfo(out, pair.second);
      }
  }

  out << "\nFinished:\n";

  for (const auto &pair : finishedProcessCache) {
    writeFinishedProcessInfo(out, pair.second);
  }

  return out.str();
}

void GlobalScheduler::printProcessReport() {
  std::cout << buildProcessReport();
}

void GlobalScheduler::writeProcessReportToFile() {
  std::string filename = "csopesy-log.txt";

  std::ofstream file(filename);

  if (!file.is_open()) {
    std::cout << "Failed to open report file: " << filename << "\n";
    return;
  }

  file << buildProcessReport();
  file.close();

  std::cout << "Report generated at " << std::filesystem::absolute(filename)
            << "!\n";
}

bool GlobalScheduler::processExists(const std::string &pName) {
  std::lock_guard<std::mutex> lock(mutex);
  return processExistsNoLock(pName);
}

void GlobalScheduler::createProcess(const std::string &name, uint32_t memorySize) {
  if (processExists(name)) {
    return;
  }

  int newPid = generatePid();

  int minIns = Globals::get().minIns;
  int maxIns = Globals::get().maxIns;
  int insCount = minIns + randInt(maxIns - minIns + 1);

  if (memorySize == 0) {
    memorySize = Globals::get().minMemPerProc;
  }

  auto newProcess = ProcessFactory::createProcess(name, newPid, insCount, memorySize);
  addProcess(newProcess);
}

void GlobalScheduler::createProcessWithCommands(
    const std::string &name, uint32_t memorySize,
    const std::vector<std::shared_ptr<ICommand>> &commands) {
  if (processExists(name)) {
    return;
  }

  int newPid = generatePid();
  if (memorySize == 0) {
    memorySize = Globals::get().minMemPerProc;
  }

  auto newProcess = std::make_shared<Process>(name, newPid, static_cast<int>(commands.size()), memorySize);
  for (const auto &cmd : commands) {
    newProcess->addCommand(cmd);
  }

  addProcess(newProcess);
}

void GlobalScheduler::wakeReadyProcesses() {
  std::vector<std::shared_ptr<Process>> readyToWake;

  {
    std::lock_guard<std::mutex> lock(mutex);

    for (auto it = waitingProcesses.begin(); it != waitingProcesses.end();) {
      auto process = it->second;

      if (process->isReadyToWake()) {
        process->setState(Process::READY);

        readyProcesses[process->getName()] = process;
        readyToWake.push_back(process);

        it = waitingProcesses.erase(it);
      } else {
        ++it;
      }
    }
  }

  for (auto &process : readyToWake) {
    scheduler->enqueue(process, process->getCpuCore());
  }
}

void GlobalScheduler::stop() {
  generateProcesses.store(false);

  for (auto &worker : workers) {
    worker->stop();
  }

  IETThread::stop();
}

bool GlobalScheduler::allWorkersFinished() const {
  for (const auto &worker : workers) {
    if (!worker->finished()) {
      return false;
    }
  }

  return true;
}

void GlobalScheduler::run() {
  unsigned long long lastGenerationTick = 0;
  while (Globals::get().running) {
    wakeReadyProcesses();

    unsigned long long currentTick = Globals::get().cpuCycles.load();

    if (generateProcesses.load()) {
      unsigned long long freq = Globals::get().batchProcessFreq;

      if (currentTick - lastGenerationTick >= freq) {
        int newPid = generatePid();

        std::string name = std::string("process_") + (newPid < 10 ? "0" : "") +
                           std::to_string(newPid);

        int minIns = Globals::get().minIns;
        int maxIns = Globals::get().maxIns;
        int insCount = minIns + randInt(maxIns - minIns + 1);

        uint32_t processSize = randPowerOfTwo(Globals::get().minMemPerProc, Globals::get().maxMemPerProc);
       

        auto newProcess = ProcessFactory::createProcess(name, newPid, insCount, processSize);
 
        //auto newProcess = ProcessFactory::createFixedProcess(name, newPid);

        addProcess(newProcess);

        lastGenerationTick = currentTick;
      }
    }

    /*
    bool shouldWriteStamp = false;
    if (generateProcesses.load()) {
      shouldWriteStamp = true;
    } else {
      std::lock_guard<std::mutex> lock(mutex);
      shouldWriteStamp = !readyProcesses.empty() || !waitingProcesses.empty() || !runningProcesses.empty();
    }

    if (shouldWriteStamp) {
      if (Globals::get().quantumCycles > 0 && currentTick - lastStampTick >= (unsigned long long)Globals::get().quantumCycles) {
        stampCounter += Globals::get().quantumCycles;
        writeMemoryStamp(stampCounter);
        lastStampTick = currentTick;
      }
    }
    */

    sleep(16);
  }
}

void GlobalScheduler::writeProcessInfo(
    std::ostream &out, const std::shared_ptr<Process> &process) {
  int coreId = process->getCpuCore();

  out << "Name: " << process->getName() << " | Core: ";

  if (coreId == Process::CORE_UNASSIGNED) {
    out << "N/A";
  } else if (coreId == Process::CORE_FINISHED) {
    out << "Finished";
  } else {
    out << coreId;
  }

  out << " | " << process->getExecutedInstructions() << " / "
      << process->getTotalInstructions() << "\n";
}

void GlobalScheduler::writeCpuStatus(std::ostream &out) {
  int coresUsed = 0;
  int coresAvailable = 0;

  for (int coreId = 0; coreId < numCores; coreId++) {
    bool hasRunningProcess = false;

    for (const auto &pair : runningProcesses) {
      auto process = pair.second;

      if (process->getCpuCore() == coreId && process->getState() == static_cast<int>(Process::RUNNING)) {
        hasRunningProcess = true;
        break;
      }
    }

    if (hasRunningProcess) {
      coresUsed++;
    } else {
      coresAvailable++;
    }
  }

  double cpuUtilization = 0.0;

  if (numCores > 0) {
    cpuUtilization = (static_cast<double>(coresUsed) / numCores) * 100.0;
  }

  out << "CPU Status:\n";
  out << "Cores Available: " << coresAvailable << "\n";
  out << "Cores Used: " << coresUsed << "\n";
  out << "CPU Utilization: " << cpuUtilization << "%\n";
}

void GlobalScheduler::writeFinishedProcessInfo(std::ostream &out,
                                               const ProcessCache &process) {
  out << "Name: " << process.name << " | Core: Finished"
      << " | " << process.executedInstructions << " / "
      << process.totalInstructions << "\n";
}

ProcessCache GlobalScheduler::createCacheFromProcess(
    const std::shared_ptr<Process> &process) {
  ProcessCache info;
  info.pid = process->getId();
  info.name = process->getName();
  info.coreId = process->getCpuCore();
  info.executedInstructions = process->getExecutedInstructions();
  info.totalInstructions = process->getTotalInstructions();
  info.logs = process->getLogs();

  // Access violation tracking
  info.accessViolation = process->hasAccessViolation();
  info.violationAddress = process->getViolationAddress();
  info.violationTimestamp = process->getViolationTimestamp();

  return info;
}

bool GlobalScheduler::processExistsNoLock(const std::string &pName) {
  return readyProcesses.find(pName) != readyProcesses.end() ||
         waitingProcesses.find(pName) != waitingProcesses.end() ||
         runningProcesses.find(pName) != runningProcesses.end() ||
         finishedProcessCache.find(pName) != finishedProcessCache.end();
}

int GlobalScheduler::generatePid() {
  return generatedProcessCount.fetch_add(1) + 1;
}

void GlobalScheduler::preempt(std::shared_ptr<Process> process, int coreId) {
  {
    std::lock_guard<std::mutex> lock(mutex);
    std::string name = process->getName();
    runningProcesses.erase(name);
    readyProcesses[name] = process;
    process->setState(Process::ProcessState::READY);
  }
  scheduler->enqueue(process, coreId);
}

void GlobalScheduler::requeueProcess(std::shared_ptr<Process> process, int coreId) {
  {
    std::lock_guard<std::mutex> lock(mutex);
    std::string name = process->getName();
    runningProcesses.erase(name);
    readyProcesses[name] = process;
    process->setState(Process::ProcessState::READY);
  }
  scheduler->enqueue(process, coreId);
}

void GlobalScheduler::writeMemoryStamp(int qq) {
  std::filesystem::create_directories("memory_stamps");

  std::ostringstream fname;
  fname << "memory_stamps/memory_stamp_" << std::setw(2) << std::setfill('0') << qq << ".txt";

  std::ofstream out(fname.str());
  if (!out.is_open()) return;

  auto now = std::chrono::system_clock::now();
  std::time_t t = std::chrono::system_clock::to_time_t(now);
  out << "Timestamp: " << std::put_time(std::localtime(&t), "(%m/%d/%Y %I:%M:%S%p)") << "\n\n";

  auto &mm = MemoryManager::get();

  out << "Number of processes in memory: " << mm.getProcessCount() << "\n\n";
  out << "Total external fragmentation in KB: " << mm.getTotalExternalFragmentation() << "\n\n";

  out << mm.visualize();

  out.close();
}

// CPU tick stats for vmstat
uint64_t GlobalScheduler::getTotalActiveTicks() const {
  uint64_t total = 0;
  for (const auto& cs : coreStats) {
    total += cs.activeTicks.load();
  }
  return total;
}

uint64_t GlobalScheduler::getTotalIdleTicks() const {
  uint64_t total = 0;
  for (const auto& cs : coreStats) {
    total += cs.idleTicks.load();
  }
  return total;
}

uint64_t GlobalScheduler::getTotalCpuTicks() const {
  return getTotalActiveTicks() + getTotalIdleTicks();
}

double GlobalScheduler::getCpuUtilization() {
  std::lock_guard<std::mutex> lock(mutex);
  int coresUsed = 0;
  for (int coreId = 0; coreId < numCores; coreId++) {
    bool hasRunningProcess = false;
    for (const auto &pair : runningProcesses) {
      if (pair.second->getCpuCore() == coreId && pair.second->getState() == static_cast<int>(Process::RUNNING)) {
        hasRunningProcess = true;
        break;
      }
    }
    if (hasRunningProcess) {
      coresUsed++;
    }
  }
  return numCores > 0 ? (static_cast<double>(coresUsed) / numCores) * 100.0 : 0.0;
}

CoreStats& GlobalScheduler::getCoreStats(int coreId) {
  return coreStats[coreId];
}