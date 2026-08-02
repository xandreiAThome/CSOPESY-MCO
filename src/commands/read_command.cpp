#include "commands/read_command.hpp"
#include "scheduler/process.hpp"
#include "memory/memory_manager.hpp"
#include "memory/paging_allocator.hpp"
#include "globals.hpp"
#include <iomanip>
#include <sstream>

ReadCommand::ReadCommand(const std::string& varName, uint32_t memoryAddress)
    : varName(varName), memoryAddress(memoryAddress) {
}

bool ReadCommand::execute(Process& process)
{
    std::ostringstream hexStream;
    hexStream << "0x"
        << std::hex
        << std::uppercase
        << memoryAddress;

    const std::string hexAddrStr = hexStream.str();
    const uint32_t maxMem = process.getMemorySize();

    constexpr uint32_t valueSize = sizeof(uint16_t);

    if (maxMem < valueSize ||
        memoryAddress > maxMem - valueSize) {
        process.setAccessViolation(hexAddrStr);
        process.addLog(
            "READ Failure. Memory access violation at address "
            + hexAddrStr
        );
        return false;
    }

    uint16_t value = 0;

    if (!PagingAllocator::get().readUint16(
        process.getId(),
        memoryAddress,
        value)) {
        process.addLog(
            "READ Failure. Unable to access page for address "
            + hexAddrStr
        );
        return false;
    }

    process.setVariable(varName, value);

    process.addLog(
        "READ "
        + varName
        + " "
        + hexAddrStr
        + " -> value: "
        + std::to_string(value)
    );

    return true;
}