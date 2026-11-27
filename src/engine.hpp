#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace acspl {

enum class Op { literal, variable, element, time, neg, add, sub, mul, div, eq, ne, lt, le, gt, ge, call };
struct Function {
    const char* name;
    std::size_t arity;
    double (*evaluate)(const double* args);
    const char* cpp;
    const char* external_symbol = nullptr;
};
const Function* find_function(std::string_view name);
struct Operand {
    Op op;
    double number = 0;
    std::size_t slot = 0;
    const Function* function = nullptr;
};
enum class Kind { assign, invoke, branch, jump, call, ret, wait, delay, move, interrupt, stop, nop };
inline constexpr std::size_t max_call_depth = 32;
struct Command {
    Kind kind;
    std::size_t arg = 0;
    std::vector<Operand> expr{};
    std::size_t source_line = 0;
    std::string label{};
    std::vector<std::vector<Operand>> indices{};
    bool relative = false;
    std::vector<Operand> velocity{};
};
struct Line {
    std::size_t number;
    std::string source;
    std::vector<Command> commands{};
};
struct Variable {
    std::string name;
    bool integer;
    std::vector<std::size_t> dimensions{};
    std::size_t base = 0;
};
struct Program {
    std::vector<Variable> variables;
    std::vector<Line> lines;
    std::size_t storage = 0;
    std::size_t slot(std::string_view name) const;
    const Variable* find_variable(std::string_view name) const;
};

std::string uppercase(std::string_view text);
Program compile(std::string_view source, std::size_t token_limit = 128);
void emit_native(const Program& program, const std::filesystem::path& output);
double parse_number(std::string_view text);
double convert_value(double value, bool integer);
std::string read_file(const std::filesystem::path& path);
std::uint64_t monotonic_ns();

enum class Status { running, waiting, done, fault };

class Machine {
public:
    using Clock = std::uint64_t (*)();
    explicit Machine(const Program& program, Clock clock = nullptr,
                     std::optional<std::uint64_t> epoch = std::nullopt);
    void restart() noexcept;
    Status step();
    std::uint64_t remaining_delay_ns() const;
    bool timed_waiting() const { return wait_duration_ns_ != 0; }
    void set(std::string_view name, double value);
    double get(std::string_view name) const;

    const Program& program;
    std::vector<double> variables;
    std::size_t pc = 0;
    std::size_t command = 0;
    std::size_t source_line = 0;
    Status status = Status::running;
    bool has_move = false;
    std::size_t axis = 0;
    double target = 0;
    bool relative = false;
    bool has_velocity = false;
    double velocity = 0;
    std::size_t interrupts = 0;
    std::string fault;

private:
    Status advance(std::size_t next, std::size_t next_command = 0);
    Status fail(std::string_view message);
    bool delay(const std::vector<Operand>& expr);
    double evaluate(const std::vector<Operand>& expr);
    std::vector<double> stack_;
    struct ReturnPoint { std::size_t pc; std::size_t command; };
    std::array<ReturnPoint, max_call_depth> return_stack_{};
    std::size_t call_depth_ = 0;
    Clock clock_;
    std::uint64_t epoch_ns_ = 0;
    bool time_sampled_ = false;
    double time_ms_ = 0;
    std::uint64_t wait_start_ns_ = 0;
    std::uint64_t wait_duration_ns_ = 0;
};

} // namespace acspl
