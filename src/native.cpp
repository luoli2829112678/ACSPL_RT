#include "engine.hpp"
#include "templates.hpp"

#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <set>
#include <sstream>
#include <stdexcept>

namespace acspl {
namespace {

const char* symbol(Op op) {
    switch (op) {
    case Op::add: return "+";
    case Op::sub: return "-";
    case Op::mul: return "*";
    case Op::div: return "/";
    case Op::eq: return "==";
    case Op::ne: return "!=";
    case Op::lt: return "<";
    case Op::le: return "<=";
    case Op::gt: return ">";
    case Op::ge: return ">=";
    default: throw std::logic_error("invalid binary operator");
    }
}

std::string variable(std::size_t slot) {
    return "c->vars[" + std::to_string(slot) + "u]";
}

void emit_index(std::ostream& out, const std::string& index, std::size_t extent,
                const std::string& offset, const std::string& fault) {
    out << "        if (" << index << " < 0 || " << index << " >= " << extent
        << ".0 || std::trunc(" << index << ") != " << index << ") return " << fault << ";\n"
        << "        " << offset << " = " << offset << " * " << extent
        << "u + static_cast<std::size_t>(" << index << ");\n";
}

std::string emit_element(std::ostream& out, const Variable& array,
                         const std::vector<std::string>& indices,
                         const std::string& offset, const std::string& fault) {
    out << "        std::size_t " << offset << " = 0;\n";
    for (std::size_t i = 0; i < indices.size(); ++i)
        emit_index(out, indices[i], array.dimensions[i], offset, fault);
    return "c->vars[" + std::to_string(array.base) + "u + " + offset + "]";
}

std::string emit_expression(std::ostream& out, const Program& program,
                            const std::vector<Operand>& expr, const std::string& fault,
                            const std::string& prefix = "v") {
    std::vector<std::string> stack;
    for (std::size_t i = 0; i < expr.size(); ++i) {
        const auto& term = expr[i];
        const auto name = prefix + std::to_string(i);
        if (term.op == Op::literal) {
            out << "        const double " << name << " = " << std::scientific
                << std::setprecision(std::numeric_limits<double>::max_digits10)
                << term.number << ";\n";
        } else if (term.op == Op::variable) {
            out << "        const double " << name << " = " << variable(program.variables[term.slot].base) << ";\n";
        } else if (term.op == Op::time) {
            out << "        const double " << name << " = current_time(c);\n";
        } else if (term.op == Op::element) {
            const auto& array = program.variables[term.slot];
            const auto first = stack.end() - array.dimensions.size();
            const std::vector<std::string> indices(first, stack.end());
            stack.erase(first, stack.end());
            const auto cell = emit_element(out, array, indices, name + "_offset", fault);
            out << "        const double " << name << " = " << cell << ";\n";
        } else if (term.op == Op::neg) {
            out << "        const double " << name << " = -" << stack.back() << ";\n";
            stack.pop_back();
        } else if (term.op == Op::call && term.function->external_symbol && term.function->arity == 0) {
            out << "        const double " << name << " = " << term.function->external_symbol << "(nullptr);\n";
        } else if (term.op == Op::call) {
            const auto first = stack.size() - term.function->arity;
            out << "        const double " << name << " = [&] {\n"
                << "            [[maybe_unused]] const double args[] = {";
            if (first == stack.size()) out << "0.0";
            for (auto arg = first; arg < stack.size(); ++arg) {
                if (arg != first) out << ", ";
                out << stack[arg];
            }
            out << "};\n            return ";
            if (term.function->external_symbol)
                out << term.function->external_symbol << "(args)";
            else
                out << '(' << term.function->cpp << ')';
            out << ";\n        }();\n";
            stack.resize(first);
        } else {
            const auto right = stack.back();
            stack.pop_back();
            if (term.op == Op::div)
                out << "        if (" << right << " == 0.0) return " << fault << ";\n";
            out << "        const double " << name << " = " << stack.back()
                << ' ' << symbol(term.op) << ' ' << right << ";\n";
            stack.pop_back();
        }
        if (term.op != Op::literal)
            out << "        if (!std::isfinite(" << name << ")) return " << fault << ";\n";
        stack.push_back(name);
    }
    return stack.empty() ? "" : stack.back();
}

void emit_command(std::ostream& out, const Program& program, const Command& command,
                  std::size_t pc, std::size_t index) {
    const auto fault = "numeric_fault(c, " + std::to_string(command.source_line) + "u)";
    if (command.kind == Kind::delay) {
        out << "        if (c->wait_duration_ns) {\n"
               "            if (wait_clock(c) - c->wait_start_ns < c->wait_duration_ns) return ACSPL_WAITING;\n"
               "            c->wait_duration_ns = 0;\n"
               "        } else {\n";
    }
    const auto arg = command.arg;
    std::string destination;
    if (command.kind == Kind::assign) {
        const auto& target = program.variables[arg];
        destination = variable(target.base);
        if (!command.indices.empty()) {
            out << "        std::size_t destination_offset = 0;\n";
            for (std::size_t i = 0; i < command.indices.size(); ++i) {
                const auto index = emit_expression(out, program, command.indices[i], fault,
                                                   "idx" + std::to_string(i) + "_");
                emit_index(out, index, target.dimensions[i], "destination_offset", fault);
            }
            destination = "c->vars[" + std::to_string(target.base) + "u + destination_offset]";
        }
    }
    const auto value = emit_expression(out, program, command.expr, fault);
    switch (command.kind) {
    case Kind::invoke: break; // 求值步骤已经调用函数并检查返回值。
    case Kind::assign:
        if (program.variables[arg].integer) {
            out << "        const double integer = std::trunc(" << value << ");\n"
                   "        if (integer < -2147483648.0 || integer > 2147483647.0)"
                   " return " << fault << ";\n";
        }
        out << "        " << destination << " = "
            << (program.variables[arg].integer ? "integer" : value) << ";\n";
        break;
    case Kind::branch:
        out << "        if (!" << value << ") return advance(c, " << arg << "u);\n";
        break;
    case Kind::jump:
        out << "        return advance(c, " << arg << "u);\n";
        break;
    case Kind::call: {
        const auto last = index + 1 == program.lines[pc].commands.size();
        out << "        if (c->call_depth >= " << max_call_depth
            << "u) { c->error = ACSPL_CALL_STACK; return ACSPL_FAULT; }\n"
            << "        c->returns[c->call_depth++] = {" << (last ? pc + 1 : pc)
            << "u, " << (last ? 0 : index + 1) << "u};\n"
            << "        return advance(c, " << arg << "u);\n";
        break;
    }
    case Kind::ret:
        out << "        if (!c->call_depth || c->call_depth > " << max_call_depth
            << "u) { c->error = ACSPL_CALL_STACK; return ACSPL_FAULT; }\n"
            << "        const auto point = c->returns[--c->call_depth];\n"
            << "        const auto result = advance(c, point.pc);\n"
            << "        c->command = point.command;\n"
            << "        return result;\n";
        break;
    case Kind::wait:
        out << "        if (!" << value << ") { c->command = " << index
            << "u; return ACSPL_WAITING; }\n";
        break;
    case Kind::delay:
        out << "            const double ns = std::ceil(" << value << " * 1000000.0);\n"
            << "            if (" << value << " < 0 || ns >= 0x1p64) return " << fault << ";\n"
            << "            if (ns > 0) {\n"
               "                c->wait_start_ns = wait_clock(c);\n"
               "                c->wait_duration_ns = static_cast<uint64_t>(ns);\n"
            << "                c->command = " << index << "u;\n"
               "                return ACSPL_WAITING;\n"
               "            }\n"
               "        }\n";
        break;
    case Kind::move: {
        const auto velocity = emit_expression(out, program, command.velocity, fault, "velocity");
        if (!velocity.empty())
            out << "        if (" << velocity << " <= 0) return " << fault << ";\n";
        out << "        c->move.axis = " << arg << "u;\n"
            << "        c->move.target = " << value << ";\n"
            << "        c->move.relative = " << (command.relative ? "1u" : "0u") << ";\n"
            << "        c->move.has_velocity = " << (velocity.empty() ? "0u" : "1u") << ";\n"
            << "        c->move.velocity = " << (velocity.empty() ? "0.0" : velocity) << ";\n"
            << "        ++c->move_count;\n";
        break;
    }
    case Kind::interrupt:
        out << "        ++c->interrupt_count;\n";
        break;
    case Kind::stop: out << "        return finish(c);\n"; break;
    case Kind::nop: break;
    }
}

void replace(std::string& text, const std::string& marker, const std::string& value) {
    const auto at = text.find(marker);
    if (at == std::string::npos) throw std::logic_error("missing template marker: " + marker);
    text.replace(at, marker.size(), value);
}

void write_file(const std::filesystem::path& path, const std::string& text) {
    std::ofstream output(path, std::ios::binary);
    output.exceptions(std::ios::failbit | std::ios::badbit);
    output << text;
    output.close();
}

} // namespace

void emit_native(const Program& program, const std::filesystem::path& output) {
    std::ostringstream slots, body;
    std::set<std::string_view> externals;
    bool reads_time = false;
    body.imbue(std::locale::classic());
    for (const auto& variable : program.variables) {
        if (variable.name.find('.') == std::string::npos)
            slots << "#define ACSPL_VAR_" << variable.name << ' ' << variable.base << "u\n";
    }
    for (std::size_t pc = 0; pc < program.lines.size(); ++pc) {
        const auto& line = program.lines[pc];
        body << "case " << pc << "u:\n    c->source_line = " << line.number << "u;\n";
        for (std::size_t i = 0; i < line.commands.size(); ++i) {
            const auto collect = [&](const std::vector<Operand>& expression) {
                for (const auto& operand : expression) {
                    if (operand.function && operand.function->external_symbol)
                        externals.insert(operand.function->external_symbol);
                    if (operand.op == Op::time) reads_time = true;
                }
            };
            collect(line.commands[i].expr);
            collect(line.commands[i].velocity);
            for (const auto& index : line.commands[i].indices) collect(index);
            body << "    if (c->command <= " << i << "u) {\n";
            emit_command(body, program, line.commands[i], pc, i);
            body << "    }\n";
        }
        body << "    return advance(c, " << pc + 1 << "u);\n";
    }

    std::string header(native_header), source(native_source);
    std::string declarations;
    for (const auto symbol : externals)
        declarations += "extern \"C\" double " + std::string(symbol) + "(const double*) noexcept;\n";
    replace(header, "@SLOTS@", slots.str());
    replace(header, "@COUNT@", std::to_string(program.storage ? program.storage : 1));
    replace(header, "@CALL_DEPTH@", std::to_string(max_call_depth));
    replace(source, "@LINES@", std::to_string(program.lines.size()));
    replace(source, "@TIME_INIT@", reads_time ? "    c->epoch_ns = wait_clock(c);" : "");
    replace(source, "@EXTERNALS@", declarations);
    replace(source, "@BODY@", body.str());
    std::filesystem::create_directories(output);
    write_file(output / "acspl.h", header);
    write_file(output / "acspl.cpp", source);
}

} // namespace acspl
