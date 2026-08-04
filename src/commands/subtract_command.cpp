#include "commands/subtract_command.hpp"
#include "scheduler/process.hpp"
#include "memory/memory_manager.hpp"

SubtractCommand::SubtractCommand(
    const std::string& destinationVariable,
    const Operand& leftOperand,
    const Operand& rightOperand
) : destinationVariable(destinationVariable),
leftOperand(leftOperand),
rightOperand(rightOperand) {
}

void SubtractCommand::execute(Process& process) {
    MemoryManager::get().accessPage(process.getId(), 0);    // access page 0 (symbol table)

    std::string leftLog = leftOperand.toLogString(process);
    std::string rightLog = rightOperand.toLogString(process);

    int result = leftOperand.resolve(process) - rightOperand.resolve(process);

    if (result < 0) {
        result = 0;
    }

    process.setVariable(destinationVariable, static_cast<uint16_t>(result));
    uint32_t address = process.getVarAddress(destinationVariable);

    MemoryManager::get().writeMemory(process.getId(), address, result, true);

    process.addLog(
        destinationVariable + " = " +
        leftLog + " - " +
        rightLog + " is performed. " +
        destinationVariable + " is now " + std::to_string(result)
    );
}