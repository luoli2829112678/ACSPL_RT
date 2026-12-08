#include "ACSPL.hpp"
#include "engine.hpp"

#include <algorithm>
#include <filesystem>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

struct ACSPL::Impl {
    enum class RunMode { stopped, continuous, step };
    enum class Suspension { none, paused, breakpoint };

    struct Execution {
        Execution(acspl::Program compiled, Clock clock, std::uint64_t epoch)
            : program(std::move(compiled)), machine(program, clock, epoch) {}

        acspl::Program program;
        acspl::Machine machine;
    };

    struct Buffer {
        bool enabled = true;
        bool autoroutines_enabled = true;
        RunMode mode = RunMode::stopped;
        Suspension suspension = Suspension::none;
        bool debug_enabled = false;
        bool skip_breakpoint = false;
        std::string path;
        std::string source;
        std::unique_ptr<Execution> execution;
        std::set<std::size_t> breakpoints;

        void STEE_RequireCompiled() const {
            if (!execution) throw std::logic_error("compile the buffer first");
        }

        Status STEE_Status() const {
            if (!execution) return Status::not_compiled;
            if (suspension != Suspension::none) return Status::suspended;
            return mode == RunMode::stopped && !execution->machine.STEE_AutoroutineActive()
                ? Status::compiled : Status::running;
        }

        void STEE_RequireStopped() const {
            if (mode != RunMode::stopped || (execution && execution->machine.STEE_AutoroutineActive()))
                throw std::logic_error("stop the buffer first");
        }

        void STEE_RequireEnabled() const {
            if (!enabled) throw std::logic_error("buffer is disabled");
        }

        void STEE_Pause() {
            if (STEE_Status() == Status::running) suspension = Suspension::paused;
        }

        void STEE_Resume(RunMode next_mode) {
            if (suspension == Suspension::breakpoint) skip_breakpoint = true;
            suspension = Suspension::none;
            mode = next_mode;
        }

        void STEE_Stop() {
            mode = RunMode::stopped;
            suspension = Suspension::none;
            skip_breakpoint = false;
        }

        void STEE_Halt() {
            if (execution && execution->machine.status != acspl::Status::fault) execution->machine.STEE_Halt();
            STEE_Stop();
        }
    };

    Buffer& STEE_Buffer(BufferId id) { return buffers.at(id); }
    const Buffer& STEE_Buffer(BufferId id) const { return buffers.at(id); }

    struct Global {
        const acspl::Variable* variable = nullptr;
        const acspl::Constant* constant = nullptr;
        std::shared_ptr<std::vector<double>> cells;
    };
    using Globals = std::map<std::string, Global>;

    static void STEE_LinkGlobals(Execution& execution, Globals& globals) {
        for (const auto& [name, constant] : execution.program.constants) {
            if (!constant.global) continue;
            const auto [entry, added] = globals.try_emplace(name, Global{nullptr, &constant, {}});
            if (added) continue;
            const auto* first = entry->second.constant;
            if (!first || first->integer != constant.integer || first->value != constant.value)
                throw std::runtime_error("incompatible GLOBAL declarations for " + name);
        }
        for (const auto& variable : execution.program.variables) {
            if (!variable.global) continue;
            auto& storage = execution.machine.STEE_GlobalStorage(variable);
            const auto [entry, added] = globals.try_emplace(variable.name, Global{&variable, nullptr, storage});
            if (added) continue;
            const auto* first = entry->second.variable;
            if (!first || first->integer != variable.integer || first->matrix != variable.matrix
                || first->string_capacity != variable.string_capacity || first->dimensions != variable.dimensions)
                throw std::runtime_error("incompatible GLOBAL declarations for " + variable.name);
            storage = entry->second.cells;
        }
    }

    std::unique_ptr<Execution> STEE_Compile(BufferId id, const Buffer& buffer) const {
        try {
            return std::make_unique<Execution>(acspl::STEE_Compile(buffer.source, max_line_tokens), clock, epoch);
        } catch (const std::runtime_error& error) {
            throw std::runtime_error("Buffer " + std::to_string(id) + " (" + buffer.path
                                     + "): " + error.what());
        }
    }

    std::unique_ptr<Execution> STEE_CompileAndLink(BufferId id, const Buffer& buffer) const {
        auto execution = STEE_Compile(id, buffer);
        Globals globals;
        for (const auto& [other_id, other] : buffers) {
            if (other_id == id || !other.execution) continue;
            STEE_LinkGlobals(*other.execution, globals);
        }
        STEE_LinkGlobals(*execution, globals);
        return execution;
    }

    void STEE_Start(BufferId id, RunMode mode, bool debug = false) {
        auto& selected = STEE_Buffer(id);
        selected.STEE_RequireEnabled();
        if (selected.STEE_Status() == Status::running) throw std::logic_error("buffer is already running");
        if (!selected.execution) selected.execution = STEE_CompileAndLink(id, selected);
        if (selected.mode == RunMode::stopped && !selected.execution->machine.STEE_AutoroutineActive()) {
            selected.execution->machine.STEE_Restart();
            if (mode == RunMode::step) {
                selected.mode = RunMode::continuous;
                selected.suspension = Suspension::paused;
                return;
            }
        }
        if (debug) selected.debug_enabled = true;
        selected.STEE_Resume(mode);
    }

    void STEE_StartFromScript(Buffer& target, const acspl::BufferInstruction& instruction) {
        if (!target.execution || target.STEE_Status() != Status::compiled || !target.enabled)
            throw std::runtime_error("START requires an enabled, compiled and stopped buffer");
        const auto& program = target.execution->program;
        std::size_t pc;
        if (!instruction.label.empty()) {
            const auto label = program.labels.find(instruction.label);
            if (label == program.labels.end() || label->second >= program.lines.size())
                throw std::runtime_error("START label does not exist in target buffer: " + instruction.label);
            pc = label->second;
        } else {
            const auto line = std::lower_bound(program.lines.begin(), program.lines.end(), instruction.line,
                [](const acspl::Line& entry, std::size_t number) { return entry.number < number; });
            if (line == program.lines.end()) throw std::runtime_error("START line is outside the target program");
            pc = static_cast<std::size_t>(line - program.lines.begin());
        }
        auto& machine = target.execution->machine;
        machine.STEE_Restart();
        // /s simulates G-Code only. ACSPL+ statements execute from the beginning.
        if (!instruction.simulation) machine.pc = pc;
        target.STEE_Resume(RunMode::continuous);
    }

    acspl::BufferFlow STEE_ControlBuffer(BufferId source, const acspl::BufferInstruction& instruction,
                                   std::optional<unsigned> destination) {
        using acspl::BufferAction;
        using acspl::BufferFlow;
        const auto action = instruction.action;
        if (action == BufferAction::stop_all) {
            for (auto& [id, target] : buffers)
                if (id != source) target.STEE_Halt();
            return BufferFlow::halt;
        }
        if (!destination && (action == BufferAction::enable_on || action == BufferAction::disable_on)) {
            for (auto& entry : buffers) entry.second.autoroutines_enabled = action == BufferAction::enable_on;
            return BufferFlow::proceed;
        }
        if (!destination) throw std::runtime_error("buffer number is required");
        const auto entry = buffers.find(*destination);
        if (entry == buffers.end())
            throw std::runtime_error("unknown buffer: " + std::to_string(*destination));
        auto& target = entry->second;
        switch (action) {
        case BufferAction::start:
            if (*destination == source) throw std::runtime_error("START requires a different buffer");
            STEE_StartFromScript(target, instruction);
            break;
        case BufferAction::pause:
            target.STEE_Pause();
            if (*destination == source) return BufferFlow::suspend;
            break;
        case BufferAction::resume:
            if (target.suspension != Suspension::none) {
                if (!target.enabled) throw std::runtime_error("cannot RESUME a disabled buffer");
                target.STEE_Resume(target.mode);
            }
            break;
        case BufferAction::stop:
            if (*destination == source) return BufferFlow::halt;
            target.STEE_Halt();
            break;
        case BufferAction::enable_on:
        case BufferAction::disable_on:
            target.autoroutines_enabled = action == BufferAction::enable_on;
            break;
        case BufferAction::stop_all:
            break;
        }
        return BufferFlow::proceed;
    }

    static acspl::BufferFlow STEE_Dispatch(void* context, unsigned source, const acspl::BufferInstruction& instruction,
                                     std::optional<unsigned> destination) {
        return static_cast<Impl*>(context)->STEE_ControlBuffer(source, instruction, destination);
    }

    std::size_t max_line_tokens = 128;
    Clock clock = nullptr;
    std::uint64_t epoch = acspl::STEE_MonotonicNs();
    std::map<BufferId, Buffer> buffers;
};

ACSPL::ACSPL() : impl_(std::make_unique<Impl>()) {}
ACSPL::~ACSPL() = default;

void ACSPL::initialize(std::size_t max_line_tokens, Clock clock) {
    if (!max_line_tokens) throw std::invalid_argument("token limit must be positive");
    impl_->buffers.clear();
    impl_->max_line_tokens = max_line_tokens;
    impl_->clock = clock;
    impl_->epoch = clock ? clock() : acspl::STEE_MonotonicNs();
}

void ACSPL::addBuffer(BufferId id, const std::string& path) {
    if (impl_->buffers.count(id))
        throw std::invalid_argument("buffer already exists: " + std::to_string(id));
    Impl::Buffer buffer;
    buffer.path = path;
    buffer.source = acspl::STEE_ReadFile(std::filesystem::u8path(path));
    impl_->buffers.emplace(id, std::move(buffer));
}

void ACSPL::compileBuffer(BufferId id) {
    auto& buffer = impl_->STEE_Buffer(id);
    buffer.STEE_RequireStopped();
    buffer.execution = impl_->STEE_CompileAndLink(id, buffer);
}

void ACSPL::compileProject() {
    if (impl_->buffers.empty()) throw std::logic_error("add a buffer file first");
    for (const auto& entry : impl_->buffers) entry.second.STEE_RequireStopped();

    std::vector<std::pair<Impl::Buffer*, std::unique_ptr<Impl::Execution>>> compiled;
    Impl::Globals globals;
    compiled.reserve(impl_->buffers.size());
    for (auto& [id, buffer] : impl_->buffers) {
        auto execution = impl_->STEE_Compile(id, buffer);
        Impl::STEE_LinkGlobals(*execution, globals);
        compiled.emplace_back(&buffer, std::move(execution));
    }
    for (auto& [buffer, execution] : compiled) buffer->execution = std::move(execution);
}

void ACSPL::enableBuffer(BufferId id) {
    impl_->STEE_Buffer(id).enabled = true;
}

void ACSPL::disableBuffer(BufferId id) {
    auto& buffer = impl_->STEE_Buffer(id);
    buffer.enabled = false;
    buffer.STEE_Pause();
}

bool ACSPL::isBufferEnabled(BufferId id) const {
    return impl_->STEE_Buffer(id).enabled;
}

void ACSPL::startBuffer(BufferId id) {
    impl_->STEE_Start(id, Impl::RunMode::continuous);
}

void ACSPL::debugBuffer(BufferId id) {
    impl_->STEE_Start(id, Impl::RunMode::continuous, true);
}

void ACSPL::stepBuffer(BufferId id) {
    impl_->STEE_Start(id, Impl::RunMode::step);
}

void ACSPL::pauseBuffer(BufferId id) {
    impl_->STEE_Buffer(id).STEE_Pause();
}

void ACSPL::resumeBuffer(BufferId id) {
    auto& buffer = impl_->STEE_Buffer(id);
    if (buffer.suspension == Impl::Suspension::none) return;
    buffer.STEE_RequireEnabled();
    buffer.STEE_Resume(buffer.mode);
}

void ACSPL::stopBuffer(BufferId id) {
    impl_->STEE_Buffer(id).STEE_Halt();
}

ACSPL::TickResult ACSPL::RT(BufferId id) {
    const auto entry = impl_->buffers.find(id);
    if (entry == impl_->buffers.end()) return {Status::not_compiled, std::nullopt};
    auto& buffer = entry->second;
    const auto status = buffer.STEE_Status();
    if (!buffer.execution || !buffer.enabled || status == Status::suspended)
        return {status, std::nullopt};

    auto& machine = buffer.execution->machine;
    if (status == Status::compiled && machine.program.autoroutines.empty()) return {status, std::nullopt};
    if (!machine.STEE_PrepareTick(buffer.mode != Impl::RunMode::stopped, buffer.autoroutines_enabled)) {
        if (machine.status == acspl::Status::fault) buffer.STEE_Stop();
        return {buffer.STEE_Status(), std::nullopt};
    }
    if (buffer.mode == Impl::RunMode::continuous && buffer.debug_enabled && !buffer.skip_breakpoint
        && machine.command == 0 && machine.status != acspl::Status::waiting
        && buffer.breakpoints.count(machine.program.lines[machine.pc].number)) {
        buffer.suspension = Impl::Suspension::breakpoint;
        return {Status::suspended, std::nullopt};
    }
    buffer.skip_breakpoint = false;

    const auto outcome = machine.STEE_StepPrepared({impl_.get(), id, Impl::STEE_Dispatch});
    if (outcome == acspl::Status::done || outcome == acspl::Status::fault) {
        buffer.STEE_Stop();
    } else if (buffer.mode == Impl::RunMode::step) {
        buffer.mode = Impl::RunMode::continuous;
        buffer.suspension = Impl::Suspension::paused;
    }
    std::optional<Move> move;
    if (machine.has_move) {
        move = Move{machine.axis, machine.target, machine.relative,
            machine.has_velocity ? std::optional<double>(machine.velocity) : std::nullopt};
    }
    return {buffer.STEE_Status(), move, machine.interrupts};
}

void ACSPL::setBreakpoint(BufferId id, std::size_t source_line) {
    auto& buffer = impl_->STEE_Buffer(id);
    const auto line_count = static_cast<std::size_t>(std::count(buffer.source.begin(), buffer.source.end(), '\n'))
        + (!buffer.source.empty() && buffer.source.back() != '\n');
    if (source_line == 0 || source_line > line_count)
        throw std::invalid_argument("line is outside the buffer source: " + std::to_string(source_line));
    buffer.breakpoints.insert(source_line);
}

void ACSPL::clearBreakpoint(BufferId id, std::size_t source_line) {
    impl_->STEE_Buffer(id).breakpoints.erase(source_line);
}

std::vector<std::size_t> ACSPL::getBreakpoints(BufferId id) const {
    const auto& breaks = impl_->STEE_Buffer(id).breakpoints;
    return {breaks.begin(), breaks.end()};
}

std::optional<std::size_t> ACSPL::getBreakpointPosition(BufferId id) const {
    const auto& buffer = impl_->STEE_Buffer(id);
    if (buffer.suspension != Impl::Suspension::breakpoint) return std::nullopt;
    const auto& execution = *buffer.execution;
    return execution.program.lines[execution.machine.pc].number;
}

ACSPL::Status ACSPL::getStatus(BufferId id) const {
    const auto entry = impl_->buffers.find(id);
    return entry == impl_->buffers.end() ? Status::not_compiled : entry->second.STEE_Status();
}

std::uint32_t ACSPL::getProgramState(BufferId id) const {
    const auto entry = impl_->buffers.find(id);
    if (entry == impl_->buffers.end()) return 0;
    const auto& buffer = entry->second;
    auto state = static_cast<std::uint32_t>(buffer.STEE_Status());
    if (buffer.execution && buffer.execution->machine.STEE_AutoroutineActive()) state |= 1u << 7;
    return state;
}

bool ACSPL::isWaiting(BufferId id) const {
    const auto& buffer = impl_->STEE_Buffer(id);
    return buffer.STEE_Status() != Status::compiled && buffer.execution
        && buffer.execution->machine.status == acspl::Status::waiting;
}

bool ACSPL::isTimedWaiting(BufferId id) const {
    const auto& buffer = impl_->STEE_Buffer(id);
    return buffer.STEE_Status() != Status::compiled && buffer.execution && buffer.execution->machine.STEE_TimedWaiting();
}

std::size_t ACSPL::getSourceLine(BufferId id) const {
    const auto& execution = impl_->STEE_Buffer(id).execution;
    return execution ? execution->machine.source_line : 0;
}

std::string ACSPL::getFault(BufferId id) const {
    const auto& buffer = impl_->STEE_Buffer(id);
    if (!buffer.execution || buffer.execution->machine.status != acspl::Status::fault) return {};
    const auto& machine = buffer.execution->machine;
    return "line " + std::to_string(machine.source_line) + ": " + machine.fault;
}

double ACSPL::getVariableValue(BufferId id, std::string_view name) const {
    const auto& buffer = impl_->STEE_Buffer(id);
    buffer.STEE_RequireCompiled();
    return buffer.execution->machine.STEE_Get(name);
}

void ACSPL::setVariableValue(BufferId id, std::string_view name, double value) {
    auto& buffer = impl_->STEE_Buffer(id);
    buffer.STEE_RequireCompiled();
    buffer.execution->machine.STEE_Set(name, value);
}

void ACSPL::clearBufferVariables(BufferId id) {
    auto& buffer = impl_->STEE_Buffer(id);
    buffer.STEE_RequireCompiled();
    buffer.STEE_RequireStopped();
    auto& variables = buffer.execution->machine.variables;
    std::fill(variables.begin(), variables.end(), 0.0);
}

void ACSPL::resetBuffer(BufferId id) {
    auto& buffer = impl_->STEE_Buffer(id);
    buffer.STEE_Stop();
    buffer.execution.reset();
}
