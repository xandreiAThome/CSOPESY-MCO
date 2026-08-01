#pragma once

#include <cstdint>
#include <string>
#include <string_view>

enum class ConsoleCommandType {
  EXIT,
  INIT,
  SCHEDULER_START,
  SCHEDULER_STOP,
  REPORT_UTIL,
  CLEAR,
  SCREEN,
  PROCESS_SMI,
  VMSTAT,
  UNKNOWN,
};

enum class ScreenCommandType {
  LIST,
  CREATE,
  CREATE_WITH_INSTRUCTIONS,
  RESUME,
  UNKNOWN,
};

struct ParsedCommand {
  ConsoleCommandType type{ConsoleCommandType::UNKNOWN};
  ScreenCommandType screenType{ScreenCommandType::UNKNOWN};
  std::string target;
  uint32_t memorySize = 0;             // MO2: for screen -s and -c
  std::string instructionString;       // MO2: for screen -c
};

class Parser {
public:
  static ParsedCommand parseCommand(std::string_view input);
};
