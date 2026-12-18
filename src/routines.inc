// Included in compiler.cpp to use the same tokenizer, expression parser and symbol table.
const std::string* HRAPL_InstanceType(const Program& p, const std::string& instance) {
    const auto local = p.local_types.find(instance);
    if (local != p.local_types.end()) return &local->second;
    const auto it = p.instance_types.find(instance);
    if (it == p.instance_types.end()) return nullptr;
    return &it->second;
}

void HRAPL_BindStruct(const Program& p, RoutineCall& call, const std::string& instance,
                      const std::string& type) {
    const auto* actual = HRAPL_InstanceType(p, instance);
    if (!actual || *actual != type) HRAPL_Invalid("expected STRUCT " + type + " for " + instance);
    for (const auto& field : p.structures.at(type).variables) {
        const auto slot = p.HRAPL_Slot(instance + "." + field.name);
        if (p.variables[slot].dimensions != field.dimensions)
            HRAPL_Invalid("expected a single STRUCT instance");
        call.references.push_back(slot);
    }
}

bool HRAPL_RoutineCall(std::string_view name, Tokens& tokens, const Program& p,
                       std::vector<Operand>& out, unsigned depth, bool statement) {
    if (p.routines.empty()) return false;
    std::string receiver, key(name);
    const auto dot = name.rfind('.');
    if (dot != std::string_view::npos) {
        receiver = name.substr(0, dot);
        const auto* type = HRAPL_InstanceType(p, receiver);
        if (!type) return false;
        key = *type + "::" + std::string(name.substr(dot + 1));
    }
    const auto index = HRAPL_RoutineIndex(p, key);
    if (!index) return false;
    if (p.active_fast_function) HRAPL_Invalid("FASTCALL cannot call a user-defined function");
    const auto& f = p.routines[*index];
    if (f.result == FastType::nothing && !statement) HRAPL_Invalid("VOID cannot be used as a value: " + key);
    Operand term{Op::routine_call, 0, *index};
    term.routine = std::make_shared<RoutineCall>();
    auto& call = *term.routine;
    if (!receiver.empty()) HRAPL_BindStruct(p, call, receiver, *HRAPL_InstanceType(p, receiver));
    for (std::size_t i = 0; i < f.parameters.size(); ++i) {
        if (i) tokens.HRAPL_Require(",");
        const auto& param = f.parameters[i];
        if (!param.reference) {
            HRAPL_Expression(tokens, p, call.values.emplace_back(), 1, depth + 1);
        } else if (param.type == "INT" || param.type == "REAL") {
            const auto slot = p.HRAPL_Slot(tokens.HRAPL_Take());
            const auto& v = p.variables[slot];
            if (!v.dimensions.empty() || v.string_capacity || v.integer != (param.type == "INT"))
                HRAPL_Invalid("REF requires a scalar of type " + param.type);
            call.references.push_back(slot);
        } else {
            HRAPL_BindStruct(p, call, std::string(tokens.HRAPL_Take()), param.type);
        }
    }
    tokens.HRAPL_Require(")");
    out.push_back(std::move(term));
    return true;
}

std::size_t HRAPL_RoutineCell(Program& p, Variable v, bool reference) {
    const auto slot = p.variables.size();
    if (!p.fast_scope.emplace(v.name, slot).second) HRAPL_Invalid("duplicate function local: " + v.name);
    v.hidden_from_buffer = true;
    v.routine_reference = reference;
    if (reference) v.fast_reference = p.fast_reference_cells++;
    HRAPL_AddVariable(p, std::move(v), 1);
    return slot;
}

void HRAPL_RoutineSignature(Tokens& tokens, Program& p, std::size_t number, const std::string& raw,
                             std::string owner) {
    const auto type = tokens.HRAPL_Take();
    const auto result = type == "INT" ? FastType::integer : type == "REAL" ? FastType::real : FastType::nothing;
    std::string name(tokens.HRAPL_Take());
    if (tokens.HRAPL_Accept(":")) {
        tokens.HRAPL_Require(":");
        if (!owner.empty() || !p.structures.count(name)) HRAPL_Invalid("unknown method owner: " + name);
        owner = name;
        name = tokens.HRAPL_Take();
    }
    HRAPL_CheckIdentifierName(name);
    if (!owner.empty()) name = owner + "::" + name;
    tokens.HRAPL_Require("(");
    std::vector<Parameter> params;
    std::vector<std::string> names;
    if (!tokens.HRAPL_Accept(")")) {
        do {
            const std::string t(tokens.HRAPL_Take());
            const bool composite = p.structures.count(t) != 0;
            if (!composite && t != "INT" && t != "REAL") HRAPL_Invalid("invalid parameter type: " + t);
            const bool ref = tokens.HRAPL_Accept("REF") || composite;
            const std::string id(tokens.HRAPL_Take());
            HRAPL_CheckIdentifierName(id);
            if (std::find(names.begin(), names.end(), id) != names.end()) HRAPL_Invalid("duplicate parameter: " + id);
            names.push_back(id);
            params.push_back({t, ref});
        } while (tokens.HRAPL_Accept(","));
        tokens.HRAPL_Require(")");
    }
    const bool definition = tokens.HRAPL_Accept("{");
    if (!definition) tokens.HRAPL_Accept(";");
    if (!tokens.HRAPL_AtEnd()) HRAPL_Invalid("unexpected token after routine signature");
    auto index = HRAPL_RoutineIndex(p, name);
    if (!index) {
        if (owner.empty()) {
            HRAPL_CheckDeclarationName(p, name);
            if (HRAPL_FindFunction(name)) HRAPL_Invalid("reserved function name: " + name);
        }
        index = p.routines.size();
        p.routines.push_back({name, result, params, number});
    }
    auto& f = p.routines[*index];
    if (result != f.result || params != f.parameters) HRAPL_Invalid("signature mismatch: " + name);
    if (!definition) return;
    if (f.entry) HRAPL_Invalid("duplicate function definition: " + name);
    p.active_routine = index;
    p.lines.push_back({number, raw, {{Kind::fast_header, 0, {}, number}}});
    f.entry = p.lines.size();
    // Composite references are bound field by field, including nested arrays and strings.
    auto bind = [&](const std::string& prefix, const std::string& t) {
        if (!prefix.empty()) p.local_types.emplace(prefix, t);
        const auto& layout = p.structures.at(t);
        const auto path = prefix.empty() ? "" : prefix + ".";
        for (const auto& [nested, child] : layout.instance_types) p.local_types.emplace(path + nested, child);
        for (auto field : layout.variables) {
            field.name = path + field.name;
            f.references.push_back(HRAPL_RoutineCell(p, std::move(field), true));
        }
    };
    if (!owner.empty()) bind("", owner);
    for (std::size_t i = 0; i < params.size(); ++i) {
        const auto& param = params[i];
        if (p.structures.count(param.type)) bind(names[i], param.type);
        else {
            const auto slot = HRAPL_RoutineCell(p, Variable{names[i], param.type == "INT"}, param.reference);
            (param.reference ? f.references : f.values).push_back(slot);
        }
    }
}

// Extract calls after branch targets have been resolved. Each site owns a return cell.
// Keeping calls in the same Line preserves inline IF and semicolon continuation points.
void HRAPL_LowerCalls(Program& p, Line& line) {
    std::vector<Command> expanded;
    std::vector<std::size_t> positions;
    const auto lower = [&](auto&& self, std::vector<Operand>& expr) -> void {
        for (auto& term : expr) {
            if (term.strings) {
                HRAPL_ValidateDisplayStrings(term.strings->left);
                HRAPL_ValidateDisplayStrings(term.strings->right);
            }
            if (term.op != Op::routine_call) continue;
            const auto& f = p.routines[term.slot];
            auto& call = *term.routine;
            if (call.references.size() != f.references.size() || call.values.size() != f.values.size())
                HRAPL_Invalid("inconsistent function parameters: " + f.name);
            for (auto& value : call.values) self(self, value);
            const auto slot = p.variables.size();
            Variable temp{"", f.result == FastType::integer};
            temp.hidden_from_buffer = true;
            HRAPL_AddVariable(p, std::move(temp), 1);
            Command enter{Kind::enter, term.slot, {}, line.number};
            call.destination = slot;
            enter.routine = std::move(term.routine);
            expanded.push_back(std::move(enter));
            term = Operand{Op::variable, 0, slot};
        }
    };
    for (auto& c : line.commands) {
        positions.push_back(expanded.size());
        for (auto& index : c.indices) lower(lower, index);
        for (auto& part : c.string_expr) for (auto& index : part.indices) lower(lower, index);
        for (auto& arg : c.axis_values) lower(lower, arg);
        lower(lower, c.bit_index);
        if (c.kind == Kind::wait)
            for (const auto& term : c.expr)
                if (term.op == Op::routine_call) HRAPL_Invalid("TILL condition cannot suspend inside a function call");
        lower(lower, c.expr);
        lower(lower, c.timeout);
        expanded.push_back(std::move(c));
    }
    positions.push_back(expanded.size());
    for (auto& c : expanded) {
        if (c.local_target || c.kind == Kind::skip || c.kind == Kind::skip_if_false || c.kind == Kind::repeat_block) {
            c.arg = positions.at(c.arg);
            for (auto& item : c.cases) item.second = positions.at(item.second);
        }
    }
    line.commands = std::move(expanded);
}
