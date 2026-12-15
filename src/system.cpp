#include "ACSPL.hpp"
#include "engine.hpp"

#include <algorithm>
#include <exception>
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
        std::string compile_fault;
        std::unique_ptr<Execution> execution;
        std::set<std::size_t> breakpoints;

        void HRAPL_RequireCompiled() const {
            if (!execution) throw std::logic_error("compile the buffer first");
        }

        Status HRAPL_Status() const {
            if (!execution) return Status::not_compiled;
            if (suspension != Suspension::none) return Status::suspended;
            return mode == RunMode::stopped && !execution->machine.HRAPL_AutoroutineActive()
                ? Status::compiled : Status::running;
        }

        void HRAPL_RequireStopped() const {
            if (mode != RunMode::stopped || (execution && execution->machine.HRAPL_AutoroutineActive()))
                throw std::logic_error("stop the buffer first");
        }

        void HRAPL_RequireEnabled() const {
            if (!enabled) throw std::logic_error("buffer is disabled");
        }

        void HRAPL_Pause() {
            if (HRAPL_Status() == Status::running) suspension = Suspension::paused;
        }

        void HRAPL_Resume(RunMode next_mode) {
            if (suspension == Suspension::breakpoint) skip_breakpoint = true;
            suspension = Suspension::none;
            mode = next_mode;
        }

        void HRAPL_Stop() {
            mode = RunMode::stopped;
            suspension = Suspension::none;
            skip_breakpoint = false;
        }

        void HRAPL_Halt() {
            if (execution && execution->machine.status != acspl::Status::fault) execution->machine.HRAPL_Halt();
            HRAPL_Stop();
        }
    };

    Buffer& HRAPL_Buffer(BufferId id) { return buffers.at(id); }
    const Buffer& HRAPL_Buffer(BufferId id) const { return buffers.at(id); }

    struct Global {
        const acspl::Variable* variable = nullptr;
        const acspl::Constant* constant = nullptr;
        std::shared_ptr<std::vector<double>> cells;
    };
    using Globals = std::map<std::string, Global>;
    std::string d_path, declarations, terminal;
    using Retained = std::map<std::string, std::shared_ptr<std::vector<double>>>;
    Retained retained;

    // Store cells only, never pointers into a discarded Program. Publish after successful linking.
    static void HRAPL_Retain(Execution& e, Retained& cells) {
        for (const auto& v : e.program.variables) {
            if (!v.persistent) continue;
            auto& storage = e.machine.HRAPL_GlobalStorage(v);
            const auto [item, added] = cells.emplace(v.name, storage);
            if (!added) {
                if (storage->size() != item->second->size())
                    throw std::runtime_error("incompatible STATIC declaration: " + v.name);
                storage = item->second;
            }
        }
    }

    static void HRAPL_LinkGlobals(Execution& execution, Globals& globals) {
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
            auto& storage = execution.machine.HRAPL_GlobalStorage(variable);
            const auto [entry, added] = globals.try_emplace(variable.name, Global{&variable, nullptr, storage});
            if (added) continue;
            const auto* first = entry->second.variable;
            if (!first || first->integer != variable.integer || first->matrix != variable.matrix
                || first->string_capacity != variable.string_capacity || first->dimensions != variable.dimensions)
                throw std::runtime_error("incompatible GLOBAL declarations for " + variable.name);
            storage = entry->second.cells;
        }
    }

    static void HRAPL_RecordCompileFault(BufferId id, Buffer& buffer, const std::exception& error) {
        buffer.compile_fault = "Buffer " + std::to_string(id) + " (" + buffer.path + "): " + error.what();
    }

    std::unique_ptr<Execution> HRAPL_Compile(const Buffer& buffer) const {
        return std::make_unique<Execution>(acspl::HRAPL_Compile(buffer.source, max_line_tokens,
            declarations + terminal), clock, epoch);
    }

    std::unique_ptr<Execution> HRAPL_CompileAndLink(BufferId id, const Buffer& buffer) {
        auto execution = HRAPL_Compile(buffer);
        Globals globals;
        for (const auto& [other_id, other] : buffers) {
            if (other_id == id || !other.execution) continue;
            HRAPL_LinkGlobals(*other.execution, globals);
        }
        HRAPL_LinkGlobals(*execution, globals);
        auto pending = retained;
        HRAPL_Retain(*execution, pending);
        retained.swap(pending);
        return execution;
    }

    bool HRAPL_TryCompileBuffer(BufferId id, Buffer& buffer) {
        compile_request_fault.reset();
        try {
            buffer.HRAPL_RequireStopped();
            buffer.execution = HRAPL_CompileAndLink(id, buffer);
            buffer.compile_fault.clear();
            return true;
        } catch (const std::exception& error) {
            HRAPL_RecordCompileFault(id, buffer, error);
            return false;
        }
    }

    void HRAPL_Start(BufferId id, RunMode mode, bool debug = false) {
        auto& selected = HRAPL_Buffer(id);
        selected.HRAPL_RequireEnabled();
        if (selected.HRAPL_Status() == Status::running) throw std::logic_error("buffer is already running");
        if (!selected.execution && !HRAPL_TryCompileBuffer(id, selected)) return;
        selected.compile_fault.clear();
        if (selected.mode == RunMode::stopped && !selected.execution->machine.HRAPL_AutoroutineActive()) {
            selected.execution->machine.HRAPL_Restart();
            if (mode == RunMode::step) {
                selected.mode = RunMode::continuous;
                selected.suspension = Suspension::paused;
                return;
            }
        }
        if (debug) selected.debug_enabled = true;
        selected.HRAPL_Resume(mode);
    }

    void HRAPL_StartFromScript(Buffer& target, const acspl::BufferInstruction& instruction) {
        if (!target.execution || target.HRAPL_Status() != Status::compiled || !target.enabled)
            throw std::runtime_error("START requires an enabled, compiled and stopped buffer");
        const auto& program = target.execution->program;
        std::size_t pc;
        if (!instruction.label.empty()) {
            const auto label = program.labels.find(instruction.label);
            if (label == program.labels.end() || label->second >= program.lines.size())
                throw std::runtime_error("START label does not exist in target buffer: " + instruction.label);
            pc = label->second;
        } else {
            const auto line = std::lower_bound(program.lines.begin() + program.entry, program.lines.end(), instruction.line,
                [](const acspl::Line& entry, std::size_t number) { return entry.number < number; });
            if (line == program.lines.end()) throw std::runtime_error("START line is outside the target program");
            pc = static_cast<std::size_t>(line - program.lines.begin());
        }
        if (program.lines[pc].function_body) throw std::runtime_error("START cannot enter a function body");
        auto& machine = target.execution->machine;
        machine.HRAPL_Restart();
        // /s simulates G-Code only. ACSPL+ statements execute from the beginning.
        if (!instruction.simulation) machine.pc = pc;
        target.HRAPL_Resume(RunMode::continuous);
    }

    acspl::BufferFlow HRAPL_ControlBuffer(BufferId source, const acspl::BufferInstruction& instruction,
                                   std::optional<unsigned> destination) {
        using acspl::BufferAction;
        using acspl::BufferFlow;
        const auto action = instruction.action;
        if (action == BufferAction::stop_all) {
            for (auto& [id, target] : buffers)
                if (id != source) target.HRAPL_Halt();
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
            HRAPL_StartFromScript(target, instruction);
            break;
        case BufferAction::pause:
            target.HRAPL_Pause();
            if (*destination == source) return BufferFlow::suspend;
            break;
        case BufferAction::resume:
            if (target.suspension != Suspension::none) {
                if (!target.enabled) throw std::runtime_error("cannot RESUME a disabled buffer");
                target.HRAPL_Resume(target.mode);
            }
            break;
        case BufferAction::stop:
            if (*destination == source) return BufferFlow::halt;
            target.HRAPL_Halt();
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

    static acspl::BufferFlow HRAPL_Dispatch(void* context, unsigned source, const acspl::BufferInstruction& instruction,
                                     std::optional<unsigned> destination) {
        return static_cast<Impl*>(context)->HRAPL_ControlBuffer(source, instruction, destination);
    }

    std::size_t max_line_tokens = 512;
    Clock clock = nullptr;
    std::uint64_t epoch = acspl::HRAPL_MonotonicNs();
    std::map<BufferId, Buffer> buffers;
    struct CompileRequestFault {
        std::optional<BufferId> buffer;
        std::string message;
    };
    std::optional<CompileRequestFault> compile_request_fault;
};

ACSPL::ACSPL() : impl_(std::make_unique<Impl>()) {}
ACSPL::~ACSPL() = default;

void ACSPL::HRAPL_Initialize(std::size_t max_line_tokens, Clock clock) {
    if (!max_line_tokens) throw std::invalid_argument("token limit must be positive");
    impl_->buffers.clear();
    impl_->retained.clear();
    impl_->d_path.clear();
    impl_->declarations.clear();
    impl_->terminal.clear();
    impl_->compile_request_fault.reset();
    impl_->max_line_tokens = max_line_tokens;
    impl_->clock = clock;
    impl_->epoch = clock ? clock() : acspl::HRAPL_MonotonicNs();
}

void ACSPL::HRAPL_AddBuffer(BufferId id, const std::string& path) {
    if (impl_->buffers.count(id))
        throw std::invalid_argument("buffer already exists: " + std::to_string(id));
    Impl::Buffer buffer;
    buffer.path = path;
    buffer.source = acspl::HRAPL_ReadFile(std::filesystem::u8path(path));
    impl_->buffers.emplace(id, std::move(buffer));
}

void ACSPL::HRAPL_AddDBuffer(const std::string& path) {
    if (!impl_->d_path.empty()) throw std::invalid_argument("D-Buffer already exists");
    for (const auto& item : impl_->buffers)
        if (item.second.execution) throw std::logic_error("add D-Buffer before compiling the project");
    auto source = acspl::HRAPL_ReadFile(std::filesystem::u8path(path));
    impl_->d_path = path;
    impl_->declarations = std::move(source);
}

void ACSPL::HRAPL_DeclareGlobal(const std::string& declaration) {
    const auto first = declaration.find_first_not_of(" \t");
    if (first == std::string::npos || declaration.find_first_of("\r\n") != std::string::npos
        || acspl::HRAPL_Uppercase(declaration.substr(first, 6)) != "GLOBAL"
        || declaration.find_first_of(" \t", first + 6) != first + 6)
        throw std::invalid_argument("expected one GLOBAL declaration");
    auto pending = impl_->terminal + "\nGLOBAL STATIC" + declaration.substr(first + 6);
    (void)acspl::HRAPL_Compile("STOP", impl_->max_line_tokens, impl_->declarations + pending);
    impl_->terminal.swap(pending);
}

void ACSPL::HRAPL_CompileBuffer(BufferId id) {
    const auto buffer = impl_->buffers.find(id);
    if (buffer == impl_->buffers.end()) {
        impl_->compile_request_fault = Impl::CompileRequestFault{id,
            "unknown buffer: " + std::to_string(id)};
        return;
    }
    impl_->HRAPL_TryCompileBuffer(id, buffer->second);
}

void ACSPL::HRAPL_CompileProject() {
    impl_->compile_request_fault.reset();
    if (impl_->buffers.empty()) {
        if (!impl_->d_path.empty() || !impl_->terminal.empty()) {
            try {
                (void)acspl::HRAPL_Compile("STOP", impl_->max_line_tokens, impl_->declarations + impl_->terminal);
            } catch (const std::exception& error) {
                impl_->compile_request_fault = Impl::CompileRequestFault{std::nullopt, error.what()};
            }
            return;
        }
        impl_->compile_request_fault = Impl::CompileRequestFault{std::nullopt, "add a buffer file first"};
        return;
    }
    auto current = impl_->buffers.end();
    try {
        for (current = impl_->buffers.begin(); current != impl_->buffers.end(); ++current)
            current->second.HRAPL_RequireStopped();

        std::vector<std::pair<Impl::Buffer*, std::unique_ptr<Impl::Execution>>> compiled;
        Impl::Globals globals;
        auto pending = impl_->retained;
        compiled.reserve(impl_->buffers.size());
        for (current = impl_->buffers.begin(); current != impl_->buffers.end(); ++current) {
            auto& buffer = current->second;
            auto execution = impl_->HRAPL_Compile(buffer);
            Impl::HRAPL_Retain(*execution, pending);
            Impl::HRAPL_LinkGlobals(*execution, globals);
            compiled.emplace_back(&buffer, std::move(execution));
        }
        impl_->retained.swap(pending);
        for (auto& [buffer, execution] : compiled) {
            buffer->execution = std::move(execution);
            buffer->compile_fault.clear();
        }
    } catch (const std::exception& error) {
        if (current != impl_->buffers.end()) {
            Impl::HRAPL_RecordCompileFault(current->first, current->second, error);
        } else {
            impl_->compile_request_fault = Impl::CompileRequestFault{std::nullopt, error.what()};
        }
    }
}

void ACSPL::HRAPL_EnableBuffer(BufferId id) {
    impl_->HRAPL_Buffer(id).enabled = true;
}

void ACSPL::HRAPL_DisableBuffer(BufferId id) {
    auto& buffer = impl_->HRAPL_Buffer(id);
    buffer.enabled = false;
    buffer.HRAPL_Pause();
}

bool ACSPL::HRAPL_IsBufferEnabled(BufferId id) const {
    return impl_->HRAPL_Buffer(id).enabled;
}

void ACSPL::HRAPL_StartBuffer(BufferId id) {
    impl_->HRAPL_Start(id, Impl::RunMode::continuous);
}

void ACSPL::HRAPL_DebugBuffer(BufferId id) {
    impl_->HRAPL_Start(id, Impl::RunMode::continuous, true);
}

void ACSPL::HRAPL_StepBuffer(BufferId id) {
    impl_->HRAPL_Start(id, Impl::RunMode::step);
}

void ACSPL::HRAPL_PauseBuffer(BufferId id) {
    impl_->HRAPL_Buffer(id).HRAPL_Pause();
}

void ACSPL::HRAPL_ResumeBuffer(BufferId id) {
    auto& buffer = impl_->HRAPL_Buffer(id);
    if (buffer.suspension == Impl::Suspension::none) return;
    buffer.HRAPL_RequireEnabled();
    buffer.HRAPL_Resume(buffer.mode);
}

void ACSPL::HRAPL_StopBuffer(BufferId id) {
    impl_->HRAPL_Buffer(id).HRAPL_Halt();
}

ACSPL::TickResult ACSPL::RT(BufferId id) {
    const auto entry = impl_->buffers.find(id);
    if (entry == impl_->buffers.end()) return {Status::not_compiled, std::nullopt};
    auto& buffer = entry->second;
    const auto status = buffer.HRAPL_Status();
    if (!buffer.execution || !buffer.enabled || status == Status::suspended)
        return {status, std::nullopt};

    auto& machine = buffer.execution->machine;
    machine.project = this;
    machine.read_state = [](void* project, unsigned target) -> unsigned {
        return static_cast<ACSPL*>(project)->HRAPL_GetProgramState(target);
    };
    if (status == Status::compiled && machine.program.autoroutines.empty()) return {status, std::nullopt};
    if (!machine.HRAPL_PrepareTick(buffer.mode != Impl::RunMode::stopped, buffer.autoroutines_enabled)) {
        if (machine.status == acspl::Status::fault) buffer.HRAPL_Stop();
        return {buffer.HRAPL_Status(), std::nullopt};
    }
    if (buffer.mode == Impl::RunMode::continuous && buffer.debug_enabled && !buffer.skip_breakpoint
        && machine.command == 0 && machine.status != acspl::Status::waiting
        && machine.pc >= machine.program.declaration_end
        && buffer.breakpoints.count(machine.program.lines[machine.pc].number)) {
        buffer.suspension = Impl::Suspension::breakpoint;
        return {Status::suspended, std::nullopt};
    }
    buffer.skip_breakpoint = false;

    const auto outcome = machine.HRAPL_StepPrepared({impl_.get(), id, Impl::HRAPL_Dispatch});
    if (outcome == acspl::Status::done || outcome == acspl::Status::fault) {
        buffer.HRAPL_Stop();
    } else if (buffer.mode == Impl::RunMode::step) {
        buffer.mode = Impl::RunMode::continuous;
        buffer.suspension = Impl::Suspension::paused;
    }
    std::optional<Move> move;
    if (machine.has_move) {
        move = Move{machine.axis, machine.target, machine.relative,
            machine.has_velocity ? std::optional<double>(machine.velocity) : std::nullopt};
    }
    return {buffer.HRAPL_Status(), move, machine.interrupts};
}

void ACSPL::HRAPL_SetBreakpoint(BufferId id, std::size_t source_line) {
    auto& buffer = impl_->HRAPL_Buffer(id);
    const auto line_count = static_cast<std::size_t>(std::count(buffer.source.begin(), buffer.source.end(), '\n'))
        + (!buffer.source.empty() && buffer.source.back() != '\n');
    if (source_line == 0 || source_line > line_count)
        throw std::invalid_argument("line is outside the buffer source: " + std::to_string(source_line));
    buffer.breakpoints.insert(source_line);
}

void ACSPL::HRAPL_ClearBreakpoint(BufferId id, std::size_t source_line) {
    impl_->HRAPL_Buffer(id).breakpoints.erase(source_line);
}

std::vector<std::size_t> ACSPL::HRAPL_GetBreakpoints(BufferId id) const {
    const auto& breaks = impl_->HRAPL_Buffer(id).breakpoints;
    return {breaks.begin(), breaks.end()};
}

std::optional<std::size_t> ACSPL::HRAPL_GetBreakpointPosition(BufferId id) const {
    const auto& buffer = impl_->HRAPL_Buffer(id);
    if (buffer.suspension != Impl::Suspension::breakpoint) return std::nullopt;
    const auto& execution = *buffer.execution;
    return execution.program.lines[execution.machine.pc].number;
}

ACSPL::Status ACSPL::HRAPL_GetStatus(BufferId id) const {
    const auto entry = impl_->buffers.find(id);
    return entry == impl_->buffers.end() ? Status::not_compiled : entry->second.HRAPL_Status();
}

std::uint32_t ACSPL::HRAPL_GetProgramState(BufferId id) const {
    const auto entry = impl_->buffers.find(id);
    if (entry == impl_->buffers.end()) return 0;
    const auto& buffer = entry->second;
    auto state = static_cast<std::uint32_t>(buffer.HRAPL_Status());
    if (buffer.execution && buffer.execution->machine.HRAPL_AutoroutineActive()) state |= 1u << 7;
    return state;
}

bool ACSPL::HRAPL_IsWaiting(BufferId id) const {
    const auto& buffer = impl_->HRAPL_Buffer(id);
    return buffer.HRAPL_Status() != Status::compiled && buffer.execution
        && buffer.execution->machine.status == acspl::Status::waiting;
}

bool ACSPL::HRAPL_IsTimedWaiting(BufferId id) const {
    const auto& buffer = impl_->HRAPL_Buffer(id);
    return buffer.HRAPL_Status() != Status::compiled && buffer.execution && buffer.execution->machine.HRAPL_TimedWaiting();
}

std::size_t ACSPL::HRAPL_GetSourceLine(BufferId id) const {
    const auto& execution = impl_->HRAPL_Buffer(id).execution;
    return execution ? execution->machine.source_line : 0;
}

std::string ACSPL::HRAPL_GetFault(BufferId id) const {
    const auto& request = impl_->compile_request_fault;
    if (request && (!request->buffer || *request->buffer == id)) return request->message;
    const auto entry = impl_->buffers.find(id);
    if (entry == impl_->buffers.end()) return {};
    const auto& buffer = entry->second;
    if (!buffer.compile_fault.empty()) return buffer.compile_fault;
    if (!buffer.execution || buffer.execution->machine.status != acspl::Status::fault) return {};
    const auto& machine = buffer.execution->machine;
    const auto prefix = machine.pc < machine.program.declaration_end ? "D-Buffer line " : "line ";
    return prefix + std::to_string(machine.source_line) + ": " + machine.fault;
}

double ACSPL::HRAPL_GetVariableValue(BufferId id, std::string_view name) const {
    const auto& buffer = impl_->HRAPL_Buffer(id);
    buffer.HRAPL_RequireCompiled();
    return buffer.execution->machine.HRAPL_Get(name);
}

void ACSPL::HRAPL_SetVariableValue(BufferId id, std::string_view name, double value) {
    auto& buffer = impl_->HRAPL_Buffer(id);
    buffer.HRAPL_RequireCompiled();
    buffer.execution->machine.HRAPL_Set(name, value);
}

void ACSPL::HRAPL_ClearBufferVariables(BufferId id) {
    auto& buffer = impl_->HRAPL_Buffer(id);
    buffer.HRAPL_RequireCompiled();
    buffer.HRAPL_RequireStopped();
    auto& variables = buffer.execution->machine.variables;
    std::fill(variables.begin(), variables.end(), 0.0);
}

void ACSPL::HRAPL_ResetBuffer(BufferId id) {
    auto& buffer = impl_->HRAPL_Buffer(id);
    buffer.HRAPL_Stop();
    buffer.execution.reset();
    buffer.compile_fault.clear();
}
