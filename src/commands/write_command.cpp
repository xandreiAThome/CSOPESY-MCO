#include "commands/write_command.hpp"
#include "scheduler/process.hpp"
#include "memory/memory_manager.hpp"
#include "globals.hpp"
#include <iomanip>
#include <sstream>

WriteCommand::WriteCommand(uint32_t memoryAddress, const Operand& valueOp)
    : memoryAddress(memoryAddress), valueOp(valueOp) {
}

bool WriteCommand::execute(Process& process) {
    std::ostringstream hexStream;
    hexStream << "0x" << std::hex << std::uppercase << memoryAddress;
    std::string hexAddrStr = hexStream.str();

    uint32_t maxMem = process.getMemorySize();
    if (maxMem == 0) {
        maxMem = Globals::get().minMemPerProc;
    }

    // Boundary check for access violation
    if (memoryAddress >= maxMem) {
        process.setAccessViolation(hexAddrStr);
        process.addLog("WRITE Failure. Memory access violation at address " + hexAddrStr);
        return false;
    }

    uint16_t val = valueOp.resolve(process);

    process.addLog("WRITE " + hexAddrStr + " " + std::to_string(val));
    return true;
}
