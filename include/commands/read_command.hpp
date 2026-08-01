#pragma once

#include "commands/icommand.hpp"
#include <string>
#include <cstdint>

class ReadCommand : public ICommand {
public:
    ReadCommand(const std::string& varName, uint32_t memoryAddress);
    void execute(Process& process) override;

    uint32_t getMemoryAddress() const { return memoryAddress; }
    std::string getVarName() const { return varName; }

private:
    std::string varName;
    uint32_t memoryAddress;
};
