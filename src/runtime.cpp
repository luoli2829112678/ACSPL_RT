#include "engine.hpp"

#include <chrono>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace acspl {
std::uint64_t monotonic_ns() {
    using namespace std::chrono;
    return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
}

namespace {
std::size_t index_value(double value, std::size_t extent, const std::string& name) {
    if (value < 0 || value >= static_cast<double>(extent) || std::trunc(value) != value)
        throw std::runtime_error("invalid array index for " + name);
    return static_cast<std::size_t>(value);
}
}
static_assert(std::numeric_limits<double>::is_iec559 && sizeof(double) == 8,
              "binary64 required");

Machine::Machine(const Program& compiled, Clock clock, std::optional<std::uint64_t> epoch)
    : program(compiled), variables(program.storage), clock_(clock ? clock : monotonic_ns),
      epoch_ns_(epoch ? *epoch : clock_()) {
    std::size_t capacity = 0;
    for (const auto& line : program.lines) {
        for (const auto& instruction : line.commands) {
            if (instruction.expr.size() > capacity) capacity = instruction.expr.size();
            if (instruction.velocity.size() > capacity) capacity = instruction.velocity.size();
            for (const auto& index : instruction.indices)
                if (index.size() > capacity) capacity = index.size();
        }
    }
    stack_.reserve(capacity);
}

void Machine::restart() noexcept {
    pc = command = source_line = axis = 0;
    status = Status::running;
    has_move = false;
    target = 0;
    relative = false;
    has_velocity = false;
    velocity = 0;
    interrupts = 0;
    fault.clear();
    stack_.clear();
    call_depth_ = 0;
    time_sampled_ = false;
    time_ms_ = 0;
    wait_start_ns_ = wait_duration_ns_ = 0;
}

void Machine::set(std::string_view name, double value) {
    const auto& variable = program.variables[program.slot(name)];
    if (!variable.dimensions.empty()) throw std::runtime_error("array requires subscripts");
    variables[variable.base] = convert_value(value, variable.integer);
}

double Machine::get(std::string_view name) const {
    const auto& variable = program.variables[program.slot(name)];
    if (!variable.dimensions.empty()) throw std::runtime_error("array requires subscripts");
    return variables[variable.base];
}

double Machine::evaluate(const std::vector<Operand>& expr) {
    stack_.clear();
    for (const auto& term : expr) {
        if (term.op == Op::literal) {
            stack_.push_back(term.number);
        } else if (term.op == Op::variable) {
            stack_.push_back(convert_value(variables[program.variables[term.slot].base], false));
        } else if (term.op == Op::element) {
            const auto& array = program.variables[term.slot];
            const auto first = stack_.size() - array.dimensions.size();
            std::size_t offset = 0;
            for (std::size_t i = 0; i < array.dimensions.size(); ++i)
                offset = offset * array.dimensions[i]
                    + index_value(stack_[first + i], array.dimensions[i], array.name);
            stack_.resize(first);
            stack_.push_back(convert_value(variables[array.base + offset], false));
        } else if (term.op == Op::time) {
            if (!time_sampled_) {
                time_ms_ = static_cast<double>(clock_() - epoch_ns_) / 1000000.0;
                time_sampled_ = true;
            }
            stack_.push_back(time_ms_);
        } else if (term.op == Op::neg) {
            stack_.back() = -stack_.back();
        } else if (term.op == Op::call) {
            const auto first = stack_.size() - term.function->arity;
            const auto* args = term.function->arity ? &stack_[first] : nullptr;
            const auto value = term.function->evaluate(args);
            if (!std::isfinite(value))
                throw std::runtime_error(std::string(term.function->name) + " returned a non-finite value");
            stack_.resize(first);
            stack_.push_back(value);
        } else {
            const auto right = stack_.back();
            stack_.pop_back();
            auto& left = stack_.back();
            switch (term.op) {
            case Op::add: left += right; break;
            case Op::sub: left -= right; break;
            case Op::mul: left *= right; break;
            case Op::div:
                if (right == 0) throw std::runtime_error("division by zero");
                left /= right;
                break;
            case Op::eq: left = left == right; break;
            case Op::ne: left = left != right; break;
            case Op::lt: left = left < right; break;
            case Op::le: left = left <= right; break;
            case Op::gt: left = left > right; break;
            case Op::ge: left = left >= right; break;
            default: throw std::logic_error("invalid expression opcode");
            }
            left = convert_value(left, false);
        }
    }
    return stack_.back();
}

std::uint64_t Machine::remaining_delay_ns() const {
    if (!wait_duration_ns_) return 0;
    const auto elapsed = clock_() - wait_start_ns_;
    return elapsed < wait_duration_ns_ ? wait_duration_ns_ - elapsed : 0;
}

bool Machine::delay(const std::vector<Operand>& expr) {
    if (timed_waiting()) {
        if (remaining_delay_ns()) return true;
        wait_duration_ns_ = 0;
        return false;
    }
    const auto ms = evaluate(expr);
    const auto ns = std::ceil(ms * 1000000.0);
    if (ms < 0 || ns >= 0x1p64) throw std::runtime_error("WAIT duration out of range");
    if (ns == 0) return false;
    wait_start_ns_ = clock_();
    wait_duration_ns_ = static_cast<std::uint64_t>(ns);
    return true;
}

Status Machine::advance(std::size_t next, std::size_t next_command) {
    pc = next;
    command = next_command;
    if (pc == program.lines.size()) return fail("program finished without a STOP command (3114)");
    return status = Status::running;
}

Status Machine::fail(std::string_view message) {
    fault = message;
    has_move = false;
    interrupts = 0;
    return status = Status::fault;
}

Status Machine::step() {
    has_move = false;
    interrupts = 0;
    time_sampled_ = false;
    if (status == Status::done || status == Status::fault) return status;
    const auto& line = program.lines.at(pc);
    source_line = line.number;
    auto next = pc + 1;
    try {
        for (; command < line.commands.size(); ++command) {
            const auto& instruction = line.commands[command];
            const auto arg = instruction.arg;
            switch (instruction.kind) {
            case Kind::assign: {
                const auto& variable = program.variables[arg];
                std::size_t offset = 0;
                for (std::size_t i = 0; i < instruction.indices.size(); ++i)
                    offset = offset * variable.dimensions[i]
                        + index_value(evaluate(instruction.indices[i]), variable.dimensions[i], variable.name);
                variables[variable.base + offset] = convert_value(evaluate(instruction.expr), variable.integer);
                break;
            }
            case Kind::invoke:
                evaluate(instruction.expr);
                break;
            case Kind::branch:
                if (evaluate(instruction.expr) == 0) next = arg;
                break;
            case Kind::jump:
                return advance(arg);
            case Kind::call:
                if (call_depth_ == return_stack_.size()) throw std::runtime_error("CALL stack overflow");
                return_stack_[call_depth_++] = command + 1 == line.commands.size()
                    ? ReturnPoint{next, 0} : ReturnPoint{pc, command + 1};
                return advance(arg);
            case Kind::ret: {
                if (!call_depth_) throw std::runtime_error("RET without CALL");
                const auto point = return_stack_[--call_depth_];
                return advance(point.pc, point.command);
            }
            case Kind::wait:
                if (evaluate(instruction.expr) == 0) return status = Status::waiting;
                break;
            case Kind::delay:
                if (delay(instruction.expr)) return status = Status::waiting;
                break;
            case Kind::move:
                target = evaluate(instruction.expr);
                axis = arg;
                relative = instruction.relative;
                has_velocity = !instruction.velocity.empty();
                if (has_velocity) {
                    velocity = evaluate(instruction.velocity);
                    if (velocity <= 0) throw std::runtime_error("PTP velocity must be positive");
                }
                has_move = true;
                break;
            case Kind::interrupt: ++interrupts; break;
            case Kind::stop:
                pc = program.lines.size();
                command = 0;
                return status = Status::done;
            case Kind::nop: break;
            }
        }
    } catch (const std::runtime_error& error) {
        source_line = line.commands[command].source_line;
        return fail(error.what());
    }
    return advance(next);
}

} // namespace acspl
