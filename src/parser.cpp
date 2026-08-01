#include "parser.hpp"

#include <sstream>
#include <string_view>

namespace {

bool readNext(std::istringstream &stream, std::string &token) {
  return static_cast<bool>(stream >> token);
}

bool hasNoMoreTokens(std::istringstream &stream) {
  std::string extra;
  return !(stream >> extra);
}

} // namespace

ParsedCommand Parser::parseCommand(std::string_view input) {
  ParsedCommand command;

  const std::string input_text(input);
  std::istringstream stream{input_text};
  std::string token;

  if (!readNext(stream, token)) {
    return command;
  }

  if (token == "exit") {
    if (hasNoMoreTokens(stream)) {
      command.type = ConsoleCommandType::EXIT;
    }
    return command;
  }

  if (token == "initialize") {
    if (hasNoMoreTokens(stream)) {
      command.type = ConsoleCommandType::INIT;
    }
    return command;
  }

  if (token == "screen") {
    if (!readNext(stream, token)) {
      return command;
    }

    command.type = ConsoleCommandType::SCREEN;

    if (token == "-ls") {
      command.screenType = ScreenCommandType::LIST;
      if (hasNoMoreTokens(stream)) {
        return command;
      }
      return ParsedCommand{};
    }

    if (token == "-r" && readNext(stream, command.target) &&
        hasNoMoreTokens(stream)) {
      command.screenType = ScreenCommandType::RESUME;
      return command;
    }

    if (token == "-s") {
      if (!readNext(stream, command.target)) {
        return ParsedCommand{};
      }
      // optional memory size argument
      std::string memToken;
      if (readNext(stream, memToken)) {
        try {
          command.memorySize = static_cast<uint32_t>(std::stoul(memToken));
        } catch (...) {
          return ParsedCommand{};
        }
        if (!hasNoMoreTokens(stream)) {
          return ParsedCommand{};
        }
      }
      command.screenType = ScreenCommandType::CREATE;
      return command;
    }

    if (token == "-c") {
      // screen -c <name> [<memsize>] "<instructions>"
      command.screenType = ScreenCommandType::CREATE_WITH_INSTRUCTIONS;

      if (!readNext(stream, command.target)) {
        return command; // Handled by MainMenuState -> "invalid command"
      }

      std::string nextToken;
      if (!readNext(stream, nextToken)) {
        return command;
      }

      // Check if nextToken is numeric (memory size)
      bool isNum = !nextToken.empty();
      for (char c : nextToken) {
        if (!std::isdigit(static_cast<unsigned char>(c))) {
          isNum = false;
          break;
        }
      }

      if (isNum) {
        try {
          command.memorySize = static_cast<uint32_t>(std::stoul(nextToken));
        } catch (...) {
          return command;
        }

        std::string rest;
        std::getline(stream, rest);
        size_t start = rest.find_first_not_of(" \t");
        if (start != std::string::npos) {
          rest = rest.substr(start);
        } else {
          rest.clear();
        }

        if (rest.size() >= 2 && rest.front() == '"' && rest.back() == '"') {
          rest = rest.substr(1, rest.size() - 2);
        }

        command.instructionString = rest;
      } else {
        // nextToken is not a number, it's the start of the instruction string
        std::string rest;
        std::getline(stream, rest);
        std::string fullInstr = nextToken;
        if (!rest.empty()) {
          fullInstr += rest;
        }

        size_t start = fullInstr.find_first_not_of(" \t");
        if (start != std::string::npos) {
          fullInstr = fullInstr.substr(start);
        }

        if (fullInstr.size() >= 2 && fullInstr.front() == '"' && fullInstr.back() == '"') {
          fullInstr = fullInstr.substr(1, fullInstr.size() - 2);
        }

        command.instructionString = fullInstr;
      }

      return command;
    }

    return ParsedCommand{};
  }

  if (token == "process-smi") {
    if (hasNoMoreTokens(stream)) {
      command.type = ConsoleCommandType::PROCESS_SMI;
    }

    return command;
  }

  if (token == "report-util") {
    if (hasNoMoreTokens(stream)) {
      command.type = ConsoleCommandType::REPORT_UTIL;
    }

    return command;
  }

  if (token == "scheduler-start") {
    if (hasNoMoreTokens(stream)) {
      command.type = ConsoleCommandType::SCHEDULER_START;
    }
    return command;
  }

  if (token == "scheduler-stop") {
    if (hasNoMoreTokens(stream)) {
      command.type = ConsoleCommandType::SCHEDULER_STOP;
    }
    return command;
  }

  if (token == "vmstat") {
    if (hasNoMoreTokens(stream)) {
      command.type = ConsoleCommandType::VMSTAT;
    }
    return command;
  }

  if (token == "clear") {
    if (hasNoMoreTokens(stream)) {
      command.type = ConsoleCommandType::CLEAR;
    }
    return command;
  }

  return ParsedCommand{};
}
