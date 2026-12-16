#include "engine.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace acspl {
std::uint64_t HRAPL_MonotonicNs() {
    using namespace std::chrono;
    return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
}

namespace {
std::size_t HRAPL_IndexValue(double value, std::size_t extent, const std::string& name) {
    if (value < 0 || value >= static_cast<double>(extent) || std::trunc(value) != value)
        throw std::runtime_error("invalid array index for " + name);
    return static_cast<std::size_t>(value);
}

std::uint32_t HRAPL_BitWord(double value) {
    return static_cast<std::uint32_t>(static_cast<std::int32_t>(HRAPL_ConvertValue(std::round(value), true)));
}

double HRAPL_SignedWord(std::uint32_t word) {
    return word >= 0x80000000u ? static_cast<double>(word) - 4294967296.0 : word;
}

unsigned HRAPL_BitPosition(double value) {
    if (value < 0 || value > 31 || std::trunc(value) != value)
        throw std::runtime_error("bit or shift index must be an integer in 0..31");
    return static_cast<unsigned>(value);
}

std::uint32_t HRAPL_ShiftRight(std::uint32_t word, unsigned count) {
    if (word < 0x80000000u) return word >> count;
    return ~((~word) >> count);
}

double HRAPL_LoadValue(double& cell, bool increment) {
    const auto value = HRAPL_ConvertValue(cell, false);
    if (increment) cell = HRAPL_ConvertValue(value + 1, true);
    return value;
}

std::size_t HRAPL_OperandCapacity(const std::vector<Operand>& expression);

std::size_t HRAPL_StringOperandCapacity(const StringExpression& expression) {
    std::size_t capacity = 0;
    for (const auto& part : expression)
        for (const auto& index : part.indices)
            capacity = std::max(capacity, HRAPL_OperandCapacity(index));
    return capacity;
}

std::size_t HRAPL_OperandCapacity(const std::vector<Operand>& expression) {
    std::size_t nested = 0;
    for (const auto& item : expression) {
        if (!item.strings) continue;
        nested = std::max(nested, HRAPL_StringOperandCapacity(item.strings->left));
        nested = std::max(nested, HRAPL_StringOperandCapacity(item.strings->right));
    }
    return expression.size() + nested;
}
}
static_assert(std::numeric_limits<double>::is_iec559 && sizeof(double) == 8,
              "binary64 required");

Machine::Machine(const Program& compiled, Clock clock, std::optional<std::uint64_t> epoch)
    : program(compiled), variables(program.storage), clock_(clock ? clock : HRAPL_MonotonicNs),
      epoch_ns_(epoch ? *epoch : clock_()) {
    loop_remaining_.resize(program.loop_count * (max_call_depth + 1));
    autoroutine_levels_.resize(program.autoroutines.size());
    for (const auto& [slot, value] : program.initial_values) variables[slot] = value;
    if (std::any_of(program.variables.begin(), program.variables.end(), [](const Variable& variable) {
        return variable.global;
    })) {
        globals_.resize(program.variables.size());
        for (const auto& variable : program.variables) {
            if (!variable.global) continue;
            std::size_t count = variable.string_capacity ? variable.string_capacity : 1;
            for (const auto extent : variable.dimensions) count *= extent;
            HRAPL_GlobalStorage(variable) = std::make_shared<std::vector<double>>(
                variables.data() + variable.base, variables.data() + variable.base + count);
        }
    }
    std::size_t capacity = 0;
    std::size_t axis_capacity = 0;
    for (const auto& line : program.lines) {
        for (const auto& instruction : line.commands) {
            capacity = std::max(capacity, HRAPL_OperandCapacity(instruction.expr));
            capacity = std::max(capacity, HRAPL_OperandCapacity(instruction.bit_index));
            capacity = std::max(capacity, HRAPL_OperandCapacity(instruction.timeout));
            capacity = std::max(capacity, HRAPL_StringOperandCapacity(instruction.string_expr));
            for (const auto& part : instruction.display.parts) {
                if (const auto* numeric = std::get_if<std::vector<Operand>>(&part.value))
                    capacity = std::max(capacity, HRAPL_OperandCapacity(*numeric));
                if (const auto* strings = std::get_if<StringExpression>(&part.value))
                    capacity = std::max(capacity, HRAPL_StringOperandCapacity(*strings));
            }
            axis_capacity = std::max(axis_capacity, instruction.axis_values.size());
            for (const auto& value : instruction.axis_values)
                capacity = std::max(capacity, HRAPL_OperandCapacity(value));
            if (instruction.routine)
                for (const auto& value : instruction.routine->values)
                    capacity = std::max(capacity, HRAPL_OperandCapacity(value));
            for (const auto& index : instruction.indices)
                capacity = std::max(capacity, HRAPL_OperandCapacity(index));
        }
    }
    for (const auto& autoroutine : program.autoroutines)
        capacity = std::max(capacity, HRAPL_OperandCapacity(autoroutine.condition));
    std::size_t function_capacity = 0;
    for (const auto& function : program.fast_functions)
        for (const auto& instruction : function.body.commands)
            function_capacity = std::max(function_capacity, HRAPL_OperandCapacity(instruction.expr));
    stack_.reserve(capacity + function_capacity);
    fast_references_.resize(program.fast_reference_cells);
    axis_values_.reserve(axis_capacity);
    matrix_workspace_.resize(program.matrix_workspace);
    display_workspace_.resize(program.display_workspace);
    array_scratch_.resize(HRAPL_ArrayCopyCapacity(program));
    pc = program.entry;
}

void Machine::HRAPL_Restart() noexcept {
    pc = program.entry;
    command = source_line = axis = 0;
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
    std::fill(loop_remaining_.begin(), loop_remaining_.end(), 0);
    interrupted_.reset();
    time_sampled_ = false;
    time_ms_ = 0;
    wait_start_ns_ = wait_duration_ns_ = 0;
}

std::shared_ptr<std::vector<double>>& Machine::HRAPL_GlobalStorage(const Variable& variable) {
    return globals_[&variable - program.variables.data()];
}

const double* Machine::HRAPL_VariableStorage(const Variable& variable) const {
    if (variable.fast_reference) {
        auto* ref = fast_references_[*variable.fast_reference];
        if (!ref) throw std::runtime_error("unbound reference: " + variable.name);
        return ref;
    }
    if (variable.global) return globals_[&variable - program.variables.data()]->data();
    return variables.data() + variable.base;
}

double* Machine::HRAPL_VariableStorage(const Variable& variable) {
    if (variable.fast_reference) return const_cast<double*>(static_cast<const Machine&>(*this).HRAPL_VariableStorage(variable));
    if (variable.global) return HRAPL_GlobalStorage(variable)->data();
    return variables.data() + variable.base;
}

array_ops::Array Machine::HRAPL_ArrayView(const Variable& variable) {
    const bool vector = variable.dimensions.size() == 1;
    return {HRAPL_VariableStorage(variable), vector ? 1 : variable.dimensions[0],
        variable.dimensions.back(), vector, variable.integer};
}

void Machine::HRAPL_Set(std::string_view name, double value) {
    const auto& variable = program.variables[program.HRAPL_Slot(name)];
    if (variable.string_capacity) throw std::runtime_error("STRING requires a string assignment");
    if (!variable.dimensions.empty()) throw std::runtime_error("array requires subscripts");
    *HRAPL_VariableStorage(variable) = HRAPL_ConvertValue(value, variable.integer);
}

double Machine::HRAPL_Get(std::string_view name) const {
    const auto constant = program.constants.find(HRAPL_Uppercase(name));
    if (constant != program.constants.end()) return constant->second.value;
    const auto& variable = program.variables[program.HRAPL_Slot(name)];
    if (variable.string_capacity) throw std::runtime_error("STRING requires a string expression");
    if (!variable.dimensions.empty()) throw std::runtime_error("array requires subscripts");
    return *HRAPL_VariableStorage(variable);
}

std::string Machine::HRAPL_GetString(const Variable& variable) const {
    const auto* bytes = HRAPL_VariableStorage(variable);
    std::string value;
    for (std::size_t i = 0; i < variable.string_capacity && bytes[i] != 0; ++i)
        value.push_back(static_cast<char>(static_cast<unsigned char>(bytes[i])));
    return value;
}

double Machine::HRAPL_Evaluate(const std::vector<Operand>& expr) {
    const auto stack_start = stack_.size();
    for (const auto& term : expr) {
        if (term.op == Op::literal) {
            stack_.push_back(term.number);
        } else if (term.op == Op::variable || term.op == Op::inc_variable) {
            auto& cell = *HRAPL_VariableStorage(program.variables[term.slot]);
            stack_.push_back(HRAPL_LoadValue(cell, term.op == Op::inc_variable));
        } else if (term.op == Op::element || term.op == Op::inc_element) {
            const auto& array = program.variables[term.slot];
            const auto first = stack_.size() - array.dimensions.size();
            std::size_t offset = 0;
            for (std::size_t i = 0; i < array.dimensions.size(); ++i)
                offset = offset * array.dimensions[i]
                    + HRAPL_IndexValue(stack_[first + i], array.dimensions[i], array.name);
            stack_.resize(first);
            stack_.push_back(HRAPL_LoadValue(HRAPL_VariableStorage(array)[offset], term.op == Op::inc_element));
        } else if (term.op == Op::time) {
            if (!time_sampled_) {
                time_ms_ = static_cast<double>(HRAPL_Now() - epoch_ns_) / 1000000.0;
                time_sampled_ = true;
            }
            stack_.push_back(time_ms_);
        } else if (term.op == Op::neg) {
            stack_.back() = -stack_.back();
        } else if (term.op == Op::logical_not) {
            stack_.back() = stack_.back() == 0;
        } else if (term.op == Op::bit_not) {
            stack_.back() = HRAPL_SignedWord(~HRAPL_BitWord(stack_.back()));
        } else if (term.op == Op::string_compare) {
            const auto left = HRAPL_EvaluateString(term.strings->left);
            const auto right = HRAPL_EvaluateString(term.strings->right);
            const auto equal = left.size == right.size
                && std::equal(left.bytes.begin(), left.bytes.begin() + left.size, right.bytes.begin());
            stack_.push_back(equal == term.strings->equal);
        } else if (term.op == Op::array_call) {
            const auto& call = term.array;
            const auto first = stack_.size() - call.argc;
            const auto source = HRAPL_ArrayView(program.variables[call.source]);
            const auto destination = call.operation == array_ops::Operation::copy
                ? HRAPL_ArrayView(program.variables[call.destination]) : array_ops::Array{};
            const auto* arguments = call.argc ? stack_.data() + first : nullptr;
            double result;
            if (!array_ops::HRAPL_Evaluate(call.operation, source, destination, arguments, call.argc,
                    array_scratch_.data(), result))
                throw std::runtime_error("invalid array function arguments or result");
            stack_.resize(first);
            stack_.push_back(result);
        } else if (term.op == Op::routine_call) {
            throw std::runtime_error("unexpected suspended function in a synchronous expression");
        } else if (term.op == Op::fast_call) {
            const auto& function = program.fast_functions[term.slot];
            const auto count = function.value_parameters;
            const auto first = stack_.size() - count;
            const auto value = HRAPL_EvaluateFast(function, count ? stack_.data() + first : nullptr, term.fast_references.get());
            stack_.resize(first);
            stack_.push_back(value);
        } else if (term.op == Op::call) {
            const auto first = stack_.size() - term.function->arity;
            const auto* args = term.function->arity ? &stack_[first] : nullptr;
            const auto value = term.function->evaluate == HRAPL_ReadPST && read_state
                ? static_cast<double>(read_state(project, static_cast<unsigned>(HRAPL_IndexValue(
                    args[0], std::numeric_limits<unsigned>::max(), "PST"))))
                : term.function->evaluate(args);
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
            case Op::mod:
                if (right == 0) throw std::runtime_error("modulo by zero");
                left = std::fmod(left, right);
                break;
            case Op::shl: left = HRAPL_SignedWord(HRAPL_BitWord(left) << HRAPL_BitPosition(right)); break;
            case Op::shr: left = HRAPL_SignedWord(HRAPL_ShiftRight(HRAPL_BitWord(left), HRAPL_BitPosition(right))); break;
            case Op::eq: left = left == right; break;
            case Op::ne: left = left != right; break;
            case Op::lt: left = left < right; break;
            case Op::le: left = left <= right; break;
            case Op::gt: left = left > right; break;
            case Op::ge: left = left >= right; break;
            case Op::bit_and: left = HRAPL_SignedWord(HRAPL_BitWord(left) & HRAPL_BitWord(right)); break;
            case Op::bit_or: left = HRAPL_SignedWord(HRAPL_BitWord(left) | HRAPL_BitWord(right)); break;
            case Op::bit_xor: left = HRAPL_SignedWord(HRAPL_BitWord(left) ^ HRAPL_BitWord(right)); break;
            case Op::bit_select: left = (HRAPL_BitWord(left) >> HRAPL_BitPosition(std::round(right))) & 1u; break;
            default: throw std::logic_error("invalid expression opcode");
            }
            left = HRAPL_ConvertValue(left, false);
        }
    }
    const auto value = stack_.back();
    stack_.resize(stack_start);
    return value;
}

double Machine::HRAPL_EvaluateFast(const FastFunction& function, const double* arguments,
                              const std::vector<std::size_t>* references) {
    auto line = function.body.number;
    try {
        std::size_t argument = 0;
        std::size_t reference = 0;
        for (std::size_t i = 0; i < function.cells.size(); ++i) {
            const auto& variable = program.variables[function.cells[i]];
            if (variable.fast_reference) {
                fast_references_[*variable.fast_reference] = HRAPL_VariableStorage(program.variables[(*references)[reference++]]);
                continue;
            }
            const auto value = i < function.parameters.size() ? arguments[argument++] : 0.0;
            *HRAPL_VariableStorage(variable) = HRAPL_ConvertValue(variable.integer ? std::round(value) : value, variable.integer);
        }
        std::size_t cursor = 0;
        while (cursor < function.body.commands.size()) {
            const auto& instruction = function.body.commands[cursor];
            line = instruction.source_line;
            const auto arg = instruction.arg;
            switch (instruction.kind) {
            case Kind::assign: {
                const auto& variable = program.variables[arg];
                const auto value = HRAPL_Evaluate(instruction.expr);
                *HRAPL_VariableStorage(variable) = HRAPL_ConvertValue(variable.integer ? std::round(value) : value, variable.integer);
                break;
            }
            case Kind::invoke:
                HRAPL_Evaluate(instruction.expr);
                break;
            case Kind::skip_if_false:
                if (HRAPL_Evaluate(instruction.expr) == 0) {
                    cursor = arg;
                    continue;
                }
                break;
            case Kind::skip:
                cursor = arg;
                continue;
            case Kind::ret: {
                if (function.result == FastType::nothing) return 0;
                const auto value = HRAPL_Evaluate(instruction.expr);
                return function.result == FastType::integer ? HRAPL_ConvertValue(std::round(value), true) : value;
            }
            default:
                throw std::logic_error("invalid FASTCALL command");
            }
            ++cursor;
        }
        line = function.body.number;
        throw std::runtime_error("FASTCALL ended without executing RET (1208)");
    } catch (const std::runtime_error&) {
        fast_fault_line_ = line;
        throw;
    }
}

StringValue Machine::HRAPL_EvaluateString(const StringExpression& expr) {
    StringValue result;
    const auto append = [&](unsigned char byte) {
        if (result.size == result.bytes.size()) throw std::runtime_error("STRING expression exceeds 254 bytes");
        result.bytes[result.size++] = byte;
    };
    for (const auto& part : expr) {
        if (!part.slot) {
            for (const auto byte : part.literal) append(static_cast<unsigned char>(byte));
            continue;
        }
        const auto& variable = program.variables[*part.slot];
        std::size_t offset = 0;
        for (std::size_t i = 0; i < part.indices.size(); ++i)
            offset = offset * variable.dimensions[i]
                + HRAPL_IndexValue(HRAPL_Evaluate(part.indices[i]), variable.dimensions[i], variable.name);
        const auto* bytes = HRAPL_VariableStorage(variable) + offset * variable.string_capacity;
        for (std::size_t i = 0; i < variable.string_capacity && bytes[i] != 0; ++i)
            append(static_cast<unsigned char>(bytes[i]));
    }
    return result;
}

bool Machine::HRAPL_EvaluateMatrix(const Command& instruction) {
    const auto input = [&](std::optional<std::size_t> slot) {
        if (!slot) return acspl_matrix::Input{};
        const auto& matrix = program.variables[*slot];
        return acspl_matrix::Input{HRAPL_VariableStorage(matrix), matrix.dimensions[0], matrix.dimensions[1]};
    };
    const auto& destination = program.variables[instruction.arg];
    const auto& operation = instruction.matrix;
    const auto scalar = instruction.expr.empty() ? 0.0 : HRAPL_Evaluate(instruction.expr);
    return acspl_matrix::HRAPL_Execute(operation.operation, input(operation.left), input(operation.right),
        {HRAPL_VariableStorage(destination), destination.dimensions[0], destination.dimensions[1]},
        scalar, matrix_workspace_.data());
}

bool Machine::HRAPL_EvaluateDisplay(const DisplayInstruction& instruction) {
    acspl_display::Output output(display_workspace_.data(), display_workspace_.size());
    for (const auto& part : instruction.parts) {
        if (const auto* text = std::get_if<std::string>(&part.value)) {
            if (!output.HRAPL_Append(*text)) return false;
        } else if (const auto* numeric = std::get_if<std::vector<Operand>>(&part.value)) {
            if (!output.HRAPL_Append(HRAPL_Evaluate(*numeric), part.format)) return false;
        } else {
            const auto value = HRAPL_EvaluateString(std::get<StringExpression>(part.value));
            const std::string_view bytes(reinterpret_cast<const char*>(value.bytes.data()), value.size);
            if (!output.HRAPL_Append(bytes, part.format)) return false;
        }
    }
    return output.HRAPL_Publish(instruction.newline);
}

double HRAPL_EvaluateConstantExpression(const std::vector<Operand>& expr) {
    for (const auto& term : expr) {
        if (term.op == Op::variable || term.op == Op::element || term.op == Op::time || term.op == Op::string_compare
            || term.op == Op::call || term.op == Op::array_call || term.op == Op::fast_call || term.op == Op::routine_call
            || term.op == Op::inc_variable || term.op == Op::inc_element)
            throw std::runtime_error("expected constant expression");
    }
    const Program empty;
    Machine evaluator(empty, nullptr, 0);
    return evaluator.HRAPL_Evaluate(expr);
}

std::size_t HRAPL_ArrayCopyCapacity(const Program& program) {
    std::size_t capacity = 0;
    for (const auto& line : program.lines) {
        for (const auto& command : line.commands) {
            if (command.kind != Kind::invoke || command.expr.empty()) continue;
            const auto& last = command.expr.back();
            if (last.op != Op::array_call || last.array.operation != array_ops::Operation::copy) continue;
            const auto& shape = program.variables[last.array.source].dimensions;
            capacity = std::max(capacity, shape.size() == 1 ? shape[0] : shape[0] * shape[1]);
        }
    }
    return capacity;
}

std::uint64_t Machine::HRAPL_RemainingDelayNs() const {
    if (!wait_duration_ns_) return 0;
    const auto elapsed = HRAPL_Now() - wait_start_ns_;
    return elapsed < wait_duration_ns_ ? wait_duration_ns_ - elapsed : 0;
}

bool Machine::HRAPL_Delay(const std::vector<Operand>& expr, std::string_view instruction) {
    if (HRAPL_TimedWaiting()) {
        if (HRAPL_RemainingDelayNs()) return true;
        wait_duration_ns_ = 0;
        return false;
    }
    const auto ms = HRAPL_Evaluate(expr);
    const auto ns = std::ceil(ms * 1000000.0);
    if (ms < 0 || ns >= 0x1p64)
        throw std::runtime_error(std::string(instruction) + " duration out of range");
    if (ns == 0) return false;
    wait_start_ns_ = HRAPL_Now();
    wait_duration_ns_ = static_cast<std::uint64_t>(ns);
    return true;
}

Status Machine::HRAPL_Advance(std::size_t next, std::size_t next_command) {
    pc = next;
    command = next_command;
    if (pc == program.lines.size()) return HRAPL_Fail("program finished without a STOP command (3114)");
    return status = Status::running;
}

Status Machine::HRAPL_Fail(std::string_view message) {
    fault = message;
    has_move = false;
    interrupts = 0;
    interrupted_.reset();
    return status = Status::fault;
}

void Machine::HRAPL_Halt() noexcept {
    interrupted_.reset();
    pc = program.lines.size();
    command = 0;
    call_depth_ = 0;
    status = Status::done;
    wait_start_ns_ = wait_duration_ns_ = 0;
}

Status Machine::HRAPL_Step() {
    if (HRAPL_PrepareTick(status != Status::done)) return HRAPL_StepPrepared();
    return status;
}

bool Machine::HRAPL_PrepareTick(bool run_main, bool scan_autoroutines,
                                std::optional<std::uint64_t> project_time) {
    project_time_ = project_time;
    has_move = false;
    interrupts = 0;
    time_sampled_ = false;
    fast_fault_line_ = 0;
    if (status == Status::fault) return false;
    if (!run_main && !interrupted_) status = Status::done;

    const auto count = scan_autoroutines && autoroutines_enabled_ ? program.autoroutines.size() : 0;
    auto selected = count;
    for (std::size_t i = 0; i < count; ++i) {
        const auto& autoroutine = program.autoroutines[i];
        try {
            const bool level = HRAPL_Evaluate(autoroutine.condition) != 0;
            if (level && !autoroutine_levels_[i] && !interrupted_ && selected == count) selected = i;
            autoroutine_levels_[i] = level;
        } catch (const std::runtime_error& error) {
            source_line = fast_fault_line_ ? fast_fault_line_ : program.lines[autoroutine.header].number;
            HRAPL_Fail(error.what());
            return false;
        }
    }
    if (selected != count) {
        interrupted_ = InterruptedProgram{{pc, command}, status, call_depth_, wait_start_ns_, wait_duration_ns_};
        wait_start_ns_ = wait_duration_ns_ = 0;
        HRAPL_Advance(program.autoroutines[selected].header + 1);
    }
    return status != Status::done && status != Status::fault;
}

BufferFlow Machine::HRAPL_ControlBuffer(const Command& instruction, const BufferScheduler& scheduler) {
    std::optional<unsigned> target;
    if (!instruction.expr.empty())
        target = static_cast<unsigned>(HRAPL_IndexValue(HRAPL_Evaluate(instruction.expr), 64, "buffer number"));
    const auto& request = instruction.buffer_instruction;
    if (scheduler.handle) return scheduler.handle(scheduler.context, scheduler.source, request, target);
    if (target && *target != 0) throw std::runtime_error("command requires a multi-buffer scheduler");
    switch (request.action) {
    case BufferAction::stop:
    case BufferAction::stop_all:
        return BufferFlow::halt;
    case BufferAction::enable_on:
    case BufferAction::disable_on:
        autoroutines_enabled_ = request.action == BufferAction::enable_on;
        return BufferFlow::proceed;
    default:
        throw std::runtime_error("command requires a multi-buffer scheduler");
    }
}

Status Machine::HRAPL_StepPrepared(const BufferScheduler& scheduler) {
    const auto& line = program.lines.at(pc);
    source_line = line.number;
    auto next = pc + 1;
    try {
        for (; command < line.commands.size(); ++command) {
            const auto& instruction = line.commands[command];
            const auto arg = instruction.arg;
            switch (instruction.kind) {
            case Kind::display:
                if (!HRAPL_EvaluateDisplay(instruction.display))
                    throw std::runtime_error("DISP formatting or stdout write failed");
                break;
            case Kind::matrix:
                if (!HRAPL_EvaluateMatrix(instruction))
                    throw std::runtime_error("singular or non-finite MATRIX operation");
                break;
            case Kind::assign: {
                const auto& variable = program.variables[arg];
                std::size_t offset = 0;
                for (std::size_t i = 0; i < instruction.indices.size(); ++i)
                    offset = offset * variable.dimensions[i]
                        + HRAPL_IndexValue(HRAPL_Evaluate(instruction.indices[i]), variable.dimensions[i], variable.name);
                if (variable.string_capacity) {
                    const auto value = HRAPL_EvaluateString(instruction.string_expr);
                    if (value.size > variable.string_capacity)
                        throw std::runtime_error("STRING assignment exceeds declared length");
                    auto* bytes = HRAPL_VariableStorage(variable) + offset * variable.string_capacity;
                    for (std::size_t i = 0; i < variable.string_capacity; ++i)
                        bytes[i] = i < value.size ? value.bytes[i] : 0;
                    break;
                }
                auto& cell = HRAPL_VariableStorage(variable)[offset];
                if (instruction.bit_index.empty()) {
                    const auto value = HRAPL_Evaluate(instruction.expr);
                    cell = HRAPL_ConvertValue(variable.integer ? std::round(value) : value, variable.integer);
                } else {
                    const auto position = HRAPL_BitPosition(HRAPL_Evaluate(instruction.bit_index));
                    const auto value = HRAPL_Evaluate(instruction.expr);
                    const auto mask = std::uint32_t{1} << position;
                    const auto word = HRAPL_BitWord(cell);
                    cell = HRAPL_SignedWord(value == 0 ? word & ~mask : word | mask);
                }
                break;
            }
            case Kind::invoke:
                HRAPL_Evaluate(instruction.expr);
                break;
            case Kind::branch:
                if (HRAPL_Evaluate(instruction.expr) == 0) next = arg;
                break;
            case Kind::skip_if_false:
                if (HRAPL_Evaluate(instruction.expr) == 0) command = arg - 1;
                break;
            case Kind::skip:
                command = arg - 1;
                break;
            case Kind::repeat_block:
                return HRAPL_Advance(pc, arg);
            case Kind::loop_enter: {
                const auto repetitions = std::round(HRAPL_Evaluate(instruction.expr));
                if (repetitions <= 0) {
                    if (!instruction.local_target) return HRAPL_Advance(arg);
                    command = arg - 1;
                    break;
                }
                if (repetitions >= 0x1p64) throw std::runtime_error("LOOP count out of range");
                loop_remaining_[call_depth_ * program.loop_count + instruction.loop_slot]
                    = static_cast<std::uint64_t>(repetitions);
                break;
            }
            case Kind::loop_next: {
                auto& remaining = loop_remaining_[call_depth_ * program.loop_count + instruction.loop_slot];
                if (!remaining) throw std::runtime_error("LOOP END without an active LOOP");
                if (--remaining) return instruction.local_target ? HRAPL_Advance(pc, arg) : HRAPL_Advance(arg);
                break;
            }
            case Kind::switch_branch: {
                const auto value = HRAPL_Evaluate(instruction.expr);
                if (std::trunc(value) != value) throw std::runtime_error("SWITCH requires an INT value");
                const auto selector = static_cast<std::int32_t>(HRAPL_ConvertValue(value, true));
                const auto found = std::find_if(instruction.cases.begin(), instruction.cases.end(),
                    [&](const auto& entry) { return entry.first == selector; });
                const auto target = found == instruction.cases.end() ? arg : found->second;
                if (!instruction.local_target) return HRAPL_Advance(target);
                command = target - 1;
                break;
            }
            case Kind::jump:
                return HRAPL_Advance(arg);
            case Kind::enter: {
                if (call_depth_ == return_stack_.size()) throw std::runtime_error("function stack overflow");
                for (std::size_t i = 0; i < call_depth_; ++i)
                    if (return_stack_[i].routine == arg) throw std::runtime_error("recursive function call");
                const auto& f = program.routines[arg];
                const auto& call = *instruction.routine;
                for (std::size_t i = 0; i < f.values.size(); ++i) {
                    const auto& v = program.variables[f.values[i]];
                    const auto x = HRAPL_Evaluate(call.values[i]);
                    variables[v.base] = HRAPL_ConvertValue(v.integer ? std::round(x) : x, v.integer);
                }
                for (std::size_t i = 0; i < f.references.size(); ++i) {
                    const auto& v = program.variables[f.references[i]];
                    fast_references_[*v.fast_reference] = HRAPL_VariableStorage(program.variables[call.references[i]]);
                }
                return_stack_[call_depth_++] = {pc, command + 1, arg, call.destination};
                return HRAPL_Advance(f.entry);
            }
            case Kind::missing_return:
                throw std::runtime_error("function ended without RET (1208)");
            case Kind::leave: {
                if (!call_depth_ || return_stack_[call_depth_ - 1].routine != arg)
                    throw std::runtime_error("invalid function return");
                const auto point = return_stack_[call_depth_ - 1];
                const auto& dest = program.variables[point.destination];
                const auto value = instruction.expr.empty() ? 0.0 : HRAPL_Evaluate(instruction.expr);
                variables[dest.base] = HRAPL_ConvertValue(dest.integer ? std::round(value) : value, dest.integer);
                --call_depth_;
                return HRAPL_Advance(point.pc, point.command);
            }
            case Kind::call:
                if (call_depth_ == return_stack_.size()) throw std::runtime_error("CALL stack overflow");
                return_stack_[call_depth_++] = command + 1 == line.commands.size()
                    ? ReturnPoint{next, 0} : ReturnPoint{pc, command + 1};
                return HRAPL_Advance(arg);
            case Kind::ret: {
                if (interrupted_ && call_depth_ == interrupted_->call_depth) {
                    const auto saved = *interrupted_;
                    interrupted_.reset();
                    pc = saved.position.pc;
                    command = saved.position.command;
                    wait_start_ns_ = saved.wait_start_ns;
                    wait_duration_ns_ = saved.wait_duration_ns;
                    return status = saved.status;
                }
                if (!call_depth_) throw std::runtime_error("RET without CALL");
                if (return_stack_[call_depth_ - 1].routine) throw std::runtime_error("expected function RET");
                const auto point = return_stack_[--call_depth_];
                return HRAPL_Advance(point.pc, point.command);
            }
            case Kind::wait:
                if (HRAPL_Evaluate(instruction.expr) != 0) {
                    wait_duration_ns_ = 0;
                } else if (instruction.timeout.empty() || HRAPL_Delay(instruction.timeout, "TILL")) {
                    return status = Status::waiting;
                }
                break;
            case Kind::delay:
                if (HRAPL_Delay(instruction.expr, "WAIT")) return status = Status::waiting;
                break;
            case Kind::axis:
            case Kind::mpoint:
            case Kind::projection: {
                axis_values_.clear();
                for (const auto& expression : instruction.axis_values)
                    axis_values_.push_back(HRAPL_Evaluate(expression));
                const auto axes = instruction.axis_count;
                const auto switches = instruction.axis_switches;
                for (std::size_t i = 0; i < axes; ++i)
                    HRAPL_IndexValue(axis_values_[i], 64, "axis (0..63)");
                if (instruction.kind != Kind::axis) {
                    const auto& array = program.variables[instruction.arg];
                    const auto rows = HRAPL_MotionArrayRows(array);
                    const auto columns = array.dimensions.back();
                    const auto* cells = HRAPL_VariableStorage(array);
                    if (instruction.kind == Kind::mpoint) {
                        const auto used_rows = HRAPL_IndexValue(axis_values_[axes], rows + 1, "MPOINT rows");
                        const auto points = HRAPL_IndexValue(axis_values_[axes + 1], columns + 1, "MPOINT points");
                        if (!HRAPL_MPointRowsForAxes(used_rows, axes) || points == 0)
                            throw std::runtime_error("invalid MPOINT row or point count");
                        HRAPL_AxisMPoint(axis_values_.data(), axes, array.name.c_str(), cells,
                                          rows, columns, used_rows, points);
                    } else {
                        HRAPL_AxisProjection(axis_values_.data(), axes, array.name.c_str(), cells, rows, columns);
                    }
                    break;
                }
                const std::string_view name(instruction.axis_command->name);
                const bool explicit_velocity = HRAPL_HasPtpSwitch(switches, HRAPLPtpSwitch::VelocityOverride);
                if (name == "PTP" && explicit_velocity && axis_values_[axes * 2] <= 0)
                    throw std::runtime_error("PTP velocity must be positive");
                if (name == "ENABLE" && axes == 1) {
                    if (!std::isfinite(HRAPL_InvokeEnable(axis_values_.data())))
                        throw std::runtime_error("ENABLE failed");
                } else {
                    instruction.axis_command->handler(axis_values_.data(), axes, axis_values_.size() - axes, switches);
                }
                if (name == "PTP" && axes == 1) {
                    axis = static_cast<std::size_t>(axis_values_[0]);
                    target = axis_values_[1];
                    relative = HRAPL_HasPtpSwitch(switches, HRAPLPtpSwitch::Relative);
                    has_velocity = explicit_velocity;
                    if (has_velocity) velocity = axis_values_[2];
                    has_move = true;
                }
                break;
            }
            case Kind::connect:
            case Kind::master: {
                const auto destination = static_cast<std::uint32_t>(
                    HRAPL_IndexValue(HRAPL_Evaluate(instruction.expr), ACSPLAxisMaxIndex + 1, "axis (0..63)"));
                const auto handler = instruction.kind == Kind::connect ? HRAPL_AxisConnect : HRAPL_AxisMaster;
                handler(destination, instruction.motion_formula.data(), instruction.motion_formula.size());
                break;
            }
            case Kind::interrupt: ++interrupts; break;
            case Kind::stop:
                HRAPL_Halt();
                return status;
            case Kind::buffer_control: {
                const auto flow = HRAPL_ControlBuffer(instruction, scheduler);
                if (flow == BufferFlow::halt) {
                    HRAPL_Halt();
                    return status;
                }
                if (flow == BufferFlow::suspend) {
                    if (command + 1 < line.commands.size()) return HRAPL_Advance(pc, command + 1);
                    return HRAPL_Advance(next);
                }
                break;
            }
            case Kind::autoroutine_header:
                throw std::runtime_error("attempt to enter autoroutine directly (1117)");
            case Kind::fast_header:
                throw std::runtime_error("attempt to enter function directly (1209)");
            case Kind::nop: break;
            }
        }
    } catch (const std::runtime_error& error) {
        source_line = fast_fault_line_ ? fast_fault_line_ : line.commands[command].source_line;
        return HRAPL_Fail(error.what());
    }
    return HRAPL_Advance(next);
}

} // namespace acspl
