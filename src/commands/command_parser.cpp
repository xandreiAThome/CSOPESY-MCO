#include "commands/command_parser.hpp"
#include "commands/add_command.hpp"
#include "commands/declare_command.hpp"
#include "commands/operand.hpp"
#include "commands/print_command.hpp"
#include "commands/read_command.hpp"
#include "commands/sleep_command.hpp"
#include "commands/subtract_command.hpp"
#include "commands/write_command.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <iostream>

namespace {

std::string trim(const std::string& str) {
    size_t first = str.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    size_t last = str.find_last_not_of(" \t\r\n");
    return str.substr(first, (last - first + 1));
}

bool isNumeric(const std::string& str) {
    if (str.empty()) return false;
    for (char c : str) {
        if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

Operand parseOperand(const std::string& token) {
    std::string t = trim(token);
    if (isNumeric(t)) {
        uint16_t val = static_cast<uint16_t>(std::stoul(t) & 0xFFFF);
        return Operand::value(val);
    }
    return Operand::variable(t);
}

} // namespace

uint32_t CommandParser::parseHexAddress(const std::string& token) {
    std::string t = trim(token);
    if (t.rfind("0x", 0) == 0 || t.rfind("0X", 0) == 0) {
        t = t.substr(2);
    }
    if (t.empty()) return 0;
    return static_cast<uint32_t>(std::stoul(t, nullptr, 16));
}

std::vector<std::shared_ptr<ICommand>> CommandParser::parseInstructionString(const std::string& input) {
    std::vector<std::shared_ptr<ICommand>> commands;
    std::stringstream ss(input);
    std::string item;

    while (std::getline(ss, item, ';')) {
        std::string trimmed = trim(item);
        if (trimmed.empty()) continue;

        auto cmd = parseSingleInstruction(trimmed);
        if (!cmd) {
            return {}; // Invalid instruction
        }
        commands.push_back(cmd);
    }

    return commands;
}

std::shared_ptr<ICommand> CommandParser::parseSingleInstruction(const std::string& line) {
    std::string trimmed = trim(line);
    if (trimmed.empty()) return nullptr;

    // Check for PRINT("...") format
    if (trimmed.rfind("PRINT(", 0) == 0 && trimmed.back() == ')') {
        std::string inner = trimmed.substr(6, trimmed.size() - 7);
        inner = trim(inner);

        // e.g. "Result: " + varC  OR  "Result: "
        size_t plusPos = inner.find('+');
        if (plusPos != std::string::npos) {
            std::string msgPart = trim(inner.substr(0, plusPos));
            std::string varPart = trim(inner.substr(plusPos + 1));

            // Strip quotes from msgPart
            if (msgPart.size() >= 2 && msgPart.front() == '"' && msgPart.back() == '"') {
                msgPart = msgPart.substr(1, msgPart.size() - 2);
            }

            return std::make_shared<PrintCommand>(msgPart, varPart);
        } else {
            // Strip quotes from inner
            if (inner.size() >= 2 && inner.front() == '"' && inner.back() == '"') {
                inner = inner.substr(1, inner.size() - 2);
            }
            return std::make_shared<PrintCommand>(inner);
        }
    }

    std::stringstream ss(trimmed);
    std::string keyword;
    ss >> keyword;

    std::transform(keyword.begin(), keyword.end(), keyword.begin(), ::toupper);

    try {
        if (keyword == "DECLARE") {
            std::string varName;
            uint16_t val;
            if (ss >> varName >> val) {
                return std::make_shared<DeclareCommand>(varName, val);
            }
        } else if (keyword == "ADD") {
            std::string target, op1Str, op2Str;
            if (ss >> target >> op1Str >> op2Str) {
                return std::make_shared<AddCommand>(target, parseOperand(op1Str), parseOperand(op2Str));
            }
        } else if (keyword == "SUBTRACT") {
            std::string target, op1Str, op2Str;
            if (ss >> target >> op1Str >> op2Str) {
                return std::make_shared<SubtractCommand>(target, parseOperand(op1Str), parseOperand(op2Str));
            }
        } else if (keyword == "WRITE") {
            std::string addrStr, valStr;
            if (ss >> addrStr >> valStr) {
                uint32_t addr = parseHexAddress(addrStr);
                return std::make_shared<WriteCommand>(addr, parseOperand(valStr));
            }
        } else if (keyword == "READ") {
            std::string varName, addrStr;
            if (ss >> varName >> addrStr) {
                uint32_t addr = parseHexAddress(addrStr);
                return std::make_shared<ReadCommand>(varName, addr);
            }
        } else if (keyword == "PRINT") {
            std::string rest;
            std::getline(ss, rest);
            rest = trim(rest);
            if (rest.size() >= 2 && rest.front() == '"' && rest.back() == '"') {
                rest = rest.substr(1, rest.size() - 2);
            }
            return std::make_shared<PrintCommand>(rest);
        } else if (keyword == "SLEEP") {
            uint16_t ticks;
            if (ss >> ticks) {
                return std::make_shared<SleepCommand>(static_cast<uint8_t>(ticks));
            }
        }
    } catch (...) {
        return nullptr;
    }

    return nullptr;
}
