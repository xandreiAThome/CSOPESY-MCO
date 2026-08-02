#include "console.hpp"
#include "globals.hpp"
#include "memory/memory_manager.hpp"
#include "memory/paging_allocator.hpp"
#include "parser.hpp"
#include "scheduler/global_scheduler.hpp"
#include "scheduler/process_cache.hpp"
#include "commands/command_parser.hpp"
#include "terminal_utils.hpp"
#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <thread>

const char *UninitializedState::commandPrompt() const {
  return "Choose command (initialize, exit, clear):";
}

const char *UninitializedState::invalidCommandMessage() const {
  return "Unknown command. Type initialize to start.";
}

const char *MainMenuState::commandPrompt() const {
  return "Choose command (screen -ls, screen -s <name> <size>, screen -c <name> <size> \"<instructions>\", "
         "screen -r <name>, scheduler-start, scheduler-stop, report-util, clear, exit):";
}

const char *MainMenuState::invalidCommandMessage() const {
  return "Unknown command. Try again.";
}

// const char *ProcessScreenState::commandPrompt() const {
//   return "Choose command (process-smi, clear, exit):";
// }

const char *ProcessScreenState::invalidCommandMessage() const {
  return "Unknown command. Try again.";
}

const char *UninitializedState::current_state() const {
  return "Cli uninitialized";
}

const char *MainMenuState::current_state() const { return "Cli main menu"; }

ProcessScreenState::ProcessScreenState(const std::string &processName)
    : attachedProcessName(processName) {
  customPrompt =
      "Choose command for " + processName + " (process-smi, clear, exit):";
  customState = "Attached to Screen: " + processName;
}

const char *ProcessScreenState::commandPrompt() const {
  return customPrompt.c_str();
}

const char *ProcessScreenState::current_state() const {
  return customState.c_str();
}

bool UninitializedState::accepts(const ParsedCommand &command) const {
  return command.type == ConsoleCommandType::INIT;
}

void UninitializedState::handle(Console &console,
                                const ParsedCommand &command) {
  if (command.type == ConsoleCommandType::INIT) {
    bool configSuccess = Globals::get().init();
    clearTerminal();

    if (configSuccess) {
      console.setState(std::make_unique<MainMenuState>());
      std::cout << "Settings initialized:\n";
      std::cout << "Number of CPUs: " << Globals::get().numCpu << '\n';
      std::cout << "Scheduler: "
                << (Globals::get().scheduler == SchedulerType::FCFS ? "FCFS"
                                                                    : "RR")
                << '\n';
      std::cout << "Quantum Cycles: " << Globals::get().quantumCycles << '\n';
      std::cout << "Batch Process Frequency: "
                << Globals::get().batchProcessFreq << '\n';
      std::cout << "Minimum Instructions: " << Globals::get().minIns << '\n';
      std::cout << "Maximum Instructions: " << Globals::get().maxIns << '\n';
      std::cout << "Delay Per Execution: " << Globals::get().delayPerExec
                << '\n';
      std::cout << "Max Overall Mem: " << Globals::get().maxOverallMem << '\n';
      std::cout << "Mem Per Frame/Page: " << Globals::get().memPerFrame << '\n';
    } else {
      std::cout << "Errors found in config.txt \n";
    }

    PagingAllocator::get().initialize(Globals::get().maxOverallMem, Globals::get().memPerFrame);
    GlobalScheduler::get().start();
  }
}

bool MainMenuState::accepts(const ParsedCommand &command) const {
  return (command.type == ConsoleCommandType::SCREEN &&
          (command.screenType == ScreenCommandType::LIST ||
           command.screenType == ScreenCommandType::CREATE ||
           command.screenType == ScreenCommandType::CREATE_WITH_INSTRUCTIONS ||
           command.screenType == ScreenCommandType::RESUME)) ||
         command.type == ConsoleCommandType::SCHEDULER_START ||
         command.type == ConsoleCommandType::SCHEDULER_STOP ||
         command.type == ConsoleCommandType::REPORT_UTIL ||
         command.type == ConsoleCommandType::VMSTAT ||
         command.type == ConsoleCommandType::PROCESS_SMI;
}

void MainMenuState::handle(Console &console, const ParsedCommand &command) {
  if (command.screenType == ScreenCommandType::LIST) {
    GlobalScheduler::get().printProcessReport();
    return;
  }

  if (command.screenType == ScreenCommandType::CREATE) {
    if (!GlobalScheduler::get().processExists(command.target)) {
      // Validate memory size if provided
      if (command.memorySize > 0) {
        uint32_t mem = command.memorySize;
        bool isPow2 = (mem & (mem - 1)) == 0;
        if (!isPow2 || mem < 64 || mem > 65536) {
          std::cout << "invalid memory allocation\n";
          return;
        }
      }
      GlobalScheduler::get().createProcess(command.target, command.memorySize);

      clearTerminal();
      console.setState(std::make_unique<ProcessScreenState>(command.target));
      return;
    } else {
      std::cout << "Process name already exists\n";
    }
  }

  // screen -c <name> <memsize> "<instructions>"
  if (command.screenType == ScreenCommandType::CREATE_WITH_INSTRUCTIONS) {
    if (command.target.empty()) {
      std::cout << "invalid command\n";
      return;
    }

    if (GlobalScheduler::get().processExists(command.target)) {
      std::cout << "Process name already exists\n";
      return;
    }

    // Validate memory size
    uint32_t mem = command.memorySize;
    if (mem > 0) {
      bool isPow2 = (mem & (mem - 1)) == 0;
      if (!isPow2 || mem < 64 || mem > 65536) {
        std::cout << "invalid memory allocation\n";
        return;
      }
    }

    // Parse instructions
    auto parsedCommands = CommandParser::parseInstructionString(command.instructionString);

    if (parsedCommands.empty() || parsedCommands.size() < 1 || parsedCommands.size() > 50) {
      std::cout << "invalid command\n";
      return;
    }

    GlobalScheduler::get().createProcessWithCommands(command.target, command.memorySize, parsedCommands);

    clearTerminal();
    console.setState(std::make_unique<ProcessScreenState>(command.target));
    return;
  }

  if (command.screenType == ScreenCommandType::RESUME) {

    if (GlobalScheduler::get().processExists(command.target)) {
      // Check for access violation before resuming
      ProcessCache cache;
      if (GlobalScheduler::get().getProcessCache(command.target, cache) &&
          cache.accessViolation) {
        std::cout << "Process " << command.target
                  << " shut down due to memory access violation error "
                  << "that occurred at " << cache.violationTimestamp << ". "
                  << cache.violationAddress << " invalid.\n";
        return;
      }
      clearTerminal();
      console.setState(std::make_unique<ProcessScreenState>(command.target));
      return;
    } else {
      std::cout << "Process " << command.target << " not found.\n";
    }
  }

  if (command.type == ConsoleCommandType::SCHEDULER_START) {
    GlobalScheduler::get().toggleProcessGeneration(true);
    std::cout << "Process generation started.\n";
    return;
  }

  if (command.type == ConsoleCommandType::SCHEDULER_STOP) {
    GlobalScheduler::get().toggleProcessGeneration(false);
    std::cout << "Process generation stopped.\n";
    return;
  }

  if (command.type == ConsoleCommandType::REPORT_UTIL) {
    GlobalScheduler::get().writeProcessReportToFile();
    return;
  }

  // vmstat command
  if (command.type == ConsoleCommandType::VMSTAT) {
    auto &mm = MemoryManager::get();
    auto &gs = GlobalScheduler::get();
    size_t totalMem = Globals::get().maxOverallMem;
    size_t freeMem = mm.getTotalFreeMemory();
    size_t usedMem = totalMem - freeMem;

    std::cout << "Total memory      : " << totalMem << " bytes\n";
    std::cout << "Used memory       : " << usedMem << " bytes\n";
    std::cout << "Free memory       : " << freeMem << " bytes\n";
    std::cout << "Idle cpu ticks    : " << gs.getTotalIdleTicks() << "\n";
    std::cout << "Active cpu ticks  : " << gs.getTotalActiveTicks() << "\n";
    std::cout << "Total cpu ticks   : " << gs.getTotalCpuTicks() << "\n";
    std::cout << "Num paged in      : 0\n"; // TODO: Wire to MemoryManager
                                            // paging stats
    std::cout << "Num paged out     : 0\n"; // TODO: Wire to MemoryManager
                                            // paging stats
    return;
  }

  // process-smi in main menu (memory summary view)
  if (command.type == ConsoleCommandType::PROCESS_SMI) {
    auto &mm = MemoryManager::get();
    size_t totalMem = Globals::get().maxOverallMem;
    size_t freeMem = mm.getTotalFreeMemory();
    size_t usedMem = totalMem - freeMem;

    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::ostringstream ts;
    ts << std::put_time(std::localtime(&t), "%m/%d/%Y %I:%M:%S%p");

    auto &gs = GlobalScheduler::get();
    uint64_t active = gs.getTotalActiveTicks();
    uint64_t total = gs.getTotalCpuTicks();
    double cpuUtil =
        total > 0 ? (static_cast<double>(active) / total) * 100.0 : 0.0;

    std::cout << "----------------------------------------------\n";
    std::cout << "| PROCESS-SMI V01.00 " << ts.str() << " |\n";
    std::cout << "|============================================|\n";
    std::cout << "| CPU-Util: " << std::fixed << std::setprecision(0) << cpuUtil
              << "%\n";
    std::cout << "| Memory Usage: " << usedMem << " / " << totalMem
              << " bytes\n";
    std::cout << "|============================================|\n";
    std::cout << "----------------------------------------------\n";

    std::cout << "Running processes and memory usage:\n";
    std::cout << "----------------------------------------------\n";

    auto blocks = mm.getProcessAddresses();
    if (blocks.empty()) {
      std::cout << "No processes in memory.\n";
    } else {
      for (const auto &block : blocks) {
        std::cout << block.processName << "   " << block.size << " bytes\n";
      }
    }
    std::cout << "----------------------------------------------\n";
    return;
  }

  if (command.type == ConsoleCommandType::EXIT) {
    std::cout << "Shutting down...\n";
    Globals::get().running = false;
    GlobalScheduler::get().stop();

    while (!GlobalScheduler::get().finished() ||
           !GlobalScheduler::get().allWorkersFinished()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }
}

bool ProcessScreenState::accepts(const ParsedCommand &command) const {
  return command.type == ConsoleCommandType::EXIT ||
         command.type == ConsoleCommandType::PROCESS_SMI;
}

void ProcessScreenState::handle(Console &console,
                                const ParsedCommand &command) {
  if (command.type == ConsoleCommandType::EXIT) {
    clearTerminal();
    console.setState(std::make_unique<MainMenuState>());
    return;
  }

  if (command.type == ConsoleCommandType::PROCESS_SMI) {

    ProcessCache process;
    bool processFound =
        GlobalScheduler::get().getProcessCache(attachedProcessName, process);

    if (!processFound) {
      std::cout << "Process " << attachedProcessName << " not found.\n";
      return;
    }

    std::cout << "Process name: " << process.name << "\n";
    std::cout << "ID: " << process.pid << "\n\n";

    std::cout << "Logs:\n";
    int line = 0;
    for (const auto &log : process.logs) {
      std::cout << line << ":: " << log << "\n";
      line++;
    }

    std::cout << "\nCurrent instruction line: " << process.executedInstructions
              << "\n";
    std::cout << "Lines of code: " << process.totalInstructions << "\n";

    if (process.executedInstructions == process.totalInstructions) {
      std::cout << "Finished!\n\n";
    }

    return;
  }
}