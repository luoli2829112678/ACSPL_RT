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
        // 注册时绑定状态表中的节点，RT 内无需查找或分配。
        explicit Buffer(Status& status) : cycle_status(status) {}
        Status& cycle_status;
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

        void HRAPL_Pause() {
            if (HRAPL_Status() == Status::running) suspension = Suspension::paused;
        }

        void HRAPL_Resume(RunMode next_mode) {
            if (suspension == Suspension::breakpoint) skip_breakpoint = true;
            suspension = Suspension::none;
            mode = next_mode;
        }

        void HRAPL_ResumeSuspended()
        {
            if (suspension != Suspension::none) HRAPL_Resume(mode);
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

    // 先校验全部编号并去重，防止遇到未知编号时只执行了部分操作。
    using Selection = std::map<BufferId, Buffer*>;
    Selection HRAPL_Select(const BufferIds& ids)
    {
        Selection selected;
        if (ids.empty()) {
            for (auto& [id, buffer] : buffers) selected.emplace_hint(selected.end(), id, &buffer);
        } else {
            for (auto id : ids) selected.emplace(id, &HRAPL_Buffer(id));
        }
        return selected;
    }

    // 全部暂停、恢复和停止时直接遍历，避免为整组操作分配临时节点。
    void HRAPL_Apply(const BufferIds& ids, void (Buffer::*action)())
    {
        if (ids.empty()) {
            for (auto& [id, buffer] : buffers) (buffer.*action)();
        } else {
            for (auto [id, buffer] : HRAPL_Select(ids)) (buffer->*action)();
        }
    }

    bool HRAPL_Build(const Selection& selected, bool missing_only = false);
    void HRAPL_Run(const Selection& selected, RunMode mode, bool debug = false);
    void HRAPL_TickBuffer(ACSPL& controller, BufferId id, Buffer& buffer, std::uint64_t now);

    void HRAPL_StartFromScript(Buffer& target, const acspl::BufferInstruction& instruction) {
        if (target.HRAPL_Status() != Status::compiled)
            throw std::runtime_error("START requires a compiled and stopped buffer");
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
            target.HRAPL_ResumeSuspended();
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
    ProjectTick statuses;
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
    impl_->statuses.clear();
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
    auto source = acspl::HRAPL_ReadFile(std::filesystem::u8path(path));
    const auto status = impl_->statuses.try_emplace(id, Status::not_compiled).first;
    try {
        Impl::Buffer buffer(status->second);
        buffer.path = path;
        buffer.source = std::move(source);
        impl_->buffers.emplace(id, std::move(buffer));
    } catch (...) {
        impl_->statuses.erase(status);
        throw;
    }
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
    HRAPL_CompileProject({id});
}

void ACSPL::HRAPL_CompileProject(const BufferIds& ids)
{
    impl_->compile_request_fault.reset();
    for (auto id : ids) {
        if (impl_->buffers.count(id)) continue;
        impl_->compile_request_fault = Impl::CompileRequestFault{id, "unknown buffer: " + std::to_string(id)};
        return;
    }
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
    impl_->HRAPL_Build(impl_->HRAPL_Select(ids));
}

bool ACSPL::Impl::HRAPL_Build(const Selection& selected, bool missing_only) {
    compile_request_fault.reset();
    const auto rebuild = [&](const Buffer& b) {
        return !missing_only || !b.execution;
    };
    auto current = selected.end();
    try {
        for (current = selected.begin(); current != selected.end(); ++current)
            if (rebuild(*current->second)) current->second->HRAPL_RequireStopped();

        // Preserve shared cells owned by a buffer outside this compilation.
        Globals globals;
        for (auto& [id, buffer] : buffers)
            if (buffer.execution && (!selected.count(id) || !rebuild(buffer)))
                HRAPL_LinkGlobals(*buffer.execution, globals);

        std::vector<std::pair<Buffer*, std::unique_ptr<Execution>>> compiled;
        auto pending = retained;
        compiled.reserve(selected.size());
        for (current = selected.begin(); current != selected.end(); ++current) {
            auto& buffer = *current->second;
            if (!rebuild(buffer)) continue;
            auto execution = HRAPL_Compile(buffer);
            HRAPL_Retain(*execution, pending);
            HRAPL_LinkGlobals(*execution, globals);
            compiled.emplace_back(&buffer, std::move(execution));
        }
        retained.swap(pending);
        for (auto& [buffer, execution] : compiled) {
            buffer->execution = std::move(execution);
            buffer->compile_fault.clear();
        }
        return true;
    } catch (const std::exception& error) {
        if (current != selected.end()) HRAPL_RecordCompileFault(current->first, *current->second, error);
        else compile_request_fault = CompileRequestFault{std::nullopt, error.what()};
        return false;
    }
}

void ACSPL::Impl::HRAPL_Run(const Selection& selected, RunMode mode, bool debug)
{
    bool needs_compile = false;
    for (const auto& [id, buffer] : selected) {
        if (mode == RunMode::step && buffer->HRAPL_Status() == Status::running)
            throw std::logic_error("pause running buffers before stepping");
        if (!buffer->execution) needs_compile = true;
    }
    if (needs_compile && !HRAPL_Build(selected, true)) return;
    for (const auto& [id, buffer] : selected) {
        if (debug) buffer->debug_enabled = true;
        const auto status = buffer->HRAPL_Status();
        if (status == Status::running) continue;
        buffer->compile_fault.clear();
        if (status == Status::compiled) {
            buffer->execution->machine.HRAPL_Restart();
            if (mode == RunMode::step) {
                buffer->mode = RunMode::continuous;
                buffer->suspension = Suspension::paused;
                continue;
            }
        }
        buffer->HRAPL_Resume(mode);
    }
}

void ACSPL::HRAPL_StartBuffer(BufferId id)
{
    auto& buffer = impl_->HRAPL_Buffer(id);
    if (buffer.HRAPL_Status() == Status::running) throw std::logic_error("buffer is already running");
    impl_->HRAPL_Run({{id, &buffer}}, Impl::RunMode::continuous);
}

void ACSPL::HRAPL_DebugBuffer(BufferId id)
{
    auto& buffer = impl_->HRAPL_Buffer(id);
    if (buffer.HRAPL_Status() == Status::running) throw std::logic_error("buffer is already running");
    impl_->HRAPL_Run({{id, &buffer}}, Impl::RunMode::continuous, true);
}

void ACSPL::HRAPL_StepBuffer(BufferId id)
{
    auto& buffer = impl_->HRAPL_Buffer(id);
    impl_->HRAPL_Run({{id, &buffer}}, Impl::RunMode::step);
}

void ACSPL::HRAPL_PauseBuffer(BufferId id) {
    impl_->HRAPL_Buffer(id).HRAPL_Pause();
}

void ACSPL::HRAPL_ResumeBuffer(BufferId id)
{
    impl_->HRAPL_Buffer(id).HRAPL_ResumeSuspended();
}

void ACSPL::HRAPL_StopBuffer(BufferId id) {
    impl_->HRAPL_Buffer(id).HRAPL_Halt();
}

void ACSPL::HRAPL_StartProject(const BufferIds& ids)
{
    impl_->HRAPL_Run(impl_->HRAPL_Select(ids), Impl::RunMode::continuous);
}

void ACSPL::HRAPL_DebugProject(const BufferIds& ids)
{
    impl_->HRAPL_Run(impl_->HRAPL_Select(ids), Impl::RunMode::continuous, true);
}

void ACSPL::HRAPL_StepProject(const BufferIds& ids)
{
    impl_->HRAPL_Run(impl_->HRAPL_Select(ids), Impl::RunMode::step);
}

void ACSPL::HRAPL_PauseProject(const BufferIds& ids)
{
    impl_->HRAPL_Apply(ids, &Impl::Buffer::HRAPL_Pause);
}

void ACSPL::HRAPL_ResumeProject(const BufferIds& ids)
{
    impl_->HRAPL_Apply(ids, &Impl::Buffer::HRAPL_ResumeSuspended);
}

void ACSPL::HRAPL_StopProject(const BufferIds& ids)
{
    impl_->HRAPL_Apply(ids, &Impl::Buffer::HRAPL_Halt);
}

const ACSPL::ProjectTick& ACSPL::RT()
{
    const auto now = impl_->clock ? impl_->clock() : acspl::HRAPL_MonotonicNs();
    for (auto& [id, buffer] : impl_->buffers) {
        impl_->HRAPL_TickBuffer(*this, id, buffer, now);
    }
    // 后执行的脚本可能暂停或停止前面的 Buffer，整轮结束后统一记录最终状态。
    for (auto& [id, buffer] : impl_->buffers) buffer.cycle_status = buffer.HRAPL_Status();
    return impl_->statuses;
}

void ACSPL::Impl::HRAPL_TickBuffer(ACSPL& controller, BufferId id, Buffer& buffer, std::uint64_t now)
{
    const auto status = buffer.HRAPL_Status();
    if (status == Status::not_compiled || status == Status::suspended) return;
    auto& machine = buffer.execution->machine;
    if (status == Status::compiled && machine.program.autoroutines.empty()) return;
    machine.project = &controller;
    machine.read_state = [](void* project, unsigned target) -> unsigned {
        return static_cast<ACSPL*>(project)->HRAPL_GetProgramState(target);
    };
    if (!machine.HRAPL_PrepareTick(buffer.mode != Impl::RunMode::stopped, buffer.autoroutines_enabled, now)) {
        if (machine.status == acspl::Status::fault) buffer.HRAPL_Stop();
        return;
    }
    if (buffer.mode == Impl::RunMode::continuous && buffer.debug_enabled && !buffer.skip_breakpoint
        && machine.command == 0 && machine.status != acspl::Status::waiting
        && machine.pc >= machine.program.declaration_end
        && buffer.breakpoints.count(machine.program.lines[machine.pc].number)) {
        buffer.suspension = Impl::Suspension::breakpoint;
        return;
    }
    buffer.skip_breakpoint = false;

    const auto outcome = machine.HRAPL_StepPrepared({this, id, HRAPL_Dispatch});
    if (outcome == acspl::Status::done || outcome == acspl::Status::fault) {
        buffer.HRAPL_Stop();
    } else if (buffer.mode == Impl::RunMode::step) {
        buffer.mode = Impl::RunMode::continuous;
        buffer.suspension = Impl::Suspension::paused;
    }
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
