#pragma once

#include "commands/icommand.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class CommandParser {
public:
    // Parse semicolon-separated instruction string for screen -c command
    // Returns vector of commands, or empty vector if invalid
    static std::vector<std::shared_ptr<ICommand>> parseInstructionString(const std::string& input);

private:
    static std::shared_ptr<ICommand> parseSingleInstruction(const std::string& line);
    static uint32_t parseHexAddress(const std::string& token);
};
