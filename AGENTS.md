# CSOPESY MCO — Agent Instructions

## Build & Run

```bash
cmake --preset linux-debug && cmake --build --preset linux-debug
./build/linux-debug/csopesy
```

No tests, no linters, no typecheck, no CI. Only build verification matters.
Presets: `linux-debug`, `linux-release`, `windows-debug`, `windows-release`.
Compiler flags: `-Wall -Wextra -pedantic`, C++20.

## Runtime Must-Knows

- Executable **must run from repo root** — `config.txt`, `assets/introText.txt`, and `csopesy-log.txt` are relative to CWD.
- `build/` is gitignored. Assets are copied from `assets/` to output dir at build time.
- `.clangd` expects compilation DB at `build/linux-debug`; regenerate if you change presets.

## Architecture

Single executable, no packages/libraries. Key modules:

| Module | Location | Role |
|---|---|---|
| Console | `src/console.cpp` / `include/console.hpp` | CLI main loop, state machine |
| Console states | `src/console_state.cpp` / `include/console_state.hpp` | `Uninitialized` → `MainMenu` ↔ `ProcessScreen` |
| Parser | `src/parser.cpp` / `include/parser.hpp` | Tokenizes input into `ParsedCommand` |
| Globals | `src/globals.cpp` / `include/globals.hpp` | Singleton — config + `cpuCycles` tick counter |
| GlobalScheduler | `src/scheduler/global_scheduler.cpp` / `include/scheduler/global_scheduler.hpp` | Singleton — manages cores, workers, queues, lifecycle |
| CoreWorker | `src/scheduler/core_worker.cpp` / `include/scheduler/core_worker.hpp` | Per-core execution loop, handles preemption, allocates memory |
| FCFSScheduler | `src/scheduler/fcfsscheduler.cpp` / `include/scheduler/fcfsscheduler.hpp` | Per-core FCFS queue, implements `IScheduler` |
| RRScheduler | `src/scheduler/rrscheduler.cpp` / `include/scheduler/rrscheduler.hpp` | Per-core RR queue, implements `IScheduler` |
| Process | `include/scheduler/process.hpp` | State machine: READY/WAITING/RUNNING/FINISHED, variable map, logs |
| ProcessCache | `include/scheduler/process_cache.hpp` | Header-only process lookup for the scheduler |
| ProcessFactory | `src/scheduler/process_factory.cpp` / `include/scheduler/process_factory.hpp` | Generates random commands with nested FOR loops (depth ≤ 3) |
| IETThread | `src/scheduler/ietthread.cpp` / `include/scheduler/ietthread.hpp` | Base thread class: `start()`/`stop()`, static `sleep(ms)` |
| MemoryManager | `src/memory/memory_manager.cpp` / `include/memory/memory_manager.hpp` | Singleton first-fit allocator over a flat frame array |
| Commands | `src/commands/*`, `include/commands/*` | `ICommand` impls: Print, Declare, Add, Subtract, Sleep, For |

Design notes live in `md/` — especially `phase2-memory-allocator.md` (memory + RR), `spec_opesy.md` (full spec), and `codebase-bugs.md` / `codebase-bug-analysis.md` (known issues). Note: `README.md` is stale in places (it documents `scheduler-test`, but the parser accepts `scheduler-start`).

## CLI Commands

Only accepted in specific console states:

| Command | States | Notes |
|---|---|---|
| `initialize` | Uninitialized | Loads `config.txt`; must succeed to proceed |
| `exit` | Any | Shuts down scheduler threads, exits main menu, back from process screen |
| `clear` | Any | Clears terminal |
| `screen -ls` | MainMenu | Lists all processes — running + finished |
| `screen -s <name>` | MainMenu | Creates process, enters its screen |
| `screen -r <name>` | MainMenu | Resumes existing process's screen |
| `process-smi` | ProcessScreen | Shows process logs, state, progress |
| `scheduler-start` | MainMenu | Starts periodic batch process generation |
| `scheduler-stop` | MainMenu | Stops batch process generation |
| `report-util` | MainMenu | Writes full process report to `csopesy-log.txt` |

## OpenSpec Workflow

This repo uses OpenSpec for change management. Skills are registered in both `.opencode/skills/` and `.github/skills/`. The active change lives in `openspec/changes/csopesy-process-scheduler-cli/`. Use the provided OpenSpec skills (`openspec-*`) for the structured workflow — all 11 steps (explore → propose → apply → verify → archive) are available as skills.

## Config (`config.txt`)

```
num-cpu 128
scheduler "fcfs"        # or "rr" — both implemented
quantum-cycles 5
batch-process-freq 10
min-ins 100
max-ins 100
delay-per-exec 2
max-overall-mem 16384   # memory parameters read by Globals::init
mem-per-frame 16
mem-per-proc 4096
```

## Notable Quirks

- RNG is per-thread `std::mt19937` seeded from `std::random_device` (`random_utils.hpp` → `randInt()`) — process instruction sequences are **not** deterministic across runs.
- `MemoryManager` is a flat frame array (`frames[i]` = owner process name or `""`), not a paged allocator; `allocate` is first-fit and is called from `core_worker.cpp`, `release` from `global_scheduler.cpp`.
- Tick thread runs at ~60fps (16ms sleep). All scheduler timing derives from `Globals::cpuCycles`.
- `IETThread::sleep()` takes milliseconds, not ticks. Core workers busy-wait on `cpuCycles` for tick-based delays.
- Default VS Code launch configs target individual file compilation (not the CMake target) — use CMake Tools extension or CLI instead.