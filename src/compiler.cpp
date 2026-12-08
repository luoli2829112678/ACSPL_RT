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
const AxisCommand* STEE_FindAxisCommand(std::string_view name) {
    for (const auto& command : axis_commands)
        if (name == command.name) return &command;
    return nullptr;
}
std::optional<MatrixOperation> STEE_FindMatrixOperation(std::string_view name) {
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
[[noreturn]] void STEE_Invalid(const std::string& error) {
    throw std::runtime_error(error);
}

class Tokens {
public:
    Tokens(std::string_view line, std::size_t limit) : line_(line) {
        const auto code = STEE_Uppercase(line);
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
                STEE_Invalid("unexpected character at column " + std::to_string(cursor - code.cbegin() + 1));
            const auto start = static_cast<std::size_t>(cursor - code.cbegin());
            const auto length = static_cast<std::size_t>(match.length());
            auto value = *cursor == '\'' || *cursor == '"'
                ? std::string(line.substr(start, length)) : match.str();
            values_.push_back({std::move(value), start, start + length});
            if (values_.size() > limit) STEE_Invalid("line exceeds configured token budget");
            cursor = match[0].second;
        }
    }

    std::string_view STEE_Peek(std::size_t offset = 0) const {
        return pos_ + offset < values_.size() ? std::string_view(values_[pos_ + offset].value) : std::string_view{};
    }

    std::string_view STEE_Take() {
        if (STEE_Peek().empty()) STEE_Invalid("unexpected end of line");
        return values_[pos_++].value;
    }

    bool STEE_Accept(std::string_view token) {
        if (STEE_Peek() != token) return false;
        ++pos_;
        return true;
    }

    void STEE_Require(std::string_view token) {
        if (!STEE_Accept(token)) STEE_Invalid("expected '" + std::string(token) + "'");
    }

    bool STEE_AtEnd() const { return STEE_Peek().empty(); }
    std::size_t STEE_Size() const { return values_.size(); }
    std::size_t STEE_Position() const { return pos_; }
    void STEE_Rewind(std::size_t position) { pos_ = position; }
    std::string_view STEE_SourceSince(std::size_t first) const {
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

void STEE_Expression(Tokens& tokens, const Program& program, std::vector<Operand>& out,
                int minimum = 1, unsigned depth = 0);
bool STEE_IntegerExpression(const Program& program, const std::vector<Operand>& expr);

std::optional<array_ops::Operation> STEE_ArrayFunction(std::string_view name) {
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

void STEE_ArrayCall(std::string_view name, array_ops::Operation operation, Tokens& tokens,
                const Program& program, std::vector<Operand>& out, unsigned depth, bool statement_call) {
    using O = array_ops::Operation;
    const auto parse_array = [&] {
        const auto slot = program.STEE_Slot(tokens.STEE_Take());
        const auto& array = program.variables[slot];
        if (array.string_capacity || array.dimensions.empty() || array.dimensions.size() > 2)
            STEE_Invalid(std::string(name) + " requires a one- or two-dimensional numeric array");
        return slot;
    };
    Operand operand{Op::array_call};
    auto& call = operand.array;
    call.operation = operation;
    if ((operation == O::copy || operation == O::fill) && !statement_call)
        STEE_Invalid(std::string(name) + " must be used as a statement");
    if (operation == O::fill) {
        STEE_Expression(tokens, program, out, 1, depth + 1);
        call.argc = 1;
        tokens.STEE_Require(",");
    }
    call.source = parse_array();
    if (operation == O::copy) {
        tokens.STEE_Require(",");
        call.destination = parse_array();
    }
    const auto index_start = call.argc;
    while (tokens.STEE_Accept(",")) {
        STEE_Expression(tokens, program, out, 1, depth + 1);
        ++call.argc;
    }
    tokens.STEE_Require(")");
    const auto& input = program.variables[call.source];
    const auto rank = input.dimensions.size();
    const auto index_count = call.argc - index_start;
    if (operation == O::shift && (rank != 1 || input.integer || input.dimensions[0] > 10000))
        STEE_Invalid("DSHIFT requires a one-dimensional REAL array of at most 10000 elements");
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
    if (!valid) STEE_Invalid("invalid argument count for " + std::string(name));
    out.push_back(std::move(operand));
}

std::optional<std::size_t> STEE_FindFastFunction(const Program& program, std::string_view name) {
    for (std::size_t i = 0; i < program.fast_functions.size(); ++i) {
        if (program.fast_functions[i].name == name) return i;
    }
    return {};
}

void STEE_FunctionCall(std::string_view name, Tokens& tokens, const Program& program,
                   std::vector<Operand>& out, unsigned depth, bool statement_call = false) {
    if (const auto operation = STEE_ArrayFunction(name)) {
        if (program.active_fast_function) STEE_Invalid("array function calls are unsupported inside FASTCALL");
        STEE_ArrayCall(name, *operation, tokens, program, out, depth, statement_call);
        return;
    }
    const auto fast = STEE_FindFastFunction(program, name);
    if (fast && program.active_fast_function) STEE_Invalid("FASTCALL cannot call a user-defined function");
    const auto* script = fast ? &program.fast_functions[*fast] : nullptr;
    if (script && !statement_call && script->result == FastType::nothing)
        STEE_Invalid("VOID function cannot be used in an expression: " + std::string(name));
    const auto* function = STEE_FindFunction(name);
    if (!fast && !function) STEE_Invalid("unknown function: " + std::string(name));
    const auto expected = script ? script->parameters.size() : function->arity;
    std::size_t arity = 0;
    std::vector<std::size_t> references;
    if (!tokens.STEE_Accept(")")) {
        do {
            if (script && arity < expected && script->parameters[arity].reference) {
                const auto* variable = program.STEE_FindVariable(tokens.STEE_Take());
                if (!variable || !variable->dimensions.empty() || variable->string_capacity
                    || variable->integer != script->parameters[arity].integer
                    || (tokens.STEE_Peek() != "," && tokens.STEE_Peek() != ")"))
                    STEE_Invalid("FASTCALL REF requires a named scalar argument of the declared type");
                references.push_back(static_cast<std::size_t>(variable - program.variables.data()));
            } else {
                STEE_Expression(tokens, program, out, 1, depth + 1);
            }
            ++arity;
        } while (tokens.STEE_Accept(","));
        tokens.STEE_Require(")");
    }
    if (arity != expected) STEE_Invalid(std::string(name) + " expects " + std::to_string(expected) + " arguments");
    if (fast) {
        Operand call{Op::fast_call, 0, *fast};
        if (!references.empty())
            call.fast_references = std::make_shared<const std::vector<std::size_t>>(std::move(references));
        out.push_back(std::move(call));
    } else {
        out.push_back({Op::call, 0, 0, function});
    }
}

std::pair<std::string_view, std::string_view> split_axis_suffix(std::string_view atom) {
    const auto last = atom.find_last_not_of("0123456789");
    if (last == std::string_view::npos) return {atom, {}};
    return {atom.substr(0, last + 1), atom.substr(last + 1)};
}

double STEE_AxisSuffixIndex(std::string_view suffix) {
    std::uint32_t axis = 0;
    const auto end = suffix.data() + suffix.size();
    const auto parsed = std::from_chars(suffix.data(), end, axis);
    if (parsed.ec != std::errc{} || parsed.ptr != end || axis > ACSPLAxisMaxIndex)
        STEE_Invalid("expected axis 0..63");
    return axis;
}

bool STEE_CompactAxisRead(std::string_view atom, std::vector<Operand>& out) {
    const auto [name, suffix] = split_axis_suffix(atom);
    if (suffix.empty()) return false;
    const auto* function = STEE_FindFunction(name);
    if (!function || !function->axis_variable) return false;
    out.push_back({Op::literal, STEE_AxisSuffixIndex(suffix)});
    out.push_back({Op::call, 0, 0, function});
    return true;
}

std::optional<Constant> STEE_NamedConstant(const Program& program, std::string_view name) {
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
        {"#STO", 18}, {"#HSSINC", 20}
    };
    for (const auto& flag : flags)
        if (flag.first == name) return Constant{static_cast<double>(flag.second), true};
    return {};
}

void STEE_Subscripts(Tokens& tokens, const Program& program, std::size_t count,
                std::vector<std::vector<Operand>>& indices, unsigned depth) {
    for (std::size_t i = 0; i < count; ++i) {
        tokens.STEE_Require("(");
        STEE_Expression(tokens, program, indices.emplace_back(), 1, depth + 1);
        tokens.STEE_Require(")");
    }
}

struct Reference {
    const Variable* variable = nullptr;
    std::vector<std::vector<Operand>> indices;
    std::optional<Constant> bit;
};

Reference STEE_VariableReference(Tokens& tokens, const Program& program, std::string_view atom, unsigned depth) {
    Reference result;
    std::string name;
    auto path = atom;
    for (;;) {
        const auto dot = path.find('.');
        name += path.substr(0, dot);
        const auto instance = program.struct_instances.find(name);
        if (instance == program.struct_instances.end() || program.fast_scope.count(name)) {
            if (dot != std::string_view::npos) name += path.substr(dot);
            break;
        }
        if (dot == std::string_view::npos) {
            STEE_Subscripts(tokens, program, instance->second, result.indices, depth);
            tokens.STEE_Require(".");
            path = tokens.STEE_Take();
        } else {
            if (instance->second) STEE_Invalid("STRUCT array requires a subscript: " + name);
            path.remove_prefix(dot + 1);
        }
        name += ".";
    }
    result.variable = program.STEE_FindVariable(name);
    if (!result.variable) {
        const auto dot = name.rfind('.');
        if (dot != std::string::npos) {
            result.bit = STEE_NamedConstant(program, std::string_view(name).substr(dot + 1));
            if (result.bit) result.variable = program.STEE_FindVariable(std::string_view(name).substr(0, dot));
        }
    }
    if (result.variable) {
        STEE_Subscripts(tokens, program, result.variable->dimensions.size() - result.indices.size(), result.indices, depth);
        if (tokens.STEE_Peek() == "(") STEE_Invalid("too many subscripts for " + result.variable->name);
    } else if (name != atom) {
        STEE_Invalid("unknown STRUCT member: " + name);
    }
    return result;
}

Operand STEE_NumericLiteral(std::string_view token) {
    const auto prefix = token.substr(0, 2);
    const bool integer = token.front() == '\'' || prefix == "0X" || prefix == "0B"
                      || token.find_first_of(".E") == std::string_view::npos;
    return {Op::literal, STEE_ParseNumber(token), 0, nullptr, integer};
}

std::string_view STEE_StringConstant(std::string_view token) {
    if (token.size() < 2 || token.front() != '"' || token.back() != '"')
        STEE_Invalid("expected STRING literal");
    const auto text = token.substr(1, token.size() - 2);
    if (text.size() > max_string_capacity || text.find('\0') != std::string_view::npos)
        STEE_Invalid("STRING literal must contain at most 254 bytes and no null bytes");
    return text;
}

StringExpression STEE_StringExpression(Tokens& tokens, const Program& program, std::string_view atom,
                                   unsigned depth, Reference ref = {}) {
    if (depth >= 128) STEE_Invalid("expression nesting exceeds 128");
    StringExpression result;
    for (;;) {
        if (atom == "(") {
            const auto first = tokens.STEE_Take();
            auto nested = STEE_StringExpression(tokens, program, first, depth + 1);
            for (auto& part : nested) result.push_back(std::move(part));
            tokens.STEE_Require(")");
        } else if (atom.front() == '"') {
            result.push_back({std::string(STEE_StringConstant(atom)), {}, {}});
        } else {
            if (!ref.variable) ref = STEE_VariableReference(tokens, program, atom, depth);
            if (!ref.variable || !ref.variable->string_capacity || ref.bit)
                STEE_Invalid("expected STRING expression");
            const auto slot = static_cast<std::size_t>(ref.variable - program.variables.data());
            result.push_back({{}, slot, std::move(ref.indices)});
        }
        if (!tokens.STEE_Accept("+")) return result;
        atom = tokens.STEE_Take();
        ref = {};
    }
}

void STEE_StringComparison(Tokens& tokens, const Program& program, std::string_view atom,
                       std::vector<Operand>& out, unsigned depth, Reference ref = {}) {
    auto left = STEE_StringExpression(tokens, program, atom, depth, std::move(ref));
    const auto comparison = tokens.STEE_Take();
    if (comparison != "=" && comparison != "<>")
        STEE_Invalid("STRING comparisons require = or <>");
    const auto first = tokens.STEE_Take();
    auto right = STEE_StringExpression(tokens, program, first, depth);
    auto strings = std::make_shared<StringComparison>(StringComparison{
        std::move(left), std::move(right), comparison == "="});
    out.push_back({Op::string_compare, 0, 0, nullptr, true, std::move(strings)});
}

void STEE_BitSpecifier(Tokens& tokens, const Program& program, std::vector<Operand>& out, unsigned depth) {
    const auto suffix = tokens.STEE_Peek();
    if (suffix.empty() || suffix.front() != '.') return;
    tokens.STEE_Take();
    if (suffix == "." && tokens.STEE_Accept("(")) {
        STEE_Expression(tokens, program, out, 1, depth + 1);
        tokens.STEE_Require(")");
        return;
    }
    const auto bit = suffix == "." ? tokens.STEE_Take() : suffix.substr(1);
    if (const auto constant = STEE_NamedConstant(program, bit))
        out.push_back({Op::literal, constant->value, 0, nullptr, constant->integer});
    else
        out.push_back(STEE_NumericLiteral(bit));
}

void STEE_EmitReference(const Program& program, const Reference& reference, bool increment,
                    std::vector<Operand>& out) {
    const auto& variable = *reference.variable;
    if (increment && !variable.integer) STEE_Invalid("++ requires an INT variable");
    for (const auto& index : reference.indices) out.insert(out.end(), index.begin(), index.end());
    const auto slot = static_cast<std::size_t>(&variable - program.variables.data());
    const auto load = variable.dimensions.empty() ? Op::variable : Op::element;
    const auto add_one = variable.dimensions.empty() ? Op::inc_variable : Op::inc_element;
    out.push_back({increment ? add_one : load, 0, slot});
}

std::optional<double> STEE_DimensionProperty(const Program& program, std::string_view name) {
    if (name.size() < 6) return std::nullopt;
    const auto suffix = name.substr(name.size() - 5);
    if (suffix != ".DIM1" && suffix != ".DIM2") return std::nullopt;
    const auto* variable = program.STEE_FindVariable(name.substr(0, name.size() - 5));
    if (!variable) return std::nullopt;
    const auto dimension = suffix == ".DIM1" ? std::size_t{0} : std::size_t{1};
    if (variable->dimensions.size() > dimension)
        return static_cast<double>(variable->dimensions[dimension]);
    return dimension == 0 ? 1.0 : 0.0;
}

void STEE_Expression(Tokens& tokens, const Program& program, std::vector<Operand>& out,
                int minimum, unsigned depth) {
    if (depth >= 128) STEE_Invalid("expression nesting exceeds 128");
    const auto atom = tokens.STEE_Take();
    Reference reference;
    if (atom == "(") {
        STEE_Expression(tokens, program, out, 1, depth + 1);
        tokens.STEE_Require(")");
    } else if (atom == "-" || atom == "+" || atom == "~" || atom == "^") {
        STEE_Expression(tokens, program, out, 6, depth + 1);
        if (atom == "-") out.push_back({Op::neg});
        if (atom == "~") out.push_back({Op::bit_not});
        if (atom == "^") out.push_back({Op::logical_not});
    } else if ((atom.front() >= '0' && atom.front() <= '9') || atom.front() == '.' || atom.front() == '\'') {
        out.push_back(STEE_NumericLiteral(atom));
    } else if (atom.front() == '"') {
        if (minimum > 2) STEE_Invalid("STRING comparison requires parentheses");
        STEE_StringComparison(tokens, program, atom, out, depth);
    } else if (atom == "TIME") {
        out.push_back({Op::time});
    } else if (const auto constant = STEE_NamedConstant(program, atom)) {
        out.push_back({Op::literal, constant->value, 0, nullptr, constant->integer});
    } else if (const auto dimension = STEE_DimensionProperty(program, atom)) {
        out.push_back({Op::literal, *dimension});
    } else if ((reference = STEE_VariableReference(tokens, program, atom, depth)).variable) {
        if (reference.variable->string_capacity) {
            if (minimum > 2) STEE_Invalid("STRING comparison requires parentheses");
            STEE_StringComparison(tokens, program, atom, out, depth, std::move(reference));
        } else {
            const bool increment = !reference.bit && tokens.STEE_Peek().substr(0, 1) != "." && tokens.STEE_Accept("++");
            STEE_EmitReference(program, reference, increment, out);
            if (reference.bit) {
                out.push_back({Op::literal, reference.bit->value, 0, nullptr, reference.bit->integer});
                out.push_back({Op::bit_select});
            }
        }
    } else if (!STEE_CompactAxisRead(atom, out)) {
        if (tokens.STEE_Accept("(")) STEE_FunctionCall(atom, tokens, program, out, depth);
        else out.push_back({Op::variable, 0, program.STEE_Slot(atom)});
    }

    while (tokens.STEE_Peek().substr(0, 1) == ".") {
        STEE_BitSpecifier(tokens, program, out, depth);
        out.push_back({Op::bit_select});
    }
    for (;;) {
        const Operator* op = nullptr;
        for (const auto& candidate : operators) {
            if (candidate.token == tokens.STEE_Peek()) op = &candidate;
        }
        if (!op || op->precedence < minimum) return;
        tokens.STEE_Take();
        STEE_Expression(tokens, program, out, op->precedence + 1, depth + 1);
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

void STEE_AddVariable(Program& program, Variable variable, std::size_t count) {
    if (!variable.fast_local && program.STEE_FindVariable(variable.name)) STEE_Invalid("duplicate variable: " + variable.name);
    if (!variable.fast_local && variable.name.find('.') == std::string::npos) {
        const auto prefix = variable.name + ".";
        for (const auto& existing : program.variables) {
            if (existing.name.compare(0, prefix.size(), prefix) == 0)
                STEE_Invalid("variable conflicts with STRUCT instance: " + variable.name);
        }
    }
    if (count > max_slots - program.storage) STEE_Invalid("buffer variable storage exceeds 1048576 cells");
    variable.base = program.storage;
    program.storage += count;
    program.variables.push_back(std::move(variable));
}

bool STEE_DeclarationType(std::string_view token) {
    return token == "INT" || token == "REAL" || token == "MATRIX" || token == "STRING"
        || token == "LOCAL" || token == "GLOBAL";
}

void STEE_CheckIdentifierName(const std::string& name) {
    if (!std::regex_match(name, identifier_pattern)) STEE_Invalid("invalid declaration name: " + name);
    if ((name != "TPOS" && STEE_FindAxisCommand(name)) || STEE_ArrayFunction(name))
        STEE_Invalid("reserved declaration name: " + name);
    for (const auto word : keywords) {
        if (name == word) STEE_Invalid("reserved declaration name: " + name);
    }
    if (STEE_FindMatrixOperation(name)) STEE_Invalid("reserved declaration name: " + name);
}

void STEE_CheckDeclarationName(const Program& program, const std::string& name) {
    STEE_CheckIdentifierName(name);
    if (program.constants.count(name) || program.STEE_FindVariable(name) || program.struct_instances.count(name)
        || STEE_FindFastFunction(program, name))
        STEE_Invalid("duplicate declaration: " + name);
}

double STEE_ConstantValue(Tokens& tokens, const Program& program) {
    const auto minus = tokens.STEE_Accept("-");
    if (!minus) tokens.STEE_Accept("+");
    const auto token = tokens.STEE_Take();
    const auto existing = program.constants.find(std::string(token));
    const auto value = existing == program.constants.end() ? STEE_ParseNumber(token) : existing->second.value;
    return minus ? -value : value;
}

double STEE_ConstantExpression(Tokens& tokens, const Program& program) {
    std::vector<Operand> values;
    STEE_Expression(tokens, program, values);
    return STEE_EvaluateConstantExpression(values);
}

std::size_t STEE_DeclareDimensions(Tokens& tokens, const Program& program, Variable& variable) {
    std::size_t count = 1;
    while (tokens.STEE_Accept("(")) {
        const auto extent = STEE_ConstantExpression(tokens, program);
        if (extent < 1 || extent > max_slots / count || std::trunc(extent) != extent)
            STEE_Invalid("invalid array extent for " + variable.name);
        const auto size = static_cast<std::size_t>(extent);
        count *= size;
        variable.dimensions.push_back(size);
        tokens.STEE_Require(")");
    }
    return count;
}

void STEE_Initializer(Tokens& tokens, const Program& constants, Program& destination,
                 const Variable& variable, std::size_t dimension, std::size_t& cell) {
    if (dimension == variable.dimensions.size()) {
        if (variable.string_capacity) {
            const auto text = STEE_StringConstant(tokens.STEE_Take());
            if (text.size() > variable.string_capacity) STEE_Invalid("STRING initializer exceeds declared length");
            for (std::size_t i = 0; i < text.size(); ++i)
                destination.initial_values.emplace_back(cell + i, static_cast<unsigned char>(text[i]));
            cell += variable.string_capacity;
            return;
        }
        const auto number = STEE_ConstantValue(tokens, constants);
        const auto value = STEE_ConvertValue(variable.integer ? std::round(number) : number, variable.integer);
        if (value != 0) destination.initial_values.emplace_back(cell, value);
        ++cell;
        return;
    }
    tokens.STEE_Require("(");
    for (std::size_t i = 0; i < variable.dimensions[dimension]; ++i) {
        if (i) tokens.STEE_Require(",");
        STEE_Initializer(tokens, constants, destination, variable, dimension + 1, cell);
    }
    tokens.STEE_Require(")");
}

void STEE_Declaration(std::string_view type, Tokens& tokens, Program& program,
                 const Program& constants, bool field = false) {
    auto scope = type == "GLOBAL" || type == "LOCAL" ? type : std::string_view{};
    if (!scope.empty()) {
        const auto specified = tokens.STEE_Peek();
        type = specified == "INT" || specified == "REAL" || specified == "MATRIX" || specified == "STRING"
             ? tokens.STEE_Take() : std::string_view("INT");
    } else if (tokens.STEE_Peek() == "GLOBAL" || tokens.STEE_Peek() == "LOCAL") {
        scope = tokens.STEE_Take();
    }
    const bool global = scope == "GLOBAL";
    if (field && !scope.empty()) STEE_Invalid("STRUCT fields cannot specify scope");
    if (global && tokens.STEE_Peek() == "STATIC") STEE_Invalid("STATIC requires a D-Buffer");
    const bool is_string = type == "STRING";
    if (type != "INT" && type != "REAL" && type != "MATRIX" && !is_string)
        STEE_Invalid("expected INT, REAL, MATRIX or STRING");
    const auto is_constant = tokens.STEE_Accept("CONST");
    if (field && type == "MATRIX") STEE_Invalid("MATRIX cannot be a STRUCT field");
    if (is_constant && (field || type == "MATRIX" || is_string)) STEE_Invalid("CONST requires a numeric scalar");
    do {
        const std::string name(tokens.STEE_Take());
        STEE_CheckDeclarationName(program, name);
        const auto integer = type == "INT";
        if (is_constant) {
            tokens.STEE_Require("=");
            const auto number = STEE_ConstantExpression(tokens, constants);
            program.constants.emplace(name, Constant{
                STEE_ConvertValue(integer ? std::round(number) : number, integer), integer, global});
            continue;
        }
        Variable variable{name, integer};
        variable.matrix = type == "MATRIX";
        variable.global = global;
        const auto count = STEE_DeclareDimensions(tokens, constants, variable);
        if (variable.matrix && variable.dimensions.size() != 2)
            STEE_Invalid("MATRIX requires two dimensions");
        if (is_string) {
            if (variable.dimensions.empty() || variable.dimensions.size() > 2
                || variable.dimensions.front() > max_string_capacity)
                STEE_Invalid("expected STRING name(length) or STRING name(length)(count), length 1..254");
            variable.string_capacity = variable.dimensions.front();
            variable.dimensions.erase(variable.dimensions.begin());
        }
        std::size_t cell = program.storage;
        STEE_AddVariable(program, std::move(variable), count);
        if (tokens.STEE_Accept("="))
            STEE_Initializer(tokens, constants, program, program.variables.back(), 0, cell);
    } while (tokens.STEE_Accept(","));
    tokens.STEE_Accept(";");
    if (!tokens.STEE_AtEnd()) STEE_Invalid("unexpected token after declaration");
}

void STEE_DeclareStruct(Tokens& tokens, Program& destination, const Program& type, const Program& constants) {
    const std::string instance(tokens.STEE_Take());
    STEE_CheckDeclarationName(destination, instance);
    Variable shape{instance, false};
    const auto instance_count = STEE_DeclareDimensions(tokens, constants, shape);
    if (shape.dimensions.size() > 1) STEE_Invalid("STRUCT arrays require one dimension");
    tokens.STEE_Accept(";");
    if (!tokens.STEE_AtEnd()) STEE_Invalid("expected a single STRUCT instance name");
    destination.struct_instances.emplace(instance, shape.dimensions.size());
    for (const auto& [name, rank] : type.struct_instances)
        destination.struct_instances.emplace(instance + "." + name, rank);
    for (auto field : type.variables) {
        const auto original_base = field.base;
        const auto destination_base = destination.storage;
        field.name = instance + "." + field.name;
        std::size_t field_count = field.string_capacity ? field.string_capacity : 1;
        for (const auto dimension : field.dimensions) field_count *= dimension;
        if (field_count > max_slots / instance_count) STEE_Invalid("buffer variable storage exceeds 1048576 cells");
        field.dimensions.insert(field.dimensions.begin(), shape.dimensions.begin(), shape.dimensions.end());
        STEE_AddVariable(destination, std::move(field), instance_count * field_count);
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

bool STEE_IntegerExpression(const Program& program, const std::vector<Operand>& expr) {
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

Command STEE_ControlEntry(std::string_view keyword, Tokens& tokens, Program& program, bool local) {
    const auto kind = keyword == "LOOP" ? Kind::loop_enter
                    : keyword == "SWITCH" ? Kind::switch_branch
                    : local ? Kind::skip_if_false : Kind::branch;
    Command condition{kind};
    condition.local_target = local;
    STEE_Expression(tokens, program, condition.expr);
    if (kind == Kind::switch_branch && !STEE_IntegerExpression(program, condition.expr))
        STEE_Invalid("SWITCH requires an INT expression");
    if (kind == Kind::loop_enter) condition.loop_slot = program.loop_count++;
    return condition;
}

void STEE_SwitchCase(std::string_view keyword, Tokens& tokens, const Program& program,
                 Block& block, Command& dispatcher, std::size_t target) {
    if (block.kind != "SWITCH") STEE_Invalid(std::string(keyword) + " without matching SWITCH");
    if (keyword == "DEFAULT") {
        if (block.has_default) STEE_Invalid("duplicate DEFAULT");
        block.has_default = true;
        dispatcher.arg = target;
    } else {
        std::vector<Operand> value;
        STEE_Expression(tokens, program, value);
        if (!STEE_IntegerExpression(program, value)) STEE_Invalid("CASE requires an INT constant expression");
        const auto result = STEE_EvaluateConstantExpression(value);
        if (std::trunc(result) != result) STEE_Invalid("CASE requires an INT constant");
        const auto integer = static_cast<std::int32_t>(STEE_ConvertValue(result, true));
        for (const auto& entry : dispatcher.cases)
            if (entry.first == integer) STEE_Invalid("duplicate CASE value");
        dispatcher.cases.emplace_back(integer, target);
    }
    tokens.STEE_Require(":");
    block.case_open = true;
}

Command STEE_Structure(std::string_view keyword, Tokens& tokens, Program& program,
                  std::vector<Block>& blocks, const Line& line) {
    const auto pc = program.lines.size();
    if (keyword == "IF" || keyword == "WHILE" || keyword == "LOOP" || keyword == "SWITCH") {
        auto condition = STEE_ControlEntry(keyword, tokens, program, false);
        // Tokens owns keyword's characters and expires after this line.
        if (keyword == "IF") blocks.push_back({"IF", pc});
        else if (keyword == "WHILE") blocks.push_back({"WHILE", pc});
        else if (keyword == "LOOP") blocks.push_back({"LOOP", pc});
        else blocks.push_back({"SWITCH", pc});
        return condition;
    }

    if (blocks.empty()) STEE_Invalid("unexpected " + std::string(keyword));
    if (keyword == "CASE" || keyword == "DEFAULT") {
        auto& block = blocks.back();
        STEE_SwitchCase(keyword, tokens, program, block, program.lines[block.pc].commands.front(), pc);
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
        if (block.kind != "IF") STEE_Invalid(std::string(keyword) + " without matching IF");
        program.lines[block.pc].commands.front().arg = pc + 1;
        block.exits.push_back(pc);
        if (keyword == "ELSE") {
            blocks.push_back({"ELSE", pc, std::move(block.exits)});
            return {Kind::jump};
        }
        Command condition{Kind::branch};
        STEE_Expression(tokens, program, condition.expr);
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

std::string_view STEE_MotionSwitches(std::string_view name) {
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

bool STEE_CommandEnd(std::string_view token) { return token.empty() || token == ";"; }

std::vector<Operand> STEE_AxisExpression(Tokens& tokens, const Program& program) {
    std::vector<Operand> axis;
    STEE_Expression(tokens, program, axis);
    if (axis.size() == 1 && axis.front().op == Op::literal) {
        const auto value = axis.front().number;
        if (value < 0 || value > ACSPLAxisMaxIndex || std::trunc(value) != value)
            STEE_Invalid("expected axis 0..63");
    }
    return axis;
}

void STEE_AxisList(Tokens& tokens, const Program& program, Command& command) {
    const auto* array = program.STEE_FindVariable(tokens.STEE_Peek());
    if (array && array->integer && array->dimensions.size() == 1 && tokens.STEE_Peek(1) != "(") {
        tokens.STEE_Take();
        const auto count = array->dimensions[0];
        if (count > 64 - command.axis_count) STEE_Invalid("too many axes");
        const auto slot = static_cast<std::size_t>(array - program.variables.data());
        for (std::size_t i = 0; i < count; ++i)
            command.axis_values.push_back({{Op::literal, static_cast<double>(i)}, {Op::element, 0.0, slot}});
        command.axis_count += count;
        return;
    }
    const bool grouped = tokens.STEE_Accept("(");
    do {
        command.axis_values.push_back(STEE_AxisExpression(tokens, program));
        if (++command.axis_count > 64) STEE_Invalid("too many axes");
    } while (grouped && tokens.STEE_Accept(","));
    if (grouped) tokens.STEE_Require(")");
}

bool STEE_JogDirections(Tokens& tokens, Command& command) {
    if (tokens.STEE_Peek() != "+" && tokens.STEE_Peek() != "-" && tokens.STEE_Peek() != "++") return false;
    std::size_t count = 0;
    do {
        for (const auto sign : tokens.STEE_Take()) {
            command.axis_values.push_back({{Op::literal, sign == '+' ? 1.0 : -1.0}});
            ++count;
        }
    } while (tokens.STEE_Peek() == "+" || tokens.STEE_Peek() == "-" || tokens.STEE_Peek() == "++");
    if (count != command.axis_count || !STEE_CommandEnd(tokens.STEE_Peek()))
        STEE_Invalid("JOG requires one direction sign per axis");
    return true;
}

void STEE_ValidateAxisArguments(const Command& command, std::string_view name) {
    const auto axes = command.axis_count;
    const auto count = command.axis_values.size() - axes;
    const auto option = [&](char ch) { return (command.axis_switches & STEE_AxisSwitch(ch)) != 0; };
    std::size_t minimum = 0, maximum = 0;
    if (name == "DISABLE" || name == "HALT" || name == "KILL" || name == "CSDESTROY") maximum = 1;
    if (name == "HOME") maximum = 10 + option('E');
    if (name == "COMMUT") maximum = 4;
    if (name == "CSCREATE") {
        if (axes != 2 && axes != 3) STEE_Invalid("CSCREATE requires two or three axes");
        minimum = axes;
        maximum = axes == 2 ? 3 : 5;
        if (axes == 3 && count == 4) STEE_Invalid("CSCREATE requires both rotation axis and angle");
    }
    if (name == "PTP" || name == "BPTP") {
        if (name == "BPTP" && option('T') && option('D')) STEE_Invalid("BPTP /t and /d are incompatible");
        if (name == "BPTP" && option('2') && axes > 2) STEE_Invalid("BPTP /2 supports at most two axes");
        if (name == "BPTP" && option('2') && option('M')) STEE_Invalid("BPTP /m and /2 are incompatible");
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
            STEE_Invalid("XSEG requires two to six axes, or exactly two with /z");
        if (option('M') && (option('L') || option('V')))
            STEE_Invalid("XSEG /m is incompatible with /l and /v");
        if (option('G') + option('H') + option('U') > 1)
            STEE_Invalid("XSEG /g, /h and /u are mutually exclusive");
        minimum = axes + option('V') + option('F') + option('J') + option('A') + option('D')
            + option('G') + option('U') + option('H') + option('Q') + 3 * option('B') + 3 * option('S');
        maximum = minimum + 1; // Optional starvation margin. The segment buffer is an array.
    }
    if (name == "LINE" || name == "ARC1" || name == "ARC2") {
        const auto coordinates = std::max(axes, std::size_t{2});
        const auto base = coordinates + (name == "ARC1" ? 3 : name == "ARC2" ? 1 : 0);
        const auto extended = option('V') + option('F') + option('T') + 3 * option('B') + option('P');
        const auto blended = option('M') + option('A') + option('S') + option('D');
        if (option('V') && option('T')) STEE_Invalid(std::string(name) + " /v and /t are incompatible");
        if (extended && blended) STEE_Invalid(std::string(name) + " combines extended and blended switches");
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
        STEE_Invalid(std::string(name) + " requires one axis");
    if (name == "SMOVE" && axes != 2 && axes != 3) STEE_Invalid("SMOVE requires two or three axes");
    if ((name == "GROUP" || name == "NURBS" || name == "SPATH" || name == "MSEG" || name == "BSEG") && axes < 2)
        STEE_Invalid(std::string(name) + " requires at least two axes");
    if (count < minimum || count > maximum)
        STEE_Invalid("invalid number of arguments for " + std::string(name));
}

std::vector<Operand> STEE_PositionAxis(Tokens& tokens, const Program& program, std::string_view suffix) {
    if (!suffix.empty()) return {{Op::literal, STEE_AxisSuffixIndex(suffix)}};
    tokens.STEE_Require("(");
    auto axis = STEE_AxisExpression(tokens, program);
    tokens.STEE_Require(")");
    return axis;
}

Command STEE_MotionFormulaStatement(Tokens& tokens, const Program& program, bool connect) {
    Command command{connect ? Kind::connect : Kind::master};
    const auto [target, index] = split_axis_suffix(tokens.STEE_Take());
    if (target != (connect ? "RPOS" : "MPOS"))
        STEE_Invalid(connect ? "CONNECT requires RPOS(axis)" : "MASTER requires MPOS(axis)");
    command.expr = STEE_PositionAxis(tokens, program, index);
    tokens.STEE_Require("=");
    const auto start = tokens.STEE_Position();
    // 校验表达式，运行时只把原始公式文本传给宿主。
    std::vector<Operand> formula;
    STEE_Expression(tokens, program, formula);
    command.motion_formula = tokens.STEE_SourceSince(start);
    return command;
}

Command STEE_MotionArrayStatement(Tokens& tokens, const Program& program, bool mpoint) {
    Command command{mpoint ? Kind::mpoint : Kind::projection};
    STEE_AxisList(tokens, program, command);
    tokens.STEE_Require(",");
    const auto name = tokens.STEE_Take();
    const auto* array = program.STEE_FindVariable(name);
    if (!array || array->integer || array->string_capacity
        || array->dimensions.empty() || array->dimensions.size() > 2)
        STEE_Invalid(std::string(mpoint ? "MPOINT" : "PROJECTION") + " requires a REAL array: " + std::string(name));
    command.arg = static_cast<std::size_t>(array - program.variables.data());
    const auto rows = STEE_MotionArrayRows(*array);
    const auto columns = array->dimensions.back();
    const auto axes = command.axis_count;
    if (!mpoint) {
        if (array->dimensions.size() != 2 || rows != axes || columns != 2)
            STEE_Invalid("PROJECTION requires a matrix with one row per axis and two columns");
        return command;
    }

    if (rows < axes) STEE_Invalid("MPOINT array requires at least one row per axis");
    if (tokens.STEE_Accept("(")) {
        STEE_Expression(tokens, program, command.axis_values.emplace_back());
        tokens.STEE_Require(",");
        STEE_Expression(tokens, program, command.axis_values.emplace_back());
        tokens.STEE_Require(")");
    } else {
        tokens.STEE_Require(",");
        command.axis_values.push_back({{Op::literal, static_cast<double>(rows)}});
        STEE_Expression(tokens, program, command.axis_values.emplace_back());
    }
    const auto& row_count = command.axis_values[axes];
    if (row_count.size() == 1 && row_count.front().op == Op::literal) {
        const auto count = row_count.front().number;
        if (count < 1 || count > rows || std::trunc(count) != count
            || !STEE_MPointRowsForAxes(static_cast<std::size_t>(count), axes))
            STEE_Invalid("invalid MPOINT row count for axis list and array shape");
    }
    const auto& point_count = command.axis_values[axes + 1];
    if (point_count.size() == 1 && point_count.front().op == Op::literal) {
        const auto count = point_count.front().number;
        if (count < 1 || count > columns || std::trunc(count) != count)
            STEE_Invalid("MPOINT point count must be a positive integer within the array columns");
    }
    return command;
}

Command STEE_AxisStatement(Tokens& tokens, const Program& program, const AxisCommand& entry, bool all,
                       std::string_view suffix) {
    Command command{Kind::axis};
    command.axis_command = &entry;
    const std::string_view name(entry.name);
    const auto options = STEE_MotionSwitches(name);
    while (tokens.STEE_Accept("/")) {
        for (const auto option : tokens.STEE_Take()) {
            if (options.find(option) == std::string_view::npos
                || (command.axis_switches & STEE_AxisSwitch(option)))
                STEE_Invalid("unsupported or duplicate " + std::string(name) + " switch: " + std::string(1, option));
            command.axis_switches |= STEE_AxisSwitch(option);
        }
    }
    if (name == "SET") {
        const auto [variable, index] = split_axis_suffix(tokens.STEE_Take());
        ACSPLAxisPositionVariable selector;
        if (variable == "FPOS") selector = ACSPLAxisPositionVariable::FPOS;
        else if (variable == "RPOS") selector = ACSPLAxisPositionVariable::RPOS;
        else if (variable == "APOS") selector = ACSPLAxisPositionVariable::APOS;
        else STEE_Invalid("SET requires FPOS(axis), RPOS(axis) or APOS(axis)");
        command.axis_values.push_back(STEE_PositionAxis(tokens, program, index));
        command.axis_count = 1;
        tokens.STEE_Require("=");
        command.axis_values.push_back({{Op::literal, static_cast<double>(selector)}});
        STEE_Expression(tokens, program, command.axis_values.emplace_back());
    } else if (name == "TPOS") {
        command.axis_values.push_back(STEE_PositionAxis(tokens, program, suffix));
        command.axis_count = 1;
        tokens.STEE_Require("=");
        STEE_Expression(tokens, program, command.axis_values.emplace_back());
    } else if (name == "FCLEAR" && STEE_CommandEnd(tokens.STEE_Peek())) {
        command.axis_switches = ACSPLAxisSwitchSystem;
    } else if (all || tokens.STEE_Accept("ALL")) {
        if (name != "ENABLE" && name != "DISABLE" && name != "HALT" && name != "KILL"
            && name != "FCLEAR" && name != "SPLIT" && name != "GO")
            STEE_Invalid(std::string(name) + " does not support ALL");
    } else {
        STEE_AxisList(tokens, program, command);
        if (name == "DEPENDS") {
            if (command.axis_count != 1) STEE_Invalid("DEPENDS requires one physical axis");
            tokens.STEE_Require(",");
            STEE_AxisList(tokens, program, command);
        }
    }
    while (tokens.STEE_Accept(",")) {
        const auto arg_count = command.axis_values.size() - command.axis_count;
        const auto explicit_velocity = (command.axis_switches & STEE_AxisSwitch('V')) != 0;
        if (name == "JOG" && arg_count == explicit_velocity && STEE_JogDirections(tokens, command)) break;
        if (name == "JOG" && arg_count >= explicit_velocity)
            STEE_Invalid("JOG direction must be specified with + or -");
        auto& argument = command.axis_values.emplace_back();
        if (name == "ARC1" && arg_count == std::max(command.axis_count, std::size_t{2}) + 2) {
            const auto sign = tokens.STEE_Take();
            if (sign != "+" && sign != "-") STEE_Invalid("ARC1 direction must be + or -");
            argument.push_back({Op::literal, sign == "+" ? 1.0 : -1.0});
        } else {
            STEE_Expression(tokens, program, argument);
        }
    }
    STEE_ValidateAxisArguments(command, name);
    return command;
}

bool STEE_StatementEnd(std::string_view token) {
    return token.empty() || token == ";" || token == "ELSEIF" || token == "ELSE" || token == "END";
}

unsigned STEE_DisplayDecimal(std::string_view text, std::size_t& position) {
    unsigned result = 0;
    while (position < text.size() && text[position] >= '0' && text[position] <= '9') {
        result = result * 10 + (text[position++] - '0');
        if (result > acspl_display::format_limit) STEE_Invalid("DISP format width or precision exceeds 1024");
    }
    return result;
}

acspl_display::Format STEE_DisplayFormat(std::string_view text, std::size_t& position) {
    acspl_display::Format result;
    result.zero_pad = position < text.size() && text[position] == '0';
    result.width = STEE_DisplayDecimal(text, position);
    if (position < text.size() && text[position] == '.') {
        const auto start = ++position;
        result.precision = STEE_DisplayDecimal(text, position);
        if (start == position) STEE_Invalid("DISP format precision requires digits");
    }
    if (position == text.size() || std::string_view("diuxXeEfgGcs").find(text[position]) == std::string_view::npos)
        STEE_Invalid("unsupported DISP format specifier");
    result.type = text[position++];
    return result;
}

void STEE_DisplayTemplate(std::string_view text, DisplayInstruction& display, std::vector<std::size_t>& pending) {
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
            display.parts.push_back({std::vector<Operand>{}, STEE_DisplayFormat(text, position)});
        } else if (ch == '\\') {
            if (position == text.size()) STEE_Invalid("incomplete DISP escape sequence");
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
                    STEE_Invalid("DISP escape \\x requires two hexadecimal ASCII digits");
                plain += static_cast<char>(byte);
                position += 2;
                break;
            }
            default: STEE_Invalid("unsupported DISP escape sequence");
            }
        } else {
            plain += ch;
        }
    }
    if (!plain.empty()) display.parts.push_back({std::move(plain)});
}

void STEE_ValidateDisplayExpression(const std::vector<Operand>& expression);

void STEE_ValidateDisplayStrings(const StringExpression& strings) {
    for (const auto& part : strings)
        for (const auto& index : part.indices) STEE_ValidateDisplayExpression(index);
}

void STEE_ValidateDisplayExpression(const std::vector<Operand>& expression) {
    for (const auto& operand : expression) {
        if (operand.op == Op::fast_call) STEE_Invalid("DISP cannot call a user-defined function");
        if (operand.strings) {
            STEE_ValidateDisplayStrings(operand.strings->left);
            STEE_ValidateDisplayStrings(operand.strings->right);
        }
    }
}

DisplayPart STEE_DisplayArgument(Tokens& tokens, const Program& program, acspl_display::Format format = {}) {
    const auto start = tokens.STEE_Position();
    const auto first = tokens.STEE_Take();
    Reference reference;
    if ((first.front() >= 'A' && first.front() <= 'Z') || first.front() == '_')
        reference = STEE_VariableReference(tokens, program, first, 0);
    if (first.front() == '"' || (reference.variable && reference.variable->string_capacity)) {
        auto strings = STEE_StringExpression(tokens, program, first, 0, std::move(reference));
        if (tokens.STEE_Peek() != "=" && tokens.STEE_Peek() != "<>") {
            if (format.type && format.type != 's') STEE_Invalid("DISP numeric format requires a numeric expression");
            STEE_ValidateDisplayStrings(strings);
            format.type = 's';
            return {std::move(strings), format};
        }
    }
    if (format.type == 's') STEE_Invalid("DISP %s requires a STRING expression");
    tokens.STEE_Rewind(start);
    std::vector<Operand> expr;
    STEE_Expression(tokens, program, expr);
    STEE_ValidateDisplayExpression(expr);
    if (!format.type) format.type = STEE_IntegerExpression(program, expr) ? 'd' : 'G';
    return {std::move(expr), format};
}

Command STEE_DisplayStatement(Tokens& tokens, const Program& program) {
    Command command{Kind::display};
    std::vector<std::size_t> pending;
    std::size_t consumed = 0;
    do {
        if (consumed < pending.size()) {
            const auto part = pending[consumed++];
            const auto format = command.display.parts[part].format;
            command.display.parts[part] = STEE_DisplayArgument(tokens, program, format);
        } else if (tokens.STEE_Peek().substr(0, 1) == "\"" && tokens.STEE_Peek(1) != "+"
                   && tokens.STEE_Peek(1) != "=" && tokens.STEE_Peek(1) != "<>") {
            pending.clear();
            consumed = 0;
            STEE_DisplayTemplate(STEE_StringConstant(tokens.STEE_Take()), command.display, pending);
        } else {
            command.display.parts.push_back(STEE_DisplayArgument(tokens, program));
        }
    } while (tokens.STEE_Accept(","));
    if (consumed != pending.size()) STEE_Invalid("DISP format is missing expression arguments");
    return command;
}

std::size_t STEE_DisplayWorkspace(const DisplayInstruction& instruction) {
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

std::size_t STEE_MatrixOperand(Tokens& tokens, const Program& program) {
    const auto name = tokens.STEE_Take();
    const auto* variable = program.STEE_FindVariable(name);
    if (!variable || !variable->matrix) STEE_Invalid("expected a MATRIX variable: " + std::string(name));
    return static_cast<std::size_t>(variable - program.variables.data());
}

std::size_t STEE_MatrixWorkspace(const Command& command, const Program& program) {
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

void STEE_ValidateMatrix(const Command& command, const Program& program) {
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
    if (!valid) STEE_Invalid("MATRIX operation dimensions do not match");
}

Command STEE_MatrixCall(MatrixOperation operation, Tokens& tokens, const Program& program) {
    Command command{Kind::matrix};
    command.matrix.operation = operation;
    tokens.STEE_Require("(");
    if (operation != MatrixOperation::identity) {
        command.matrix.left = STEE_MatrixOperand(tokens, program);
        tokens.STEE_Require(",");
        if (operation == MatrixOperation::scale) {
            STEE_Expression(tokens, program, command.expr);
            tokens.STEE_Require(",");
        } else if (operation != MatrixOperation::transpose && operation != MatrixOperation::inverse) {
            command.matrix.right = STEE_MatrixOperand(tokens, program);
            tokens.STEE_Require(",");
        }
    }
    command.arg = STEE_MatrixOperand(tokens, program);
    tokens.STEE_Require(")");
    STEE_ValidateMatrix(command, program);
    return command;
}

Command STEE_MatrixAssignment(std::size_t destination, Tokens& tokens, const Program& program) {
    Command command{Kind::matrix, destination};
    command.matrix.left = STEE_MatrixOperand(tokens, program);
    if (!STEE_StatementEnd(tokens.STEE_Peek())) {
        const auto op = tokens.STEE_Take();
        if (op == "+") command.matrix.operation = MatrixOperation::add;
        else if (op == "-") command.matrix.operation = MatrixOperation::subtract;
        else if (op == ".*") command.matrix.operation = MatrixOperation::elementwise;
        else if (op == "/") command.matrix.operation = MatrixOperation::divide;
        else if (op == "*") {
            const auto* next = program.STEE_FindVariable(tokens.STEE_Peek());
            command.matrix.operation = next && next->matrix && tokens.STEE_Peek(1) != "("
                ? MatrixOperation::multiply : MatrixOperation::scale;
        } else {
            STEE_Invalid("expected MATRIX operator +, -, *, .* or /");
        }
        if (command.matrix.operation == MatrixOperation::scale)
            STEE_Expression(tokens, program, command.expr, 6);
        else
            command.matrix.right = STEE_MatrixOperand(tokens, program);
    }
    STEE_ValidateMatrix(command, program);
    return command;
}

std::optional<BufferAction> STEE_BufferAction(std::string_view keyword) {
    constexpr std::pair<std::string_view, BufferAction> actions[] = {
        {"START", BufferAction::start}, {"STOP", BufferAction::stop}, {"STOPALL", BufferAction::stop_all},
        {"PAUSE", BufferAction::pause}, {"RESUME", BufferAction::resume},
        {"ENABLEON", BufferAction::enable_on}, {"DISABLEON", BufferAction::disable_on}
    };
    for (const auto& action : actions)
        if (action.first == keyword) return action.second;
    return {};
}

Command STEE_BufferControl(BufferAction action, Tokens& tokens, const Program& program) {
    Command command{Kind::buffer_control};
    auto& instruction = command.buffer_instruction;
    instruction.action = action;
    if (action == BufferAction::stop_all) return command;
    if (action == BufferAction::start && tokens.STEE_Accept("/")) {
        tokens.STEE_Require("S");
        instruction.simulation = true;
    }
    if ((action == BufferAction::enable_on || action == BufferAction::disable_on)
        && STEE_StatementEnd(tokens.STEE_Peek())) return command;
    STEE_Expression(tokens, program, command.expr);
    if (action == BufferAction::start && tokens.STEE_Accept(",")) {
        const auto location = tokens.STEE_Take();
        if (std::regex_match(location.begin(), location.end(), identifier_pattern)) {
            instruction.label = location;
        } else {
            const auto result = std::from_chars(location.data(), location.data() + location.size(), instruction.line);
            if (result.ec != std::errc{} || result.ptr != location.data() + location.size() || !instruction.line)
                STEE_Invalid("START requires a positive source line number or a label");
        }
    } else if (action == BufferAction::start && !instruction.simulation) {
        STEE_Invalid("START requires a source line number or a label");
    }
    return command;
}

Command STEE_Statement(Tokens& tokens, const Program& program, bool& has_move) {
    const auto keyword = tokens.STEE_Take();
    if (keyword == "STOP" && STEE_StatementEnd(tokens.STEE_Peek())) return {Kind::stop};
    if (const auto action = STEE_BufferAction(keyword)) return STEE_BufferControl(*action, tokens, program);
    if (keyword == "INTERRUPT") return {Kind::interrupt};
    if (keyword == "RET") {
        Command command{Kind::ret};
        if (!program.active_fast_function) return command;
        if (program.fast_functions[*program.active_fast_function].result != FastType::nothing)
            STEE_Expression(tokens, program, command.expr);
        else if (!STEE_StatementEnd(tokens.STEE_Peek())) STEE_Invalid("VOID function RET cannot take a value");
        return command;
    }
    if (keyword == "CONNECT" || keyword == "MASTER")
        return STEE_MotionFormulaStatement(tokens, program, keyword == "CONNECT");
    if (keyword == "MPOINT" || keyword == "PROJECTION")
        return STEE_MotionArrayStatement(tokens, program, keyword == "MPOINT");
    if (keyword == "CALL" || keyword == "GOTO") {
        Command command{keyword == "CALL" ? Kind::call : Kind::jump};
        command.label = tokens.STEE_Take();
        if (!std::regex_match(command.label, identifier_pattern)) STEE_Invalid("invalid label name");
        return command;
    }
    if (const auto operation = STEE_FindMatrixOperation(keyword))
        return STEE_MatrixCall(*operation, tokens, program);
    if (keyword == "DISP") return STEE_DisplayStatement(tokens, program);
    if (const auto* target = program.STEE_FindVariable(keyword); target && target->matrix && tokens.STEE_Accept("="))
        return STEE_MatrixAssignment(static_cast<std::size_t>(target - program.variables.data()), tokens, program);

    auto axis_name = keyword;
    std::string_view suffix;
    if (keyword.substr(0, 4) == "TPOS") {
        const auto [target, index] = split_axis_suffix(keyword);
        if (target == "TPOS") {
            const bool declared = program.STEE_FindVariable(keyword) || STEE_NamedConstant(program, keyword)
                || program.struct_instances.count(std::string(keyword)) != 0;
            axis_name = declared
                ? std::string_view{} : target;
            suffix = index;
        }
    }
    const bool all_axes = keyword == "DISABLEALL" || keyword == "KILLALL"
                       || keyword == "HALTALL" || keyword == "SPLITALL";
    if (all_axes) axis_name.remove_suffix(3);
    if (const auto* entry = STEE_FindAxisCommand(axis_name)) {
        if (axis_name == "PTP") {
            if (has_move) STEE_Invalid("only one PTP per program line");
            has_move = true;
        }
        return STEE_AxisStatement(tokens, program, *entry, all_axes, suffix);
    }

    Command command{Kind::assign};
    if (keyword == "TILL" || keyword == "WAIT") {
        command.kind = keyword == "TILL" ? Kind::wait : Kind::delay;
    } else {
        auto reference = STEE_VariableReference(tokens, program, keyword, 0);
        if (!reference.variable && tokens.STEE_Accept("(")) {
            command.kind = Kind::invoke;
            STEE_FunctionCall(keyword, tokens, program, command.expr, 0, true);
            return command;
        }
        command.arg = reference.variable
            ? static_cast<std::size_t>(reference.variable - program.variables.data()) : program.STEE_Slot(keyword);
        if (program.variables[command.arg].string_capacity) {
            if (reference.bit) STEE_Invalid("STRING variables do not support bit assignment");
            command.indices = std::move(reference.indices);
            tokens.STEE_Require("=");
            const auto first = tokens.STEE_Take();
            command.string_expr = STEE_StringExpression(tokens, program, first, 0);
            return command;
        }
        if (tokens.STEE_Accept("++")) {
            if (reference.bit) STEE_Invalid("++ requires an INT variable");
            command.kind = Kind::invoke;
            STEE_EmitReference(program, reference, true, command.expr);
            return command;
        }
        command.indices = std::move(reference.indices);
        if (reference.bit)
            command.bit_index.push_back({Op::literal, reference.bit->value, 0, nullptr, reference.bit->integer});
        else
            STEE_BitSpecifier(tokens, program, command.bit_index, 0);
        if (!command.bit_index.empty()
            && (!program.variables[command.arg].integer || !STEE_IntegerExpression(program, command.bit_index)))
            STEE_Invalid("bit assignment requires an INT variable and INT selector");
        tokens.STEE_Require("=");
    }
    STEE_Expression(tokens, program, command.expr);
    if (command.kind == Kind::wait && tokens.STEE_Accept(","))
        STEE_Expression(tokens, program, command.timeout);
    return command;
}

void STEE_Statements(Tokens& tokens, const Program& program, bool& has_move,
                std::size_t number, Line& line, unsigned inline_depth = 0);

bool STEE_InlineIf(const Tokens& tokens, const Program& program) {
    if (tokens.STEE_Peek() != "IF") return false;
    auto probe = tokens;
    probe.STEE_Take();
    std::vector<Operand> condition;
    STEE_Expression(probe, program, condition);
    probe.STEE_Accept(";");
    return !probe.STEE_AtEnd();
}

void STEE_AppendInlineIf(Tokens& tokens, const Program& program, bool& has_move,
                      std::size_t number, Line& line, unsigned inline_depth) {
    if (inline_depth >= 128) STEE_Invalid("IF nesting exceeds 128");
    tokens.STEE_Require("IF");
    std::vector<std::size_t> exits;
    do {
        const auto condition = line.commands.size();
        auto& branch = line.commands.emplace_back(Command{Kind::skip_if_false});
        branch.source_line = number;
        STEE_Expression(tokens, program, branch.expr);
        tokens.STEE_Accept(";");
        STEE_Statements(tokens, program, has_move, number, line, inline_depth + 1);
        if (line.commands.size() == condition + 1) STEE_Invalid("expected inline IF body");
        if (tokens.STEE_Peek() == "ELSEIF" || tokens.STEE_Peek() == "ELSE") {
            exits.push_back(line.commands.size());
            line.commands.push_back({Kind::skip, 0, {}, number});
        }
        line.commands[condition].arg = line.commands.size();
    } while (tokens.STEE_Accept("ELSEIF"));
    if (tokens.STEE_Accept("ELSE")) {
        tokens.STEE_Accept(";");
        const auto start = line.commands.size();
        STEE_Statements(tokens, program, has_move, number, line, inline_depth + 1);
        if (line.commands.size() == start) STEE_Invalid("expected inline ELSE body");
    }
    tokens.STEE_Require("END");
    for (const auto exit : exits) line.commands[exit].arg = line.commands.size();
}

void STEE_Statements(Tokens& tokens, const Program& program, bool& has_move,
                std::size_t number, Line& line, unsigned inline_depth) {
    do {
        const auto head = tokens.STEE_Peek();
        if (inline_depth && (head == "ELSEIF" || head == "ELSE" || head == "END")) return;
        if (head == "IF") {
            STEE_AppendInlineIf(tokens, program, has_move, number, line, inline_depth);
            continue;
        }
        auto command = STEE_Statement(tokens, program, has_move);
        command.source_line = number;
        line.commands.push_back(std::move(command));
    } while (tokens.STEE_Accept(";") && !tokens.STEE_AtEnd());
}

bool STEE_ControlStatement(std::string_view head) {
    return head == "IF" || head == "ELSE" || head == "ELSEIF" || head == "WHILE"
        || head == "LOOP" || head == "SWITCH" || head == "CASE" || head == "DEFAULT" || head == "END";
}

void STEE_BlockControl(Tokens& tokens, Program& program, Line& group, std::vector<Block>& scopes,
                   std::size_t number, bool& has_move) {
    const auto keyword = tokens.STEE_Take();
    const auto append = [&](Command command) {
        command.source_line = number;
        group.commands.push_back(std::move(command));
    };
    if (keyword == "IF" || keyword == "WHILE" || keyword == "LOOP" || keyword == "SWITCH") {
        const auto kind = keyword == "IF" ? "IF" : keyword == "WHILE" ? "WHILE"
                        : keyword == "LOOP" ? "LOOP" : "SWITCH";
        scopes.push_back({kind, group.commands.size()});
        append(STEE_ControlEntry(keyword, tokens, program, true));
    } else {
        if (scopes.empty()) STEE_Invalid("unexpected " + std::string(keyword) + " in BLOCK");
        auto& scope = scopes.back();
        if (keyword == "ELSEIF" || keyword == "ELSE") {
            if (scope.kind != "IF") STEE_Invalid(std::string(keyword) + " without matching IF in BLOCK");
            scope.exits.push_back(group.commands.size());
            append({Kind::skip});
            group.commands[scope.pc].arg = group.commands.size();
            scope.pc = group.commands.size();
            if (keyword == "ELSEIF") append(STEE_ControlEntry("IF", tokens, program, true));
            else scope.kind = "ELSE";
        } else if (keyword == "CASE" || keyword == "DEFAULT") {
            STEE_SwitchCase(keyword, tokens, program, scope, group.commands[scope.pc], group.commands.size());
            tokens.STEE_Accept(";");
            if (!tokens.STEE_AtEnd()) STEE_Statements(tokens, program, has_move, number, group);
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
    tokens.STEE_Accept(";");
    if (!tokens.STEE_AtEnd()) STEE_Invalid("unexpected token after " + std::string(keyword) + " in BLOCK");
}

std::size_t STEE_AddFastCell(Program& program, FastFunction& function, const std::string& name,
                          bool integer, bool reference = false) {
    STEE_CheckIdentifierName(name);
    const auto slot = program.variables.size();
    if (!program.fast_scope.emplace(name, slot).second) STEE_Invalid("duplicate FASTCALL local: " + name);
    Variable variable{name, integer};
    variable.fast_local = true;
    if (reference) variable.fast_reference = program.fast_reference_cells++;
    STEE_AddVariable(program, std::move(variable), 1);
    function.cells.push_back(slot);
    return slot;
}

void STEE_FastSignature(Tokens& tokens, Program& program, std::size_t number, const std::string& source) {
    const auto type = tokens.STEE_Take();
    const auto result = type == "INT" ? FastType::integer : type == "REAL" ? FastType::real : FastType::nothing;
    tokens.STEE_Require("FASTCALL");
    const std::string name(tokens.STEE_Take());
    tokens.STEE_Require("(");
    std::vector<FastParameter> parameters;
    std::vector<std::string> names;
    std::size_t value_parameters = 0;
    if (!tokens.STEE_Accept(")")) {
        do {
            const auto parameter = tokens.STEE_Take();
            if (parameter != "INT" && parameter != "REAL")
                STEE_Invalid("FASTCALL parameters must be scalar INT or REAL");
            const auto reference = tokens.STEE_Accept("REF");
            const std::string parameter_name(tokens.STEE_Take());
            STEE_CheckIdentifierName(parameter_name);
            if (tokens.STEE_Peek() == "(") STEE_Invalid("FASTCALL array parameters are unsupported");
            if (std::find(names.begin(), names.end(), parameter_name) != names.end())
                STEE_Invalid("duplicate FASTCALL parameter: " + parameter_name);
            names.push_back(parameter_name);
            parameters.push_back({parameter == "INT", reference});
            value_parameters += !reference;
        } while (tokens.STEE_Accept(","));
        tokens.STEE_Require(")");
    }
    const bool definition = tokens.STEE_Accept("{");
    if (!definition) tokens.STEE_Accept(";");
    if (!tokens.STEE_AtEnd()) STEE_Invalid("unexpected token after FASTCALL signature");
    auto index = STEE_FindFastFunction(program, name);
    if (!index) {
        STEE_CheckDeclarationName(program, name);
        if (STEE_FindFunction(name)) STEE_Invalid("FASTCALL name conflicts with a built-in function: " + name);
        index = program.fast_functions.size();
        program.fast_functions.push_back({name, result, parameters, value_parameters, {}, {}, number});
    }
    auto& function = program.fast_functions[*index];
    if (function.result != result || function.parameters != parameters)
        STEE_Invalid("FASTCALL signature does not match its declaration: " + name);
    if (!definition) return;
    if (function.defined) STEE_Invalid("duplicate FASTCALL definition: " + name);
    program.lines.push_back({number, source, {{Kind::fast_header, *index, {}, number}}});
    program.active_fast_function = index;
    function.body.number = number;
    for (std::size_t i = 0; i < names.size(); ++i)
        STEE_AddFastCell(program, function, names[i], parameters[i].integer, parameters[i].reference);
}

void STEE_FastBody(Tokens& tokens, Program& program, std::vector<Block>& scopes, std::size_t number) {
    auto& function = program.fast_functions[*program.active_fast_function];
    auto& body = function.body;
    const auto head = tokens.STEE_Peek();
    if (tokens.STEE_Accept("}")) {
        tokens.STEE_Accept(";");
        if (!tokens.STEE_AtEnd()) STEE_Invalid("unexpected token after FASTCALL definition");
        if (!scopes.empty()) STEE_Invalid("unclosed IF in FASTCALL definition");
        if (std::none_of(body.commands.begin(), body.commands.end(), [](const Command& command) {
                return command.kind == Kind::ret;
            })) STEE_Invalid("FASTCALL requires RET");
        function.defined = true;
        program.active_fast_function.reset();
        program.fast_scope.clear();
        return;
    }
    const auto first = body.commands.size();
    bool has_move = false;
    if (head == "INT" || head == "REAL") {
        tokens.STEE_Take();
        do {
            const std::string name(tokens.STEE_Take());
            Command command{Kind::assign, STEE_AddFastCell(program, function, name, head == "INT"), {}, number};
            if (tokens.STEE_Peek() == "(") STEE_Invalid("FASTCALL locals must be scalar INT or REAL");
            if (tokens.STEE_Accept("=")) STEE_Expression(tokens, program, command.expr);
            else command.expr.push_back({Op::literal, 0});
            body.commands.push_back(std::move(command));
        } while (tokens.STEE_Accept(","));
        if (tokens.STEE_Accept(";") && !tokens.STEE_AtEnd()) STEE_Statements(tokens, program, has_move, number, body);
    } else if (STEE_ControlStatement(head) && !STEE_InlineIf(tokens, program)) {
        if (head != "IF" && head != "ELSEIF" && head != "ELSE" && head != "END")
            STEE_Invalid("unsupported control structure in FASTCALL: " + std::string(head));
        STEE_BlockControl(tokens, program, body, scopes, number, has_move);
    } else {
        STEE_Statements(tokens, program, has_move, number, body);
    }
    if (!tokens.STEE_AtEnd()) STEE_Invalid("unexpected token after FASTCALL statement");
    for (auto i = first; i < body.commands.size(); ++i) {
        const auto& command = body.commands[i];
        if (command.kind == Kind::assign) {
            const auto& target = program.variables[command.arg];
            if (!target.dimensions.empty() || target.string_capacity || !command.bit_index.empty())
                STEE_Invalid("FASTCALL assignment requires a numeric scalar target");
        } else if (command.kind != Kind::ret && command.kind != Kind::invoke
                   && command.kind != Kind::skip && command.kind != Kind::skip_if_false) {
            STEE_Invalid("unsupported statement in FASTCALL: " + std::string(head));
        }
    }
}
} // namespace

std::string STEE_Uppercase(std::string_view text) {
    std::string result(text);
    for (char& ch : result) {
        if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
    }
    return result;
}

double STEE_ParseNumber(std::string_view text) {
    if (text.size() == 3 && text.front() == '\'' && text.back() == '\'') {
        const auto character = static_cast<unsigned char>(text[1]);
        if (character >= 128) STEE_Invalid("character constant must be ASCII");
        return character;
    }
    const auto prefix = text.substr(0, 2);
    const bool hexadecimal = prefix == "0X" || prefix == "0x";
    if (hexadecimal || prefix == "0B" || prefix == "0b") {
        std::uint32_t word = 0;
        const auto end = text.data() + text.size();
        const auto result = std::from_chars(text.data() + 2, end, word, hexadecimal ? 16 : 2);
        if (result.ec != std::errc{} || result.ptr != end)
            STEE_Invalid("invalid 32-bit integer constant: " + std::string(text));
        return word >= 0x80000000u ? static_cast<double>(word) - 4294967296.0 : word;
    }
    std::istringstream input{std::string(text)};
    input.imbue(std::locale::classic());
    double value = 0;
    if (!(input >> std::noskipws >> value) || input.STEE_Peek() != std::char_traits<char>::eof()
        || !std::isfinite(value))
        STEE_Invalid("invalid binary64 number: " + std::string(text));
    return value;
}

double STEE_ConvertValue(double value, bool integer) {
    if (!std::isfinite(value)) STEE_Invalid("non-finite value");
    if (!integer) return value;
    value = std::trunc(value);
    if (value < -2147483648.0 || value > 2147483647.0) STEE_Invalid("INT overflow");
    return value;
}

std::string STEE_ReadFile(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) STEE_Invalid("cannot open " + path.u8string());
    std::ostringstream contents;
    contents << input.rdbuf();
    if (input.bad()) STEE_Invalid("cannot read " + path.u8string());
    return contents.str();
}

std::size_t Program::STEE_Slot(std::string_view name) const {
    const auto key = STEE_Uppercase(name);
    if (const auto* variable = STEE_FindVariable(key))
        return static_cast<std::size_t>(variable - variables.data());
    STEE_Invalid("unknown variable: " + key);
}

const Variable* Program::STEE_FindVariable(std::string_view name) const {
    if (!fast_scope.empty()) {
        const auto cell = fast_scope.find(name);
        if (cell != fast_scope.end()) return &variables[cell->second];
    }
    for (const auto& variable : variables) {
        if (!variable.fast_local && variable.name == name) return &variable;
    }
    return nullptr;
}

Program STEE_Compile(std::string_view source, std::size_t token_limit) {
    if (!token_limit) STEE_Invalid("token limit must be positive");
    if (source.substr(0, 3) == "\xEF\xBB\xBF") source.remove_prefix(3);
    std::istringstream input{std::string(source)};
    std::vector<Block> blocks;
    std::vector<Block> fast_scopes;
    Program program;
    std::map<std::string, std::size_t> labels;
    std::map<std::string, Program> structures;
    Program* struct_fields = nullptr;
    std::size_t struct_line = 0;
    std::optional<Line> group;
    std::vector<Block> group_scopes;
    std::size_t autoroutine_line = 0;
    std::size_t group_tokens = 0;
    bool group_has_move = false;
    std::string raw;
    std::size_t number = 0;
    while (std::getline(input, raw)) {
        ++number;
        if (!raw.empty() && raw.back() == '\r') raw.pop_back();
        try {
            Tokens tokens(raw, token_limit);
            auto head = tokens.STEE_Peek();
            if (tokens.STEE_AtEnd()) continue;
            if (number > std::numeric_limits<unsigned>::max())
                STEE_Invalid("source line number too large");
            if (program.active_fast_function) {
                STEE_FastBody(tokens, program, fast_scopes, number);
                continue;
            }
            if ((head == "INT" || head == "REAL" || head == "VOID") && tokens.STEE_Peek(1) == "FASTCALL") {
                if (group || struct_fields || !blocks.empty() || autoroutine_line)
                    STEE_Invalid("FASTCALL must be declared and defined at buffer scope");
                STEE_FastSignature(tokens, program, number, raw);
                continue;
            }
            if (struct_fields) {
                tokens.STEE_Take();
                if (head == "}") {
                    tokens.STEE_Accept(";");
                    if (!tokens.STEE_AtEnd() || struct_fields->variables.empty())
                        STEE_Invalid("expected closing brace after STRUCT fields");
                    struct_fields = nullptr;
                } else if (head == "INT" || head == "REAL" || head == "STRING") {
                    STEE_Declaration(head, tokens, *struct_fields, program, true);
                } else {
                    const auto member = structures.find(std::string(head));
                    if (member == structures.end() || &member->second == struct_fields)
                        STEE_Invalid("invalid STRUCT field type: " + std::string(head));
                    STEE_DeclareStruct(tokens, *struct_fields, member->second, program);
                }
                continue;
            }
            if (head == "STRUCT") {
                if (group || !blocks.empty()) STEE_Invalid("STRUCT is only allowed at buffer scope");
                tokens.STEE_Take();
                const std::string name(tokens.STEE_Take());
                tokens.STEE_Require("{");
                if (!tokens.STEE_AtEnd() || !std::regex_match(name, identifier_pattern))
                    STEE_Invalid("expected STRUCT name {");
                for (const auto keyword : keywords)
                    if (name == keyword) STEE_Invalid("reserved STRUCT name: " + name);
                const auto [type, inserted] = structures.try_emplace(name);
                if (!inserted) STEE_Invalid("duplicate STRUCT: " + name);
                struct_fields = &type->second;
                struct_line = number;
                continue;
            }
            const auto type = structures.find(std::string(head));
            if (type != structures.end() && std::regex_match(std::string(tokens.STEE_Peek(1)), identifier_pattern)) {
                if (group || !blocks.empty()) STEE_Invalid("STRUCT instance is only allowed at buffer scope");
                tokens.STEE_Take();
                STEE_DeclareStruct(tokens, program, type->second, program);
                continue;
            }
            const bool case_label = head == "CASE" || head == "DEFAULT";
            if (!blocks.empty() && blocks.back().kind == "SWITCH" && !blocks.back().case_open
                && !case_label && head != "END")
                STEE_Invalid("expected CASE, DEFAULT or END in SWITCH");
            if (tokens.STEE_Peek(1) == ":" && !case_label) {
                if (group || !blocks.empty()) STEE_Invalid("label is only allowed at buffer scope");
                const std::string name(tokens.STEE_Take());
                if (!std::regex_match(name, identifier_pattern)) STEE_Invalid("invalid label name");
                if (!labels.emplace(name, program.lines.size()).second) STEE_Invalid("duplicate label: " + name);
                tokens.STEE_Require(":");
                if (tokens.STEE_AtEnd()) continue;
                head = tokens.STEE_Peek();
            }
            if (group && head == "END" && group_scopes.empty()) {
                tokens.STEE_Take();
                tokens.STEE_Accept(";");
                if (!tokens.STEE_AtEnd()) STEE_Invalid("BLOCK closing END must be on its own line");
                if (group->commands.empty()) STEE_Invalid("empty BLOCK");
                program.lines.push_back(std::move(*group));
                group.reset();
                continue;
            }
            if (group) {
                if (tokens.STEE_Size() > token_limit - group_tokens)
                    STEE_Invalid("BLOCK exceeds configured token budget");
                group_tokens += tokens.STEE_Size();
                if (!group_scopes.empty() && group_scopes.back().kind == "SWITCH"
                    && !group_scopes.back().case_open && !case_label && head != "END")
                    STEE_Invalid("expected CASE, DEFAULT or END in SWITCH");
                if (STEE_ControlStatement(head) && !STEE_InlineIf(tokens, program)) {
                    STEE_BlockControl(tokens, program, *group, group_scopes, number, group_has_move);
                } else {
                    if (head == "BLOCK" || head == "ON" || STEE_DeclarationType(head))
                        STEE_Invalid("unsupported declaration or control structure in BLOCK");
                    STEE_Statements(tokens, program, group_has_move, number, *group);
                }
                if (!tokens.STEE_AtEnd()) STEE_Invalid("unexpected token: " + std::string(tokens.STEE_Peek()));
                group->source += "\n" + raw;
                continue;
            }
            if (head == "BLOCK") {
                tokens.STEE_Take();
                tokens.STEE_Accept(";");
                if (!tokens.STEE_AtEnd()) STEE_Invalid("BLOCK must be on its own line");
                group.emplace(Line{number, raw});
                group_tokens = 0;
                group_has_move = false;
                continue;
            }
            if (STEE_DeclarationType(head)) {
                tokens.STEE_Take();
                STEE_Declaration(head, tokens, program, program);
                continue;
            }
            if (head == "AXISDEF") {
                if (!blocks.empty()) STEE_Invalid("AXISDEF is only allowed at buffer scope");
                tokens.STEE_Take();
                do {
                    const std::string name(tokens.STEE_Take());
                    STEE_CheckDeclarationName(program, name);
                    if (labels.count(name)) STEE_Invalid("axis alias conflicts with a label: " + name);
                    tokens.STEE_Require("=");
                    const auto axis = STEE_ConstantValue(tokens, program);
                    if (axis < 0 || axis > 63 || std::trunc(axis) != axis) STEE_Invalid("expected axis 0..63");
                    program.constants.emplace(name, Constant{axis, true});
                } while (tokens.STEE_Accept(","));
                tokens.STEE_Accept(";");
                if (!tokens.STEE_AtEnd()) STEE_Invalid("unexpected token after AXISDEF");
                continue;
            }

            Line line{number, raw};
            if (head == "ON") {
                if (!blocks.empty() || autoroutine_line) STEE_Invalid("ON must be at buffer scope");
                tokens.STEE_Take();
                Autoroutine autoroutine{program.lines.size(), {}};
                STEE_Expression(tokens, program, autoroutine.condition);
                program.autoroutines.push_back(std::move(autoroutine));
                line.commands.push_back({Kind::autoroutine_header, 0, {}, number});
                tokens.STEE_Accept(";");
                autoroutine_line = number;
            } else if (STEE_ControlStatement(head) && !STEE_InlineIf(tokens, program)) {
                tokens.STEE_Take();
                auto command = STEE_Structure(head, tokens, program, blocks, line);
                command.source_line = number;
                line.commands.push_back(std::move(command));
                tokens.STEE_Accept(";");
                if ((head == "CASE" || head == "DEFAULT") && !tokens.STEE_AtEnd()) {
                    bool has_move = false;
                    STEE_Statements(tokens, program, has_move, number, line);
                }
            } else {
                bool has_move = false;
                STEE_Statements(tokens, program, has_move, number, line);
                if (autoroutine_line && blocks.empty() && line.commands.back().kind == Kind::ret)
                    autoroutine_line = 0;
            }
            if (!tokens.STEE_AtEnd()) STEE_Invalid("unexpected token: " + std::string(tokens.STEE_Peek()));
            program.lines.push_back(std::move(line));
        } catch (const std::runtime_error& error) {
            STEE_Invalid("line " + std::to_string(number) + ": " + error.what());
        }
    }
    if (program.active_fast_function) {
        const auto number = program.fast_functions[*program.active_fast_function].body.number;
        STEE_Invalid("line " + std::to_string(number) + ": unclosed FASTCALL definition");
    }
    for (const auto& function : program.fast_functions) {
        if (!function.defined)
            STEE_Invalid("line " + std::to_string(function.declaration_line) + ": undefined FASTCALL function " + function.name);
    }
    if (struct_fields) STEE_Invalid("line " + std::to_string(struct_line) + ": unclosed STRUCT");
    if (autoroutine_line) STEE_Invalid("line " + std::to_string(autoroutine_line) + ": ON requires RET");
    if (group) STEE_Invalid("line " + std::to_string(group->number) + ": unclosed BLOCK");
    if (!blocks.empty())
        STEE_Invalid("line " + std::to_string(program.lines[blocks.back().pc].number) + ": unclosed block");
    if (program.lines.empty()) STEE_Invalid("no executable lines");
    for (auto& line : program.lines) {
        for (auto& command : line.commands) {
            if (command.kind == Kind::matrix)
                program.matrix_workspace = std::max(program.matrix_workspace, STEE_MatrixWorkspace(command, program));
            if (command.kind == Kind::display)
                program.display_workspace = std::max(program.display_workspace, STEE_DisplayWorkspace(command.display));
            if (command.label.empty()) continue;
            const auto target = labels.find(command.label);
            if (target == labels.end() || target->second >= program.lines.size())
                STEE_Invalid("line " + std::to_string(command.source_line) + ": unresolved label: " + command.label);
            command.arg = target->second;
        }
    }
    program.labels = std::move(labels);
    return program;
}

} // namespace acspl
