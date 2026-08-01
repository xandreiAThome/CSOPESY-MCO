#pragma once

#include "commands/icommand.hpp"
#include "commands/operand.hpp"
#include <string>
#include <cstdint>

class WriteCommand : public ICommand {
public:
    WriteCommand(uint32_t memoryAddress, const Operand& valueOp);
    void execute(Process& process) override;

    uint32_t getMemoryAddress() const { return memoryAddress; }

private:
    uint32_t memoryAddress;
    Operand valueOp;
};
