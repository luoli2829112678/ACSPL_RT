#include "engine.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <limits>
#include <map>
#include <locale>
#include <optional>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace acspl {
namespace {
constexpr std::string_view keywords[] = {
    "INT", "REAL", "IF", "ELSEIF", "ELSE", "END", "WHILE", "TILL", "WAIT", "PTP", "ENABLE", "STOP", "BLOCK",
    "CALL", "GOTO", "RET", "TIME", "INTERRUPT", "STRUCT", "LOCAL", "MATRIX", "STRING", "CONST", "AXISDEF",
    "LOOP", "SWITCH", "CASE", "DEFAULT", "ON", "GLOBAL", "STATIC",
    "ENABLEON", "DISABLEON", "START", "PAUSE", "RESUME", "STOPALL", "CONNECT", "MASTER", "FASTCALL", "VOID", "REF",
    "MPOINT", "PROJECTION", "DISP"
};
constexpr AxisCommand axis_commands[] = {
#define ACSPL_AXIS_COMMAND(keyword, entry) {#keyword, entry, #entry},
#include "axis_commands.def"
#undef ACSPL_AXIS_COMMAND
};
const AxisCommand* HRAPL_FindAxisCommand(std::string_view name) {
    for (const auto& command : axis_commands)
        if (name == command.name) return &command;
    return nullptr;
}
std::optional<MatrixOperation> HRAPL_FindMatrixOperation(std::string_view name) {
    constexpr std::pair<std::string_view, MatrixOperation> operations[] = {
        {"MATRIXADD", MatrixOperation::add}, {"MATRIXSUB", MatrixOperation::subtract},
        {"MATRIXMUL", MatrixOperation::multiply}, {"MATRIXMULSC", MatrixOperation::scale},
        {"MATRIXMULEW", MatrixOperation::elementwise}, {"MATRIXDIV", MatrixOperation::divide},
        {"MATRIXIDENT", MatrixOperation::identity}, {"MATRIXTRANS", MatrixOperation::transpose},
        {"MATRIXINV", MatrixOperation::inverse}
    };
    for (const auto& entry : operations)
        if (name == entry.first) return entry.second;
    return {};
}
constexpr const char* identifier = "[A-Z_][A-Z_0-9]*";
constexpr std::size_t max_slots = 1048576;
constexpr const char* number = R"((?:[0-9]+(?:\.[0-9]+|\.(?![#A-Z_])|\.(?=E[+-]?[0-9]+))?|\.(?!0[XB])[0-9]+)(?:E[+-]?[0-9]+)?)";
const std::regex token_pattern(
    std::string(R"re('[^\r\n]'|"[^"\r\n]*"|0X[0-9A-F]+|0B[01]+|)re") + number + "|" +
    identifier + R"((?:\.[A-Z_][A-Z_0-9]*)*|#[A-Z_][A-Z_0-9]*|<=|>=|<>|<<|>>|\+\+|\.\*|[+*/%&|~^().=<>,;:{}-])");
const std::regex identifier_pattern(identifier);

struct Operator {
    std::string_view token;
    Op op;
    int precedence;
};
constexpr Operator operators[] = {
    {"&", Op::bit_and, 1}, {"|", Op::bit_or, 1}, {"~", Op::bit_xor, 1},
    {"=", Op::eq, 2}, {"<>", Op::ne, 2}, {"<", Op::lt, 2}, {"<=", Op::le, 2},
    {">", Op::gt, 2}, {">=", Op::ge, 2}, {"<<", Op::shl, 3}, {">>", Op::shr, 3},
    {"+", Op::add, 4}, {"-", Op::sub, 4}, {"*", Op::mul, 5}, {"/", Op::div, 5}, {"%", Op::mod, 5}
};
[[noreturn]] void HRAPL_Invalid(const std::string& error) {
    throw std::runtime_error(error);
}

class Tokens {
public:
    Tokens(std::string_view line, std::size_t limit) : line_(line) {
        const auto code = HRAPL_Uppercase(line);
        auto cursor = code.cbegin();
        while (cursor != code.cend()) {
            if (*cursor == '!') break;
            if (std::string_view(" \t\r\f\v").find(*cursor) != std::string_view::npos) {
                ++cursor;
                continue;
            }
            std::match_results<std::string::const_iterator> match;
            if (!std::regex_search(cursor, code.cend(), match, token_pattern,
                                   std::regex_constants::match_continuous))
                HRAPL_Invalid("unexpected character at column " + std::to_string(cursor - code.cbegin() + 1));
            const auto start = static_cast<std::size_t>(cursor - code.cbegin());
            const auto length = static_cast<std::size_t>(match.length());
            auto value = *cursor == '\'' || *cursor == '"'
                ? std::string(line.substr(start, length)) : match.str();
            values_.push_back({std::move(value), start, start + length});
            if (values_.size() > limit) HRAPL_Invalid("line exceeds configured token budget");
            cursor = match[0].second;
        }
    }

    std::string_view HRAPL_Peek(std::size_t offset = 0) const {
        return pos_ + offset < values_.size() ? std::string_view(values_[pos_ + offset].value) : std::string_view{};
    }

    std::string_view HRAPL_Take() {
        if (HRAPL_Peek().empty()) HRAPL_Invalid("unexpected end of line");
        return values_[pos_++].value;
    }

    bool HRAPL_Accept(std::string_view token) {
        if (HRAPL_Peek() != token) return false;
        ++pos_;
        return true;
    }

    void HRAPL_Require(std::string_view token) {
        if (!HRAPL_Accept(token)) HRAPL_Invalid("expected '" + std::string(token) + "'");
    }

    bool HRAPL_AtEnd() const { return HRAPL_Peek().empty(); }
    std::size_t HRAPL_Size() const { return values_.size(); }
    std::size_t HRAPL_Position() const { return pos_; }
    void HRAPL_Rewind(std::size_t position) { pos_ = position; }
    std::string_view HRAPL_SourceSince(std::size_t first) const {
        if (first == pos_) return {};
        const auto start = values_[first].start;
        return line_.substr(start, values_[pos_ - 1].end - start);
    }

private:
    struct Token {
        std::string value;
        std::size_t start;
        std::size_t end;
    };
    std::string_view line_;
    std::vector<Token> values_;
    std::size_t pos_ = 0;
};

void HRAPL_Expression(Tokens& tokens, const Program& program, std::vector<Operand>& out,
                int minimum = 1, unsigned depth = 0);
bool HRAPL_IntegerExpression(const Program& program, const std::vector<Operand>& expr);

std::optional<array_ops::Operation> HRAPL_ArrayFunction(std::string_view name) {
    using O = array_ops::Operation;
    constexpr std::pair<std::string_view, O> functions[] = {
        {"AVG", O::average}, {"COPY", O::copy}, {"DSHIFT", O::shift}, {"FILL", O::fill},
        {"MAX", O::maximum}, {"MAXI", O::maximum_index}, {"MIN", O::minimum},
        {"MINI", O::minimum_index}, {"SIZEOF", O::size}
    };
    for (const auto& [keyword, operation] : functions)
        if (keyword == name) return operation;
    return std::nullopt;
}

void HRAPL_ArrayCall(std::string_view name, array_ops::Operation operation, Tokens& tokens,
                const Program& program, std::vector<Operand>& out, unsigned depth, bool statement_call) {
    using O = array_ops::Operation;
    const auto HRAPL_ParseArray = [&] {
        const auto slot = program.HRAPL_Slot(tokens.HRAPL_Take());
        const auto& array = program.variables[slot];
        if (array.string_capacity || array.dimensions.empty() || array.dimensions.size() > 2)
            HRAPL_Invalid(std::string(name) + " requires a one- or two-dimensional numeric array");
        return slot;
    };
    Operand operand{Op::array_call};
    auto& call = operand.array;
    call.operation = operation;
    if ((operation == O::copy || operation == O::fill) && !statement_call)
        HRAPL_Invalid(std::string(name) + " must be used as a statement");
    if (operation == O::fill) {
        HRAPL_Expression(tokens, program, out, 1, depth + 1);
        call.argc = 1;
        tokens.HRAPL_Require(",");
    }
    call.source = HRAPL_ParseArray();
    if (operation == O::copy) {
        tokens.HRAPL_Require(",");
        call.destination = HRAPL_ParseArray();
    }
    const auto index_start = call.argc;
    while (tokens.HRAPL_Accept(",")) {
        HRAPL_Expression(tokens, program, out, 1, depth + 1);
        ++call.argc;
    }
    tokens.HRAPL_Require(")");
    const auto& input = program.variables[call.source];
    const auto rank = input.dimensions.size();
    const auto index_count = call.argc - index_start;
    if (operation == O::shift && (rank != 1 || input.integer || input.dimensions[0] > 10000))
        HRAPL_Invalid("DSHIFT requires a one-dimensional REAL array of at most 10000 elements");
    bool valid;
    switch (operation) {
    case O::average: valid = index_count == 0; break;
    case O::size: valid = index_count <= 1; break;
    case O::shift: valid = index_count == 2; break;
    case O::copy:
        valid = !index_count || (rank == program.variables[call.destination].dimensions.size()
            && index_count == 4 * rank);
        break;
    default: valid = index_count == 0 || index_count == 2 || (rank == 2 && index_count == 4); break;
    }
    if (!valid) HRAPL_Invalid("invalid argument count for " + std::string(name));
    out.push_back(std::move(operand));
}

std::optional<std::size_t> HRAPL_FindFastFunction(const Program& program, std::string_view name) {
    for (std::size_t i = 0; i < program.fast_functions.size(); ++i) {
        if (program.fast_functions[i].name == name) return i;
    }
    return {};
}

std::optional<std::size_t> HRAPL_RoutineIndex(const Program& program, std::string_view name) {
    for (std::size_t i = 0; i < program.routines.size(); ++i)
        if (program.routines[i].name == name) return i;
    return {};
}

bool HRAPL_RoutineCall(std::string_view name, Tokens& tokens, const Program& program,
                       std::vector<Operand>& out, unsigned depth, bool statement);

void HRAPL_FunctionCall(std::string_view name, Tokens& tokens, const Program& program,
                   std::vector<Operand>& out, unsigned depth, bool statement_call = false) {
    if (HRAPL_RoutineCall(name, tokens, program, out, depth, statement_call)) return;
    if (const auto operation = HRAPL_ArrayFunction(name)) {
        if (program.active_fast_function) HRAPL_Invalid("array function calls are unsupported inside FASTCALL");
        HRAPL_ArrayCall(name, *operation, tokens, program, out, depth, statement_call);
        return;
    }
    const auto fast = HRAPL_FindFastFunction(program, name);
    if (fast && program.active_fast_function) HRAPL_Invalid("FASTCALL cannot call a user-defined function");
    const auto* script = fast ? &program.fast_functions[*fast] : nullptr;
    if (script && !statement_call && script->result == FastType::nothing)
        HRAPL_Invalid("VOID function cannot be used in an expression: " + std::string(name));
    const auto* function = HRAPL_FindFunction(name);
    if (!fast && !function) HRAPL_Invalid("unknown function: " + std::string(name));
    const auto expected = script ? script->parameters.size() : function->arity;
    std::size_t arity = 0;
    std::vector<std::size_t> references;
    if (!tokens.HRAPL_Accept(")")) {
        do {
            if (script && arity < expected && script->parameters[arity].reference) {
                const auto* variable = program.HRAPL_FindVariable(tokens.HRAPL_Take());
                if (!variable || !variable->dimensions.empty() || variable->string_capacity
                    || variable->integer != script->parameters[arity].integer
                    || (tokens.HRAPL_Peek() != "," && tokens.HRAPL_Peek() != ")"))
                    HRAPL_Invalid("FASTCALL REF requires a named scalar argument of the declared type");
                references.push_back(static_cast<std::size_t>(variable - program.variables.data()));
            } else {
                HRAPL_Expression(tokens, program, out, 1, depth + 1);
            }
            ++arity;
        } while (tokens.HRAPL_Accept(","));
        tokens.HRAPL_Require(")");
    }
    if (arity != expected) HRAPL_Invalid(std::string(name) + " expects " + std::to_string(expected) + " arguments");
    if (fast) {
        Operand call{Op::fast_call, 0, *fast};
        if (!references.empty())
            call.fast_references = std::make_shared<const std::vector<std::size_t>>(std::move(references));
        out.push_back(std::move(call));
    } else {
        out.push_back({Op::call, 0, 0, function});
    }
}

std::pair<std::string_view, std::string_view> HRAPL_SplitAxisSuffix(std::string_view atom) {
    const auto last = atom.find_last_not_of("0123456789");
    if (last == std::string_view::npos) return {atom, {}};
    return {atom.substr(0, last + 1), atom.substr(last + 1)};
}

double HRAPL_AxisSuffixIndex(std::string_view suffix) {
    std::uint32_t axis = 0;
    const auto end = suffix.data() + suffix.size();
    const auto parsed = std::from_chars(suffix.data(), end, axis);
    if (parsed.ec != std::errc{} || parsed.ptr != end || axis > ACSPLAxisMaxIndex)
        HRAPL_Invalid("expected axis 0..63");
    return axis;
}

bool HRAPL_CompactAxisRead(std::string_view atom, std::vector<Operand>& out) {
    const auto [name, suffix] = HRAPL_SplitAxisSuffix(atom);
    if (suffix.empty()) return false;
    const auto* function = HRAPL_FindFunction(name);
    if (!function || !function->axis_variable) return false;
    out.push_back({Op::literal, HRAPL_AxisSuffixIndex(suffix)});
    out.push_back({Op::call, 0, 0, function});
    return true;
}

std::optional<Constant> HRAPL_NamedConstant(const Program& program, std::string_view name) {
    if (!program.fast_scope.empty() && program.fast_scope.count(name)) return {};
    const auto constant = program.constants.find(std::string(name));
    if (constant != program.constants.end()) return constant->second;
    if (name.empty() || name.front() != '#') return {};
    // Bit designators from the AST, MST, PST and FAULT tables in the ACSPL+ reference.
    constexpr std::pair<std::string_view, int> flags[] = {
        {"#LEAD", 0}, {"#DC", 3}, {"#PEGREADY", 4}, {"#MOVE", 5}, {"#ACC", 6},
        {"#BUILDUP", 7}, {"#VELLOCK", 8}, {"#POSLOCK", 9}, {"#TRIGGER", 11},
        {"#NEWSEGM", 16}, {"#STARV", 17}, {"#ENCWARN", 18}, {"#ENC2WARN", 19}, {"#INRANGE", 20},
        {"#LCTICKLE", 21}, {"#LCMODUL", 22}, {"#FOLLOWED", 23}, {"#HOLD", 24},
        {"#INHOMING", 25}, {"#DECOMPON", 26}, {"#INSHAPE", 27}, {"#ENCPROC", 29},
        {"#ENABLED", 0}, {"#OPEN", 1}, {"#INPOS", 4}, {"#INTARGA", 25}, {"#INTARGB", 26},
        {"#INTARGC", 27}, {"#COMPILED", 0}, {"#RUN", 1}, {"#SUSPEND", 2}, {"#DEBUG", 5}, {"#AUTO", 7},
        {"#RL", 0}, {"#LL", 1}, {"#NT", 2}, {"#HOT", 4}, {"#SRL", 5}, {"#SLL", 6},
        {"#ENCNC", 7}, {"#ENC2NC", 8}, {"#DRIVE", 9}, {"#ENC", 10}, {"#ENC2", 11},
        {"#PE", 12}, {"#CPE", 13}, {"#VL", 14}, {"#AL", 15}, {"#CL", 16}, {"#SP", 17},
        {"#STO", 18}, {"#HSSINC", 20},
        {"#DUMMY", 0}, {"#OPEN", 1}, {"#MICRO", 2}, {"#HOME", 3},
        {"#STEPPER", 4}, {"#ENCLOOP", 5}, {"#STEPENC", 6}, {"#NANO", 7},
        {"#BRUSHL", 8}, {"#BRUSHOK", 9}, {"#PHASE2", 10}, {"#DBRAKE", 11},
        {"#INVENC", 12}, {"#INVDOUT", 13}, {"#NOTCH", 14}, {"#NOFILT", 15},
        {"#BI_QUAD", 16}, {"#DEFCON", 17}, {"#FASTSC", 18}, {"#ENMOD", 19},
        {"#DUALLOOP", 20}, {"#LINEAR", 21}, {"#ABSCOMM", 22}, {"#BRAKE", 23},
        {"#HSSI", 24}, {"#GANTRY", 25}, {"#BI_QUAD1", 26}, {"#HALL", 27},
        {"#INVHALL", 28}, {"#MODULO", 29}, {"#USER1", 30}, {"#USER2", 31},
    };
    for (const auto& flag : flags)
        if (flag.first == name) return Constant{static_cast<double>(flag.second), true};
    return {};
}

void HRAPL_Subscripts(Tokens& tokens, const Program& program, std::size_t count,
                std::vector<std::vector<Operand>>& indices, unsigned depth) {
    for (std::size_t i = 0; i < count; ++i) {
        tokens.HRAPL_Require("(");
        HRAPL_Expression(tokens, program, indices.emplace_back(), 1, depth + 1);
        tokens.HRAPL_Require(")");
    }
}

struct Reference {
    const Variable* variable = nullptr;
    std::vector<std::vector<Operand>> indices;
    std::optional<Constant> bit;
};

Reference HRAPL_VariableReference(Tokens& tokens, const Program& program, std::string_view atom, unsigned depth) {
    Reference result;
    std::string name;
    auto path = atom;
    for (;;) {
        const auto dot = path.find('.');
        name += path.substr(0, dot);
        const auto instance = program.struct_instances.find(name);
        if (instance == program.struct_instances.end() || program.fast_scope.count(name)
            || program.local_types.count(name)) {
            if (dot != std::string_view::npos) name += path.substr(dot);
            break;
        }
        if (dot == std::string_view::npos) {
            HRAPL_Subscripts(tokens, program, instance->second, result.indices, depth);
            tokens.HRAPL_Require(".");
            path = tokens.HRAPL_Take();
        } else {
            if (instance->second) HRAPL_Invalid("STRUCT array requires a subscript: " + name);
            path.remove_prefix(dot + 1);
        }
        name += ".";
    }
    result.variable = program.HRAPL_FindVariable(name);
    if (!result.variable) {
        const auto dot = name.rfind('.');
        if (dot != std::string::npos) {
            result.bit = HRAPL_NamedConstant(program, std::string_view(name).substr(dot + 1));
            if (result.bit) result.variable = program.HRAPL_FindVariable(std::string_view(name).substr(0, dot));
        }
    }
    if (result.variable) {
        if (result.indices.size() > result.variable->dimensions.size()) HRAPL_Invalid("too many STRUCT indices");
        HRAPL_Subscripts(tokens, program, result.variable->dimensions.size() - result.indices.size(), result.indices, depth);
        if (tokens.HRAPL_Peek() == "(") HRAPL_Invalid("too many subscripts for " + result.variable->name);
    } else if (name != atom) {
        HRAPL_Invalid("unknown STRUCT member: " + name);
    }
    return result;
}

Operand HRAPL_NumericLiteral(std::string_view token) {
    const auto prefix = token.substr(0, 2);
    const bool integer = token.front() == '\'' || prefix == "0X" || prefix == "0B"
                      || token.find_first_of(".E") == std::string_view::npos;
    return {Op::literal, HRAPL_ParseNumber(token), 0, nullptr, integer};
}

std::string_view HRAPL_StringConstant(std::string_view token) {
    if (token.size() < 2 || token.front() != '"' || token.back() != '"')
        HRAPL_Invalid("expected STRING literal");
    const auto text = token.substr(1, token.size() - 2);
    if (text.size() > max_string_capacity || text.find('\0') != std::string_view::npos)
        HRAPL_Invalid("STRING literal must contain at most 254 bytes and no null bytes");
    return text;
}

StringExpression HRAPL_StringExpression(Tokens& tokens, const Program& program, std::string_view atom,
                                   unsigned depth, Reference ref = {}) {
    if (depth >= 128) HRAPL_Invalid("expression nesting exceeds 128");
    StringExpression result;
    for (;;) {
        if (atom == "(") {
            const auto first = tokens.HRAPL_Take();
            auto nested = HRAPL_StringExpression(tokens, program, first, depth + 1);
            for (auto& part : nested) result.push_back(std::move(part));
            tokens.HRAPL_Require(")");
        } else if (atom.front() == '"') {
            result.push_back({std::string(HRAPL_StringConstant(atom)), {}, {}});
        } else {
            if (!ref.variable) ref = HRAPL_VariableReference(tokens, program, atom, depth);
            if (!ref.variable || !ref.variable->string_capacity || ref.bit)
                HRAPL_Invalid("expected STRING expression");
            const auto slot = static_cast<std::size_t>(ref.variable - program.variables.data());
            result.push_back({{}, slot, std::move(ref.indices)});
        }
        if (!tokens.HRAPL_Accept("+")) return result;
        atom = tokens.HRAPL_Take();
        ref = {};
    }
}

void HRAPL_StringComparison(Tokens& tokens, const Program& program, std::string_view atom,
                       std::vector<Operand>& out, unsigned depth, Reference ref = {}) {
    auto left = HRAPL_StringExpression(tokens, program, atom, depth, std::move(ref));
    const auto comparison = tokens.HRAPL_Take();
    if (comparison != "=" && comparison != "<>")
        HRAPL_Invalid("STRING comparisons require = or <>");
    const auto first = tokens.HRAPL_Take();
    auto right = HRAPL_StringExpression(tokens, program, first, depth);
    auto strings = std::make_shared<StringComparison>(StringComparison{
        std::move(left), std::move(right), comparison == "="});
    out.push_back({Op::string_compare, 0, 0, nullptr, true, std::move(strings)});
}

void HRAPL_BitSpecifier(Tokens& tokens, const Program& program, std::vector<Operand>& out, unsigned depth) {
    const auto suffix = tokens.HRAPL_Peek();
    if (suffix.empty() || suffix.front() != '.') return;
    tokens.HRAPL_Take();
    if (suffix == "." && tokens.HRAPL_Accept("(")) {
        HRAPL_Expression(tokens, program, out, 1, depth + 1);
        tokens.HRAPL_Require(")");
        return;
    }
    const auto bit = suffix == "." ? tokens.HRAPL_Take() : suffix.substr(1);
    if (const auto constant = HRAPL_NamedConstant(program, bit))
        out.push_back({Op::literal, constant->value, 0, nullptr, constant->integer});
    else
        out.push_back(HRAPL_NumericLiteral(bit));
}

void HRAPL_EmitReference(const Program& program, const Reference& reference, bool increment,
                    std::vector<Operand>& out) {
    const auto& variable = *reference.variable;
    if (increment && !variable.integer) HRAPL_Invalid("++ requires an INT variable");
    for (const auto& index : reference.indices) out.insert(out.end(), index.begin(), index.end());
    const auto slot = static_cast<std::size_t>(&variable - program.variables.data());
    const auto load = variable.dimensions.empty() ? Op::variable : Op::element;
    const auto add_one = variable.dimensions.empty() ? Op::inc_variable : Op::inc_element;
    out.push_back({increment ? add_one : load, 0, slot});
}

std::optional<double> HRAPL_DimensionProperty(const Program& program, std::string_view name) {
    if (name.size() < 6) return std::nullopt;
    const auto suffix = name.substr(name.size() - 5);
    if (suffix != ".DIM1" && suffix != ".DIM2") return std::nullopt;
    const auto* variable = program.HRAPL_FindVariable(name.substr(0, name.size() - 5));
    if (!variable) return std::nullopt;
    const auto dimension = suffix == ".DIM1" ? std::size_t{0} : std::size_t{1};
    if (variable->dimensions.size() > dimension)
        return static_cast<double>(variable->dimensions[dimension]);
    return dimension == 0 ? 1.0 : 0.0;
}

void HRAPL_Expression(Tokens& tokens, const Program& program, std::vector<Operand>& out,
                int minimum, unsigned depth) {
    if (depth >= 128) HRAPL_Invalid("expression nesting exceeds 128");
    const auto atom = tokens.HRAPL_Take();
    Reference reference;
    if (atom == "(") {
        HRAPL_Expression(tokens, program, out, 1, depth + 1);
        tokens.HRAPL_Require(")");
    } else if (atom == "-" || atom == "+" || atom == "~" || atom == "^") {
        HRAPL_Expression(tokens, program, out, 6, depth + 1);
        if (atom == "-") out.push_back({Op::neg});
        if (atom == "~") out.push_back({Op::bit_not});
        if (atom == "^") out.push_back({Op::logical_not});
    } else if ((atom.front() >= '0' && atom.front() <= '9') || atom.front() == '.' || atom.front() == '\'') {
        out.push_back(HRAPL_NumericLiteral(atom));
    } else if (atom.front() == '"') {
        if (minimum > 2) HRAPL_Invalid("STRING comparison requires parentheses");
        HRAPL_StringComparison(tokens, program, atom, out, depth);
    } else if (atom == "TIME") {
        out.push_back({Op::time});
    } else if (atom == "CTIME") {
        out.push_back({Op::call, 0, 0, HRAPL_FindFunction(atom)});
    } else if (const auto constant = HRAPL_NamedConstant(program, atom)) {
        out.push_back({Op::literal, constant->value, 0, nullptr, constant->integer});
    } else if (const auto dimension = HRAPL_DimensionProperty(program, atom)) {
        out.push_back({Op::literal, *dimension});
    } else if ((reference = HRAPL_VariableReference(tokens, program, atom, depth)).variable) {
        if (reference.variable->string_capacity) {
            if (minimum > 2) HRAPL_Invalid("STRING comparison requires parentheses");
            HRAPL_StringComparison(tokens, program, atom, out, depth, std::move(reference));
        } else {
            const bool increment = !reference.bit && tokens.HRAPL_Peek().substr(0, 1) != "." && tokens.HRAPL_Accept("++");
            HRAPL_EmitReference(program, reference, increment, out);
            if (reference.bit) {
                out.push_back({Op::literal, reference.bit->value, 0, nullptr, reference.bit->integer});
                out.push_back({Op::bit_select});
            }
        }
    } else if (!HRAPL_CompactAxisRead(atom, out)) {
        if (tokens.HRAPL_Accept("(")) HRAPL_FunctionCall(atom, tokens, program, out, depth);
        else out.push_back({Op::variable, 0, program.HRAPL_Slot(atom)});
    }

    while (tokens.HRAPL_Peek().substr(0, 1) == ".") {
        HRAPL_BitSpecifier(tokens, program, out, depth);
        out.push_back({Op::bit_select});
    }
    for (;;) {
        const Operator* op = nullptr;
        for (const auto& candidate : operators) {
            if (candidate.token == tokens.HRAPL_Peek()) op = &candidate;
        }
        if (!op || op->precedence < minimum) return;
        tokens.HRAPL_Take();
        HRAPL_Expression(tokens, program, out, op->precedence + 1, depth + 1);
        out.push_back({op->op});
    }
}

struct Block {
    std::string_view kind;
    std::size_t pc;
    std::vector<std::size_t> exits{};
    bool case_open = false;
    bool has_default = false;
};

void HRAPL_AddVariable(Program& program, Variable variable, std::size_t count) {
    if (!variable.hidden_from_buffer && program.HRAPL_FindVariable(variable.name))
        HRAPL_Invalid("duplicate variable: " + variable.name);
    if (!variable.hidden_from_buffer && variable.name.find('.') == std::string::npos) {
        const auto prefix = variable.name + ".";
        for (const auto& existing : program.variables) {
            if (!existing.hidden_from_buffer && existing.name.compare(0, prefix.size(), prefix) == 0)
                HRAPL_Invalid("variable conflicts with STRUCT instance: " + variable.name);
        }
    }
    if (count > max_slots - program.storage) HRAPL_Invalid("buffer variable storage exceeds 1048576 cells");
    variable.base = program.storage;
    program.storage += count;
    program.variables.push_back(std::move(variable));
}

bool HRAPL_DeclarationType(std::string_view token) {
    return token == "INT" || token == "REAL" || token == "MATRIX" || token == "STRING"
        || token == "LOCAL" || token == "GLOBAL";
}

void HRAPL_CheckIdentifierName(const std::string& name) {
    if (const auto* fn = HRAPL_FindFunction(name); fn && fn->system)
        HRAPL_Invalid("reserved system variable: " + name);
    if (!std::regex_match(name, identifier_pattern)) HRAPL_Invalid("invalid declaration name: " + name);
    if ((name != "TPOS" && HRAPL_FindAxisCommand(name)) || HRAPL_ArrayFunction(name))
        HRAPL_Invalid("reserved declaration name: " + name);
    for (const auto word : keywords) {
        if (name == word) HRAPL_Invalid("reserved declaration name: " + name);
    }
    if (HRAPL_FindMatrixOperation(name)) HRAPL_Invalid("reserved declaration name: " + name);
}

void HRAPL_CheckDeclarationName(const Program& program, const std::string& name) {
    HRAPL_CheckIdentifierName(name);
    if (program.constants.count(name) || program.HRAPL_FindVariable(name) || program.struct_instances.count(name)
        || HRAPL_FindFastFunction(program, name) || HRAPL_RoutineIndex(program, name))
        HRAPL_Invalid("duplicate declaration: " + name);
}

double HRAPL_ConstantValue(Tokens& tokens, const Program& program) {
    const auto minus = tokens.HRAPL_Accept("-");
    if (!minus) tokens.HRAPL_Accept("+");
    const auto token = tokens.HRAPL_Take();
    const auto existing = program.constants.find(std::string(token));
    const auto value = existing == program.constants.end() ? HRAPL_ParseNumber(token) : existing->second.value;
    return minus ? -value : value;
}

double HRAPL_ConstantExpression(Tokens& tokens, const Program& program) {
    std::vector<Operand> values;
    HRAPL_Expression(tokens, program, values);
    return HRAPL_EvaluateConstantExpression(values);
}

std::size_t HRAPL_DeclareDimensions(Tokens& tokens, const Program& program, Variable& variable) {
    std::size_t count = 1;
    while (tokens.HRAPL_Accept("(")) {
        const auto extent = HRAPL_ConstantExpression(tokens, program);
        if (extent < 1 || extent > max_slots / count || std::trunc(extent) != extent)
            HRAPL_Invalid("invalid array extent for " + variable.name);
        const auto size = static_cast<std::size_t>(extent);
        count *= size;
        variable.dimensions.push_back(size);
        tokens.HRAPL_Require(")");
    }
    return count;
}

void HRAPL_Initializer(Tokens& tokens, const Program& constants, Program& destination,
                 const Variable& variable, std::size_t dimension, std::size_t& cell) {
    if (dimension == variable.dimensions.size()) {
        if (variable.string_capacity) {
            const auto text = HRAPL_StringConstant(tokens.HRAPL_Take());
            if (text.size() > variable.string_capacity) HRAPL_Invalid("STRING initializer exceeds declared length");
            for (std::size_t i = 0; i < text.size(); ++i)
                destination.initial_values.emplace_back(cell + i, static_cast<unsigned char>(text[i]));
            cell += variable.string_capacity;
            return;
        }
        const auto number = HRAPL_ConstantValue(tokens, constants);
        const auto value = HRAPL_ConvertValue(variable.integer ? std::round(number) : number, variable.integer);
        if (value != 0) destination.initial_values.emplace_back(cell, value);
        ++cell;
        return;
    }
    tokens.HRAPL_Require("(");
    for (std::size_t i = 0; i < variable.dimensions[dimension]; ++i) {
        if (i) tokens.HRAPL_Require(",");
        HRAPL_Initializer(tokens, constants, destination, variable, dimension + 1, cell);
    }
    tokens.HRAPL_Require(")");
}

void HRAPL_Declaration(std::string_view type, Tokens& tokens, Program& program,
                 const Program& constants, bool field = false, bool declarations = false,
                 std::size_t inherited = 0) {
    auto scope = type == "GLOBAL" || type == "LOCAL" ? type : std::string_view{};
    const bool persistent = declarations && scope == "GLOBAL" && tokens.HRAPL_Accept("STATIC");
    if (!scope.empty()) {
        const auto specified = tokens.HRAPL_Peek();
        type = specified == "INT" || specified == "REAL" || specified == "MATRIX" || specified == "STRING"
             ? tokens.HRAPL_Take() : std::string_view("INT");
    } else if (tokens.HRAPL_Peek() == "GLOBAL" || tokens.HRAPL_Peek() == "LOCAL") {
        scope = tokens.HRAPL_Take();
    }
    const bool global = scope == "GLOBAL";
    if (declarations && !global) HRAPL_Invalid("D-Buffer requires GLOBAL declarations");
    if (field && !scope.empty()) HRAPL_Invalid("STRUCT fields cannot specify scope");
    if (global && tokens.HRAPL_Peek() == "STATIC") HRAPL_Invalid("STATIC requires a D-Buffer");
    const bool is_string = type == "STRING";
    if (type != "INT" && type != "REAL" && type != "MATRIX" && !is_string)
        HRAPL_Invalid("expected INT, REAL, MATRIX or STRING");
    const auto is_constant = tokens.HRAPL_Accept("CONST");
    if (persistent && is_constant) HRAPL_Invalid("STATIC cannot be CONST");
    if (field && type == "MATRIX") HRAPL_Invalid("MATRIX cannot be a STRUCT field");
    if (is_constant && (field || type == "MATRIX" || is_string)) HRAPL_Invalid("CONST requires a numeric scalar");
    do {
        const std::string name(tokens.HRAPL_Take());
        const auto* existing = global && inherited && !is_constant ? program.HRAPL_FindVariable(name) : nullptr;
        if (!existing || existing >= program.variables.data() + inherited) HRAPL_CheckDeclarationName(program, name);
        const auto integer = type == "INT";
        if (is_constant) {
            tokens.HRAPL_Require("=");
            const auto number = HRAPL_ConstantExpression(tokens, constants);
            program.constants.emplace(name, Constant{
                HRAPL_ConvertValue(integer ? std::round(number) : number, integer), integer, global});
            continue;
        }
        Variable variable{name, integer};
        variable.matrix = type == "MATRIX";
        variable.global = global;
        variable.persistent = persistent;
        const auto count = HRAPL_DeclareDimensions(tokens, constants, variable);
        if (variable.matrix && variable.dimensions.size() != 2)
            HRAPL_Invalid("MATRIX requires two dimensions");
        if (is_string) {
            if (variable.dimensions.empty() || variable.dimensions.size() > 2
                || variable.dimensions.front() > max_string_capacity)
                HRAPL_Invalid("expected STRING name(length) or STRING name(length)(count), length 1..254");
            variable.string_capacity = variable.dimensions.front();
            variable.dimensions.erase(variable.dimensions.begin());
        }
        if (existing) {
            if (existing->integer != integer || existing->matrix != variable.matrix
                || existing->dimensions != variable.dimensions || existing->string_capacity != variable.string_capacity)
                HRAPL_Invalid("incompatible D-Buffer declaration: " + name);
            continue;
        }
        std::size_t cell = program.storage;
        HRAPL_AddVariable(program, std::move(variable), count);
        if (tokens.HRAPL_Accept("="))
            HRAPL_Initializer(tokens, constants, program, program.variables.back(), 0, cell);
    } while (tokens.HRAPL_Accept(","));
    tokens.HRAPL_Accept(";");
    if (!tokens.HRAPL_AtEnd()) HRAPL_Invalid("unexpected token after declaration");
}

void HRAPL_DeclareStruct(Tokens& tokens, Program& destination, const Program& type, const Program& constants,
                         std::string_view type_name, bool global = false, bool persistent = false) {
    const std::string instance(tokens.HRAPL_Take());
    HRAPL_CheckDeclarationName(destination, instance);
    Variable shape{instance, false};
    const auto instance_count = HRAPL_DeclareDimensions(tokens, constants, shape);
    if (shape.dimensions.size() > 1) HRAPL_Invalid("STRUCT arrays require one dimension");
    tokens.HRAPL_Accept(";");
    if (!tokens.HRAPL_AtEnd()) HRAPL_Invalid("expected a single STRUCT instance name");
    destination.struct_instances.emplace(instance, shape.dimensions.size());
    destination.instance_types.emplace(instance, type_name);
    for (const auto& [name, nested] : type.instance_types)
        destination.instance_types.emplace(instance + "." + name, nested);
    for (const auto& [name, rank] : type.struct_instances)
        destination.struct_instances.emplace(instance + "." + name, rank);
    for (auto field : type.variables) {
        const auto original_base = field.base;
        const auto destination_base = destination.storage;
        field.name = instance + "." + field.name;
        field.global = global;
        field.persistent = persistent;
        std::size_t field_count = field.string_capacity ? field.string_capacity : 1;
        for (const auto dimension : field.dimensions) field_count *= dimension;
        if (field_count > max_slots / instance_count) HRAPL_Invalid("buffer variable storage exceeds 1048576 cells");
        field.dimensions.insert(field.dimensions.begin(), shape.dimensions.begin(), shape.dimensions.end());
        HRAPL_AddVariable(destination, std::move(field), instance_count * field_count);
        const auto begin = std::lower_bound(type.initial_values.begin(), type.initial_values.end(), original_base,
            [](const auto& value, std::size_t cell) { return value.first < cell; });
        const auto end = std::lower_bound(begin, type.initial_values.end(), original_base + field_count,
            [](const auto& value, std::size_t cell) { return value.first < cell; });
        if (begin == end) continue;
        for (std::size_t i = 0; i < instance_count; ++i) {
            const auto base = destination_base + i * field_count;
            for (auto value = begin; value != end; ++value)
                destination.initial_values.emplace_back(base + value->first - original_base, value->second);
        }
    }
}

// D-Buffer 的函数已经绑定到字段槽位。保留槽位和类型，只撤出私有实例的名称。
void HRAPL_HideDBufferLocals(Program& program)
{
    for (auto& field : program.variables) {
        if (field.global || field.hidden_from_buffer) continue;
        field.hidden_from_buffer = true;
        // 例如 cache.item.value 同时登记了 cache 和 cache.item 两级实例。
        for (auto dot = field.name.find('.'); dot != std::string::npos; dot = field.name.find('.', dot + 1)) {
            const auto instance = field.name.substr(0, dot);
            program.struct_instances.erase(instance);
            program.instance_types.erase(instance);
        }
    }
}

bool HRAPL_IntegerExpression(const Program& program, const std::vector<Operand>& expr) {
    std::vector<bool> types;
    for (const auto& term : expr) {
        switch (term.op) {
        case Op::literal:
            types.push_back(term.integer_literal);
            break;
        case Op::element:
        case Op::inc_element:
            types.resize(types.size() - program.variables[term.slot].dimensions.size());
            [[fallthrough]];
        case Op::variable:
        case Op::inc_variable:
            types.push_back(program.variables[term.slot].integer);
            break;
        case Op::time:
            types.push_back(false);
            break;
        case Op::string_compare:
            types.push_back(true);
            break;
        case Op::call:
            types.resize(types.size() - term.function->arity);
            types.push_back(term.function->integer_result);
            break;
        case Op::routine_call:
            types.push_back(program.routines[term.slot].result == FastType::integer);
            break;
        case Op::fast_call: {
            const auto& function = program.fast_functions[term.slot];
            types.resize(types.size() - function.value_parameters);
            types.push_back(function.result == FastType::integer);
            break;
        }
        case Op::array_call: {
            using O = array_ops::Operation;
            const auto operation = term.array.operation;
            types.resize(types.size() - term.array.argc);
            types.push_back(operation == O::size || operation == O::maximum_index || operation == O::minimum_index);
            break;
        }
        case Op::neg:
            break;
        case Op::bit_not:
        case Op::logical_not:
            types.back() = true;
            break;
        default: {
            const bool right = types.back();
            types.pop_back();
            if (term.op == Op::add || term.op == Op::sub || term.op == Op::mul)
                types.back() = types.back() && right;
            else
                types.back() = term.op != Op::div && term.op != Op::mod;
            break;
        }
        }
    }
    return types.back();
}

Command HRAPL_ControlEntry(std::string_view keyword, Tokens& tokens, Program& program, bool local) {
    const auto kind = keyword == "LOOP" ? Kind::loop_enter
                    : keyword == "SWITCH" ? Kind::switch_branch
                    : local ? Kind::skip_if_false : Kind::branch;
    Command condition{kind};
    condition.local_target = local;
    HRAPL_Expression(tokens, program, condition.expr);
    if (kind == Kind::switch_branch && !HRAPL_IntegerExpression(program, condition.expr))
        HRAPL_Invalid("SWITCH requires an INT expression");
    if (kind == Kind::loop_enter) condition.loop_slot = program.loop_count++;
    return condition;
}

void HRAPL_SwitchCase(std::string_view keyword, Tokens& tokens, const Program& program,
                 Block& block, Command& dispatcher, std::size_t target) {
    if (block.kind != "SWITCH") HRAPL_Invalid(std::string(keyword) + " without matching SWITCH");
    if (keyword == "DEFAULT") {
        if (block.has_default) HRAPL_Invalid("duplicate DEFAULT");
        block.has_default = true;
        dispatcher.arg = target;
    } else {
        std::vector<Operand> value;
        HRAPL_Expression(tokens, program, value);
        if (!HRAPL_IntegerExpression(program, value)) HRAPL_Invalid("CASE requires an INT constant expression");
        const auto result = HRAPL_EvaluateConstantExpression(value);
        if (std::trunc(result) != result) HRAPL_Invalid("CASE requires an INT constant");
        const auto integer = static_cast<std::int32_t>(HRAPL_ConvertValue(result, true));
        for (const auto& entry : dispatcher.cases)
            if (entry.first == integer) HRAPL_Invalid("duplicate CASE value");
        dispatcher.cases.emplace_back(integer, target);
    }
    tokens.HRAPL_Require(":");
    block.case_open = true;
}

Command HRAPL_Structure(std::string_view keyword, Tokens& tokens, Program& program,
                  std::vector<Block>& blocks, const Line& line) {
    const auto pc = program.lines.size();
    if (keyword == "IF" || keyword == "WHILE" || keyword == "LOOP" || keyword == "SWITCH") {
        auto condition = HRAPL_ControlEntry(keyword, tokens, program, false);
        // Tokens owns keyword's characters and expires after this line.
        if (keyword == "IF") blocks.push_back({"IF", pc});
        else if (keyword == "WHILE") blocks.push_back({"WHILE", pc});
        else if (keyword == "LOOP") blocks.push_back({"LOOP", pc});
        else blocks.push_back({"SWITCH", pc});
        return condition;
    }

    if (blocks.empty()) HRAPL_Invalid("unexpected " + std::string(keyword));
    if (keyword == "CASE" || keyword == "DEFAULT") {
        auto& block = blocks.back();
        HRAPL_SwitchCase(keyword, tokens, program, block, program.lines[block.pc].commands.front(), pc);
        return {Kind::nop};
    }
    if (keyword == "END" && blocks.back().kind == "SWITCH" && blocks.back().case_open) {
        auto& block = blocks.back();
        block.exits.push_back(pc);
        block.case_open = false;
        return {Kind::jump};
    }
    auto block = std::move(blocks.back());
    blocks.pop_back();
    if (keyword == "ELSE" || keyword == "ELSEIF") {
        if (block.kind != "IF") HRAPL_Invalid(std::string(keyword) + " without matching IF");
        program.lines[block.pc].commands.front().arg = pc + 1;
        block.exits.push_back(pc);
        if (keyword == "ELSE") {
            blocks.push_back({"ELSE", pc, std::move(block.exits)});
            return {Kind::jump};
        }
        Command condition{Kind::branch};
        HRAPL_Expression(tokens, program, condition.expr);
        // 到达过上一个分支体时跳出，只有判定为假的边才进入这个条件。
        Line skip{line.number, line.source, {{Kind::jump, 0, {}, line.number}}};
        program.lines.push_back(std::move(skip));
        blocks.push_back({"IF", pc + 1, std::move(block.exits)});
        return condition;
    }
    for (const auto exit : block.exits) program.lines[exit].commands.front().arg = pc + 1;
    auto& opener = program.lines[block.pc].commands.front();
    if (block.kind != "ELSE" && !block.has_default) opener.arg = pc + 1;
    if (block.kind == "WHILE") return {Kind::jump, block.pc};
    if (block.kind == "LOOP") {
        Command next{Kind::loop_next, block.pc + 1};
        next.loop_slot = opener.loop_slot;
        return next;
    }
    return {Kind::nop};
}

std::string_view HRAPL_MotionSwitches(std::string_view name) {
    if (name == "PTP") return "EFMQRVWZ";
    if (name == "BPTP") return "DEFMQRTVWZ2";
    if (name == "JOG") return "VW";
    if (name == "SS1RESET") return "F";
    if (name == "HALT" || name == "KILL" || name == "HOME") return "E";
    if (name == "CSCREATE") return "R";
    if (name == "MPTP") return "CQRVWZ";
    if (name == "MSEG") return "CVW";
    if (name == "PATH" || name == "PVSPLINE") return "CQRTW";
    if (name == "SLAVE") return "PTW";
    if (name == "TRACK") return "QW";
    if (name == "BSEG") return "QRWZ";
    if (name == "XSEG") return "ABDFGHJLMQRSUVWYZ";
    if (name == "NURBS") return "ALQVW";
    if (name == "SPATH") return "AGLQVW";
    if (name == "NPOINT") return "CDFKPVW";
    if (name == "SEGMENT") return "CFPV";
    if (name == "LINE" || name == "ARC1" || name == "ARC2") return "ABDFMPSTV";
    if (name == "SMOVE") return "VZ";
    if (name == "SPTP") return "EVWZ";
    return {};
}

bool HRAPL_CommandEnd(std::string_view token) { return token.empty() || token == ";"; }

std::vector<Operand> HRAPL_AxisExpression(Tokens& tokens, const Program& program) {
    std::vector<Operand> axis;
    HRAPL_Expression(tokens, program, axis);
    if (axis.size() == 1 && axis.front().op == Op::literal) {
        const auto value = axis.front().number;
        if (value < 0 || value > ACSPLAxisMaxIndex || std::trunc(value) != value)
            HRAPL_Invalid("expected axis 0..63");
    }
    return axis;
}

void HRAPL_AxisList(Tokens& tokens, const Program& program, Command& command) {
    const auto* array = program.HRAPL_FindVariable(tokens.HRAPL_Peek());
    if (array && array->integer && array->dimensions.size() == 1 && tokens.HRAPL_Peek(1) != "(") {
        tokens.HRAPL_Take();
        const auto count = array->dimensions[0];
        if (count > 64 - command.axis_count) HRAPL_Invalid("too many axes");
        const auto slot = static_cast<std::size_t>(array - program.variables.data());
        for (std::size_t i = 0; i < count; ++i)
            command.axis_values.push_back({{Op::literal, static_cast<double>(i)}, {Op::element, 0.0, slot}});
        command.axis_count += count;
        return;
    }
    const bool grouped = tokens.HRAPL_Accept("(");
    do {
        command.axis_values.push_back(HRAPL_AxisExpression(tokens, program));
        if (++command.axis_count > 64) HRAPL_Invalid("too many axes");
    } while (grouped && tokens.HRAPL_Accept(","));
    if (grouped) tokens.HRAPL_Require(")");
}

bool HRAPL_JogDirections(Tokens& tokens, Command& command) {
    if (tokens.HRAPL_Peek() != "+" && tokens.HRAPL_Peek() != "-" && tokens.HRAPL_Peek() != "++") return false;
    std::size_t count = 0;
    do {
        for (const auto sign : tokens.HRAPL_Take()) {
            command.axis_values.push_back({{Op::literal, sign == '+' ? 1.0 : -1.0}});
            ++count;
        }
    } while (tokens.HRAPL_Peek() == "+" || tokens.HRAPL_Peek() == "-" || tokens.HRAPL_Peek() == "++");
    if (count != command.axis_count || !HRAPL_CommandEnd(tokens.HRAPL_Peek()))
        HRAPL_Invalid("JOG requires one direction sign per axis");
    return true;
}

void HRAPL_ValidateAxisArguments(const Command& command, std::string_view name) {
    const auto axes = command.axis_count;
    const auto count = command.axis_values.size() - axes;
    const auto option = [&](char ch) { return (command.axis_switches & HRAPL_AxisSwitch(ch)) != 0; };
    std::size_t minimum = 0, maximum = 0;
    if (name == "DISABLE" || name == "HALT" || name == "KILL" || name == "CSDESTROY") maximum = 1;
    if (name == "HOME") maximum = 10 + option('E');
    if (name == "COMMUT") maximum = 4;
    if (name == "CSCREATE") {
        if (axes != 2 && axes != 3) HRAPL_Invalid("CSCREATE requires two or three axes");
        minimum = axes;
        maximum = axes == 2 ? 3 : 5;
        if (axes == 3 && count == 4) HRAPL_Invalid("CSCREATE requires both rotation axis and angle");
    }
    if (name == "PTP" || name == "BPTP") {
        if (name == "BPTP" && option('T') && option('D')) HRAPL_Invalid("BPTP /t and /d are incompatible");
        if (name == "BPTP" && option('2') && axes > 2) HRAPL_Invalid("BPTP /2 supports at most two axes");
        if (name == "BPTP" && option('2') && option('M')) HRAPL_Invalid("BPTP /m and /2 are incompatible");
        minimum = maximum = axes + option('V') + option('F') + option('Q') + option('T') + option('D');
    }
    if (name == "JOG") { minimum = option('V'); maximum = minimum + axes; }
    if (name == "TRACK") minimum = maximum = option('Q');
    if (name == "SLAVE") minimum = maximum = 2 * option('T');
    if (name == "MPTP") { minimum = option('Q'); maximum = minimum + 1; }
    if (name == "PATH" || name == "PVSPLINE") minimum = maximum = !option('T') + option('Q');
    if (name == "MSEG") minimum = maximum = 2;
    if (name == "BSEG") { minimum = 5 + option('Q'); maximum = minimum + 1; }
    if (name == "XSEG") {
        if (axes < 2 || axes > 6 || (option('Z') && axes != 2))
            HRAPL_Invalid("XSEG requires two to six axes, or exactly two with /z");
        if (option('M') && (option('L') || option('V')))
            HRAPL_Invalid("XSEG /m is incompatible with /l and /v");
        if (option('G') + option('H') + option('U') > 1)
            HRAPL_Invalid("XSEG /g, /h and /u are mutually exclusive");
        minimum = axes + option('V') + option('F') + option('J') + option('A') + option('D')
            + option('G') + option('U') + option('H') + option('Q') + 3 * option('B') + 3 * option('S');
        maximum = minimum + 1; // Optional starvation margin. The segment buffer is an array.
    }
    if (name == "LINE" || name == "ARC1" || name == "ARC2") {
        const auto coordinates = std::max(axes, std::size_t{2});
        const auto base = coordinates + (name == "ARC1" ? 3 : name == "ARC2" ? 1 : 0);
        const auto extended = option('V') + option('F') + option('T') + 3 * option('B') + option('P');
        const auto blended = option('M') + option('A') + option('S') + option('D');
        if (option('V') && option('T')) HRAPL_Invalid(std::string(name) + " /v and /t are incompatible");
        if (extended && blended) HRAPL_Invalid(std::string(name) + " combines extended and blended switches");
        minimum = base + extended + blended;
        maximum = minimum + (command.axis_switches == 0); // Optional MSEG /v velocity.
    }
    if (name == "POINT") { minimum = axes; maximum = axes * 2 + 1; }
    if (name == "NURBS" || name == "SPATH")
        minimum = maximum = (name == "SPATH" ? axes : 0) + option('V') + option('A') + option('L') + option('Q');
    if (name == "NPOINT")
        minimum = maximum = axes + option('V') + option('K') + option('W') + option('F') + option('P');
    if (name == "SEGMENT")
        minimum = maximum = axes + option('V') + option('F') + option('P');
    if (name == "SMOVE" || name == "SPTP") minimum = maximum = axes + option('V');
    if (name == "SET") minimum = maximum = 2;
    if (name == "TPOS") minimum = maximum = 1;
    if ((name == "HOME" || name == "COMMUT" || name == "FOLLOW" || name == "UNFOLLOW"
         || name == "SLAVE" || name == "TRACK" || name == "SET" || name == "TPOS"
         || name == "SS1RESET") && axes != 1)
        HRAPL_Invalid(std::string(name) + " requires one axis");
    if (name == "SMOVE" && axes != 2 && axes != 3) HRAPL_Invalid("SMOVE requires two or three axes");
    if ((name == "GROUP" || name == "NURBS" || name == "SPATH" || name == "MSEG" || name == "BSEG") && axes < 2)
        HRAPL_Invalid(std::string(name) + " requires at least two axes");
    if (count < minimum || count > maximum)
        HRAPL_Invalid("invalid number of arguments for " + std::string(name));
}

std::vector<Operand> HRAPL_PositionAxis(Tokens& tokens, const Program& program, std::string_view suffix) {
    if (!suffix.empty()) return {{Op::literal, HRAPL_AxisSuffixIndex(suffix)}};
    tokens.HRAPL_Require("(");
    auto axis = HRAPL_AxisExpression(tokens, program);
    tokens.HRAPL_Require(")");
    return axis;
}

Command HRAPL_MotionFormulaStatement(Tokens& tokens, const Program& program, bool connect) {
    Command command{connect ? Kind::connect : Kind::master};
    const auto [target, index] = HRAPL_SplitAxisSuffix(tokens.HRAPL_Take());
    if (target != (connect ? "RPOS" : "MPOS"))
        HRAPL_Invalid(connect ? "CONNECT requires RPOS(axis)" : "MASTER requires MPOS(axis)");
    command.expr = HRAPL_PositionAxis(tokens, program, index);
    tokens.HRAPL_Require("=");
    const auto start = tokens.HRAPL_Position();
    // 校验表达式，运行时只把原始公式文本传给宿主。
    std::vector<Operand> formula;
    HRAPL_Expression(tokens, program, formula);
    command.motion_formula = tokens.HRAPL_SourceSince(start);
    return command;
}

Command HRAPL_MotionArrayStatement(Tokens& tokens, const Program& program, bool mpoint) {
    Command command{mpoint ? Kind::mpoint : Kind::projection};
    HRAPL_AxisList(tokens, program, command);
    tokens.HRAPL_Require(",");
    const auto name = tokens.HRAPL_Take();
    const auto* array = program.HRAPL_FindVariable(name);
    if (!array || array->integer || array->string_capacity
        || array->dimensions.empty() || array->dimensions.size() > 2)
        HRAPL_Invalid(std::string(mpoint ? "MPOINT" : "PROJECTION") + " requires a REAL array: " + std::string(name));
    command.arg = static_cast<std::size_t>(array - program.variables.data());
    const auto rows = HRAPL_MotionArrayRows(*array);
    const auto columns = array->dimensions.back();
    const auto axes = command.axis_count;
    if (!mpoint) {
        if (array->dimensions.size() != 2 || rows != axes || columns != 2)
            HRAPL_Invalid("PROJECTION requires a matrix with one row per axis and two columns");
        return command;
    }

    if (rows < axes) HRAPL_Invalid("MPOINT array requires at least one row per axis");
    if (tokens.HRAPL_Accept("(")) {
        HRAPL_Expression(tokens, program, command.axis_values.emplace_back());
        tokens.HRAPL_Require(",");
        HRAPL_Expression(tokens, program, command.axis_values.emplace_back());
        tokens.HRAPL_Require(")");
    } else {
        tokens.HRAPL_Require(",");
        command.axis_values.push_back({{Op::literal, static_cast<double>(rows)}});
        HRAPL_Expression(tokens, program, command.axis_values.emplace_back());
    }
    const auto& row_count = command.axis_values[axes];
    if (row_count.size() == 1 && row_count.front().op == Op::literal) {
        const auto count = row_count.front().number;
        if (count < 1 || count > rows || std::trunc(count) != count
            || !HRAPL_MPointRowsForAxes(static_cast<std::size_t>(count), axes))
            HRAPL_Invalid("invalid MPOINT row count for axis list and array shape");
    }
    const auto& point_count = command.axis_values[axes + 1];
    if (point_count.size() == 1 && point_count.front().op == Op::literal) {
        const auto count = point_count.front().number;
        if (count < 1 || count > columns || std::trunc(count) != count)
            HRAPL_Invalid("MPOINT point count must be a positive integer within the array columns");
    }
    return command;
}

Command HRAPL_AxisStatement(Tokens& tokens, const Program& program, const AxisCommand& entry, bool all,
                       std::string_view suffix) {
    Command command{Kind::axis};
    command.axis_command = &entry;
    const std::string_view name(entry.name);
    const auto options = HRAPL_MotionSwitches(name);
    while (tokens.HRAPL_Accept("/")) {
        for (const auto option : tokens.HRAPL_Take()) {
            if (options.find(option) == std::string_view::npos
                || (command.axis_switches & HRAPL_AxisSwitch(option)))
                HRAPL_Invalid("unsupported or duplicate " + std::string(name) + " switch: " + std::string(1, option));
            command.axis_switches |= HRAPL_AxisSwitch(option);
        }
    }
    if (name == "SET") {
        const auto [variable, index] = HRAPL_SplitAxisSuffix(tokens.HRAPL_Take());
        ACSPLAxisPositionVariable selector;
        if (variable == "FPOS") selector = ACSPLAxisPositionVariable::FPOS;
        else if (variable == "RPOS") selector = ACSPLAxisPositionVariable::RPOS;
        else if (variable == "APOS") selector = ACSPLAxisPositionVariable::APOS;
        else HRAPL_Invalid("SET requires FPOS(axis), RPOS(axis) or APOS(axis)");
        command.axis_values.push_back(HRAPL_PositionAxis(tokens, program, index));
        command.axis_count = 1;
        tokens.HRAPL_Require("=");
        command.axis_values.push_back({{Op::literal, static_cast<double>(selector)}});
        HRAPL_Expression(tokens, program, command.axis_values.emplace_back());
    } else if (name == "TPOS") {
        command.axis_values.push_back(HRAPL_PositionAxis(tokens, program, suffix));
        command.axis_count = 1;
        tokens.HRAPL_Require("=");
        HRAPL_Expression(tokens, program, command.axis_values.emplace_back());
    } else if (name == "FCLEAR" && HRAPL_CommandEnd(tokens.HRAPL_Peek())) {
        command.axis_switches = ACSPLAxisSwitchSystem;
    } else if (all || tokens.HRAPL_Accept("ALL")) {
        if (name != "ENABLE" && name != "DISABLE" && name != "HALT" && name != "KILL"
            && name != "FCLEAR" && name != "SPLIT" && name != "GO")
            HRAPL_Invalid(std::string(name) + " does not support ALL");
    } else {
        HRAPL_AxisList(tokens, program, command);
        if (name == "DEPENDS") {
            if (command.axis_count != 1) HRAPL_Invalid("DEPENDS requires one physical axis");
            tokens.HRAPL_Require(",");
            HRAPL_AxisList(tokens, program, command);
        }
    }
    while (tokens.HRAPL_Accept(",")) {
        const auto arg_count = command.axis_values.size() - command.axis_count;
        const auto explicit_velocity = (command.axis_switches & HRAPL_AxisSwitch('V')) != 0;
        if (name == "JOG" && arg_count == explicit_velocity && HRAPL_JogDirections(tokens, command)) break;
        if (name == "JOG" && arg_count >= explicit_velocity)
            HRAPL_Invalid("JOG direction must be specified with + or -");
        auto& argument = command.axis_values.emplace_back();
        if (name == "ARC1" && arg_count == std::max(command.axis_count, std::size_t{2}) + 2) {
            const auto sign = tokens.HRAPL_Take();
            if (sign != "+" && sign != "-") HRAPL_Invalid("ARC1 direction must be + or -");
            argument.push_back({Op::literal, sign == "+" ? 1.0 : -1.0});
        } else {
            HRAPL_Expression(tokens, program, argument);
        }
    }
    HRAPL_ValidateAxisArguments(command, name);
    return command;
}

bool HRAPL_StatementEnd(std::string_view token) {
    return token.empty() || token == ";" || token == "ELSEIF" || token == "ELSE" || token == "END";
}

unsigned HRAPL_DisplayDecimal(std::string_view text, std::size_t& position) {
    unsigned result = 0;
    while (position < text.size() && text[position] >= '0' && text[position] <= '9') {
        result = result * 10 + (text[position++] - '0');
        if (result > acspl_display::format_limit) HRAPL_Invalid("DISP format width or precision exceeds 1024");
    }
    return result;
}

acspl_display::Format HRAPL_DisplayFormat(std::string_view text, std::size_t& position) {
    acspl_display::Format result;
    result.zero_pad = position < text.size() && text[position] == '0';
    result.width = HRAPL_DisplayDecimal(text, position);
    if (position < text.size() && text[position] == '.') {
        const auto start = ++position;
        result.precision = HRAPL_DisplayDecimal(text, position);
        if (start == position) HRAPL_Invalid("DISP format precision requires digits");
    }
    if (position == text.size() || std::string_view("diuxXeEfgGcs").find(text[position]) == std::string_view::npos)
        HRAPL_Invalid("unsupported DISP format specifier");
    result.type = text[position++];
    return result;
}

void HRAPL_DisplayTemplate(std::string_view text, DisplayInstruction& display, std::vector<std::size_t>& pending) {
    std::string plain;
    for (std::size_t position = 0; position < text.size();) {
        const auto ch = text[position++];
        if (ch == '%') {
            if (position < text.size() && text[position] == '%') {
                ++position;
                plain += '%';
                continue;
            }
            if (!plain.empty()) {
                display.parts.push_back({std::move(plain)});
                plain.clear();
            }
            pending.push_back(display.parts.size());
            display.parts.push_back({std::vector<Operand>{}, HRAPL_DisplayFormat(text, position)});
        } else if (ch == '\\') {
            if (position == text.size()) HRAPL_Invalid("incomplete DISP escape sequence");
            switch (text[position++]) {
            case 'r': plain += '\r'; break;
            case 'n': plain += '\n'; break;
            case 't': plain += '\t'; break;
            case '\\': plain += '\\'; break;
            case 's': display.newline = false; break;
            case 'x': {
                const auto hex = text.substr(position, 2);
                unsigned byte = 0;
                const auto parsed = std::from_chars(hex.data(), hex.data() + hex.size(), byte, 16);
                if (hex.size() != 2 || parsed.ec != std::errc{} || parsed.ptr != hex.data() + 2 || byte > 127)
                    HRAPL_Invalid("DISP escape \\x requires two hexadecimal ASCII digits");
                plain += static_cast<char>(byte);
                position += 2;
                break;
            }
            default: HRAPL_Invalid("unsupported DISP escape sequence");
            }
        } else {
            plain += ch;
        }
    }
    if (!plain.empty()) display.parts.push_back({std::move(plain)});
}

void HRAPL_ValidateDisplayExpression(const std::vector<Operand>& expression);

void HRAPL_ValidateDisplayStrings(const StringExpression& strings) {
    for (const auto& part : strings)
        for (const auto& index : part.indices) HRAPL_ValidateDisplayExpression(index);
}

void HRAPL_ValidateDisplayExpression(const std::vector<Operand>& expression) {
    for (const auto& operand : expression) {
        if (operand.op == Op::fast_call || operand.op == Op::routine_call)
            HRAPL_Invalid("DISP cannot call a user-defined function");
        if (operand.strings) {
            HRAPL_ValidateDisplayStrings(operand.strings->left);
            HRAPL_ValidateDisplayStrings(operand.strings->right);
        }
    }
}

DisplayPart HRAPL_DisplayArgument(Tokens& tokens, const Program& program, acspl_display::Format format = {}) {
    const auto start = tokens.HRAPL_Position();
    const auto first = tokens.HRAPL_Take();
    Reference reference;
    if ((first.front() >= 'A' && first.front() <= 'Z') || first.front() == '_')
        reference = HRAPL_VariableReference(tokens, program, first, 0);
    if (first.front() == '"' || (reference.variable && reference.variable->string_capacity)) {
        auto strings = HRAPL_StringExpression(tokens, program, first, 0, std::move(reference));
        if (tokens.HRAPL_Peek() != "=" && tokens.HRAPL_Peek() != "<>") {
            if (format.type && format.type != 's') HRAPL_Invalid("DISP numeric format requires a numeric expression");
            HRAPL_ValidateDisplayStrings(strings);
            format.type = 's';
            return {std::move(strings), format};
        }
    }
    if (format.type == 's') HRAPL_Invalid("DISP %s requires a STRING expression");
    tokens.HRAPL_Rewind(start);
    std::vector<Operand> expr;
    HRAPL_Expression(tokens, program, expr);
    HRAPL_ValidateDisplayExpression(expr);
    if (!format.type) format.type = HRAPL_IntegerExpression(program, expr) ? 'd' : 'G';
    return {std::move(expr), format};
}

Command HRAPL_DisplayStatement(Tokens& tokens, const Program& program) {
    Command command{Kind::display};
    std::vector<std::size_t> pending;
    std::size_t consumed = 0;
    do {
        if (consumed < pending.size()) {
            const auto part = pending[consumed++];
            const auto format = command.display.parts[part].format;
            command.display.parts[part] = HRAPL_DisplayArgument(tokens, program, format);
        } else if (tokens.HRAPL_Peek().substr(0, 1) == "\"" && tokens.HRAPL_Peek(1) != "+"
                   && tokens.HRAPL_Peek(1) != "=" && tokens.HRAPL_Peek(1) != "<>") {
            pending.clear();
            consumed = 0;
            HRAPL_DisplayTemplate(HRAPL_StringConstant(tokens.HRAPL_Take()), command.display, pending);
        } else {
            command.display.parts.push_back(HRAPL_DisplayArgument(tokens, program));
        }
    } while (tokens.HRAPL_Accept(","));
    if (consumed != pending.size()) HRAPL_Invalid("DISP format is missing expression arguments");
    return command;
}

std::size_t HRAPL_DisplayWorkspace(const DisplayInstruction& instruction) {
    std::size_t size = 1;
    for (const auto& part : instruction.parts) {
        if (const auto* text = std::get_if<std::string>(&part.value)) {
            size += text->size();
        } else {
            const auto bound = std::holds_alternative<StringExpression>(part.value)
                ? max_string_capacity : acspl_display::number_capacity;
            size += std::max(bound, static_cast<std::size_t>(part.format.width));
        }
    }
    return size;
}

std::size_t HRAPL_MatrixOperand(Tokens& tokens, const Program& program) {
    const auto name = tokens.HRAPL_Take();
    const auto* variable = program.HRAPL_FindVariable(name);
    if (!variable || !variable->matrix) HRAPL_Invalid("expected a MATRIX variable: " + std::string(name));
    return static_cast<std::size_t>(variable - program.variables.data());
}

std::size_t HRAPL_MatrixWorkspace(const Command& command, const Program& program) {
    const auto& output = program.variables[command.arg].dimensions;
    const auto cells = output[0] * output[1];
    switch (command.matrix.operation) {
    case MatrixOperation::inverse: return 2 * cells;
    case MatrixOperation::divide: {
        const auto& right = program.variables[*command.matrix.right].dimensions;
        return cells + 2 * right[0] * right[1];
    }
    default: return cells;
    }
}

void HRAPL_ValidateMatrix(const Command& command, const Program& program) {
    const auto& output = program.variables[command.arg].dimensions;
    const auto& left = command.matrix.left ? program.variables[*command.matrix.left].dimensions : output;
    const auto& right = command.matrix.right ? program.variables[*command.matrix.right].dimensions : output;
    bool valid = false;
    switch (command.matrix.operation) {
    case MatrixOperation::copy:
    case MatrixOperation::scale: valid = left == output; break;
    case MatrixOperation::add:
    case MatrixOperation::subtract:
    case MatrixOperation::elementwise: valid = left == right && left == output; break;
    case MatrixOperation::multiply:
        valid = left[1] == right[0] && output[0] == left[0] && output[1] == right[1];
        break;
    case MatrixOperation::divide: valid = right[0] == right[1] && left[1] == right[0] && left == output; break;
    case MatrixOperation::identity:
    case MatrixOperation::inverse: valid = left[0] == left[1] && left == output; break;
    case MatrixOperation::transpose: valid = left[0] == output[1] && left[1] == output[0]; break;
    }
    if (!valid) HRAPL_Invalid("MATRIX operation dimensions do not match");
}

Command HRAPL_MatrixCall(MatrixOperation operation, Tokens& tokens, const Program& program) {
    Command command{Kind::matrix};
    command.matrix.operation = operation;
    tokens.HRAPL_Require("(");
    if (operation != MatrixOperation::identity) {
        command.matrix.left = HRAPL_MatrixOperand(tokens, program);
        tokens.HRAPL_Require(",");
        if (operation == MatrixOperation::scale) {
            HRAPL_Expression(tokens, program, command.expr);
            tokens.HRAPL_Require(",");
        } else if (operation != MatrixOperation::transpose && operation != MatrixOperation::inverse) {
            command.matrix.right = HRAPL_MatrixOperand(tokens, program);
            tokens.HRAPL_Require(",");
        }
    }
    command.arg = HRAPL_MatrixOperand(tokens, program);
    tokens.HRAPL_Require(")");
    HRAPL_ValidateMatrix(command, program);
    return command;
}

Command HRAPL_MatrixAssignment(std::size_t destination, Tokens& tokens, const Program& program) {
    Command command{Kind::matrix, destination};
    command.matrix.left = HRAPL_MatrixOperand(tokens, program);
    if (!HRAPL_StatementEnd(tokens.HRAPL_Peek())) {
        const auto op = tokens.HRAPL_Take();
        if (op == "+") command.matrix.operation = MatrixOperation::add;
        else if (op == "-") command.matrix.operation = MatrixOperation::subtract;
        else if (op == ".*") command.matrix.operation = MatrixOperation::elementwise;
        else if (op == "/") command.matrix.operation = MatrixOperation::divide;
        else if (op == "*") {
            const auto* next = program.HRAPL_FindVariable(tokens.HRAPL_Peek());
            command.matrix.operation = next && next->matrix && tokens.HRAPL_Peek(1) != "("
                ? MatrixOperation::multiply : MatrixOperation::scale;
        } else {
            HRAPL_Invalid("expected MATRIX operator +, -, *, .* or /");
        }
        if (command.matrix.operation == MatrixOperation::scale)
            HRAPL_Expression(tokens, program, command.expr, 6);
        else
            command.matrix.right = HRAPL_MatrixOperand(tokens, program);
    }
    HRAPL_ValidateMatrix(command, program);
    return command;
}

std::optional<BufferAction> HRAPL_BufferAction(std::string_view keyword) {
    constexpr std::pair<std::string_view, BufferAction> actions[] = {
        {"START", BufferAction::start}, {"STOP", BufferAction::stop}, {"STOPALL", BufferAction::stop_all},
        {"PAUSE", BufferAction::pause}, {"RESUME", BufferAction::resume},
        {"ENABLEON", BufferAction::enable_on}, {"DISABLEON", BufferAction::disable_on}
    };
    for (const auto& action : actions)
        if (action.first == keyword) return action.second;
    return {};
}

Command HRAPL_BufferControl(BufferAction action, Tokens& tokens, const Program& program) {
    Command command{Kind::buffer_control};
    auto& instruction = command.buffer_instruction;
    instruction.action = action;
    if (action == BufferAction::stop_all) return command;
    if (action == BufferAction::start && tokens.HRAPL_Accept("/")) {
        tokens.HRAPL_Require("S");
        instruction.simulation = true;
    }
    if ((action == BufferAction::enable_on || action == BufferAction::disable_on)
        && HRAPL_StatementEnd(tokens.HRAPL_Peek())) return command;
    HRAPL_Expression(tokens, program, command.expr);
    if (action == BufferAction::start && tokens.HRAPL_Accept(",")) {
        const auto location = tokens.HRAPL_Take();
        if (std::regex_match(location.begin(), location.end(), identifier_pattern)) {
            instruction.label = location;
        } else {
            const auto result = std::from_chars(location.data(), location.data() + location.size(), instruction.line);
            if (result.ec != std::errc{} || result.ptr != location.data() + location.size() || !instruction.line)
                HRAPL_Invalid("START requires a positive source line number or a label");
        }
    } else if (action == BufferAction::start && !instruction.simulation) {
        HRAPL_Invalid("START requires a source line number or a label");
    }
    return command;
}

Command HRAPL_Statement(Tokens& tokens, const Program& program, bool& has_move) {
    const auto keyword = tokens.HRAPL_Take();
    const auto [base, index] = HRAPL_SplitAxisSuffix(keyword);
    if (const auto* sys = HRAPL_FindFunction(base); sys && sys->system
        && !program.HRAPL_FindVariable(keyword) && !program.constants.count(std::string(keyword))) {
        if (!sys->writer) HRAPL_Invalid("read-only system variable: " + std::string(base));
        Command write{Kind::invoke};
        if (!sys->arity) {
            if (!index.empty()) HRAPL_Invalid("CTIME is scalar");
            write.expr.push_back({Op::literal, 0});
        } else if (!index.empty()) write.expr.push_back({Op::literal, HRAPL_AxisSuffixIndex(index)});
        else {
            tokens.HRAPL_Require("(");
            HRAPL_Expression(tokens, program, write.expr);
            tokens.HRAPL_Require(")");
        }
        std::vector<Operand> bit;
        HRAPL_BitSpecifier(tokens, program, bit, 0);
        if (bit.empty()) write.expr.push_back({Op::literal, -1});
        else {
            if (!sys->integer_result || !HRAPL_IntegerExpression(program, bit))
                HRAPL_Invalid("bit write requires an integer word and selector");
            write.expr.insert(write.expr.end(), bit.begin(), bit.end());
            static constexpr Function checked_bit{"bit (0..31)", 1, HRAPL_CheckSystemBit, nullptr, "HRAPL_CheckSystemBit", true};
            write.expr.push_back({Op::call, 0, 0, &checked_bit});
        }
        tokens.HRAPL_Require("=");
        HRAPL_Expression(tokens, program, write.expr);
        write.expr.push_back({Op::call, 0, 0, sys->writer});
        return write;
    }
    if (keyword == "STOP" && HRAPL_StatementEnd(tokens.HRAPL_Peek())) return {Kind::stop};
    if (const auto action = HRAPL_BufferAction(keyword)) return HRAPL_BufferControl(*action, tokens, program);
    if (keyword == "INTERRUPT") return {Kind::interrupt};
    if (keyword == "RET") {
        Command command{Kind::ret};
        if (program.active_routine) {
            command.kind = Kind::leave;
            command.arg = *program.active_routine;
            if (program.routines[command.arg].result != FastType::nothing)
                HRAPL_Expression(tokens, program, command.expr);
            else if (!HRAPL_StatementEnd(tokens.HRAPL_Peek())) HRAPL_Invalid("VOID RET cannot take a value");
            return command;
        }
        if (!program.active_fast_function) return command;
        if (program.fast_functions[*program.active_fast_function].result != FastType::nothing)
            HRAPL_Expression(tokens, program, command.expr);
        else if (!HRAPL_StatementEnd(tokens.HRAPL_Peek())) HRAPL_Invalid("VOID function RET cannot take a value");
        return command;
    }
    if (keyword == "CONNECT" || keyword == "MASTER")
        return HRAPL_MotionFormulaStatement(tokens, program, keyword == "CONNECT");
    if (keyword == "MPOINT" || keyword == "PROJECTION")
        return HRAPL_MotionArrayStatement(tokens, program, keyword == "MPOINT");
    if (keyword == "CALL" || keyword == "GOTO") {
        if (program.active_routine) HRAPL_Invalid("a function cannot jump to a Buffer label");
        Command command{keyword == "CALL" ? Kind::call : Kind::jump};
        command.label = tokens.HRAPL_Take();
        if (!std::regex_match(command.label, identifier_pattern)) HRAPL_Invalid("invalid label name");
        return command;
    }
    if (const auto operation = HRAPL_FindMatrixOperation(keyword))
        return HRAPL_MatrixCall(*operation, tokens, program);
    if (keyword == "DISP") return HRAPL_DisplayStatement(tokens, program);
    if (const auto* target = program.HRAPL_FindVariable(keyword); target && target->matrix && tokens.HRAPL_Accept("="))
        return HRAPL_MatrixAssignment(static_cast<std::size_t>(target - program.variables.data()), tokens, program);

    auto axis_name = keyword;
    std::string_view suffix;
    if (keyword.substr(0, 4) == "TPOS") {
        const auto [target, index] = HRAPL_SplitAxisSuffix(keyword);
        if (target == "TPOS") {
            const bool declared = program.HRAPL_FindVariable(keyword) || HRAPL_NamedConstant(program, keyword)
                || program.struct_instances.count(std::string(keyword)) != 0;
            axis_name = declared
                ? std::string_view{} : target;
            suffix = index;
        }
    }
    const bool all_axes = keyword == "DISABLEALL" || keyword == "KILLALL"
                       || keyword == "HALTALL" || keyword == "SPLITALL";
    if (all_axes) axis_name.remove_suffix(3);
    if (const auto* entry = HRAPL_FindAxisCommand(axis_name)) {
        if (axis_name == "PTP") {
            if (has_move) HRAPL_Invalid("only one PTP per program line");
            has_move = true;
        }
        return HRAPL_AxisStatement(tokens, program, *entry, all_axes, suffix);
    }

    Command command{Kind::assign};
    if (keyword == "TILL" || keyword == "WAIT") {
        command.kind = keyword == "TILL" ? Kind::wait : Kind::delay;
    } else {
        auto reference = HRAPL_VariableReference(tokens, program, keyword, 0);
        if (!reference.variable && tokens.HRAPL_Accept("(")) {
            command.kind = Kind::invoke;
            HRAPL_FunctionCall(keyword, tokens, program, command.expr, 0, true);
            return command;
        }
        command.arg = reference.variable
            ? static_cast<std::size_t>(reference.variable - program.variables.data()) : program.HRAPL_Slot(keyword);
        if (program.variables[command.arg].string_capacity) {
            if (reference.bit) HRAPL_Invalid("STRING variables do not support bit assignment");
            command.indices = std::move(reference.indices);
            tokens.HRAPL_Require("=");
            const auto first = tokens.HRAPL_Take();
            command.string_expr = HRAPL_StringExpression(tokens, program, first, 0);
            return command;
        }
        if (tokens.HRAPL_Accept("++")) {
            if (reference.bit) HRAPL_Invalid("++ requires an INT variable");
            command.kind = Kind::invoke;
            HRAPL_EmitReference(program, reference, true, command.expr);
            return command;
        }
        command.indices = std::move(reference.indices);
        if (reference.bit)
            command.bit_index.push_back({Op::literal, reference.bit->value, 0, nullptr, reference.bit->integer});
        else
            HRAPL_BitSpecifier(tokens, program, command.bit_index, 0);
        if (!command.bit_index.empty()
            && (!program.variables[command.arg].integer || !HRAPL_IntegerExpression(program, command.bit_index)))
            HRAPL_Invalid("bit assignment requires an INT variable and INT selector");
        tokens.HRAPL_Require("=");
    }
    HRAPL_Expression(tokens, program, command.expr);
    if (command.kind == Kind::wait && tokens.HRAPL_Accept(","))
        HRAPL_Expression(tokens, program, command.timeout);
    return command;
}

void HRAPL_Statements(Tokens& tokens, const Program& program, bool& has_move,
                std::size_t number, Line& line, unsigned inline_depth = 0);

bool HRAPL_InlineIf(const Tokens& tokens, const Program& program) {
    if (tokens.HRAPL_Peek() != "IF") return false;
    auto probe = tokens;
    probe.HRAPL_Take();
    std::vector<Operand> condition;
    HRAPL_Expression(probe, program, condition);
    probe.HRAPL_Accept(";");
    return !probe.HRAPL_AtEnd();
}

void HRAPL_AppendInlineIf(Tokens& tokens, const Program& program, bool& has_move,
                      std::size_t number, Line& line, unsigned inline_depth) {
    if (inline_depth >= 128) HRAPL_Invalid("IF nesting exceeds 128");
    tokens.HRAPL_Require("IF");
    std::vector<std::size_t> exits;
    do {
        const auto condition = line.commands.size();
        auto& branch = line.commands.emplace_back(Command{Kind::skip_if_false});
        branch.source_line = number;
        HRAPL_Expression(tokens, program, branch.expr);
        tokens.HRAPL_Accept(";");
        HRAPL_Statements(tokens, program, has_move, number, line, inline_depth + 1);
        if (line.commands.size() == condition + 1) HRAPL_Invalid("expected inline IF body");
        if (tokens.HRAPL_Peek() == "ELSEIF" || tokens.HRAPL_Peek() == "ELSE") {
            exits.push_back(line.commands.size());
            line.commands.push_back({Kind::skip, 0, {}, number});
        }
        line.commands[condition].arg = line.commands.size();
    } while (tokens.HRAPL_Accept("ELSEIF"));
    if (tokens.HRAPL_Accept("ELSE")) {
        tokens.HRAPL_Accept(";");
        const auto start = line.commands.size();
        HRAPL_Statements(tokens, program, has_move, number, line, inline_depth + 1);
        if (line.commands.size() == start) HRAPL_Invalid("expected inline ELSE body");
    }
    tokens.HRAPL_Require("END");
    for (const auto exit : exits) line.commands[exit].arg = line.commands.size();
}

void HRAPL_Statements(Tokens& tokens, const Program& program, bool& has_move,
                std::size_t number, Line& line, unsigned inline_depth) {
    do {
        const auto head = tokens.HRAPL_Peek();
        if (inline_depth && (head == "ELSEIF" || head == "ELSE" || head == "END")) return;
        if (head == "IF") {
            HRAPL_AppendInlineIf(tokens, program, has_move, number, line, inline_depth);
            continue;
        }
        auto command = HRAPL_Statement(tokens, program, has_move);
        command.source_line = number;
        line.commands.push_back(std::move(command));
    } while (tokens.HRAPL_Accept(";") && !tokens.HRAPL_AtEnd());
}

bool HRAPL_ControlStatement(std::string_view head) {
    return head == "IF" || head == "ELSE" || head == "ELSEIF" || head == "WHILE"
        || head == "LOOP" || head == "SWITCH" || head == "CASE" || head == "DEFAULT" || head == "END";
}

void HRAPL_BlockControl(Tokens& tokens, Program& program, Line& group, std::vector<Block>& scopes,
                   std::size_t number, bool& has_move) {
    const auto keyword = tokens.HRAPL_Take();
    const auto append = [&](Command command) {
        command.source_line = number;
        group.commands.push_back(std::move(command));
    };
    if (keyword == "IF" || keyword == "WHILE" || keyword == "LOOP" || keyword == "SWITCH") {
        const auto kind = keyword == "IF" ? "IF" : keyword == "WHILE" ? "WHILE"
                        : keyword == "LOOP" ? "LOOP" : "SWITCH";
        scopes.push_back({kind, group.commands.size()});
        append(HRAPL_ControlEntry(keyword, tokens, program, true));
    } else {
        if (scopes.empty()) HRAPL_Invalid("unexpected " + std::string(keyword) + " in BLOCK");
        auto& scope = scopes.back();
        if (keyword == "ELSEIF" || keyword == "ELSE") {
            if (scope.kind != "IF") HRAPL_Invalid(std::string(keyword) + " without matching IF in BLOCK");
            scope.exits.push_back(group.commands.size());
            append({Kind::skip});
            group.commands[scope.pc].arg = group.commands.size();
            scope.pc = group.commands.size();
            if (keyword == "ELSEIF") append(HRAPL_ControlEntry("IF", tokens, program, true));
            else scope.kind = "ELSE";
        } else if (keyword == "CASE" || keyword == "DEFAULT") {
            HRAPL_SwitchCase(keyword, tokens, program, scope, group.commands[scope.pc], group.commands.size());
            tokens.HRAPL_Accept(";");
            if (!tokens.HRAPL_AtEnd()) HRAPL_Statements(tokens, program, has_move, number, group);
        } else if (scope.kind == "SWITCH" && scope.case_open) {
            scope.exits.push_back(group.commands.size());
            append({Kind::skip});
            scope.case_open = false;
        } else {
            if (scope.kind == "WHILE") append({Kind::repeat_block, scope.pc});
            if (scope.kind == "LOOP") {
                Command repeat{Kind::loop_next, scope.pc + 1};
                repeat.local_target = true;
                repeat.loop_slot = group.commands[scope.pc].loop_slot;
                append(std::move(repeat));
            }
            if (scope.kind != "ELSE" && !scope.has_default)
                group.commands[scope.pc].arg = group.commands.size();
            for (const auto exit : scope.exits) group.commands[exit].arg = group.commands.size();
            scopes.pop_back();
        }
    }
    tokens.HRAPL_Accept(";");
    if (!tokens.HRAPL_AtEnd()) HRAPL_Invalid("unexpected token after " + std::string(keyword) + " in BLOCK");
}

std::size_t HRAPL_AddFastCell(Program& program, FastFunction& function, const std::string& name,
                          bool integer, bool reference = false) {
    HRAPL_CheckIdentifierName(name);
    const auto slot = program.variables.size();
    if (!program.fast_scope.emplace(name, slot).second) HRAPL_Invalid("duplicate FASTCALL local: " + name);
    Variable variable{name, integer};
    variable.hidden_from_buffer = true;
    if (reference) variable.fast_reference = program.fast_reference_cells++;
    HRAPL_AddVariable(program, std::move(variable), 1);
    function.cells.push_back(slot);
    return slot;
}

void HRAPL_FastSignature(Tokens& tokens, Program& program, std::size_t number, const std::string& source) {
    const auto type = tokens.HRAPL_Take();
    const auto result = type == "INT" ? FastType::integer : type == "REAL" ? FastType::real : FastType::nothing;
    tokens.HRAPL_Require("FASTCALL");
    const std::string name(tokens.HRAPL_Take());
    tokens.HRAPL_Require("(");
    std::vector<FastParameter> parameters;
    std::vector<std::string> names;
    std::size_t value_parameters = 0;
    if (!tokens.HRAPL_Accept(")")) {
        do {
            const auto parameter = tokens.HRAPL_Take();
            if (parameter != "INT" && parameter != "REAL")
                HRAPL_Invalid("FASTCALL parameters must be scalar INT or REAL");
            const auto reference = tokens.HRAPL_Accept("REF");
            const std::string parameter_name(tokens.HRAPL_Take());
            HRAPL_CheckIdentifierName(parameter_name);
            if (tokens.HRAPL_Peek() == "(") HRAPL_Invalid("FASTCALL array parameters are unsupported");
            if (std::find(names.begin(), names.end(), parameter_name) != names.end())
                HRAPL_Invalid("duplicate FASTCALL parameter: " + parameter_name);
            names.push_back(parameter_name);
            parameters.push_back({parameter == "INT", reference});
            value_parameters += !reference;
        } while (tokens.HRAPL_Accept(","));
        tokens.HRAPL_Require(")");
    }
    const bool definition = tokens.HRAPL_Accept("{");
    if (!definition) tokens.HRAPL_Accept(";");
    if (!tokens.HRAPL_AtEnd()) HRAPL_Invalid("unexpected token after FASTCALL signature");
    auto index = HRAPL_FindFastFunction(program, name);
    if (!index) {
        HRAPL_CheckDeclarationName(program, name);
        if (HRAPL_FindFunction(name)) HRAPL_Invalid("FASTCALL name conflicts with a built-in function: " + name);
        index = program.fast_functions.size();
        program.fast_functions.push_back({name, result, parameters, value_parameters, {}, {}, number});
    }
    auto& function = program.fast_functions[*index];
    if (function.result != result || function.parameters != parameters)
        HRAPL_Invalid("FASTCALL signature does not match its declaration: " + name);
    if (!definition) return;
    if (function.defined) HRAPL_Invalid("duplicate FASTCALL definition: " + name);
    program.lines.push_back({number, source, {{Kind::fast_header, *index, {}, number}}});
    program.active_fast_function = index;
    function.body.number = number;
    for (std::size_t i = 0; i < names.size(); ++i)
        HRAPL_AddFastCell(program, function, names[i], parameters[i].integer, parameters[i].reference);
}

void HRAPL_FastBody(Tokens& tokens, Program& program, std::vector<Block>& scopes, std::size_t number) {
    auto& function = program.fast_functions[*program.active_fast_function];
    auto& body = function.body;
    const auto head = tokens.HRAPL_Peek();
    if (tokens.HRAPL_Accept("}")) {
        tokens.HRAPL_Accept(";");
        if (!tokens.HRAPL_AtEnd()) HRAPL_Invalid("unexpected token after FASTCALL definition");
        if (!scopes.empty()) HRAPL_Invalid("unclosed IF in FASTCALL definition");
        if (std::none_of(body.commands.begin(), body.commands.end(), [](const Command& command) {
                return command.kind == Kind::ret;
            })) HRAPL_Invalid("FASTCALL requires RET");
        function.defined = true;
        program.active_fast_function.reset();
        program.fast_scope.clear();
        return;
    }
    const auto first = body.commands.size();
    bool has_move = false;
    if (head == "INT" || head == "REAL") {
        tokens.HRAPL_Take();
        do {
            const std::string name(tokens.HRAPL_Take());
            Command command{Kind::assign, HRAPL_AddFastCell(program, function, name, head == "INT"), {}, number};
            if (tokens.HRAPL_Peek() == "(") HRAPL_Invalid("FASTCALL locals must be scalar INT or REAL");
            if (tokens.HRAPL_Accept("=")) HRAPL_Expression(tokens, program, command.expr);
            else command.expr.push_back({Op::literal, 0});
            body.commands.push_back(std::move(command));
        } while (tokens.HRAPL_Accept(","));
        if (tokens.HRAPL_Accept(";") && !tokens.HRAPL_AtEnd()) HRAPL_Statements(tokens, program, has_move, number, body);
    } else if (HRAPL_ControlStatement(head) && !HRAPL_InlineIf(tokens, program)) {
        if (head != "IF" && head != "ELSEIF" && head != "ELSE" && head != "END")
            HRAPL_Invalid("unsupported control structure in FASTCALL: " + std::string(head));
        HRAPL_BlockControl(tokens, program, body, scopes, number, has_move);
    } else {
        HRAPL_Statements(tokens, program, has_move, number, body);
    }
    if (!tokens.HRAPL_AtEnd()) HRAPL_Invalid("unexpected token after FASTCALL statement");
    for (auto i = first; i < body.commands.size(); ++i) {
        const auto& command = body.commands[i];
        if (command.kind == Kind::assign) {
            const auto& target = program.variables[command.arg];
            if (!target.dimensions.empty() || target.string_capacity || !command.bit_index.empty())
                HRAPL_Invalid("FASTCALL assignment requires a numeric scalar target");
        } else if (command.kind != Kind::ret && command.kind != Kind::invoke
                   && command.kind != Kind::skip && command.kind != Kind::skip_if_false) {
            HRAPL_Invalid("unsupported statement in FASTCALL: " + std::string(head));
        }
    }
}
#include "routines.inc"
} // namespace

std::string HRAPL_Uppercase(std::string_view text) {
    std::string result(text);
    for (char& ch : result) {
        if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
    }
    return result;
}

double HRAPL_ParseNumber(std::string_view text) {
    if (text.size() == 3 && text.front() == '\'' && text.back() == '\'') {
        const auto character = static_cast<unsigned char>(text[1]);
        if (character >= 128) HRAPL_Invalid("character constant must be ASCII");
        return character;
    }
    const auto prefix = text.substr(0, 2);
    const bool hexadecimal = prefix == "0X" || prefix == "0x";
    if (hexadecimal || prefix == "0B" || prefix == "0b") {
        std::uint32_t word = 0;
        const auto end = text.data() + text.size();
        const auto result = std::from_chars(text.data() + 2, end, word, hexadecimal ? 16 : 2);
        if (result.ec != std::errc{} || result.ptr != end)
            HRAPL_Invalid("invalid 32-bit integer constant: " + std::string(text));
        return word >= 0x80000000u ? static_cast<double>(word) - 4294967296.0 : word;
    }
    std::istringstream input{std::string(text)};
    input.imbue(std::locale::classic());
    double value = 0;
    if (!(input >> std::noskipws >> value) || input.peek() != std::char_traits<char>::eof()
        || !std::isfinite(value))
        HRAPL_Invalid("invalid binary64 number: " + std::string(text));
    return value;
}

double HRAPL_ConvertValue(double value, bool integer) {
    if (!std::isfinite(value)) HRAPL_Invalid("non-finite value");
    if (!integer) return value;
    value = std::trunc(value);
    if (value < -2147483648.0 || value > 2147483647.0) HRAPL_Invalid("INT overflow");
    return value;
}

std::string HRAPL_ReadFile(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) HRAPL_Invalid("cannot open " + path.u8string());
    std::ostringstream contents;
    contents << input.rdbuf();
    if (input.bad()) HRAPL_Invalid("cannot read " + path.u8string());
    return contents.str();
}

std::size_t Program::HRAPL_Slot(std::string_view name) const {
    const auto key = HRAPL_Uppercase(name);
    if (const auto* variable = HRAPL_FindVariable(key))
        return static_cast<std::size_t>(variable - variables.data());
    HRAPL_Invalid("unknown variable: " + key);
}

const Variable* Program::HRAPL_FindVariable(std::string_view name) const {
    if (!fast_scope.empty()) {
        const auto cell = fast_scope.find(name);
        if (cell != fast_scope.end()) return &variables[cell->second];
    }
    for (const auto& variable : variables) {
        if (!variable.hidden_from_buffer && variable.name == name) return &variable;
    }
    return nullptr;
}

Program HRAPL_Compile(std::string_view source, std::size_t token_limit,
                      std::string_view declarations, std::string_view terminal)
{
    if (!token_limit) HRAPL_Invalid("token limit must be positive");
    if (source.substr(0, 3) == "\xEF\xBB\xBF") source.remove_prefix(3);
    if (declarations.substr(0, 3) == "\xEF\xBB\xBF") declarations.remove_prefix(3);
    bool in_d = !declarations.empty() || !terminal.empty();
    bool d_stopped = false;
    std::size_t inherited = 0;
    std::istringstream input{std::string(in_d ? declarations : source)};
    std::vector<Block> blocks;
    std::vector<Block> fast_scopes;
    Program program;
    std::map<std::string, std::size_t> labels;
    auto& structures = program.structures;
    std::string struct_name;
    bool methods_started = false;
    Program* struct_fields = nullptr;
    std::size_t struct_line = 0;
    std::optional<Line> group;
    std::vector<Block> group_scopes;
    std::size_t autoroutine_line = 0;
    std::size_t group_tokens = 0;
    bool group_has_move = false;
    std::string raw;
    std::size_t number = 0;
    for (;;) {
        if (!std::getline(input, raw)) {
            if (!in_d) break;
            if (struct_fields || program.active_fast_function || program.active_routine || group || !blocks.empty())
                HRAPL_Invalid("D-Buffer line " + std::to_string(number) + ": incomplete declaration");
            // 文件末尾的 STOP 只结束 D-Buffer 文件，不影响宿主另行登记的全局声明。
            if (!terminal.empty()) {
                input.clear();
                input.str(std::string(terminal));
                terminal = {};
                d_stopped = false;
                continue;
            }
            program.declaration_end = program.entry = program.lines.size();
            for (const auto& f : program.routines)
                if (!f.entry) HRAPL_Invalid("D-Buffer line " + std::to_string(f.declaration) + ": undefined function " + f.name);
            for (const auto& f : program.fast_functions)
                if (!f.defined) HRAPL_Invalid("D-Buffer line " + std::to_string(f.declaration_line) + ": undefined FASTCALL " + f.name);
            HRAPL_HideDBufferLocals(program);
            inherited = program.variables.size();
            in_d = false;
            number = 0;
            input.clear();
            input.str(std::string(source));
            continue;
        }
        ++number;
        if (!raw.empty() && raw.back() == '\r') raw.pop_back();
        try {
            Tokens tokens(raw, token_limit);
            auto head = tokens.HRAPL_Peek();
            if (tokens.HRAPL_AtEnd()) continue;
            if (in_d && d_stopped) HRAPL_Invalid("STOP must be the last statement in D-Buffer");
            if (number > std::numeric_limits<unsigned>::max())
                HRAPL_Invalid("source line number too large");
            if (program.active_fast_function) {
                HRAPL_FastBody(tokens, program, fast_scopes, number);
                continue;
            }
            if (program.active_routine) {
                if (tokens.HRAPL_Accept("}")) {
                    tokens.HRAPL_Accept(";");
                    if (!tokens.HRAPL_AtEnd() || !blocks.empty() || group) HRAPL_Invalid("unclosed function block");
                    program.lines.push_back({number, raw, {{Kind::missing_return, 0, {}, number}}});
                    const auto entry = program.routines[*program.active_routine].entry;
                    for (auto pc = entry; pc < program.lines.size(); ++pc) program.lines[pc].function_body = true;
                    auto& header = program.lines[entry - 1].commands.front();
                    header.kind = Kind::jump;
                    header.arg = program.lines.size();
                    if (program.entry == entry - 1) program.entry = header.arg;
                    program.active_routine.reset();
                    program.fast_scope.clear();
                    program.local_types.clear();
                    continue;
                }
                if (head == "INT" || head == "REAL") {
                    if (group) HRAPL_Invalid("local declaration inside BLOCK");
                    tokens.HRAPL_Take();
                    Line local{number, raw};
                    do {
                        const std::string id(tokens.HRAPL_Take());
                        HRAPL_CheckIdentifierName(id);
                        const auto slot = HRAPL_RoutineCell(program, Variable{id, head == "INT"}, false);
                        Command init{Kind::assign, slot, {}, number};
                        if (tokens.HRAPL_Accept("=")) HRAPL_Expression(tokens, program, init.expr);
                        else init.expr.push_back({Op::literal, 0});
                        local.commands.push_back(std::move(init));
                    } while (tokens.HRAPL_Accept(","));
                    tokens.HRAPL_Accept(";");
                    if (!tokens.HRAPL_AtEnd()) HRAPL_Invalid("expected scalar function local");
                    program.lines.push_back(std::move(local));
                    continue;
                }
                if (head == "ON" || head == "STRUCT" || head == "AXISDEF" || HRAPL_DeclarationType(head)
                    || tokens.HRAPL_Peek(1) == ":" || structures.count(std::string(head)))
                    HRAPL_Invalid("invalid declaration in function");
            }
            if ((head == "INT" || head == "REAL" || head == "VOID") && tokens.HRAPL_Peek(1) == "FASTCALL") {
                if (group || struct_fields || !blocks.empty() || autoroutine_line)
                    HRAPL_Invalid("FASTCALL must be declared and defined at buffer scope");
                HRAPL_FastSignature(tokens, program, number, raw);
                continue;
            }
            const auto param = tokens.HRAPL_Peek(3);
            if (!program.active_routine && (head == "INT" || head == "REAL" || head == "VOID")
                && (tokens.HRAPL_Peek(2) == ":" || (tokens.HRAPL_Peek(2) == "("
                    && (param == ")" || param == "INT" || param == "REAL" || structures.count(std::string(param)))))) {
                if (group || !blocks.empty() || autoroutine_line) HRAPL_Invalid("unexpected function signature");
                if (struct_fields) methods_started = true;
                HRAPL_RoutineSignature(tokens, program, number, raw, struct_fields ? struct_name : "");
                continue;
            }
            if (struct_fields && !program.active_routine) {
                tokens.HRAPL_Take();
                if (head == "}") {
                    tokens.HRAPL_Accept(";");
                    if (!tokens.HRAPL_AtEnd() || struct_fields->variables.empty())
                        HRAPL_Invalid("expected closing brace after STRUCT fields");
                    struct_fields = nullptr;
                } else if (methods_started) HRAPL_Invalid("fields must precede STRUCT methods");
                else if (head == "INT" || head == "REAL" || head == "STRING") {
                    HRAPL_Declaration(head, tokens, *struct_fields, program, true);
                } else {
                    const auto member = structures.find(std::string(head));
                    if (member == structures.end() || &member->second == struct_fields)
                        HRAPL_Invalid("invalid STRUCT field type: " + std::string(head));
                    HRAPL_DeclareStruct(tokens, *struct_fields, member->second, program, head);
                }
                continue;
            }
            if (head == "STRUCT") {
                if (group || !blocks.empty()) HRAPL_Invalid("STRUCT is only allowed at buffer scope");
                tokens.HRAPL_Take();
                const std::string name(tokens.HRAPL_Take());
                tokens.HRAPL_Require("{");
                if (!tokens.HRAPL_AtEnd() || !std::regex_match(name, identifier_pattern))
                    HRAPL_Invalid("expected STRUCT name {");
                for (const auto keyword : keywords)
                    if (name == keyword) HRAPL_Invalid("reserved STRUCT name: " + name);
                const auto [type, inserted] = structures.try_emplace(name);
                if (!inserted) HRAPL_Invalid("duplicate STRUCT: " + name);
                struct_fields = &type->second;
                struct_name = name;
                methods_started = false;
                struct_line = number;
                continue;
            }
            const bool global_struct = in_d && head == "GLOBAL";
            const bool persistent_struct = global_struct && tokens.HRAPL_Peek(1) == "STATIC";
            const auto struct_offset = global_struct ? (persistent_struct ? 2 : 1) : 0;
            const auto type = structures.find(std::string(tokens.HRAPL_Peek(struct_offset)));
            if (type != structures.end() && std::regex_match(std::string(tokens.HRAPL_Peek(1)), identifier_pattern)) {
                if (group || !blocks.empty()) HRAPL_Invalid("STRUCT instance is only allowed at buffer scope");
                for (int i = 0; i < struct_offset; ++i) tokens.HRAPL_Take();
                tokens.HRAPL_Take();
                HRAPL_DeclareStruct(tokens, program, type->second, program, type->first, global_struct, persistent_struct);
                continue;
            }
            if (in_d && !program.active_routine) {
                if (tokens.HRAPL_Accept("STOP")) {
                    tokens.HRAPL_Accept(";");
                    if (!tokens.HRAPL_AtEnd()) HRAPL_Invalid("D-Buffer STOP must be on its own line");
                    d_stopped = true;
                    continue;
                }
                if (!HRAPL_DeclarationType(head) && head != "AXISDEF")
                    HRAPL_Invalid("D-Buffer accepts declarations and an optional final STOP only");
            }
            const bool case_label = head == "CASE" || head == "DEFAULT";
            if (!blocks.empty() && blocks.back().kind == "SWITCH" && !blocks.back().case_open
                && !case_label && head != "END")
                HRAPL_Invalid("expected CASE, DEFAULT or END in SWITCH");
            if (tokens.HRAPL_Peek(1) == ":" && !case_label) {
                if (group || !blocks.empty()) HRAPL_Invalid("label is only allowed at buffer scope");
                const std::string name(tokens.HRAPL_Take());
                if (!std::regex_match(name, identifier_pattern)) HRAPL_Invalid("invalid label name");
                if (!labels.emplace(name, program.lines.size()).second) HRAPL_Invalid("duplicate label: " + name);
                tokens.HRAPL_Require(":");
                if (tokens.HRAPL_AtEnd()) continue;
                head = tokens.HRAPL_Peek();
            }
            if (group && head == "END" && group_scopes.empty()) {
                tokens.HRAPL_Take();
                tokens.HRAPL_Accept(";");
                if (!tokens.HRAPL_AtEnd()) HRAPL_Invalid("BLOCK closing END must be on its own line");
                if (group->commands.empty()) HRAPL_Invalid("empty BLOCK");
                program.lines.push_back(std::move(*group));
                group.reset();
                continue;
            }
            if (group) {
                if (tokens.HRAPL_Size() > token_limit - group_tokens)
                    HRAPL_Invalid("BLOCK exceeds configured token budget");
                group_tokens += tokens.HRAPL_Size();
                if (!group_scopes.empty() && group_scopes.back().kind == "SWITCH"
                    && !group_scopes.back().case_open && !case_label && head != "END")
                    HRAPL_Invalid("expected CASE, DEFAULT or END in SWITCH");
                if (HRAPL_ControlStatement(head) && !HRAPL_InlineIf(tokens, program)) {
                    HRAPL_BlockControl(tokens, program, *group, group_scopes, number, group_has_move);
                } else {
                    if (head == "BLOCK" || head == "ON" || HRAPL_DeclarationType(head))
                        HRAPL_Invalid("unsupported declaration or control structure in BLOCK");
                    HRAPL_Statements(tokens, program, group_has_move, number, *group);
                }
                if (!tokens.HRAPL_AtEnd()) HRAPL_Invalid("unexpected token: " + std::string(tokens.HRAPL_Peek()));
                group->source += "\n" + raw;
                continue;
            }
            if (head == "BLOCK") {
                tokens.HRAPL_Take();
                tokens.HRAPL_Accept(";");
                if (!tokens.HRAPL_AtEnd()) HRAPL_Invalid("BLOCK must be on its own line");
                group.emplace(Line{number, raw});
                group_tokens = 0;
                group_has_move = false;
                continue;
            }
            if (HRAPL_DeclarationType(head)) {
                tokens.HRAPL_Take();
                HRAPL_Declaration(head, tokens, program, program, false, in_d, inherited);
                continue;
            }
            if (head == "AXISDEF") {
                if (!blocks.empty()) HRAPL_Invalid("AXISDEF is only allowed at buffer scope");
                tokens.HRAPL_Take();
                do {
                    const std::string name(tokens.HRAPL_Take());
                    HRAPL_CheckDeclarationName(program, name);
                    if (labels.count(name)) HRAPL_Invalid("axis alias conflicts with a label: " + name);
                    tokens.HRAPL_Require("=");
                    const auto axis = HRAPL_ConstantValue(tokens, program);
                    if (axis < 0 || axis > 63 || std::trunc(axis) != axis) HRAPL_Invalid("expected axis 0..63");
                    program.constants.emplace(name, Constant{axis, true});
                } while (tokens.HRAPL_Accept(","));
                tokens.HRAPL_Accept(";");
                if (!tokens.HRAPL_AtEnd()) HRAPL_Invalid("unexpected token after AXISDEF");
                continue;
            }

            Line line{number, raw};
            if (head == "ON") {
                if (!blocks.empty() || autoroutine_line) HRAPL_Invalid("ON must be at buffer scope");
                tokens.HRAPL_Take();
                Autoroutine autoroutine{program.lines.size(), {}};
                HRAPL_Expression(tokens, program, autoroutine.condition);
                for (const auto& term : autoroutine.condition) {
                    if (term.op == Op::routine_call) HRAPL_Invalid("ON condition cannot suspend");
                    if (term.strings) {
                        HRAPL_ValidateDisplayStrings(term.strings->left);
                        HRAPL_ValidateDisplayStrings(term.strings->right);
                    }
                }
                program.autoroutines.push_back(std::move(autoroutine));
                line.commands.push_back({Kind::autoroutine_header, 0, {}, number});
                tokens.HRAPL_Accept(";");
                autoroutine_line = number;
            } else if (HRAPL_ControlStatement(head) && !HRAPL_InlineIf(tokens, program)) {
                tokens.HRAPL_Take();
                auto command = HRAPL_Structure(head, tokens, program, blocks, line);
                command.source_line = number;
                line.commands.push_back(std::move(command));
                tokens.HRAPL_Accept(";");
                if ((head == "CASE" || head == "DEFAULT") && !tokens.HRAPL_AtEnd()) {
                    bool has_move = false;
                    HRAPL_Statements(tokens, program, has_move, number, line);
                }
            } else {
                bool has_move = false;
                HRAPL_Statements(tokens, program, has_move, number, line);
                if (autoroutine_line && blocks.empty() && line.commands.back().kind == Kind::ret)
                    autoroutine_line = 0;
            }
            if (!tokens.HRAPL_AtEnd()) HRAPL_Invalid("unexpected token: " + std::string(tokens.HRAPL_Peek()));
            program.lines.push_back(std::move(line));
        } catch (const std::runtime_error& error) {
            HRAPL_Invalid(std::string(in_d ? "D-Buffer line " : "line ") + std::to_string(number) + ": " + error.what());
        }
    }
    if (program.active_fast_function) {
        const auto number = program.fast_functions[*program.active_fast_function].body.number;
        HRAPL_Invalid("line " + std::to_string(number) + ": unclosed FASTCALL definition");
    }
    for (const auto& function : program.fast_functions) {
        if (!function.defined)
            HRAPL_Invalid("line " + std::to_string(function.declaration_line) + ": undefined FASTCALL function " + function.name);
    }
    if (struct_fields) HRAPL_Invalid("line " + std::to_string(struct_line) + ": unclosed STRUCT");
    if (autoroutine_line) HRAPL_Invalid("line " + std::to_string(autoroutine_line) + ": ON requires RET");
    if (group) HRAPL_Invalid("line " + std::to_string(group->number) + ": unclosed BLOCK");
    if (!blocks.empty())
        HRAPL_Invalid("line " + std::to_string(program.lines[blocks.back().pc].number) + ": unclosed block");
    if (program.active_routine) HRAPL_Invalid("line " + std::to_string(number) + ": unclosed function");
    for (const auto& f : program.routines)
        if (!f.entry) HRAPL_Invalid("line " + std::to_string(f.declaration) + ": undefined function " + f.name);
    if (program.lines.size() == program.entry) HRAPL_Invalid("no executable lines");
    for (auto& line : program.lines) {
        if (!program.routines.empty()) {
            try { HRAPL_LowerCalls(program, line); }
            catch (const std::runtime_error& e) {
                HRAPL_Invalid("line " + std::to_string(line.number) + ": " + e.what());
            }
        }
        for (auto& command : line.commands) {
            if (command.kind == Kind::matrix)
                program.matrix_workspace = std::max(program.matrix_workspace, HRAPL_MatrixWorkspace(command, program));
            if (command.kind == Kind::display)
                program.display_workspace = std::max(program.display_workspace, HRAPL_DisplayWorkspace(command.display));
            if (command.label.empty()) continue;
            const auto target = labels.find(command.label);
            if (target == labels.end() || target->second >= program.lines.size())
                HRAPL_Invalid("line " + std::to_string(command.source_line) + ": unresolved label: " + command.label);
            command.arg = target->second;
        }
    }
    program.labels = std::move(labels);
    return program;
}

} // namespace acspl
