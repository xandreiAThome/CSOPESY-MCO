#include "scheduler/process.hpp"
#include "memory/memory_manager.hpp"
#include "globals.hpp"
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

Process::Process(const std::string& processName, int processId, int numInstructions,
                 uint32_t memorySize)
    : name(processName), id(processId), totalInstructions(numInstructions),
    processState(static_cast<int>(ProcessState::READY)),
    memorySize(memorySize) {
    if (memorySize > 0) {
        auto& globals = Globals::get();
        numPages = memorySize / globals.memPerFrame;
        if (numPages == 0) numPages = 1;
    }
}

void Process::executeInstruction() {
    if (!hasFinished()) {
        commandList[currentInstructionIndex.load()]->execute(*this);
        currentInstructionIndex.fetch_add(1);
    }
}

int Process::getRemainingInstructions() const {
    return totalInstructions - currentInstructionIndex.load();
}

int Process::getExecutedInstructions() const {
    return currentInstructionIndex.load();
}

bool Process::hasFinished() const {
    return currentInstructionIndex.load() >= totalInstructions;
}

int Process::getTotalInstructions() const {
    return totalInstructions;
}

int Process::getId() const {
    return id;
}

std::string Process::getName() const {
    return name;
}

int Process::getCpuCore() const {
    return cpuCore.load();
}

uint16_t Process::getVariable(const std::string& name) {
    if (variables.find(name) == variables.end()) {
        variables[name] = 0;
    }
    return variables[name];
}

uint32_t Process::getVarAddress(const std::string& name) {
    if (variables.find(name) == variables.end()) {
        return 0;
    }

    return varAddresses[name];
}

size_t Process::getNumVars() const {
    return variables.size();
}

Process::ProcessState Process::getState() const {
    return static_cast<ProcessState>(processState.load());
}

unsigned long long Process::getWakeUpTick() const {
    return wakeUpTick.load();
}

std::vector<std::string> Process::getLogs() const {
    std::lock_guard<std::mutex> lock(logsMutex);
    return logs;
}

void Process::addCommand(std::shared_ptr<ICommand> command) {
    commandList.push_back(command);
    totalInstructions = commandList.size();
}

void Process::setState(ProcessState newState) {
    processState.store(static_cast<int>(newState));
}

void Process::setCpuCore(int newCoreId) {
    cpuCore.store(newCoreId);
}

void Process::setArrivalTime(unsigned long long newTime) {
    this->arrivalTime = newTime;
}

void Process::setVariable(const std::string& name, uint16_t value) {
    auto it = variables.find(name);

    // Existing variable: update value without changing its address
    if (it != variables.end()) {
        it->second = value;
        return;
    }

    // New variable: enforce the 32-variable limit
    if (variables.size() >= MAX_VARIABLES) {
        return;
    }

    const uint32_t address =
        static_cast<uint32_t>(variables.size() * sizeof(uint16_t));

    varAddresses[name] = address;
    variables[name] = value;

    MemoryManager::get().writeMemory(getId(), address, value, true);
}


void Process::addLog(const std::string& logMessage) {
    std::lock_guard<std::mutex> lock(logsMutex);
    logs.push_back(logMessage);
}

void Process::sleep(uint8_t ticks) {
    wakeUpTick.store(Globals::get().cpuCycles + ticks);
    processState.store(static_cast<int>(ProcessState::WAITING));
}

bool Process::isReadyToWake() const {
    return static_cast<ProcessState>(processState.load()) == ProcessState::WAITING
        && Globals::get().cpuCycles >= wakeUpTick.load();
}

// Memory model getters
uint32_t Process::getMemorySize() const {
    return memorySize;
}

uint32_t Process::getNumPages() const {
    return numPages;
}

// Access violation
void Process::setAccessViolation(const std::string& hexAddr) {
    accessViolation = true;
    violationAddress = hexAddr;

    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::ostringstream oss;
    oss << std::put_time(std::localtime(&t), "%H:%M:%S");
    violationTimestamp = oss.str();

    processState.store(static_cast<int>(ProcessState::FINISHED));
}

bool Process::hasAccessViolation() const {
    return accessViolation;
}

std::string Process::getViolationAddress() const {
    return violationAddress;
}

std::string Process::getViolationTimestamp() const {
    return violationTimestamp;
}
