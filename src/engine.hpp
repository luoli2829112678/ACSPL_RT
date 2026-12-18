#pragma once

#include "ACSPLHostFunctions.hpp"
#include "matrix_kernel.inc"
#include "display_kernel.inc"
#include "array_operations.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace acspl {

enum class Op {
    literal, variable, element, inc_variable, inc_element, time, call, routine_call,
    neg, bit_not, logical_not, add, sub, mul, div, mod, shl, shr,
    eq, ne, lt, le, gt, ge, bit_and, bit_or, bit_xor, bit_select, string_compare, array_call, fast_call
};
struct Function {
    const char* name;
    std::size_t arity;
    double (*evaluate)(const double* args);
    const char* cpp;
    const char* external_symbol = nullptr;
    bool integer_result = false;
    bool axis_variable = false;
    const Function* writer = nullptr;
    bool system = false;
};
const Function* HRAPL_FindFunction(std::string_view name);
struct StringComparison;
struct RoutineCall;
struct ArrayCall {
    array_ops::Operation operation = array_ops::Operation::size;
    std::size_t source = 0;
    std::size_t destination = 0;
    std::size_t argc = 0;
};
struct Operand {
    Op op;
    double number = 0;
    std::size_t slot = 0;
    const Function* function = nullptr;
    bool integer_literal = true;
    std::shared_ptr<const StringComparison> strings{};
    ArrayCall array{};
    std::shared_ptr<const std::vector<std::size_t>> fast_references{};
    std::shared_ptr<RoutineCall> routine{};
};
struct StringPart {
    std::string literal;
    std::optional<std::size_t> slot;
    std::vector<std::vector<Operand>> indices;
};
using StringExpression = std::vector<StringPart>;
struct StringComparison {
    StringExpression left;
    StringExpression right;
    bool equal;
};
inline constexpr std::size_t max_string_capacity = 254;
struct StringValue {
    std::array<unsigned char, max_string_capacity> bytes{};
    std::size_t size = 0;
};
struct AxisCommand {
    const char* name;
    ACSPLAxisHandler handler;
    const char* external_symbol;
};
constexpr std::uint32_t HRAPL_AxisSwitch(char option) {
    return option == '2' ? ACSPLAxisSwitchBptp2 : std::uint32_t{1} << (option - 'A');
}
enum class Kind {
    assign, invoke, branch, jump, call, ret, wait, delay, axis, interrupt, stop, nop,
    loop_enter, loop_next, switch_branch, skip_if_false, skip, repeat_block, autoroutine_header, buffer_control, matrix,
    connect, master, fast_header, mpoint, projection, display, enter, leave, missing_return
};
using MatrixOperation = acspl_matrix::Operation;
struct MatrixInstruction {
    MatrixOperation operation = MatrixOperation::copy;
    std::optional<std::size_t> left{};
    std::optional<std::size_t> right{};
};
struct DisplayPart {
    std::variant<std::string, std::vector<Operand>, StringExpression> value;
    acspl_display::Format format{};
};
struct DisplayInstruction {
    std::vector<DisplayPart> parts;
    bool newline = true;
};
enum class BufferAction { start, pause, resume, stop, stop_all, enable_on, disable_on };
struct BufferInstruction {
    BufferAction action = BufferAction::stop;
    std::size_t line = 1;
    std::string label;
    bool simulation = false;
};
enum class BufferFlow { proceed, suspend, halt };
struct BufferScheduler {
    void* context = nullptr;
    unsigned source = 0;
    BufferFlow (*handle)(void*, unsigned, const BufferInstruction&, std::optional<unsigned>) = nullptr;
};
inline constexpr std::size_t max_call_depth = 32;
struct Command {
    Kind kind;
    std::size_t arg = 0;
    std::vector<Operand> expr{};
    std::size_t source_line = 0;
    std::string label{};
    std::vector<std::vector<Operand>> indices{};
    std::vector<Operand> timeout{};
    std::size_t loop_slot = 0;
    bool local_target = false;
    std::vector<std::pair<std::int32_t, std::size_t>> cases{};
    BufferInstruction buffer_instruction{};
    std::vector<Operand> bit_index{};
    const AxisCommand* axis_command = nullptr;
    std::vector<std::vector<Operand>> axis_values{};
    std::size_t axis_count = 0;
    std::uint32_t axis_switches = 0;
    StringExpression string_expr{};
    MatrixInstruction matrix{};
    std::string motion_formula{};
    DisplayInstruction display{};
    std::shared_ptr<const RoutineCall> routine{};
};
struct Line {
    std::size_t number;
    std::string source;
    std::vector<Command> commands{};
    bool function_body = false;
};
struct Variable {
    std::string name;
    bool integer;
    std::vector<std::size_t> dimensions{};
    std::size_t base = 0;
    bool global = false;
    std::size_t string_capacity = 0;
    bool matrix = false;
    // 函数内部槽位和 D-Buffer 私有字段仍可按槽号访问，不参与普通 Buffer 的名称查找。
    bool hidden_from_buffer = false;
    std::optional<std::size_t> fast_reference{};
    bool persistent = false;
    bool routine_reference = false;
};
inline std::size_t HRAPL_MotionArrayRows(const Variable& array) {
    return array.dimensions.size() == 1 ? 1 : array.dimensions[0];
}
inline bool HRAPL_MPointRowsForAxes(std::size_t rows, std::size_t axes) {
    return rows == axes || rows == axes + 1 || rows == 2 * axes || rows == 2 * axes + 1;
}
struct Constant {
    double value;
    bool integer;
    bool global = false;
};
struct Autoroutine {
    std::size_t header;
    std::vector<Operand> condition;
};
enum class FastType { integer, real, nothing };
struct FastParameter {
    bool integer;
    bool reference;

    bool operator==(const FastParameter& other) const {
        return integer == other.integer && reference == other.reference;
    }
};
struct FastFunction {
    std::string name;
    FastType result;
    std::vector<FastParameter> parameters;
    std::size_t value_parameters;
    std::vector<std::size_t> cells;
    Line body{};
    std::size_t declaration_line;
    bool defined = false;
};
struct Parameter {
    std::string type;
    bool reference;
    bool operator==(const Parameter& other) const { return type == other.type && reference == other.reference; }
};
struct Routine {
    std::string name;
    FastType result;
    std::vector<Parameter> parameters;
    std::size_t declaration;
    std::size_t entry = 0;
    std::vector<std::size_t> values, references;
};
struct RoutineCall {
    std::vector<std::vector<Operand>> values;
    std::vector<std::size_t> references;
    std::size_t destination = 0;
};
struct Program {
    std::vector<Variable> variables;
    std::vector<Line> lines;
    std::map<std::string, Constant> constants;
    std::map<std::string, std::size_t> struct_instances;
    std::map<std::string, std::string> instance_types, local_types;
    std::map<std::string, Program> structures;
    std::vector<Routine> routines;
    std::optional<std::size_t> active_routine;
    std::size_t entry = 0;
    std::size_t declaration_end = 0;
    std::vector<std::pair<std::size_t, double>> initial_values;
    std::size_t storage = 0;
    std::size_t loop_count = 0;
    std::size_t matrix_workspace = 0;
    std::size_t display_workspace = 0;
    std::vector<Autoroutine> autoroutines;
    std::map<std::string, std::size_t> labels;
    std::vector<FastFunction> fast_functions;
    std::size_t fast_reference_cells = 0;
    std::optional<std::size_t> active_fast_function;
    std::map<std::string, std::size_t, std::less<>> fast_scope;
    std::size_t HRAPL_Slot(std::string_view name) const;
    const Variable* HRAPL_FindVariable(std::string_view name) const;
};

std::string HRAPL_Uppercase(std::string_view text);
Program HRAPL_Compile(std::string_view source, std::size_t token_limit = 128,
                      std::string_view declarations = {}, std::string_view terminal = {});
void HRAPL_EmitNative(const Program& program, const std::filesystem::path& output);
double HRAPL_ParseNumber(std::string_view text);
double HRAPL_ConvertValue(double value, bool integer);
double HRAPL_EvaluateConstantExpression(const std::vector<Operand>& expr);
std::size_t HRAPL_ArrayCopyCapacity(const Program& program);
std::string HRAPL_ReadFile(const std::filesystem::path& path);
std::uint64_t HRAPL_MonotonicNs();

enum class Status { running, waiting, done, fault };

class Machine {
public:
    using Clock = std::uint64_t (*)();
    explicit Machine(const Program& program, Clock clock = nullptr,
                     std::optional<std::uint64_t> epoch = std::nullopt);
    void HRAPL_Restart() noexcept;
    Status HRAPL_Step();
    bool HRAPL_PrepareTick(bool run_main, bool scan_autoroutines = true,
                           std::optional<std::uint64_t> project_time = std::nullopt);
    Status HRAPL_StepPrepared(const BufferScheduler& scheduler = {});
    void HRAPL_Halt() noexcept;
    bool HRAPL_AutoroutineActive() const noexcept { return interrupted_.has_value(); }
    std::uint64_t HRAPL_RemainingDelayNs() const;
    bool HRAPL_TimedWaiting() const { return wait_duration_ns_ != 0; }
    void HRAPL_Set(std::string_view name, double value);
    double HRAPL_Get(std::string_view name) const;
    std::string HRAPL_GetString(const Variable& variable) const;
    std::shared_ptr<std::vector<double>>& HRAPL_GlobalStorage(const Variable& variable);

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
    void* project = nullptr;
    unsigned (*read_state)(void*, unsigned) = nullptr;

private:
    friend double HRAPL_EvaluateConstantExpression(const std::vector<Operand>& expr);
    Status HRAPL_Advance(std::size_t next, std::size_t next_command = 0);
    Status HRAPL_Fail(std::string_view message);
    bool HRAPL_Delay(const std::vector<Operand>& expr, std::string_view instruction);
    BufferFlow HRAPL_ControlBuffer(const Command& command, const BufferScheduler& scheduler);
    double HRAPL_Evaluate(const std::vector<Operand>& expr);
    double HRAPL_EvaluateFast(const FastFunction& function, const double* arguments,
                         const std::vector<std::size_t>* references);
    array_ops::Array HRAPL_ArrayView(const Variable& variable);
    bool HRAPL_EvaluateMatrix(const Command& instruction);
    bool HRAPL_EvaluateDisplay(const DisplayInstruction& instruction);
    const double* HRAPL_VariableStorage(const Variable& variable) const;
    double* HRAPL_VariableStorage(const Variable& variable);
    std::vector<std::shared_ptr<std::vector<double>>> globals_;
    StringValue HRAPL_EvaluateString(const StringExpression& expr);
    std::vector<double> stack_;
    std::vector<double*> fast_references_;
    std::size_t fast_fault_line_ = 0;
    std::vector<double> axis_values_;
    std::vector<double> array_scratch_;
    std::vector<double> matrix_workspace_;
    std::vector<char> display_workspace_;
    struct ReturnPoint {
        std::size_t pc, command;
        std::optional<std::size_t> routine{};
        std::size_t destination = 0;
    };
    std::array<ReturnPoint, max_call_depth> return_stack_{};
    std::size_t call_depth_ = 0;
    std::vector<std::uint64_t> loop_remaining_;
    std::vector<bool> autoroutine_levels_;
    bool autoroutines_enabled_ = true;
    struct InterruptedProgram {
        ReturnPoint position;
        Status status;
        std::size_t call_depth;
        std::uint64_t wait_start_ns;
        std::uint64_t wait_duration_ns;
    };
    std::optional<InterruptedProgram> interrupted_;
    Clock clock_;
    std::optional<std::uint64_t> project_time_;
    std::uint64_t HRAPL_Now() const { return project_time_ ? *project_time_ : clock_(); }
    std::uint64_t epoch_ns_ = 0;
    bool time_sampled_ = false;
    double time_ms_ = 0;
    std::uint64_t wait_start_ns_ = 0;
    std::uint64_t wait_duration_ns_ = 0;
};

} // namespace acspl
