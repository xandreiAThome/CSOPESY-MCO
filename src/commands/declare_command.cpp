#include "commands/declare_command.hpp"
#include "scheduler/process.hpp"
#include "memory/paging_allocator.hpp"
#include <string>

DeclareCommand::DeclareCommand(const std::string& varName, uint16_t value)
    : varName(varName), value(value) {
}

bool DeclareCommand::execute(Process& process) {
    // allocate symbol table page (page 0)
    if (!PagingAllocator::get().allocate(
        process.getId(),
        0)) {
        return false;   // page fault
    }

    process.setVariable(varName, value);
    process.addLog(
        varName + " is declared as " + std::to_string(value)
    );

    return true;
}