#include "commands/read_command.hpp"
#include "scheduler/process.hpp"
#include "memory/memory_manager.hpp"
#include "globals.hpp"
#include <iomanip>
#include <sstream>

ReadCommand::ReadCommand(const std::string& varName, uint32_t memoryAddress)
    : varName(varName), memoryAddress(memoryAddress) {
}

void ReadCommand::execute(Process& process) {
    std::ostringstream hexStream;
    hexStream << "0x" << std::hex << std::uppercase << memoryAddress;
    std::string hexAddrStr = hexStream.str();

    // Boundary check for access violation
    if (!MemoryManager::get().isValidAddress(process.getId(), memoryAddress)) {
        process.setAccessViolation(hexAddrStr);
        process.addLog("Memory access violation at address " + hexAddrStr);
        return;
    }

    // Read uint16 value from memory
    uint16_t val = MemoryManager::get().readMemory(process.getId(), memoryAddress);
    process.setVariable(varName, val);

    process.addLog("READ " + varName + " " + hexAddrStr + " -> value: " + std::to_string(val));
}
