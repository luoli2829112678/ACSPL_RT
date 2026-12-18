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

const char* HRAPL_Symbol(Op op) {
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
    case Op::bit_and: return "&";
    case Op::bit_or: return "|";
    case Op::bit_xor: return "^";
    default: throw std::logic_error("invalid binary operator");
    }
}

std::string HRAPL_Variable(std::size_t slot) {
    return "c->vars[" + std::to_string(slot) + "u]";
}

std::string HRAPL_Base(const Variable& v) {
    return v.routine_reference ? "c->references[" + std::to_string(*v.fast_reference) + "u]"
                               : std::to_string(v.base) + "u";
}

std::string HRAPL_ScalarCell(const Variable& value) {
    if (value.routine_reference) return "c->vars[" + HRAPL_Base(value) + "]";
    return value.fast_reference ? "reference_" + std::to_string(*value.fast_reference) : HRAPL_Variable(value.base);
}

std::string_view HRAPL_MotionFormulaSymbol(Kind kind) {
    if (kind == Kind::connect) return "HRAPL_AxisConnect";
    if (kind == Kind::master) return "HRAPL_AxisMaster";
    return {};
}

void HRAPL_EmitByteString(std::ostream& out, std::string_view contents) {
    out << '"';
    for (const auto ch : contents) {
        const auto byte = static_cast<unsigned char>(ch);
        out << '\\' << (byte >> 6) << ((byte >> 3) & 7) << (byte & 7);
    }
    out << '"';
}

std::string HRAPL_ArrayView(const Variable& value) {
    const bool vector = value.dimensions.size() == 1;
    return "{&" + HRAPL_ScalarCell(value) + ", " + std::to_string(vector ? 1 : value.dimensions[0])
        + "u, " + std::to_string(value.dimensions.back()) + "u, " + (vector ? "true" : "false")
        + ", " + (value.integer ? "true" : "false") + "}";
}

const char* HRAPL_MatrixName(MatrixOperation operation) {
    switch (operation) {
    case MatrixOperation::copy: return "copy";
    case MatrixOperation::add: return "add";
    case MatrixOperation::subtract: return "subtract";
    case MatrixOperation::multiply: return "multiply";
    case MatrixOperation::scale: return "scale";
    case MatrixOperation::elementwise: return "elementwise";
    case MatrixOperation::divide: return "divide";
    case MatrixOperation::identity: return "identity";
    case MatrixOperation::transpose: return "transpose";
    case MatrixOperation::inverse: return "inverse";
    }
    throw std::logic_error("invalid MATRIX operation");
}

std::string HRAPL_MatrixView(const Variable& matrix) {
    return "&" + HRAPL_Variable(matrix.base) + ", " + std::to_string(matrix.dimensions[0])
         + "u, " + std::to_string(matrix.dimensions[1]) + "u";
}

void HRAPL_EmitMotionArray(std::ostream& out, const Program& program, const Command& command,
                       const std::vector<std::string>& values, const std::string& fault) {
    const auto& array = program.variables[command.arg];
    const auto axes = command.axis_count;
    const auto rows = HRAPL_MotionArrayRows(array);
    const auto columns = array.dimensions.back();
    const bool mpoint = command.kind == Kind::mpoint;
    if (mpoint) {
        const auto& used_rows = values[axes];
        const auto& points = values[axes + 1];
        out << "        if (!(" << used_rows << " == " << axes << ".0";
        for (auto row = axes + 1; row <= rows && row <= 2 * axes + 1; ++row) {
            if (HRAPL_MPointRowsForAxes(row, axes)) out << " || " << used_rows << " == " << row << ".0";
        }
        out << ") || !(" << points << " >= 1.0 && " << points << " <= " << columns
            << ".0 && std::trunc(" << points << ") == " << points << ")) return " << fault << ";\n";
    }
    out << "        " << (mpoint ? "HRAPL_AxisMPoint" : "HRAPL_AxisProjection")
        << "(axis_values, " << axes << "u, ";
    HRAPL_EmitByteString(out, array.name);
    out << ", &" << HRAPL_ScalarCell(array) << ", " << rows << "u, " << columns << "u";
    if (mpoint)
        out << ", static_cast<std::size_t>(" << values[axes] << "), static_cast<std::size_t>("
            << values[axes + 1] << ')';
    out << ");\n";
}

void HRAPL_EmitMatrix(std::ostream& out, const Program& program, const Command& command,
                 const std::string& value, const std::string& fault) {
    const auto& instruction = command.matrix;
    const auto input = [&](std::optional<std::size_t> slot) {
        return slot ? "{" + HRAPL_MatrixView(program.variables[*slot]) + "}" : "{}";
    };
    out << "        if (!acspl_matrix::HRAPL_Execute(acspl_matrix::Operation::" << HRAPL_MatrixName(instruction.operation)
        << ", " << input(instruction.left) << ", " << input(instruction.right)
        << ", {" << HRAPL_MatrixView(program.variables[command.arg]) << "}, "
        << (value.empty() ? "0.0" : value) << ", c->matrix_workspace)) return " << fault << ";\n";
}

void HRAPL_EmitIndex(std::ostream& out, const std::string& index, std::size_t extent,
                const std::string& offset, const std::string& fault) {
    out << "        if (" << index << " < 0 || " << index << " >= " << extent
        << ".0 || std::trunc(" << index << ") != " << index << ") return " << fault << ";\n"
        << "        " << offset << " = " << offset << " * " << extent
        << "u + static_cast<std::size_t>(" << index << ");\n";
}

std::string HRAPL_EmitElement(std::ostream& out, const Variable& array,
                         const std::vector<std::string>& indices,
                         const std::string& offset, const std::string& fault) {
    out << "        std::size_t " << offset << " = 0;\n";
    for (std::size_t i = 0; i < indices.size(); ++i)
        HRAPL_EmitIndex(out, indices[i], array.dimensions[i], offset, fault);
    return "c->vars[" + HRAPL_Base(array) + " + " + offset + "]";
}

void HRAPL_EmitLoad(std::ostream& out, const std::string& cell, const std::string& name,
               bool increment, const std::string& fault) {
    out << "        const double " << name << " = " << cell << ";\n";
    if (increment) {
        out << "        if (!std::isfinite(" << name << ") || " << name << " >= 2147483647.0)"
            << " return " << fault << ";\n"
            << "        " << cell << " = " << name << " + 1.0;\n";
    }
}

void HRAPL_EmitBitWord(std::ostream& out, const std::string& value, const std::string& name,
                   const std::string& fault) {
    out << "        uint32_t " << name << ";\n"
        << "        if (!HRAPL_BitWord(" << value << ", " << name << ")) return " << fault << ";\n";
}

void HRAPL_EmitBitPosition(std::ostream& out, const std::string& value, const std::string& name,
                       bool round, const std::string& fault) {
    out << "        unsigned " << name << ";\n"
        << "        if (!HRAPL_BitPosition(";
    if (round) out << "std::round(";
    out << value << (round ? ")" : "") << ", " << name << ")) return " << fault << ";\n";
}

std::string HRAPL_EmitExpression(std::ostream& out, const Program& program,
                            const std::vector<Operand>& expr, const std::string& fault,
                            const std::string& prefix = "v");

void HRAPL_EmitString(std::ostream& out, const Program& program, const StringExpression& expr,
                 const std::string& fault, const std::string& name) {
    out << "        StringValue " << name << ";\n";
    for (std::size_t i = 0; i < expr.size(); ++i) {
        const auto& part = expr[i];
        if (!part.slot) {
            out << "        if (!HRAPL_AppendString(" << name << ", ";
            HRAPL_EmitByteString(out, part.literal);
            out << ", " << part.literal.size() << "u)) return " << fault << ";\n";
            continue;
        }
        const auto& target = program.variables[*part.slot];
        auto cell = HRAPL_ScalarCell(target);
        if (!part.indices.empty()) {
            const auto prefix = name + "_p" + std::to_string(i);
            const auto offset = prefix + "_offset";
            out << "        std::size_t " << offset << " = 0;\n";
            for (std::size_t j = 0; j < part.indices.size(); ++j) {
                const auto index = HRAPL_EmitExpression(out, program, part.indices[j], fault,
                                                   prefix + "_i" + std::to_string(j) + "_");
                HRAPL_EmitIndex(out, index, target.dimensions[j], offset, fault);
            }
            cell = "c->vars[" + HRAPL_Base(target) + " + " + offset
                 + " * " + std::to_string(target.string_capacity) + "u]";
        }
        out << "        if (!HRAPL_AppendString(" << name << ", &" << cell << ", "
            << target.string_capacity << "u)) return " << fault << ";\n";
    }
}

void HRAPL_EmitDisplay(std::ostream& out, const Program& program, const DisplayInstruction& instruction,
                  const std::string& fault) {
    out << "        acspl_display::Output display(c->display_workspace, sizeof(c->display_workspace));\n";
    for (std::size_t i = 0; i < instruction.parts.size(); ++i) {
        const auto& part = instruction.parts[i];
        if (const auto* text = std::get_if<std::string>(&part.value)) {
            out << "        if (!display.HRAPL_Append(std::string_view(";
            HRAPL_EmitByteString(out, *text);
            out << ", " << text->size() << "u))) return " << fault << ";\n";
            continue;
        }
        const auto prefix = "display_part" + std::to_string(i) + "_";
        std::string value;
        if (const auto* numeric = std::get_if<std::vector<Operand>>(&part.value)) {
            value = HRAPL_EmitExpression(out, program, *numeric, fault, prefix);
        } else {
            HRAPL_EmitString(out, program, std::get<StringExpression>(part.value), fault, prefix);
            value = "std::string_view(reinterpret_cast<const char*>(" + prefix + ".bytes), " + prefix + ".size)";
        }
        const auto& format = part.format;
        out << "        if (!display.HRAPL_Append(" << value << ", {'" << format.type << "', " << format.width
            << "u, " << format.precision << ", " << (format.zero_pad ? "true" : "false")
            << "})) return " << fault << ";\n";
    }
    out << "        if (!display.HRAPL_Publish(" << (instruction.newline ? "true" : "false")
        << ")) return " << fault << ";\n";
}

std::string HRAPL_EmitExpression(std::ostream& out, const Program& program,
                            const std::vector<Operand>& expr, const std::string& fault,
                            const std::string& prefix) {
    std::vector<std::string> stack;
    for (std::size_t i = 0; i < expr.size(); ++i) {
        const auto& term = expr[i];
        const auto name = prefix + std::to_string(i);
        if (term.op == Op::literal) {
            out << "        const double " << name << " = " << std::scientific
                << std::setprecision(std::numeric_limits<double>::max_digits10)
                << term.number << ";\n";
        } else if (term.op == Op::variable || term.op == Op::inc_variable) {
            HRAPL_EmitLoad(out, HRAPL_ScalarCell(program.variables[term.slot]), name, term.op == Op::inc_variable, fault);
        } else if (term.op == Op::time) {
            out << "        const double " << name << " = HRAPL_CurrentTime(c);\n";
        } else if (term.op == Op::element || term.op == Op::inc_element) {
            const auto& array = program.variables[term.slot];
            const auto first = stack.end() - array.dimensions.size();
            const std::vector<std::string> indices(first, stack.end());
            stack.erase(first, stack.end());
            const auto cell = HRAPL_EmitElement(out, array, indices, name + "_offset", fault);
            HRAPL_EmitLoad(out, cell, name, term.op == Op::inc_element, fault);
        } else if (term.op == Op::neg || term.op == Op::logical_not) {
            out << "        const double " << name << " = " << (term.op == Op::neg ? '-' : '!')
                << stack.back() << ";\n";
            stack.pop_back();
        } else if (term.op == Op::bit_not) {
            HRAPL_EmitBitWord(out, stack.back(), name + "_word", fault);
            out << "        const double " << name << " = HRAPL_SignedWord(~" << name << "_word);\n";
            stack.pop_back();
        } else if (term.op == Op::string_compare) {
            HRAPL_EmitString(out, program, term.strings->left, fault, name + "_left");
            HRAPL_EmitString(out, program, term.strings->right, fault, name + "_right");
            out << "        const double " << name << " = HRAPL_EqualStrings(" << name << "_left, "
                << name << "_right) == " << (term.strings->equal ? "true" : "false") << ";\n";
        } else if (term.op == Op::array_call) {
            const auto& call = term.array;
            const auto first = stack.size() - call.argc;
            if (call.argc) {
                out << "        const double " << name << "_args[] = {";
                for (auto i = first; i < stack.size(); ++i) {
                    if (i != first) out << ", ";
                    out << stack[i];
                }
                out << "};\n";
            }
            const auto copies = call.operation == array_ops::Operation::copy;
            out << "        double " << name << ";\n"
                << "        if (!acspl::array_ops::HRAPL_Evaluate(static_cast<acspl::array_ops::Operation>("
                << static_cast<unsigned>(call.operation) << "), " << HRAPL_ArrayView(program.variables[call.source])
                << ", " << (copies ? HRAPL_ArrayView(program.variables[call.destination]) : "{}") << ", "
                << (call.argc ? name + "_args" : "nullptr") << ", " << call.argc << "u, "
                << (copies ? "c->array_scratch" : "nullptr") << ", " << name << ")) return " << fault << ";\n";
            stack.resize(first);
        } else if (term.op == Op::fast_call) {
            const auto& function = program.fast_functions[term.slot];
            const auto first = stack.size() - function.value_parameters;
            out << "        double " << name << ";\n"
                << "        if (fastcall_" << term.slot << "(c, " << name;
            auto value = first;
            std::size_t reference = 0;
            for (const auto& parameter : function.parameters) {
                if (parameter.reference)
                    out << ", " << HRAPL_ScalarCell(program.variables[(*term.fast_references)[reference++]]);
                else
                    out << ", " << stack[value++];
            }
            out << ") == ACSPL_FAULT) return ACSPL_FAULT;\n";
            stack.resize(first);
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
            const auto left = stack.back();
            stack.pop_back();
            if (term.op == Op::div || term.op == Op::mod)
                out << "        if (" << right << " == 0.0) return " << fault << ";\n";
            switch (term.op) {
            case Op::mod:
                out << "        const double " << name << " = std::fmod(" << left << ", " << right << ");\n";
                break;
            case Op::shl:
            case Op::shr:
            case Op::bit_select:
                HRAPL_EmitBitWord(out, left, name + "_word", fault);
                HRAPL_EmitBitPosition(out, right, name + "_count", term.op == Op::bit_select, fault);
                out << "        const double " << name << " = ";
                if (term.op == Op::shl)
                    out << "HRAPL_SignedWord(" << name << "_word << " << name << "_count)";
                else if (term.op == Op::shr)
                    out << "HRAPL_SignedWord(HRAPL_ShiftRight(" << name << "_word, " << name << "_count))";
                else
                    out << '(' << name << "_word >> " << name << "_count) & 1u";
                out << ";\n";
                break;
            case Op::bit_and:
            case Op::bit_or:
            case Op::bit_xor:
                HRAPL_EmitBitWord(out, left, name + "_left", fault);
                HRAPL_EmitBitWord(out, right, name + "_right", fault);
                out << "        const double " << name << " = HRAPL_SignedWord(" << name << "_left "
                    << HRAPL_Symbol(term.op) << ' ' << name << "_right);\n";
                break;
            default:
                out << "        const double " << name << " = " << left << ' '
                    << HRAPL_Symbol(term.op) << ' ' << right << ";\n";
                break;
            }
        }
        if (term.op != Op::literal)
            out << "        if (!std::isfinite(" << name << ")) return " << fault << ";\n";
        stack.push_back(name);
    }
    return stack.empty() ? "" : stack.back();
}

void HRAPL_EmitDelay(std::ostream& out, const Program& program, const std::vector<Operand>& expression,
                const std::string& fault, std::size_t index) {
    out << "        if (c->wait_duration_ns) {\n"
           "            if (HRAPL_WaitClock(c) - c->wait_start_ns < c->wait_duration_ns) return ACSPL_WAITING;\n"
           "            c->wait_duration_ns = 0;\n"
           "        } else {\n";
    const auto value = HRAPL_EmitExpression(out, program, expression, fault, "delay_");
    out << "            const double ns = std::ceil(" << value << " * 1000000.0);\n"
        << "            if (" << value << " < 0 || ns >= 0x1p64) return " << fault << ";\n"
        << "            if (ns > 0) {\n"
           "                c->wait_start_ns = HRAPL_WaitClock(c);\n"
           "                c->wait_duration_ns = static_cast<uint64_t>(ns);\n"
        << "                c->command = " << index << "u;\n"
           "                return ACSPL_WAITING;\n"
           "            }\n"
           "        }\n";
}

std::string HRAPL_EmitFastScalar(std::ostream&, const std::string&, bool, const std::string&, const std::string&);

void HRAPL_EmitCommand(std::ostream& out, const Program& program, const Command& command,
                  std::size_t pc, std::size_t index) {
    const auto fault = "HRAPL_NumericFault(c, " + std::to_string(command.source_line) + "u)";
    if (command.kind == Kind::delay) {
        HRAPL_EmitDelay(out, program, command.expr, fault, index);
        return;
    }
    const auto arg = command.arg;
    std::string destination;
    if (command.kind == Kind::assign) {
        const auto& target = program.variables[arg];
        destination = HRAPL_ScalarCell(target);
        if (!command.indices.empty()) {
            out << "        std::size_t destination_offset = 0;\n";
            for (std::size_t i = 0; i < command.indices.size(); ++i) {
                const auto index = HRAPL_EmitExpression(out, program, command.indices[i], fault,
                                                   "idx" + std::to_string(i) + "_");
                HRAPL_EmitIndex(out, index, target.dimensions[i], "destination_offset", fault);
            }
            destination = "c->vars[" + HRAPL_Base(target) + " + destination_offset";
            if (target.string_capacity) destination += " * " + std::to_string(target.string_capacity) + "u";
            destination += "]";
        }
        if (!command.bit_index.empty()) {
            const auto bit = HRAPL_EmitExpression(out, program, command.bit_index, fault, "bit");
            HRAPL_EmitBitPosition(out, bit, "destination_bit", false, fault);
        }
    }
    const auto value = HRAPL_EmitExpression(out, program, command.expr, fault);
    switch (command.kind) {
    case Kind::display: HRAPL_EmitDisplay(out, program, command.display, fault); break;
    case Kind::matrix: HRAPL_EmitMatrix(out, program, command, value, fault); break;
    case Kind::invoke: break; // 求值步骤已经调用函数并检查返回值。
    case Kind::assign:
        if (program.variables[arg].string_capacity) {
            HRAPL_EmitString(out, program, command.string_expr, fault, "assigned");
            out << "        if (!HRAPL_StoreString(&" << destination << ", "
                << program.variables[arg].string_capacity << "u, assigned)) return " << fault << ";\n";
            break;
        }
        if (!command.bit_index.empty()) {
            HRAPL_EmitBitWord(out, destination, "destination_word", fault);
            out << "        const uint32_t mask = uint32_t{1} << destination_bit;\n"
                << "        " << destination << " = HRAPL_SignedWord(" << value
                << " == 0 ? destination_word & ~mask : destination_word | mask);\n";
            break;
        }
        if (program.variables[arg].integer) {
            out << "        const double integer = std::round(" << value << ");\n"
                   "        if (integer < -2147483648.0 || integer > 2147483647.0)"
                   " return " << fault << ";\n";
        }
        out << "        " << destination << " = "
            << (program.variables[arg].integer ? "integer" : value) << ";\n";
        break;
    case Kind::branch:
        out << "        if (!" << value << ") return HRAPL_Advance(c, " << arg << "u);\n";
        break;
    case Kind::skip_if_false:
        out << "        if (!" << value << ") c->command = " << arg << "u;\n";
        break;
    case Kind::skip:
        out << "        c->command = " << arg << "u;\n";
        break;
    case Kind::repeat_block:
        out << "        c->command = " << arg << "u;\n        return ACSPL_RUNNING;\n";
        break;
    case Kind::loop_enter:
        out << "        const double repetitions = std::round(" << value << ");\n";
        if (command.local_target)
            out << "        if (repetitions <= 0) c->command = " << arg << "u;\n        else {\n";
        else
            out << "        if (repetitions <= 0) return HRAPL_Advance(c, " << arg << "u);\n";
        out << "        if (repetitions >= 0x1p64) return " << fault << ";\n"
            << "        c->loop_remaining[c->call_depth * " << program.loop_count << "u + "
            << command.loop_slot << "u] = static_cast<uint64_t>(repetitions);\n";
        if (command.local_target) out << "        }\n";
        break;
    case Kind::loop_next:
        out << "        auto& remaining = c->loop_remaining[c->call_depth * " << program.loop_count << "u + "
            << command.loop_slot << "u];\n"
            << "        if (!remaining) { c->error = ACSPL_BAD_STATE; return ACSPL_FAULT; }\n";
        if (command.local_target)
            out << "        if (--remaining) { c->command = " << arg << "u; return ACSPL_RUNNING; }\n";
        else
            out << "        if (--remaining) return HRAPL_Advance(c, " << arg << "u);\n";
        break;
    case Kind::switch_branch: {
        out << "        if (std::trunc(" << value << ") != " << value << " || " << value
            << " < -2147483648.0 || " << value << " > 2147483647.0) return " << fault << ";\n"
            << "        switch (static_cast<int32_t>(" << value << ")) {\n";
        const auto target = [&](std::size_t label) {
            if (command.local_target) out << "c->command = " << label << "u; break;\n";
            else out << "return HRAPL_Advance(c, " << label << "u);\n";
        };
        for (const auto& entry : command.cases) {
            out << "        case " << entry.first << ": ";
            target(entry.second);
        }
        out << "        default: ";
        target(arg);
        out << "        }\n";
        break;
    }
    case Kind::jump:
        out << "        return HRAPL_Advance(c, " << arg << "u);\n";
        break;
    case Kind::enter: {
        const auto& f = program.routines[arg];
        const auto& call = *command.routine;
        out << "        if (c->call_depth >= " << max_call_depth
            << "u) { c->error = ACSPL_CALL_STACK; return ACSPL_FAULT; }\n"
               "        for (uint32_t n = 0; n < c->call_depth; ++n)\n"
               "            if (c->returns[n].routine == " << arg + 1
            << "u) { c->error = ACSPL_CALL_STACK; return ACSPL_FAULT; }\n";
        for (std::size_t i = 0; i < f.values.size(); ++i) {
            const auto prefix = "param_" + std::to_string(i) + "_";
            const auto& target = program.variables[f.values[i]];
            const auto x = HRAPL_EmitExpression(out, program, call.values[i], fault, prefix);
            const auto actual = HRAPL_EmitFastScalar(out, x, target.integer, prefix + "int", fault);
            out << "        " << HRAPL_ScalarCell(target) << " = " << actual << ";\n";
        }
        for (std::size_t i = 0; i < f.references.size(); ++i)
            out << "        " << HRAPL_Base(program.variables[f.references[i]]) << " = "
                << HRAPL_Base(program.variables[call.references[i]]) << ";\n";
        out << "        c->returns[c->call_depth++] = {" << pc << "u, " << index + 1
            << "u, " << arg + 1 << "u, " << program.variables[call.destination].base << "u};\n"
            << "        return HRAPL_Advance(c, " << f.entry << "u);\n";
        break;
    }
    case Kind::missing_return:
        out << "        c->error = ACSPL_FAST_NO_RETURN; return ACSPL_FAULT;\n";
        break;
    case Kind::leave: {
        const auto result = HRAPL_EmitFastScalar(out, command.expr.empty() ? "0.0" : value,
            program.routines[arg].result == FastType::integer, "result", fault);
        out << "        if (!c->call_depth || c->call_depth > " << max_call_depth
            << "u || c->returns[c->call_depth-1].routine != " << arg + 1
            << "u) { c->error = ACSPL_CALL_STACK; return ACSPL_FAULT; }\n"
               "        const auto point = c->returns[--c->call_depth];\n"
               "        c->vars[point.destination] = " << result << ";\n"
               "        c->pc = point.pc; c->command = point.command; return ACSPL_RUNNING;\n";
        break;
    }
    case Kind::call: {
        const auto last = index + 1 == program.lines[pc].commands.size();
        out << "        if (c->call_depth >= " << max_call_depth
            << "u) { c->error = ACSPL_CALL_STACK; return ACSPL_FAULT; }\n"
            << "        c->returns[c->call_depth++] = {" << (last ? pc + 1 : pc)
            << "u, " << (last ? 0 : index + 1) << (program.routines.empty() ? "u};\n" : "u, 0, 0};\n")
            << "        return HRAPL_Advance(c, " << arg << "u);\n";
        break;
    }
    case Kind::ret:
        if (!program.autoroutines.empty())
            out << "        if (c->autoroutine.active && c->call_depth == c->autoroutine.call_depth)\n"
                   "            return HRAPL_ResumeInterrupted(c);\n";
        out << "        if (!c->call_depth || c->call_depth > " << max_call_depth
            << "u) { c->error = ACSPL_CALL_STACK; return ACSPL_FAULT; }\n"
            << "        const auto point = c->returns[--c->call_depth];\n"
            << "        const auto result = HRAPL_Advance(c, point.pc);\n"
            << "        c->command = point.command;\n"
            << "        return result;\n";
        break;
    case Kind::wait:
        if (command.timeout.empty()) {
            out << "        if (!" << value << ") { c->command = " << index
                << "u; return ACSPL_WAITING; }\n";
        } else {
            out << "        if (" << value << ") {\n"
                   "            c->wait_duration_ns = 0;\n"
                   "        } else {\n";
            HRAPL_EmitDelay(out, program, command.timeout, fault, index);
            out << "        }\n";
        }
        break;
    case Kind::delay:
        break;
    case Kind::axis:
    case Kind::mpoint:
    case Kind::projection: {
        const auto axes = command.axis_count;
        const auto switches = command.axis_switches;
        std::vector<std::string> values;
        for (const auto& expression : command.axis_values)
            values.push_back(HRAPL_EmitExpression(out, program, expression, fault, "axis_" + std::to_string(values.size()) + "_"));
        if (!values.empty()) {
            out << "        const double axis_values[] = {" << values.front();
            for (std::size_t i = 1; i < values.size(); ++i) out << ", " << values[i];
            out << "};\n";
        }
        for (std::size_t i = 0; i < axes; ++i)
            out << "        if (" << values[i] << " < 0 || " << values[i] << " > 63 || std::trunc("
                << values[i] << ") != " << values[i] << ") return " << fault << ";\n";
        if (command.kind != Kind::axis) {
            HRAPL_EmitMotionArray(out, program, command, values, fault);
            break;
        }
        const std::string_view name(command.axis_command->name);
        const bool explicit_velocity = HRAPL_HasPtpSwitch(switches, HRAPLPtpSwitch::VelocityOverride);
        if (name == "PTP" && explicit_velocity)
            out << "        if (axis_values[" << axes * 2 << "] <= 0) return " << fault << ";\n";
        if (name == "ENABLE" && axes == 1) {
            out << "        if (!std::isfinite(HRAPL_InvokeEnable(axis_values))) return " << fault << ";\n";
        } else {
            out << "        " << command.axis_command->external_symbol << '('
                << (values.empty() ? "nullptr" : "axis_values") << ", " << axes << "u, "
                << values.size() - axes << "u, " << switches << "u);\n";
        }
        if (name == "PTP" && axes == 1) {
            out << "        c->move.axis = static_cast<uint32_t>(axis_values[0]);\n"
                << "        c->move.target = axis_values[1];\n"
                << "        c->move.relative = " << HRAPL_HasPtpSwitch(switches, HRAPLPtpSwitch::Relative) << "u;\n"
                << "        c->move.has_velocity = " << explicit_velocity << "u;\n"
                << "        c->move.velocity = " << (explicit_velocity ? "axis_values[2]" : "0.0") << ";\n"
                << "        ++c->move_count;\n";
        }
        break;
    }
    case Kind::connect:
    case Kind::master:
        out << "        if (!(" << value << " >= 0 && " << value << " <= " << ACSPLAxisMaxIndex
            << " && std::trunc(" << value << ") == " << value << ")) return " << fault << ";\n"
            << "        " << HRAPL_MotionFormulaSymbol(command.kind) << "(static_cast<uint32_t>(" << value << "), ";
        HRAPL_EmitByteString(out, command.motion_formula);
        out << ", " << command.motion_formula.size() << "u);\n";
        break;
    case Kind::interrupt:
        out << "        ++c->interrupt_count;\n";
        break;
    case Kind::stop: out << "        return HRAPL_Finish(c);\n"; break;
    case Kind::buffer_control:
        if (!value.empty()) {
            out << "        if (" << value << " < 0 || " << value << " > 63 || std::trunc("
                << value << ") != " << value << ") return " << fault << ";\n";
            out << "        if (" << value << " != 0) { c->error = ACSPL_BAD_STATE; return ACSPL_FAULT; }\n";
        }
        switch (command.buffer_instruction.action) {
        case BufferAction::stop:
        case BufferAction::stop_all:
            out << "        return HRAPL_Finish(c);\n";
            break;
        case BufferAction::enable_on:
        case BufferAction::disable_on:
            if (!program.autoroutines.empty())
                out << "        c->autoroutines_disabled = "
                    << (command.buffer_instruction.action == BufferAction::disable_on ? 1 : 0) << "u;\n";
            break;
        case BufferAction::start:
        case BufferAction::pause:
        case BufferAction::resume:
            out << "        c->error = ACSPL_BAD_STATE;\n"
                   "        return ACSPL_FAULT;\n";
            break;
        }
        break;
    case Kind::autoroutine_header:
        out << "        c->error = ACSPL_DIRECT_AUTOROUTINE;\n"
               "        return ACSPL_FAULT;\n";
        break;
    case Kind::fast_header:
        out << "        c->error = ACSPL_FAST_DIRECT_ENTRY;\n"
               "        return ACSPL_FAULT;\n";
        break;
    case Kind::nop: break;
    }
}

std::string HRAPL_EmitFastScalar(std::ostream& out, const std::string& value, bool integer,
                             const std::string& rounded, const std::string& fault) {
    if (!integer) return value;
    out << "        const double " << rounded << " = std::round(" << value << ");\n"
        << "        if (" << rounded << " < -2147483648.0 || " << rounded
        << " > 2147483647.0) return " << fault << ";\n";
    return rounded;
}

void HRAPL_EmitFastFunction(std::ostream& out, const Program& program, std::size_t index) {
    const auto& function = program.fast_functions[index];
    const auto arity = function.parameters.size();
    const auto entry_fault = "HRAPL_NumericFault(c, " + std::to_string(function.body.number) + "u)";
    out << "[[maybe_unused]] static ACSPL_Status fastcall_" << index << "(ACSPL_Context *c, double& result";
    for (std::size_t i = 0; i < arity; ++i) {
        if (function.parameters[i].reference)
            out << ", [[maybe_unused]] double& " << HRAPL_ScalarCell(program.variables[function.cells[i]]);
        else
            out << ", double parameter_" << i;
    }
    out << ") {\n";
    for (std::size_t i = 0; i < function.cells.size(); ++i) {
        const auto& target = program.variables[function.cells[i]];
        if (target.fast_reference) continue;
        const auto value = i < arity ? HRAPL_EmitFastScalar(out, "parameter_" + std::to_string(i), target.integer,
                                      "rounded_" + std::to_string(i), entry_fault) : "0.0";
        out << "        " << HRAPL_Variable(target.base) << " = " << value << ";\n";
    }
    const auto& commands = function.body.commands;
    std::set<std::size_t> labels;
    for (const auto& command : commands)
        if (command.kind == Kind::skip || command.kind == Kind::skip_if_false) labels.insert(command.arg);
    for (std::size_t i = 0; i < commands.size(); ++i) {
        if (labels.count(i)) out << "    fast_line_" << i << ":\n";
        out << "    {\n";
        const auto& command = commands[i];
        const auto fault = "HRAPL_NumericFault(c, " + std::to_string(command.source_line) + "u)";
        switch (command.kind) {
        case Kind::ret: {
            std::string value = "0.0";
            if (!command.expr.empty()) {
                value = HRAPL_EmitExpression(out, program, command.expr, fault);
                value = HRAPL_EmitFastScalar(out, value, function.result == FastType::integer, "rounded", fault);
            }
            out << "        result = " << value << ";\n        return ACSPL_RUNNING;\n";
            break;
        }
        case Kind::skip_if_false: {
            const auto value = HRAPL_EmitExpression(out, program, command.expr, fault);
            out << "        if (!" << value << ") goto fast_line_" << command.arg << ";\n";
            break;
        }
        case Kind::skip:
            out << "        goto fast_line_" << command.arg << ";\n";
            break;
        default:
            HRAPL_EmitCommand(out, program, command, 0, i);
            break;
        }
        out << "    }\n";
    }
    if (labels.count(commands.size())) out << "    fast_line_" << commands.size() << ":\n";
    out << "    c->source_line = " << function.body.number << "u;\n"
           "    c->error = ACSPL_FAST_NO_RETURN;\n"
           "    return ACSPL_FAULT;\n"
           "}\n";
}

void HRAPL_EmitAutoroutines(std::ostream& out, const Program& program) {
    if (program.autoroutines.empty()) return;
    out << "static ACSPL_Status HRAPL_ResumeInterrupted(ACSPL_Context *c) {\n"
           "    c->pc = c->autoroutine.pc;\n"
           "    c->command = c->autoroutine.command;\n"
           "    c->wait_start_ns = c->autoroutine.wait_start_ns;\n"
           "    c->wait_duration_ns = c->autoroutine.wait_duration_ns;\n"
           "    c->autoroutine.active = 0;\n"
           "    return c->autoroutine.status;\n"
           "}\n"
           "static ACSPL_Status HRAPL_PollAutoroutines(ACSPL_Context *c) {\n"
           "    if (c->autoroutines_disabled) return c->status;\n"
           "    uint32_t selected = 0;\n";
    for (std::size_t i = 0; i < program.autoroutines.size(); ++i) {
        const auto& autoroutine = program.autoroutines[i];
        const auto fault = "HRAPL_NumericFault(c, " + std::to_string(program.lines[autoroutine.header].number) + "u)";
        out << "    {\n";
        const auto condition = HRAPL_EmitExpression(out, program, autoroutine.condition, fault);
        out << "        const bool level = " << condition << " != 0;\n"
            << "        if (level && !c->autoroutine_levels[" << i << "u] && !c->autoroutine.active && !selected)\n"
            << "            selected = " << autoroutine.header + 1 << "u;\n"
            << "        c->autoroutine_levels[" << i << "u] = level;\n"
            << "    }\n";
    }
    out << "    if (!selected) return c->status;\n"
           "    c->autoroutine = {c->pc, c->command, c->call_depth, c->status,\n"
           "                      c->wait_start_ns, c->wait_duration_ns, 1};\n"
           "    c->wait_start_ns = c->wait_duration_ns = 0;\n"
           "    return HRAPL_Advance(c, selected);\n"
           "}\n";
}

void HRAPL_Replace(std::string& text, const std::string& marker, const std::string& value) {
    const auto at = text.find(marker);
    if (at == std::string::npos) throw std::logic_error("missing template marker: " + marker);
    text.replace(at, marker.size(), value);
}

void HRAPL_WriteFile(const std::filesystem::path& path, const std::string& text) {
    std::ofstream output(path, std::ios::binary);
    output.exceptions(std::ios::failbit | std::ios::badbit);
    output << text;
    output.close();
}

} // namespace

void HRAPL_EmitNative(const Program& program, const std::filesystem::path& output) {
    std::ostringstream slots, body, initializers, autoroutine_helpers, fastcall_helpers;
    std::set<std::string_view> externals, axis_externals, motion_formula_externals;
    bool reads_time = false, uses_mpoint = false, uses_projection = false;
    bool uses_array_functions = false;
    body.imbue(std::locale::classic());
    autoroutine_helpers.imbue(std::locale::classic());
    fastcall_helpers.imbue(std::locale::classic());
    const auto collect = [&](auto&& self, const std::vector<Operand>& expression) -> void {
        for (const auto& operand : expression) {
            if (operand.function && operand.function->external_symbol)
                externals.insert(operand.function->external_symbol);
            if (operand.op == Op::time) reads_time = true;
            if (operand.op == Op::array_call) uses_array_functions = true;
            if (operand.strings) {
                for (const auto* side : {&operand.strings->left, &operand.strings->right})
                    for (const auto& part : *side)
                        for (const auto& index : part.indices) self(self, index);
            }
        }
    };
    for (std::size_t i = 0; i < program.fast_functions.size(); ++i) {
        const auto& function = program.fast_functions[i];
        for (const auto& command : function.body.commands) collect(collect, command.expr);
        HRAPL_EmitFastFunction(fastcall_helpers, program, i);
    }
    for (const auto& autoroutine : program.autoroutines) collect(collect, autoroutine.condition);
    HRAPL_EmitAutoroutines(autoroutine_helpers, program);
    initializers.imbue(std::locale::classic());
    if (program.entry) initializers << "    c->pc = " << program.entry << "u;\n";
    initializers << std::scientific << std::setprecision(std::numeric_limits<double>::max_digits10);
    for (const auto& [slot, value] : program.initial_values)
        initializers << "    c->vars[" << slot << "u] = " << value << ";\n";
    for (const auto& variable : program.variables) {
        if (!variable.hidden_from_buffer && variable.name.find('.') == std::string::npos)
            slots << "#define ACSPL_VAR_" << variable.name << ' ' << variable.base << "u\n";
    }
    for (std::size_t pc = 0; pc < program.lines.size(); ++pc) {
        const auto& line = program.lines[pc];
        body << "case " << pc << "u:\n    c->source_line = " << line.number << "u;\n";
        for (std::size_t i = 0; i < line.commands.size(); ++i) {
            const auto& command = line.commands[i];
            for (const auto& part : command.display.parts) {
                if (const auto* numeric = std::get_if<std::vector<Operand>>(&part.value))
                    collect(collect, *numeric);
                if (const auto* strings = std::get_if<StringExpression>(&part.value))
                    for (const auto& item : *strings)
                        for (const auto& index : item.indices) collect(collect, index);
            }
            collect(collect, command.expr);
            collect(collect, command.bit_index);
            collect(collect, command.timeout);
            for (const auto& index : command.indices) collect(collect, index);
            for (const auto& part : command.string_expr)
                for (const auto& index : part.indices) collect(collect, index);
            for (const auto& expression : command.axis_values) collect(collect, expression);
            if (command.routine)
                for (const auto& expression : command.routine->values) collect(collect, expression);
            uses_mpoint |= command.kind == Kind::mpoint;
            uses_projection |= command.kind == Kind::projection;
            if (const auto symbol = HRAPL_MotionFormulaSymbol(command.kind); !symbol.empty())
                motion_formula_externals.insert(symbol);
            if (command.axis_command) {
                if (std::string_view(command.axis_command->name) == "ENABLE" && command.axis_count == 1)
                    externals.insert("HRAPL_InvokeEnable");
                else
                    axis_externals.insert(command.axis_command->external_symbol);
            }
            body << "    if (c->command <= " << i << "u) {\n";
            HRAPL_EmitCommand(body, program, line.commands[i], pc, i);
            body << "    }\n";
        }
        body << "    return HRAPL_Advance(c, " << pc + 1 << "u);\n";
    }

    std::string header(native_header), source(native_source);
    std::string declarations;
    for (const auto symbol : externals)
        declarations += "extern \"C\" double " + std::string(symbol) + "(const double*) noexcept;\n";
    for (const auto symbol : axis_externals)
        declarations += "extern \"C\" void " + std::string(symbol)
                      + "(const double*, std::size_t, std::size_t, uint32_t) noexcept;\n";
    for (const auto symbol : motion_formula_externals)
        declarations += "extern \"C\" void " + std::string(symbol)
                      + "(uint32_t, const char*, std::size_t) noexcept;\n";
    if (uses_mpoint)
        declarations += "extern \"C\" void HRAPL_AxisMPoint(const double*, std::size_t, const char*, "
                        "const double*, std::size_t, std::size_t, std::size_t, std::size_t) noexcept;\n";
    if (uses_projection)
        declarations += "extern \"C\" void HRAPL_AxisProjection(const double*, std::size_t, const char*, "
                        "const double*, std::size_t, std::size_t) noexcept;\n";
    HRAPL_Replace(header, "@SLOTS@", slots.str());
    HRAPL_Replace(header, "@COUNT@", std::to_string(program.storage ? program.storage : 1));
    const auto array_scratch = HRAPL_ArrayCopyCapacity(program);
    HRAPL_Replace(header, "@ARRAY_SCRATCH@", array_scratch
        ? "    double array_scratch[" + std::to_string(array_scratch) + "]; /* COPY 的暂存区。 */"
        : "");
    HRAPL_Replace(header, "@CALL_DEPTH@", std::to_string(max_call_depth));
    HRAPL_Replace(header, "@ROUTINE_FRAME@", program.routines.empty() ? "" :
        "        uint32_t routine, destination; /* 函数编号与返回值位置。 */\n");
    HRAPL_Replace(header, "@ROUTINE_BINDINGS@", program.routines.empty() || !program.fast_reference_cells ? "" :
        "    uint32_t references[" + std::to_string(program.fast_reference_cells) + "]; /* 引用形参偏移。 */");
    HRAPL_Replace(header, "@MATRIX_STORAGE@", program.matrix_workspace
        ? "    double matrix_workspace[" + std::to_string(program.matrix_workspace) + "];\n"
        : "");
    HRAPL_Replace(source, "@MATRIX_KERNEL@", program.matrix_workspace ? native_matrix_kernel : "");
    HRAPL_Replace(header, "@DISPLAY_STORAGE@", program.display_workspace
        ? "    char display_workspace[" + std::to_string(program.display_workspace) + "];\n"
        : "");
    HRAPL_Replace(source, "@DISPLAY_KERNEL@", program.display_workspace ? native_display_kernel : "");
    HRAPL_Replace(header, "@LOOP_STORAGE@", program.loop_count
        ? "    uint64_t loop_remaining[" + std::to_string(program.loop_count * (max_call_depth + 1))
          + "]; /* 各调用层的 LOOP 剩余次数。 */\n"
        : "");
    const bool has_autoroutines = !program.autoroutines.empty();
    HRAPL_Replace(header, "@AUTOROUTINE_STORAGE@", has_autoroutines
        ? "    uint8_t autoroutine_levels[" + std::to_string(program.autoroutines.size()) + "];\n"
          "    uint8_t autoroutines_disabled; /* ENABLEON 或 DISABLEON 设置的激活许可。 */\n"
          "    struct {\n"
          "        uint32_t pc, command, call_depth;\n"
          "        ACSPL_Status status;\n"
          "        uint64_t wait_start_ns, wait_duration_ns;\n"
          "        uint8_t active;\n"
          "    } autoroutine; /* ON 挂起主程序时保存的执行位置和等待时间。 */\n"
        : "");
    HRAPL_Replace(source, "@AUTOROUTINE_HELPERS@", autoroutine_helpers.str());
    HRAPL_Replace(source, "@FASTCALL_HELPERS@", fastcall_helpers.str());
    HRAPL_Replace(source, "@TERMINAL_TEST@", has_autoroutines
        ? "c->status == ACSPL_FAULT" : "c->status == ACSPL_DONE || c->status == ACSPL_FAULT");
    HRAPL_Replace(source, "@STEP_CYCLE@", has_autoroutines
        ? "    c->status = HRAPL_PollAutoroutines(c);\n"
          "    if (c->status != ACSPL_DONE && c->status != ACSPL_FAULT) c->status = HRAPL_Step(c);"
        : "    c->status = HRAPL_Step(c);");
    HRAPL_Replace(source, "@AUTOROUTINE_TERMINAL@", has_autoroutines
        ? "    if (c->status == ACSPL_DONE || c->status == ACSPL_FAULT) c->autoroutine.active = 0;\n"
        : "");
    HRAPL_Replace(source, "@LINES@", std::to_string(program.lines.size()));
    HRAPL_Replace(source, "@TIME_INIT@", reads_time ? "    c->epoch_ns = HRAPL_WaitClock(c);" : "");
    HRAPL_Replace(source, "@VARIABLE_INIT@", initializers.str());
    HRAPL_Replace(source, "@ARRAY_KERNEL@", uses_array_functions ? array_kernel : "");
    HRAPL_Replace(source, "@EXTERNALS@", declarations);
    HRAPL_Replace(source, "@BODY@", body.str());
    std::filesystem::create_directories(output);
    HRAPL_WriteFile(output / "acspl.h", header);
    HRAPL_WriteFile(output / "acspl.cpp", source);
}

} // namespace acspl
