#include "commands/write_command.hpp"
#include "scheduler/process.hpp"
#include "memory/memory_manager.hpp"
#include "memory/paging_allocator.hpp"
#include "globals.hpp"
#include <iomanip>
#include <sstream>

WriteCommand::WriteCommand(uint32_t memoryAddress, const Operand& valueOp)
    : memoryAddress(memoryAddress), valueOp(valueOp) {
}

bool WriteCommand::execute(Process& process)
{
    std::ostringstream hexStream;
    hexStream << "0x"
        << std::hex
        << std::uppercase
        << memoryAddress;

    const std::string hexAddrStr = hexStream.str();
    const uint32_t maxMem = process.getMemorySize();

    constexpr uint32_t valueSize = sizeof(uint16_t);

    // A uint16_t requires memoryAddress and memoryAddress + 1.
    if (maxMem < valueSize ||
        memoryAddress > maxMem - valueSize) {
        process.setAccessViolation(hexAddrStr);
        process.addLog(
            "WRITE Failure. Memory access violation at address "
            + hexAddrStr
        );
        return false;
    }

    const uint16_t value = valueOp.resolve(process);

    const bool written = PagingAllocator::get().writeUint16(
        process.getId(),
        memoryAddress,
        value
    );

    if (!written) {
        process.addLog(
            "WRITE Failure. Unable to access page for address "
            + hexAddrStr
        );
        return false;
    }

    process.addLog(
        "WRITE "
        + hexAddrStr
        + " "
        + std::to_string(value)
    );

    return true;
}
