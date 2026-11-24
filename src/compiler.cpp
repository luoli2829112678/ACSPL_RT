#include "engine.hpp"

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
    "CALL", "GOTO", "RET", "TIME", "INTERRUPT", "STRUCT"
};
constexpr const char* identifier = "[A-Z_][A-Z_0-9]*";
constexpr const char* number = R"((?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:E[+-]?[0-9]+)?)";
const std::regex token_pattern(
    std::string(number) + "|" + identifier + R"((?:\.[A-Z_][A-Z_0-9]*)*|<=|>=|<>|[+*/()=<>,;:{}-])");
const std::regex identifier_pattern(identifier);

struct Operator {
    std::string_view token;
    Op op;
    int precedence;
};
constexpr Operator operators[] = {
    {"=", Op::eq, 1}, {"<>", Op::ne, 1}, {"<", Op::lt, 1}, {"<=", Op::le, 1},
    {">", Op::gt, 1}, {">=", Op::ge, 1}, {"+", Op::add, 2}, {"-", Op::sub, 2},
    {"*", Op::mul, 3}, {"/", Op::div, 3}
};
[[noreturn]] void invalid(const std::string& error) {
    throw std::runtime_error(error);
}

class Tokens {
public:
    Tokens(std::string_view line, std::size_t limit) {
        const auto code = uppercase(line.substr(0, line.find('!')));
        auto cursor = code.cbegin();
        while (cursor != code.cend()) {
            if (std::string_view(" \t\r\f\v").find(*cursor) != std::string_view::npos) {
                ++cursor;
                continue;
            }
            std::match_results<std::string::const_iterator> match;
            if (!std::regex_search(cursor, code.cend(), match, token_pattern,
                                   std::regex_constants::match_continuous))
                invalid("unexpected character at column " + std::to_string(cursor - code.cbegin() + 1));
            values_.push_back(match.str());
            if (values_.size() > limit) invalid("line exceeds configured token budget");
            cursor = match[0].second;
        }
    }

    std::string_view peek(std::size_t offset = 0) const {
        return pos_ + offset < values_.size() ? std::string_view(values_[pos_ + offset]) : std::string_view{};
    }

    std::string_view take() {
        if (peek().empty()) invalid("unexpected end of line");
        return values_[pos_++];
    }

    bool accept(std::string_view token) {
        if (peek() != token) return false;
        ++pos_;
        return true;
    }

    void require(std::string_view token) {
        if (!accept(token)) invalid("expected '" + std::string(token) + "'");
    }

    bool at_end() const { return peek().empty(); }
    std::size_t size() const { return values_.size(); }

private:
    std::vector<std::string> values_;
    std::size_t pos_ = 0;
};

void expression(Tokens& tokens, const Program& program, std::vector<Operand>& out,
                int minimum = 1, unsigned depth = 0);

void function_call(std::string_view name, Tokens& tokens, const Program& program,
                   std::vector<Operand>& out, unsigned depth) {
    const auto* function = find_function(name);
    if (!function) invalid("unknown function: " + std::string(name));
    std::size_t arity = 0;
    if (!tokens.accept(")")) {
        do {
            expression(tokens, program, out, 1, depth + 1);
            ++arity;
        } while (tokens.accept(","));
        tokens.require(")");
    }
    if (arity != function->arity)
        invalid(std::string(name) + " expects " + std::to_string(function->arity) + " arguments");
    out.push_back({Op::call, 0, 0, function});
}

void subscripts(Tokens& tokens, const Program& program, const Variable& array,
                std::vector<Operand>& out, unsigned depth) {
    for (std::size_t i = 0; i < array.dimensions.size(); ++i) {
        tokens.require("(");
        expression(tokens, program, out, 1, depth + 1);
        tokens.require(")");
    }
    if (tokens.peek() == "(") invalid("too many subscripts for " + array.name);
}

void expression(Tokens& tokens, const Program& program, std::vector<Operand>& out,
                int minimum, unsigned depth) {
    if (depth == 128) invalid("expression nesting exceeds 128");
    const auto atom = tokens.take();
    if (atom == "(") {
        expression(tokens, program, out, 1, depth + 1);
        tokens.require(")");
    } else if (atom == "-" || atom == "+") {
        expression(tokens, program, out, 4, depth + 1);
        if (atom == "-") out.push_back({Op::neg});
    } else if ((atom.front() >= '0' && atom.front() <= '9') || atom.front() == '.') {
        out.push_back({Op::literal, parse_number(atom)});
    } else if (atom == "TIME") {
        out.push_back({Op::time});
    } else if (const auto* variable = program.find_variable(atom)) {
        subscripts(tokens, program, *variable, out, depth);
        out.push_back({variable->dimensions.empty() ? Op::variable : Op::element,
                       0, static_cast<std::size_t>(variable - program.variables.data())});
    } else if (tokens.accept("(")) {
        function_call(atom, tokens, program, out, depth);
    } else {
        out.push_back({Op::variable, 0, program.slot(atom)});
    }

    for (;;) {
        const Operator* op = nullptr;
        for (const auto& candidate : operators) {
            if (candidate.token == tokens.peek()) op = &candidate;
        }
        if (!op || op->precedence < minimum) return;
        tokens.take();
        expression(tokens, program, out, op->precedence + 1, depth + 1);
        out.push_back({op->op});
    }
}

struct Block {
    std::string_view kind;
    std::size_t pc;
    std::vector<std::size_t> exits{};
};

void add_variable(Program& program, Variable variable, std::size_t count) {
    constexpr std::size_t max_slots = 1048576;
    if (program.find_variable(variable.name)) invalid("duplicate variable: " + variable.name);
    if (variable.name.find('.') == std::string::npos) {
        const auto prefix = variable.name + ".";
        for (const auto& existing : program.variables) {
            if (existing.name.compare(0, prefix.size(), prefix) == 0)
                invalid("variable conflicts with STRUCT instance: " + variable.name);
        }
    }
    if (count > max_slots - program.storage) invalid("buffer variable storage exceeds 1048576 cells");
    variable.base = program.storage;
    program.storage += count;
    program.variables.push_back(std::move(variable));
}

void declaration(Tokens& tokens, Program& program, bool integer) {
    do {
        const std::string name(tokens.take());
        if (!std::regex_match(name, identifier_pattern))
            invalid("invalid variable name: " + name);
        for (const auto word : keywords) {
            if (name == word) invalid("reserved variable name: " + name);
        }
        Variable variable{name, integer};
        std::size_t count = 1;
        constexpr std::size_t max_slots = 1048576;
        while (tokens.accept("(")) {
            const auto token = tokens.take();
            std::size_t extent = 0;
            const auto result = std::from_chars(token.data(), token.data() + token.size(), extent);
            if (result.ec != std::errc{} || result.ptr != token.data() + token.size() ||
                !extent || extent > max_slots / count)
                invalid("invalid array extent for " + name);
            count *= extent;
            variable.dimensions.push_back(extent);
            tokens.require(")");
        }
        add_variable(program, std::move(variable), count);
    } while (tokens.accept(","));
    tokens.accept(";");
    if (!tokens.at_end()) invalid("unexpected token after declaration");
}

void declare_struct(Tokens& tokens, Program& destination, const Program& type) {
    const std::string instance(tokens.take());
    if (!std::regex_match(instance, identifier_pattern)) invalid("invalid STRUCT instance name");
    if (destination.find_variable(instance)) invalid("duplicate variable: " + instance);
    for (const auto& variable : destination.variables) {
        if (variable.name.compare(0, instance.size() + 1, instance + ".") == 0)
            invalid("duplicate STRUCT instance: " + instance);
    }
    tokens.accept(";");
    if (!tokens.at_end()) invalid("expected a single STRUCT instance name");
    for (auto field : type.variables) {
        field.name = instance + "." + field.name;
        std::size_t count = 1;
        for (const auto dimension : field.dimensions) count *= dimension;
        add_variable(destination, std::move(field), count);
    }
}

Command structure(std::string_view keyword, Tokens& tokens, Program& program,
                  std::vector<Block>& blocks, const Line& line) {
    const auto pc = program.lines.size();
    if (keyword == "IF" || keyword == "WHILE") {
        Command condition{Kind::branch};
        expression(tokens, program, condition.expr);
        blocks.push_back({keyword == "IF" ? "IF" : "WHILE", pc});
        return condition;
    }

    if (blocks.empty()) invalid("unexpected " + std::string(keyword));
    auto block = std::move(blocks.back());
    blocks.pop_back();
    if (keyword == "ELSE" || keyword == "ELSEIF") {
        if (block.kind != "IF") invalid(std::string(keyword) + " without matching IF");
        program.lines[block.pc].commands.front().arg = pc + 1;
        block.exits.push_back(pc);
        if (keyword == "ELSE") {
            blocks.push_back({"ELSE", pc, std::move(block.exits)});
            return {Kind::jump};
        }
        Command condition{Kind::branch};
        expression(tokens, program, condition.expr);
        // 到达过上一个分支体时跳出，只有判定为假的边才进入这个条件。
        Line skip{line.number, line.source, {{Kind::jump, 0, {}, line.number}}};
        program.lines.push_back(std::move(skip));
        blocks.push_back({"IF", pc + 1, std::move(block.exits)});
        return condition;
    }
    for (const auto exit : block.exits) program.lines[exit].commands.front().arg = pc + 1;
    if (block.kind != "ELSE") program.lines[block.pc].commands.front().arg = pc + 1;
    if (block.kind == "WHILE") return {Kind::jump, block.pc};
    return {Kind::nop};
}

Command statement(Tokens& tokens, const Program& program, bool& has_move) {
    const auto keyword = tokens.take();
    if (keyword == "STOP") return {Kind::stop};
    if (keyword == "INTERRUPT") return {Kind::interrupt};
    if (keyword == "RET") return {Kind::ret};
    if (keyword == "CALL" || keyword == "GOTO") {
        Command command{keyword == "CALL" ? Kind::call : Kind::jump};
        command.label = tokens.take();
        if (!std::regex_match(command.label, identifier_pattern)) invalid("invalid label name");
        return command;
    }

    Command command{Kind::assign};
    if (keyword == "TILL" || keyword == "WAIT") {
        command.kind = keyword == "TILL" ? Kind::wait : Kind::delay;
    } else if (keyword == "ENABLE") {
        command.kind = Kind::invoke;
        expression(tokens, program, command.expr);
        command.expr.push_back({Op::call, 0, 0, find_function(keyword)});
        return command;
    } else if (keyword == "PTP") {
        if (has_move) invalid("only one PTP per program line");
        has_move = true;
        command.kind = Kind::move;
        bool explicit_velocity = false;
        while (tokens.accept("/")) {
            const auto switches = tokens.take();
            for (const char option : switches) {
                if (option == 'R' && !command.relative) command.relative = true;
                else if (option == 'V' && !explicit_velocity) explicit_velocity = true;
                else invalid("unsupported or duplicate PTP switch: " + std::string(1, option));
            }
        }
        const auto axis = tokens.take();
        const auto result = std::from_chars(axis.data(), axis.data() + axis.size(), command.arg);
        if (result.ec != std::errc{} || result.ptr != axis.data() + axis.size() || command.arg > 63)
            invalid("expected PTP axis (0..63), target");
        tokens.require(",");
        expression(tokens, program, command.expr);
        if (explicit_velocity) {
            tokens.require(",");
            expression(tokens, program, command.velocity);
        }
        return command;
    } else {
        const auto* variable = program.find_variable(keyword);
        if (!variable && tokens.accept("(")) {
            command.kind = Kind::invoke;
            function_call(keyword, tokens, program, command.expr, 0);
            return command;
        }
        command.arg = program.slot(keyword);
        const auto& target = program.variables[command.arg];
        for (std::size_t i = 0; i < target.dimensions.size(); ++i) {
            tokens.require("(");
            expression(tokens, program, command.indices.emplace_back());
            tokens.require(")");
        }
        tokens.require("=");
    }
    expression(tokens, program, command.expr);
    return command;
}

void statements(Tokens& tokens, const Program& program, bool& has_move,
                std::size_t number, Line& line) {
    do {
        auto command = statement(tokens, program, has_move);
        command.source_line = number;
        line.commands.push_back(std::move(command));
    } while (tokens.accept(";") && !tokens.at_end());
}
} // namespace

std::string uppercase(std::string_view text) {
    std::string result(text);
    for (char& ch : result) {
        if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
    }
    return result;
}

double parse_number(std::string_view text) {
    std::istringstream input{std::string(text)};
    input.imbue(std::locale::classic());
    double value = 0;
    if (!(input >> std::noskipws >> value) || input.peek() != std::char_traits<char>::eof()
        || !std::isfinite(value))
        invalid("invalid binary64 number: " + std::string(text));
    return value;
}

double convert_value(double value, bool integer) {
    if (!std::isfinite(value)) invalid("non-finite value");
    if (!integer) return value;
    value = std::trunc(value);
    if (value < -2147483648.0 || value > 2147483647.0) invalid("INT overflow");
    return value;
}

std::string read_file(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) invalid("cannot open " + path.u8string());
    std::ostringstream contents;
    contents << input.rdbuf();
    if (input.bad()) invalid("cannot read " + path.u8string());
    return contents.str();
}

std::size_t Program::slot(std::string_view name) const {
    const auto key = uppercase(name);
    if (const auto* variable = find_variable(key))
        return static_cast<std::size_t>(variable - variables.data());
    invalid("unknown variable: " + key);
}

const Variable* Program::find_variable(std::string_view name) const {
    for (const auto& variable : variables) {
        if (variable.name == name) return &variable;
    }
    return nullptr;
}

Program compile(std::string_view source, std::size_t token_limit) {
    if (!token_limit) invalid("token limit must be positive");
    if (source.substr(0, 3) == "\xEF\xBB\xBF") source.remove_prefix(3);
    std::istringstream input{std::string(source)};
    std::vector<Block> blocks;
    Program program;
    std::map<std::string, std::size_t> labels;
    std::map<std::string, Program> structures;
    Program* struct_fields = nullptr;
    std::size_t struct_line = 0;
    std::optional<Line> group;
    std::size_t group_tokens = 0;
    bool group_has_move = false;
    std::string raw;
    std::size_t number = 0;
    while (std::getline(input, raw)) {
        ++number;
        if (!raw.empty() && raw.back() == '\r') raw.pop_back();
        try {
            Tokens tokens(raw, token_limit);
            auto head = tokens.peek();
            if (tokens.at_end()) continue;
            if (number > std::numeric_limits<unsigned>::max())
                invalid("source line number too large");
            if (struct_fields) {
                tokens.take();
                if (head == "}") {
                    tokens.accept(";");
                    if (!tokens.at_end() || struct_fields->variables.empty())
                        invalid("expected closing brace after STRUCT fields");
                    struct_fields = nullptr;
                } else if (head == "INT" || head == "REAL") {
                    declaration(tokens, *struct_fields, head == "INT");
                } else {
                    invalid("STRUCT currently accepts INT and REAL fields");
                }
                continue;
            }
            if (head == "STRUCT") {
                if (group || !blocks.empty()) invalid("STRUCT is only allowed at buffer scope");
                tokens.take();
                const std::string name(tokens.take());
                tokens.require("{");
                if (!tokens.at_end() || !std::regex_match(name, identifier_pattern))
                    invalid("expected STRUCT name {");
                for (const auto keyword : keywords)
                    if (name == keyword) invalid("reserved STRUCT name: " + name);
                const auto [type, inserted] = structures.try_emplace(name);
                if (!inserted) invalid("duplicate STRUCT: " + name);
                struct_fields = &type->second;
                struct_line = number;
                continue;
            }
            const auto type = structures.find(std::string(head));
            if (type != structures.end() && std::regex_match(std::string(tokens.peek(1)), identifier_pattern)) {
                if (group || !blocks.empty()) invalid("STRUCT instance is only allowed at buffer scope");
                tokens.take();
                declare_struct(tokens, program, type->second);
                continue;
            }
            if (tokens.peek(1) == ":") {
                if (group || !blocks.empty()) invalid("label is only allowed at buffer scope");
                const std::string name(tokens.take());
                if (!std::regex_match(name, identifier_pattern)) invalid("invalid label name");
                if (!labels.emplace(name, program.lines.size()).second) invalid("duplicate label: " + name);
                tokens.require(":");
                if (tokens.at_end()) continue;
                head = tokens.peek();
            }
            if (group && head == "END") {
                tokens.take();
                tokens.accept(";");
                if (!tokens.at_end()) invalid("BLOCK closing END must be on its own line");
                if (group->commands.empty()) invalid("empty BLOCK");
                program.lines.push_back(std::move(*group));
                group.reset();
                continue;
            }
            if (group) {
                if (head == "BLOCK" || head == "IF" || head == "WHILE" || head == "ELSE" || head == "ELSEIF"
                    || head == "INT" || head == "REAL")
                    invalid("BLOCK accepts assignments, function calls, TILL, WAIT, PTP and STOP");
                if (tokens.size() > token_limit - group_tokens)
                    invalid("BLOCK exceeds configured token budget");
                group_tokens += tokens.size();
                statements(tokens, program, group_has_move, number, *group);
                if (!tokens.at_end()) invalid("unexpected token: " + std::string(tokens.peek()));
                group->source += "\n" + raw;
                continue;
            }
            if (head == "BLOCK") {
                tokens.take();
                tokens.accept(";");
                if (!tokens.at_end()) invalid("BLOCK must be on its own line");
                group.emplace(Line{number, raw});
                group_tokens = 0;
                group_has_move = false;
                continue;
            }
            if (head == "INT" || head == "REAL") {
                tokens.take();
                declaration(tokens, program, head == "INT");
                continue;
            }

            Line line{number, raw};
            if (head == "IF" || head == "WHILE" || head == "ELSE" || head == "ELSEIF" || head == "END") {
                tokens.take();
                auto command = structure(head, tokens, program, blocks, line);
                command.source_line = number;
                line.commands.push_back(std::move(command));
                tokens.accept(";");
            } else {
                bool has_move = false;
                statements(tokens, program, has_move, number, line);
            }
            if (!tokens.at_end()) invalid("unexpected token: " + std::string(tokens.peek()));
            program.lines.push_back(std::move(line));
        } catch (const std::runtime_error& error) {
            invalid("line " + std::to_string(number) + ": " + error.what());
        }
    }
    if (struct_fields) invalid("line " + std::to_string(struct_line) + ": unclosed STRUCT");
    if (group) invalid("line " + std::to_string(group->number) + ": unclosed BLOCK");
    if (!blocks.empty())
        invalid("line " + std::to_string(program.lines[blocks.back().pc].number) + ": unclosed block");
    if (program.lines.empty()) invalid("no executable lines");
    for (auto& line : program.lines) {
        for (auto& command : line.commands) {
            if (command.label.empty()) continue;
            const auto target = labels.find(command.label);
            if (target == labels.end() || target->second >= program.lines.size())
                invalid("line " + std::to_string(command.source_line) + ": unresolved label: " + command.label);
            command.arg = target->second;
        }
    }
    return program;
}

} // namespace acspl
