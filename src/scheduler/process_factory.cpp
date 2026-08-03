#include "scheduler/process_factory.hpp"

#include "commands/add_command.hpp"
#include "commands/declare_command.hpp"
#include "commands/operand.hpp"
#include "commands/print_command.hpp"
#include "commands/sleep_command.hpp"
#include "commands/subtract_command.hpp"
#include "commands/for_command.hpp"
#include "commands/read_command.hpp"
#include "commands/write_command.hpp"
#include "globals.hpp"

#include "random_utils.hpp"

std::shared_ptr<Process>
ProcessFactory::createProcess(const std::string &processName, int processId,
                              int numInstructions) {
  uint32_t minMem = Globals::get().minMemPerProc;
  uint32_t maxMem = Globals::get().maxMemPerProc;
  std::vector<uint32_t> validSizes;
  for (uint32_t i = minMem; i <= maxMem; i *= 2) {
      validSizes.push_back(i);
  }
  uint32_t memSize = validSizes[randInt(static_cast<int>(validSizes.size()))];

  auto process = std::make_shared<Process>(processName, processId, 0, memSize);
  generateRandomCommands(process, numInstructions);
  return process;
}

std::shared_ptr<Process>
ProcessFactory::createTestProcess(const std::string &processName,
                                  int processId) {
  auto process = std::make_shared<Process>(processName, processId, 0);
  return process;
}

void ProcessFactory::generateRandomCommands(
    std::shared_ptr<Process> process,
    int numInstructions
) {
    std::vector<std::shared_ptr<ICommand>> finalCommands;

    while (static_cast<int>(finalCommands.size()) < numInstructions) {
        std::shared_ptr<ICommand> rawCommand;

        if (randInt(100) < 15) {
            rawCommand = generateRandomForLoop(1);
        }
        else {
            rawCommand = generateRandomBasicCommand();
        }

        auto expandedCandidate = expandCommand(rawCommand);

        // Only insert for loop if it doesn't surpass the set number of instructions
        if (
            finalCommands.size() + expandedCandidate.size()
            <= static_cast<size_t>(numInstructions)
            ) {
            finalCommands.insert(
                finalCommands.end(),
                expandedCandidate.begin(),
                expandedCandidate.end()
            );
        }
        else {
            finalCommands.push_back(generateRandomBasicCommand());
        }
    }

    for (const auto& cmd : finalCommands) {
        process->addCommand(cmd);
    }
}

// Expand command if for loop. If not for loop, return same command
std::vector<std::shared_ptr<ICommand>>
ProcessFactory::expandCommand(
    const std::shared_ptr<ICommand>& command
) {
    std::vector<std::shared_ptr<ICommand>> expanded;

    auto forCommand = std::dynamic_pointer_cast<ForCommand>(command);

    if (forCommand) {
        forCommand->expandInto(expanded, 1);
    }
    else {
        expanded.push_back(command);
    }

    return expanded;
}

// Optional expand an already given vector of commands 
// e.g. [FOR(...), ADD, ADD, FOR(...)]
std::vector<std::shared_ptr<ICommand>>
ProcessFactory::expandCommands(
    const std::vector<std::shared_ptr<ICommand>>& commands
) {
    std::vector<std::shared_ptr<ICommand>> expanded;

    for (const auto& command : commands) {
        auto expandedCommand = expandCommand(command);

        expanded.insert(
            expanded.end(),
            expandedCommand.begin(),
            expandedCommand.end()
        );
    }

    return expanded;
}


std::shared_ptr<ICommand>
ProcessFactory::generateRandomBasicCommand() {
    int commandType = randInt(7);  // Randomly select non-for command type
    std::string varName = randomVariableName();

    // helper function for 50/50 variable or literal operand
    auto randomOp = []() -> Operand {
        if (randInt(2) == 0) {
            return Operand::variable(randomVariableName());
        }
        return Operand::value(static_cast<uint16_t>(randInt(100)));
        };

    switch (commandType) {
    case 0:
        return std::make_shared<PrintCommand>();

    case 1:
        return std::make_shared<DeclareCommand>(
            varName,
            static_cast<uint16_t>(randInt(100))
        );

    case 2:
        return std::make_shared<AddCommand>(
            varName,
            randomOp(),
            randomOp()
        );

    case 3:
        return std::make_shared<SubtractCommand>(
            varName,
            randomOp(),
            randomOp()
        );

    case 4:
        return std::make_shared<SleepCommand>(
            static_cast<uint8_t>(1 + randInt(10))
        );

    case 5: {
        // READ command: read from random valid address into a variable
        std::string var = randomVariableName();
        uint32_t addr = static_cast<uint32_t>(randInt(64)) * 2; // Random even address within symbol table area
        return std::make_shared<ReadCommand>(var, addr);
    }
    case 6: {
        // WRITE command: write random value to random valid address
        uint32_t addr = static_cast<uint32_t>(randInt(64)) * 2; // Random even address
        Operand val = Operand::value(static_cast<uint16_t>(randInt(65536)));
        return std::make_shared<WriteCommand>(addr, val);
    }

    default:
        return std::make_shared<PrintCommand>();
    }
}

// Command block for FOR loop
std::vector<std::shared_ptr<ICommand>>
ProcessFactory::generateRandomCommandBlock(
    int numInstructions,
    int currentForDepth
) {
    const int MAX_DEPTH = 3;

    std::vector<std::shared_ptr<ICommand>> block;
    int remaining = numInstructions;

    while (remaining > 0) {
        if (currentForDepth < MAX_DEPTH && randInt(100) < 15) {
            block.push_back(generateRandomForLoop(currentForDepth + 1));
        }
        else {
            block.push_back(generateRandomBasicCommand());
        }

        remaining--;
    }

    return block;
}

std::shared_ptr<ICommand>
ProcessFactory::generateRandomForLoop(int currentForDepth) {
    int innerInstructionsCount = 1 + randInt(3);
    int repeats = 2 + randInt(4);

    auto innerBlock = generateRandomCommandBlock(
        innerInstructionsCount,
        currentForDepth
    );

    return std::make_shared<ForCommand>(innerBlock, repeats);
}


std::string ProcessFactory::randomVariableName() {
  return "var_" + std::to_string(randInt(10));
}

std::shared_ptr<Process> ProcessFactory::createFixedProcess(
    const std::string& processName, int processId) {
    auto process = std::make_shared<Process>(processName, processId, 0);

    // seed x, y, z = 0 explicitly, satisfying "in symbol table" at creation
    process->addCommand(std::make_shared<DeclareCommand>("x", 0));
    process->addCommand(std::make_shared<DeclareCommand>("y", 0));
    process->addCommand(std::make_shared<DeclareCommand>("z", 0));

    std::vector<std::shared_ptr<ICommand>> innerBlock = {
      std::make_shared<AddCommand>("x", Operand::variable("x"), Operand::value(1)),
      std::make_shared<PrintCommand>("Value from: ", "x"),
      std::make_shared<AddCommand>("y", Operand::variable("y"), Operand::value(1)),
      std::make_shared<PrintCommand>("Value from: ", "y"),
      std::make_shared<AddCommand>("z", Operand::variable("z"), Operand::value(1)),
      std::make_shared<PrintCommand>("Value from: ", "z"),
    };

    auto forCommand = std::make_shared<ForCommand>(innerBlock, 100);
    auto expanded = expandCommand(forCommand);

    for (const auto& cmd : expanded) {
        process->addCommand(cmd);
    }

    return process;
}