//a template for the process
#pragma once

#include <string>
#include <vector>
#include <memory>
#include <unordered_map>
#include <atomic>
#include <mutex>
#include <cstdint>
#include "commands/icommand.hpp"

class Process {
public:
    static constexpr int CORE_UNASSIGNED = -1;
    static constexpr int CORE_FINISHED   = -2;

    // Symbol table constraints
    static constexpr int MAX_VARIABLES = 32;
    static constexpr int SYMBOL_TABLE_SIZE_BYTES = 64;

    enum ProcessState {
        READY,
        WAITING,
        RUNNING,
        FINISHED
    };

    Process(const std::string& processName, int processId, int numInstructions,
            uint32_t memorySize = 0);

    void executeInstruction();
    int getRemainingInstructions() const;
    int getExecutedInstructions() const;
    int getTotalInstructions() const;
    bool hasFinished() const;
    int getId() const;
    std::string getName() const;
    int getCpuCore() const;

    uint16_t getVariable(const std::string& name);
    uint32_t getVarAddress(const std::string& name);
    size_t getNumVars() const;

    ProcessState getState() const;
    unsigned long long getWakeUpTick() const;
    std::vector<std::string> getLogs() const;

    // Memory model
    uint32_t getMemorySize() const;
    uint32_t getNumPages() const;

    // Access violation
    void setAccessViolation(const std::string& hexAddr);
    bool hasAccessViolation() const;
    std::string getViolationAddress() const;
    std::string getViolationTimestamp() const;

    void addCommand(std::shared_ptr<ICommand> command);
    void setState(ProcessState newState);
    void setCpuCore(int newCoreId);
    void setArrivalTime(unsigned long long newTime);

    void setVariable(const std::string& name, uint16_t value);

    void addLog(const std::string& logMessage);
    void sleep(uint8_t ticks);
    bool isReadyToWake() const;

private:
    std::string name;
    int id;
    int totalInstructions;
    std::atomic<int> currentInstructionIndex{ 0 };

    std::vector<std::shared_ptr<ICommand>> commandList;
    std::atomic<int> processState;
    std::atomic<int> cpuCore{ -1 };
    unsigned long long arrivalTime;

    std::unordered_map<std::string, uint16_t> variables;
    std::unordered_map<std::string, uint32_t> varAddresses;

    std::vector<std::string> logs;
    mutable std::mutex logsMutex;
    std::atomic<unsigned long long> wakeUpTick{ ~0ULL };

    // Memory model
    uint32_t memorySize = 0;
    uint32_t numPages = 0;

    // Access violation tracking
    bool accessViolation = false;
    std::string violationAddress;
    std::string violationTimestamp;
};

