#include "ACSPL.hpp"
#include "engine.hpp"

#include <algorithm>
#include <filesystem>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

struct ACSPL::Impl {
    struct Execution {
        Execution(acspl::Program compiled, Clock clock, std::uint64_t epoch)
            : program(std::move(compiled)), machine(program, clock, epoch) {}

        acspl::Program program;
        acspl::Machine machine;
    };

    struct Buffer {
        bool enabled = false;
        bool started = false;
        bool skip_breakpoint = false;
        Status status = Status::loaded;
        std::string path;
        std::string source;
        std::unique_ptr<Execution> execution;
        std::set<std::size_t> breakpoints;

        void requireCompiled() const {
            if (!execution) throw std::logic_error("compile the project first");
        }

        void requireIdle() const {
            if (started) throw std::logic_error("disable or reset the buffer first");
        }
    };

    Buffer& buffer(BufferId id) { return buffers.at(id); }
    const Buffer& buffer(BufferId id) const { return buffers.at(id); }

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

void ACSPL::compileProject() {
    if (impl_->buffers.empty()) throw std::logic_error("add a buffer file first");
    for (const auto& entry : impl_->buffers) entry.second.requireIdle();

    std::vector<std::pair<Impl::Buffer*, std::unique_ptr<Impl::Execution>>> compiled;
    compiled.reserve(impl_->buffers.size());
    for (auto& [id, buffer] : impl_->buffers) {
        try {
            compiled.emplace_back(&buffer, std::make_unique<Impl::Execution>(
                acspl::compile(buffer.source, impl_->max_line_tokens), impl_->clock, impl_->epoch));
        } catch (const std::runtime_error& error) {
            throw std::runtime_error("Buffer " + std::to_string(id) + " (" + buffer.path
                                     + "): " + error.what());
        }
    }
    for (auto& [buffer, execution] : compiled) {
        buffer->execution = std::move(execution);
        buffer->skip_breakpoint = false;
        buffer->status = Status::ready;
    }
}

void ACSPL::enableBuffer(BufferId id) {
    impl_->buffer(id).enabled = true;
}

void ACSPL::disableBuffer(BufferId id) {
    auto& buffer = impl_->buffer(id);
    buffer.enabled = false;
    buffer.started = false;
    if (buffer.status == Status::running || buffer.status == Status::waiting)
        buffer.status = Status::paused;
}

bool ACSPL::isBufferEnabled(BufferId id) const {
    return impl_->buffer(id).enabled;
}

void ACSPL::startBuffer(BufferId id) {
    auto& buffer = impl_->buffer(id);
    buffer.requireCompiled();
    if (!buffer.enabled) throw std::logic_error("buffer is disabled");
    if (buffer.status == Status::done || buffer.status == Status::fault)
        throw std::logic_error("reset the completed or faulted buffer first");
    if (buffer.status == Status::breakpoint) buffer.skip_breakpoint = true;
    buffer.status = buffer.execution->machine.status == acspl::Status::waiting
        ? Status::waiting : Status::running;
    buffer.started = true;
}

ACSPL::TickResult ACSPL::RT(BufferId id) {
    auto& buffer = impl_->buffer(id);
    if (!buffer.started) return {buffer.status, std::nullopt};

    auto& machine = buffer.execution->machine;
    const auto line = machine.program.lines[machine.pc].number;
    if (!buffer.skip_breakpoint && machine.command == 0 && machine.status != acspl::Status::waiting
        && buffer.breakpoints.count(line)) {
        buffer.status = Status::breakpoint;
        buffer.started = false;
        return {buffer.status, std::nullopt};
    }
    buffer.skip_breakpoint = false;

    switch (machine.step()) {
    case acspl::Status::running: buffer.status = Status::running; break;
    case acspl::Status::waiting: buffer.status = Status::waiting; break;
    case acspl::Status::done: buffer.status = Status::done; break;
    case acspl::Status::fault: buffer.status = Status::fault; break;
    }
    if (buffer.status == Status::done || buffer.status == Status::fault) buffer.started = false;
    std::optional<Move> move;
    if (machine.has_move) {
        move = Move{machine.axis, machine.target, machine.relative,
            machine.has_velocity ? std::optional<double>(machine.velocity) : std::nullopt};
    }
    return {buffer.status, move, machine.interrupts};
}

void ACSPL::setBreakpoint(BufferId id, std::size_t source_line) {
    auto& buffer = impl_->buffer(id);
    buffer.requireCompiled();
    const auto& lines = buffer.execution->program.lines;
    const auto found = std::lower_bound(lines.begin(), lines.end(), source_line,
        [](const acspl::Line& line, std::size_t number) { return line.number < number; });
    if (found == lines.end() || found->number != source_line)
        throw std::invalid_argument("line is not executable: " + std::to_string(source_line));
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
    if (buffer.status != Status::breakpoint) return std::nullopt;
    const auto& execution = *buffer.execution;
    return execution.program.lines[execution.machine.pc].number;
}

ACSPL::Status ACSPL::getStatus(BufferId id) const {
    return impl_->buffer(id).status;
}

bool ACSPL::isTimedWaiting(BufferId id) const {
    const auto& execution = impl_->buffer(id).execution;
    return execution && execution->machine.timed_waiting();
}

std::size_t ACSPL::getSourceLine(BufferId id) const {
    const auto& execution = impl_->buffer(id).execution;
    return execution ? execution->machine.source_line : 0;
}

std::string ACSPL::getFault(BufferId id) const {
    const auto& buffer = impl_->buffer(id);
    if (!buffer.execution || buffer.status != Status::fault) return {};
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

void ACSPL::resetBuffer(BufferId id) {
    auto& buffer = impl_->buffer(id);
    buffer.requireCompiled();
    buffer.execution->machine.reset();
    buffer.started = false;
    buffer.skip_breakpoint = false;
    buffer.status = Status::ready;
}
