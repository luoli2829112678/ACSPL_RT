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
        RunMode mode = RunMode::stopped;
        Suspension suspension = Suspension::none;
        bool debug_enabled = false;
        bool skip_breakpoint = false;
        std::string path;
        std::string source;
        std::unique_ptr<Execution> execution;
        std::set<std::size_t> breakpoints;

        void requireCompiled() const {
            if (!execution) throw std::logic_error("compile the buffer first");
        }

        Status status() const {
            if (!execution) return Status::not_compiled;
            if (suspension != Suspension::none) return Status::suspended;
            return mode == RunMode::stopped ? Status::compiled : Status::running;
        }

        void requireStopped() const {
            if (mode != RunMode::stopped) throw std::logic_error("stop the buffer first");
        }

        void requireEnabled() const {
            if (!enabled) throw std::logic_error("buffer is disabled");
        }

        void pause() {
            if (status() == Status::running) suspension = Suspension::paused;
        }

        void resume(RunMode next_mode) {
            if (suspension == Suspension::breakpoint) skip_breakpoint = true;
            suspension = Suspension::none;
            mode = next_mode;
        }

        void stop() {
            mode = RunMode::stopped;
            suspension = Suspension::none;
            skip_breakpoint = false;
        }
    };

    Buffer& buffer(BufferId id) { return buffers.at(id); }
    const Buffer& buffer(BufferId id) const { return buffers.at(id); }

    std::unique_ptr<Execution> compile(BufferId id, const Buffer& buffer) const {
        try {
            return std::make_unique<Execution>(acspl::compile(buffer.source, max_line_tokens), clock, epoch);
        } catch (const std::runtime_error& error) {
            throw std::runtime_error("Buffer " + std::to_string(id) + " (" + buffer.path
                                     + "): " + error.what());
        }
    }

    void start(BufferId id, RunMode mode, bool debug = false) {
        auto& selected = buffer(id);
        selected.requireEnabled();
        if (selected.status() == Status::running) throw std::logic_error("buffer is already running");
        if (!selected.execution) selected.execution = compile(id, selected);
        if (selected.mode == RunMode::stopped) {
            selected.execution->machine.restart();
            if (mode == RunMode::step) {
                selected.mode = RunMode::continuous;
                selected.suspension = Suspension::paused;
                return;
            }
        }
        if (debug) selected.debug_enabled = true;
        selected.resume(mode);
    }

    std::size_t max_line_tokens = 128;
    Clock clock = nullptr;
    std::uint64_t epoch = acspl::monotonic_ns();
    std::map<BufferId, Buffer> buffers;
};

ACSPL::ACSPL() : impl_(std::make_unique<Impl>()) {}
ACSPL::~ACSPL() = default;

void ACSPL::initialize(std::size_t max_line_tokens, Clock clock) {
    if (!max_line_tokens) throw std::invalid_argument("token limit must be positive");
    impl_->buffers.clear();
    impl_->max_line_tokens = max_line_tokens;
    impl_->clock = clock;
    impl_->epoch = clock ? clock() : acspl::monotonic_ns();
}

void ACSPL::addBuffer(BufferId id, const std::string& path) {
    if (impl_->buffers.count(id))
        throw std::invalid_argument("buffer already exists: " + std::to_string(id));
    Impl::Buffer buffer;
    buffer.path = path;
    buffer.source = acspl::read_file(std::filesystem::u8path(path));
    impl_->buffers.emplace(id, std::move(buffer));
}

void ACSPL::compileBuffer(BufferId id) {
    auto& buffer = impl_->buffer(id);
    buffer.requireStopped();
    buffer.execution = impl_->compile(id, buffer);
}

void ACSPL::compileProject() {
    if (impl_->buffers.empty()) throw std::logic_error("add a buffer file first");
    for (const auto& entry : impl_->buffers) entry.second.requireStopped();

    std::vector<std::pair<Impl::Buffer*, std::unique_ptr<Impl::Execution>>> compiled;
    compiled.reserve(impl_->buffers.size());
    for (auto& [id, buffer] : impl_->buffers) {
        compiled.emplace_back(&buffer, impl_->compile(id, buffer));
    }
    for (auto& [buffer, execution] : compiled) buffer->execution = std::move(execution);
}

void ACSPL::enableBuffer(BufferId id) {
    impl_->buffer(id).enabled = true;
}

void ACSPL::disableBuffer(BufferId id) {
    auto& buffer = impl_->buffer(id);
    buffer.enabled = false;
    buffer.pause();
}

bool ACSPL::isBufferEnabled(BufferId id) const {
    return impl_->buffer(id).enabled;
}

void ACSPL::startBuffer(BufferId id) {
    impl_->start(id, Impl::RunMode::continuous);
}

void ACSPL::debugBuffer(BufferId id) {
    impl_->start(id, Impl::RunMode::continuous, true);
}

void ACSPL::stepBuffer(BufferId id) {
    impl_->start(id, Impl::RunMode::step);
}

void ACSPL::pauseBuffer(BufferId id) {
    impl_->buffer(id).pause();
}

void ACSPL::resumeBuffer(BufferId id) {
    auto& buffer = impl_->buffer(id);
    if (buffer.suspension == Impl::Suspension::none) return;
    buffer.requireEnabled();
    buffer.resume(buffer.mode);
}

void ACSPL::stopBuffer(BufferId id) {
    impl_->buffer(id).stop();
}

ACSPL::TickResult ACSPL::RT(BufferId id) {
    const auto entry = impl_->buffers.find(id);
    if (entry == impl_->buffers.end()) return {Status::not_compiled, std::nullopt};
    auto& buffer = entry->second;
    const auto status = buffer.status();
    if (status != Status::running) return {status, std::nullopt};

    auto& machine = buffer.execution->machine;
    if (buffer.mode == Impl::RunMode::continuous && buffer.debug_enabled && !buffer.skip_breakpoint
        && machine.command == 0 && machine.status != acspl::Status::waiting
        && buffer.breakpoints.count(machine.program.lines[machine.pc].number)) {
        buffer.suspension = Impl::Suspension::breakpoint;
        return {Status::suspended, std::nullopt};
    }
    buffer.skip_breakpoint = false;

    const auto outcome = machine.step();
    if (outcome == acspl::Status::done || outcome == acspl::Status::fault) {
        buffer.stop();
    } else if (buffer.mode == Impl::RunMode::step) {
        buffer.mode = Impl::RunMode::continuous;
        buffer.suspension = Impl::Suspension::paused;
    }
    std::optional<Move> move;
    if (machine.has_move) {
        move = Move{machine.axis, machine.target, machine.relative,
            machine.has_velocity ? std::optional<double>(machine.velocity) : std::nullopt};
    }
    return {buffer.status(), move, machine.interrupts};
}

void ACSPL::setBreakpoint(BufferId id, std::size_t source_line) {
    auto& buffer = impl_->buffer(id);
    const auto line_count = static_cast<std::size_t>(std::count(buffer.source.begin(), buffer.source.end(), '\n'))
        + (!buffer.source.empty() && buffer.source.back() != '\n');
    if (source_line == 0 || source_line > line_count)
        throw std::invalid_argument("line is outside the buffer source: " + std::to_string(source_line));
    buffer.breakpoints.insert(source_line);
}

void ACSPL::clearBreakpoint(BufferId id, std::size_t source_line) {
    impl_->buffer(id).breakpoints.erase(source_line);
}

std::vector<std::size_t> ACSPL::getBreakpoints(BufferId id) const {
    const auto& breaks = impl_->buffer(id).breakpoints;
    return {breaks.begin(), breaks.end()};
}

std::optional<std::size_t> ACSPL::getBreakpointPosition(BufferId id) const {
    const auto& buffer = impl_->buffer(id);
    if (buffer.suspension != Impl::Suspension::breakpoint) return std::nullopt;
    const auto& execution = *buffer.execution;
    return execution.program.lines[execution.machine.pc].number;
}

ACSPL::Status ACSPL::getStatus(BufferId id) const {
    const auto entry = impl_->buffers.find(id);
    return entry == impl_->buffers.end() ? Status::not_compiled : entry->second.status();
}

std::uint32_t ACSPL::getProgramState(BufferId id) const {
    return static_cast<std::uint32_t>(getStatus(id));
}

bool ACSPL::isWaiting(BufferId id) const {
    const auto& buffer = impl_->buffer(id);
    return buffer.mode != Impl::RunMode::stopped && buffer.execution->machine.status == acspl::Status::waiting;
}

bool ACSPL::isTimedWaiting(BufferId id) const {
    const auto& buffer = impl_->buffer(id);
    return buffer.mode != Impl::RunMode::stopped && buffer.execution->machine.timed_waiting();
}

std::size_t ACSPL::getSourceLine(BufferId id) const {
    const auto& execution = impl_->buffer(id).execution;
    return execution ? execution->machine.source_line : 0;
}

std::string ACSPL::getFault(BufferId id) const {
    const auto& buffer = impl_->buffer(id);
    if (!buffer.execution || buffer.execution->machine.status != acspl::Status::fault) return {};
    const auto& machine = buffer.execution->machine;
    return "line " + std::to_string(machine.source_line) + ": " + machine.fault;
}

double ACSPL::getVariableValue(BufferId id, std::string_view name) const {
    const auto& buffer = impl_->buffer(id);
    buffer.requireCompiled();
    return buffer.execution->machine.get(name);
}

void ACSPL::setVariableValue(BufferId id, std::string_view name, double value) {
    auto& buffer = impl_->buffer(id);
    buffer.requireCompiled();
    buffer.execution->machine.set(name, value);
}

void ACSPL::clearBufferVariables(BufferId id) {
    auto& buffer = impl_->buffer(id);
    buffer.requireCompiled();
    buffer.requireStopped();
    auto& variables = buffer.execution->machine.variables;
    std::fill(variables.begin(), variables.end(), 0.0);
}

void ACSPL::resetBuffer(BufferId id) {
    auto& buffer = impl_->buffer(id);
    buffer.stop();
    buffer.execution.reset();
}
