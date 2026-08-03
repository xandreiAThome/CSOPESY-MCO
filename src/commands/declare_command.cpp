#include "commands/declare_command.hpp"
#include "scheduler/process.hpp"
#include "memory/memory_manager.hpp"
#include <string>

DeclareCommand::DeclareCommand(const std::string& varName, uint16_t value)
    : varName(varName), value(value) {
}

void DeclareCommand::execute(Process& process) {
    MemoryManager::get().accessPage(process.getId(), 0);    // access page 0 (symbol table)


    process.setVariable(varName, value);
    process.addLog(
        varName + " is declared as " + std::to_string(value)
    );
}