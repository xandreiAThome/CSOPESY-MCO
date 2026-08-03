#include "commands/write_command.hpp"
#include "scheduler/process.hpp"
#include "memory/memory_manager.hpp"
#include "globals.hpp"
#include <iomanip>
#include <sstream>

WriteCommand::WriteCommand(uint32_t memoryAddress, const Operand& valueOp)
    : memoryAddress(memoryAddress), valueOp(valueOp) {
}

void WriteCommand::execute(Process& process) {
    std::ostringstream hexStream;
    hexStream << "0x" << std::hex << std::uppercase << memoryAddress;
    std::string hexAddrStr = hexStream.str();


    // Boundary check for access violation
    if (!MemoryManager::get().isValidAddress(process.getId(), memoryAddress)) {
        process.setAccessViolation(hexAddrStr);
        process.addLog("Memory access violation at address " + hexAddrStr);
        return;
    }

    uint16_t val = valueOp.resolve(process);
    bool varVal = valueOp.isVar();  // Check if operand is variable
    MemoryManager::get().writeMemory(process.getId(), memoryAddress, val, varVal);

    process.addLog("WRITE " + hexAddrStr + " " + std::to_string(val));
}
