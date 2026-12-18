#include "engine.hpp"
#include "cli.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <utility>

namespace {
using namespace acspl;

std::size_t HRAPL_Positive(std::string_view text) {
    std::size_t value = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || !value)
        throw std::runtime_error("expected positive integer: " + std::string(text));
    return value;
}

const char* HRAPL_StatusName(Status status) {
    switch (status) {
    case Status::running: return "RUNNING";
    case Status::waiting: return "WAITING";
    case Status::done: return "DONE";
    case Status::fault: return "FAULT";
    }
    return "UNKNOWN";
}

void HRAPL_PrintTick(Machine& machine) {
    machine.HRAPL_Step();
    std::cout << "line=" << machine.source_line << ' ' << HRAPL_StatusName(machine.status);
    if (machine.has_move) {
        std::cout << " PTP axis=" << machine.axis << " target=" << machine.target;
        if (machine.relative) std::cout << " relative";
        if (machine.has_velocity) std::cout << " velocity=" << machine.velocity;
    }
    if (machine.interrupts) std::cout << " INTERRUPT count=" << machine.interrupts;
    if (machine.status == Status::fault) std::cout << ": " << machine.fault;
    std::cout << '\n';
}

void HRAPL_PrintVariables(const Machine& machine) {
    for (const auto& variable : machine.program.variables) {
        if (variable.hidden_from_buffer || !variable.dimensions.empty()) continue;
        if (variable.string_capacity) {
            std::cout << variable.name << '=' << std::quoted(machine.HRAPL_GetString(variable)) << '\n';
        } else {
            std::cout << variable.name << '=' << machine.HRAPL_Get(variable.name) << '\n';
        }
    }
}

bool HRAPL_Active(const Machine& machine) {
    return machine.status == Status::running || machine.status == Status::waiting;
}

void HRAPL_WaitUntilNextPoll(const Machine& machine) {
    const auto ns = std::min<std::uint64_t>(machine.HRAPL_RemainingDelayNs(), 1000000);
    if (ns) std::this_thread::sleep_for(std::chrono::nanoseconds(ns));
}

int HRAPL_Run(Machine& machine, std::size_t limit) {
    for (std::size_t tick = 0; tick < limit; ++tick) {
        HRAPL_PrintTick(machine);
        if (machine.status == Status::waiting && machine.HRAPL_TimedWaiting()) {
            HRAPL_WaitUntilNextPoll(machine);
            continue;
        }
        if (machine.status != Status::running) {
            HRAPL_PrintVariables(machine);
            if (machine.status == Status::done) return 0;
            return machine.status == Status::waiting ? 2 : 1;
        }
    }
    std::cerr << "tick limit reached (" << limit << ")\n";
    return 3;
}

void HRAPL_DebugHelp() {
    std::cout << "step | continue | break LINE | delete LINE | list | where\n"
                 "vars | print NAME | set NAME VALUE | help | quit\n";
}

void HRAPL_Where(const Machine& machine) {
    if (HRAPL_Active(machine)) {
        const auto& line = machine.program.lines[machine.pc];
        std::cout << "next " << line.number << ':' << machine.command + 1 << ' '
                  << line.source << '\n';
    } else {
        std::cout << HRAPL_StatusName(machine.status) << " at line " << machine.source_line << '\n';
    }
}

int HRAPL_Debug(Machine& machine, std::size_t limit) {
    std::set<std::size_t> breaks;
    bool at_breakpoint = false;
    HRAPL_DebugHelp();
    HRAPL_Where(machine);
    std::string input;
    while (std::cout << "acspl> " && std::getline(std::cin, input)) {
        std::istringstream words(input);
        std::vector<std::string> args;
        for (std::string word; words >> word;) args.push_back(std::move(word));
        if (args.empty()) continue;
        const auto& op = args.front();
        try {
            if (op == "quit" && args.size() == 1) break;
            if (op == "help" && args.size() == 1) {
                HRAPL_DebugHelp();
            } else if (op == "list" && args.size() == 1) {
                std::size_t last_line = 0;
                for (const auto& line : machine.program.lines) {
                    if (line.number == last_line) continue; // 同一 ELSEIF 行可有两个内部执行入口。
                    std::cout << (breaks.count(line.number) ? "* " : "  ")
                              << line.number << ' ' << line.source << '\n';
                    last_line = line.number;
                }
            } else if (op == "where" && args.size() == 1) {
                HRAPL_Where(machine);
            } else if (op == "vars" && args.size() == 1) {
                HRAPL_PrintVariables(machine);
            } else if (op == "print" && args.size() == 2) {
                const auto value = machine.HRAPL_Get(args[1]);
                std::cout << HRAPL_Uppercase(args[1]) << '=' << value << '\n';
            } else if (op == "set" && args.size() == 3) {
                machine.HRAPL_Set(args[1], HRAPL_ParseNumber(args[2]));
            } else if (op == "break" && args.size() == 2) {
                const auto number = HRAPL_Positive(args[1]);
                bool found = false;
                for (const auto& line : machine.program.lines) {
                    if (line.number == number) found = true;
                }
                if (!found) throw std::runtime_error("line is not executable");
                breaks.insert(number);
            } else if (op == "delete" && args.size() == 2) {
                breaks.erase(HRAPL_Positive(args[1]));
            } else if (op == "step" && args.size() == 1) {
                at_breakpoint = false;
                if (HRAPL_Active(machine)) HRAPL_PrintTick(machine);
                HRAPL_Where(machine);
            } else if (op == "continue" && args.size() == 1) {
                std::size_t tick = 0;
                for (; tick < limit && HRAPL_Active(machine); ++tick) {
                    const auto line = machine.program.lines[machine.pc].number;
                    if (!at_breakpoint && machine.command == 0 && machine.status == Status::running && breaks.count(line)) {
                        std::cout << "breakpoint at line " << line << '\n';
                        at_breakpoint = true;
                        break;
                    }
                    at_breakpoint = false;
                    HRAPL_PrintTick(machine);
                    if (machine.status == Status::waiting) {
                        if (!machine.HRAPL_TimedWaiting()) break;
                        HRAPL_WaitUntilNextPoll(machine);
                    }
                }
                if (tick == limit && HRAPL_Active(machine)) std::cout << "tick limit reached\n";
                HRAPL_Where(machine);
            } else {
                throw std::runtime_error("unknown command or wrong number of arguments");
            }
        } catch (const std::runtime_error& error) {
            std::cout << "error: " << error.what() << '\n';
        }
    }
    return machine.status == Status::fault ? 1 : 0;
}

void HRAPL_Usage() {
    std::cout << "HRAPL_Test check SOURCE [--max-line-tokens N]\n"
                 "HRAPL_Test compile SOURCE OUTPUT_DIR [--max-line-tokens N]\n"
                 "HRAPL_Test run|debug SOURCE [--set NAME=VALUE] [--max-ticks N]\n"
                 "                       [--max-line-tokens N]\n"
                 "All modes accept [--dbuffer DECLARATIONS]\n";
}
} // namespace

int HRAPL_RunACSPLCLI(int argc, char** argv) {
    std::cout << std::setprecision(17);
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        HRAPL_Usage();
        return 0;
    }
    if (argc < 3) {
        HRAPL_Usage();
        return 1;
    }
    const std::string mode = argv[1];
    const std::filesystem::path source = argv[2];
    try {
        const bool execute = mode == "run" || mode == "debug";
        if (!execute && mode != "check" && mode != "compile")
            throw std::runtime_error("unknown mode: " + mode);
        std::filesystem::path output;
        int index = 3;
        if (mode == "compile") {
            if (index == argc || std::string_view(argv[index]).substr(0, 2) == "--")
                throw std::runtime_error("compile requires OUTPUT_DIR");
            output = argv[index++];
        }
        std::size_t token_limit = 128;
        std::size_t tick_limit = 10000;
        std::string declarations;
        std::vector<std::pair<std::string, double>> inputs;
        for (; index < argc; ++index) {
            const std::string_view flag = argv[index];
            if (++index == argc) throw std::runtime_error("missing value for " + std::string(flag));
            const std::string_view value = argv[index];
            if (flag == "--max-line-tokens") token_limit = HRAPL_Positive(value);
            else if (flag == "--dbuffer") declarations = HRAPL_ReadFile(std::filesystem::u8path(value));
            else if (execute && flag == "--max-ticks") tick_limit = HRAPL_Positive(value);
            else if (execute && flag == "--set") {
                const auto equal = value.find('=');
                if (equal == 0 || equal == std::string_view::npos)
                    throw std::runtime_error("expected NAME=VALUE");
                inputs.emplace_back(value.substr(0, equal), HRAPL_ParseNumber(value.substr(equal + 1)));
            } else {
                throw std::runtime_error("unknown option: " + std::string(flag));
            }
        }

        const auto program = HRAPL_Compile(HRAPL_ReadFile(source), token_limit, declarations);
        if (mode == "check") {
            std::cout << "OK: " << program.lines.size() << " executable lines, "
                      << program.variables.size() << " variables\n";
        } else if (mode == "compile") {
            HRAPL_EmitNative(program, output);
            std::cout << "Generated " << (output / "acspl.cpp") << " and acspl.h\n";
        } else {
            Machine machine(program);
            for (const auto& input : inputs) machine.HRAPL_Set(input.first, input.second);
            return mode == "debug" ? HRAPL_Debug(machine, tick_limit) : HRAPL_Run(machine, tick_limit);
        }
    } catch (const std::exception& error) {
        std::cerr << source.string() << ": " << error.what() << '\n';
        return 1;
    }
    return 0;
}
