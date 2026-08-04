#include "commands/declare_command.hpp"
#include "scheduler/process.hpp"
#include "memory/memory_manager.hpp"
#include <string>

DeclareCommand::DeclareCommand(const std::string& varName, uint16_t value)
    : varName(varName), value(value) {
}

void DeclareCommand::execute(Process& process) {


    process.setVariable(varName, value);

    uint32_t address = process.getVarAddress(varName);

    MemoryManager::get().writeMemory(process.getId(), address, value, true);

    process.addLog(
        varName + " is declared as " + std::to_string(value)
    );
}