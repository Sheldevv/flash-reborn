#include "flashreborn/scripting/VisualScriptCompile.h"

#include "CompilerInternal.h"

#include <utility>

namespace fbr::scripting {

namespace {

using namespace detail;

std::string blockContext(const VisualBlock& block, const std::string& where) {
    std::string text = where + " block '" + block.type + "'";
    if (!block.id.empty()) text += " (id '" + block.id + "')";
    return text;
}

bool readInput(const VisualBlock& block, const std::string& key, std::string& out) {
    auto it = block.inputs.find(key);
    if (it == block.inputs.end()) return false;
    out = it->second;
    return true;
}

// Reads a raw (non-expression) input such as a key, object, or scene name.
bool requiredRawInput(const VisualBlock& block, const std::string& key, std::string& out,
                      std::vector<std::string>& errors, const std::string& context) {
    if (!readInput(block, key, out) || trim(out).empty()) {
        errors.push_back(context + ": missing input '" + key + "'");
        return false;
    }
    out = trim(out);
    return true;
}

IrExpr requiredExprInput(const VisualBlock& block, const std::string& key, std::vector<std::string>& errors,
                         const std::string& context) {
    std::string source;
    if (!readInput(block, key, source) || trim(source).empty()) {
        errors.push_back(context + ": missing input '" + key + "'");
        return IrExpr::numberLiteral(0.0);
    }
    return parseOrZero(source, errors, context + " input '" + key + "'");
}

std::string selfNameFor(const std::string& name, const std::string& selfName) {
    std::string t = trim(name);
    if (t == "self") return selfName;
    return t;
}

std::string describeBlockTrigger(const IrHandler& handler) {
    std::string text = toString(handler.trigger);
    if (handler.trigger == IrTrigger::OnKeyPressed || handler.trigger == IrTrigger::OnKeyReleased) {
        text += " (" + handler.subject + ")";
    } else if (handler.trigger == IrTrigger::OnClick) {
        text += handler.subject.empty() ? " (any)" : " (" + handler.subject + ")";
    } else if (handler.trigger == IrTrigger::OnCollision) {
        text += " (" + handler.subject + ", " + handler.other + ")";
    } else if (handler.trigger == IrTrigger::OnMessage || handler.trigger == IrTrigger::OnTimer) {
        text += " (" + handler.subject + ")";
    }
    return text;
}

std::vector<IrStmt> compileBlockList(const std::vector<VisualBlock>& blocks, std::vector<std::string>& errors,
                                     const std::string& where);

std::vector<IrStmt> compileStatement(const VisualBlock& block, std::vector<std::string>& errors,
                                     const std::string& where) {
    using Kind = IrStmt::Kind;
    std::vector<IrStmt> out;
    const std::string& type = block.type;
    const std::string context = blockContext(block, where);

    if (type == "control_if") {
        IrStmt stmt = IrStmt::make(Kind::If);
        stmt.expr = requiredExprInput(block, "condition", errors, context);
        stmt.body = compileBlockList(block.body, errors, context + " > then");
        stmt.elseBody = compileBlockList(block.elseBody, errors, context + " > else");
        out.push_back(std::move(stmt));
        return out;
    }
    if (type == "control_repeat") {
        IrStmt stmt = IrStmt::make(Kind::Repeat);
        stmt.expr = requiredExprInput(block, "times", errors, context);
        stmt.body = compileBlockList(block.body, errors, context + " > body");
        out.push_back(std::move(stmt));
        return out;
    }
    if (type == "variables_set" || type == "variables_change") {
        std::string variable;
        if (!requiredRawInput(block, "variable", variable, errors, context)) return out;
        if (!isIdentifier(variable)) {
            errors.push_back(context + ": variable name '" + variable + "' is not a valid identifier");
            return out;
        }
        IrStmt stmt = IrStmt::make(type == "variables_set" ? Kind::SetVar : Kind::AddVar);
        stmt.target = variable;
        stmt.expr = requiredExprInput(block, "value", errors, context);
        out.push_back(std::move(stmt));
        return out;
    }
    if (type == "object_set_property") {
        std::string property;
        if (!requiredRawInput(block, "property", property, errors, context)) return out;
        std::string object;
        readInput(block, "object", object);
        IrStmt stmt = IrStmt::make(Kind::SetProperty);
        stmt.target = normalizeObjectName(object);
        stmt.property = property;
        stmt.expr = requiredExprInput(block, "value", errors, context);
        out.push_back(std::move(stmt));
        return out;
    }
    if (type == "object_destroy") {
        std::string object;
        readInput(block, "object", object);
        IrStmt stmt = IrStmt::make(Kind::Destroy);
        stmt.target = normalizeObjectName(object);
        out.push_back(std::move(stmt));
        return out;
    }
    if (type == "object_spawn") {
        std::string name;
        if (!requiredRawInput(block, "name", name, errors, context)) return out;
        IrStmt stmt = IrStmt::make(Kind::Spawn);
        stmt.target = name;
        stmt.expr = requiredExprInput(block, "x", errors, context);
        stmt.expr2 = requiredExprInput(block, "y", errors, context);
        out.push_back(std::move(stmt));
        return out;
    }
    if (type == "object_move_by") {
        std::string object;
        readInput(block, "object", object);
        std::string target = normalizeObjectName(object);
        IrExpr dx = requiredExprInput(block, "dx", errors, context);
        IrExpr dy = requiredExprInput(block, "dy", errors, context);
        IrStmt moveX = IrStmt::make(Kind::SetProperty);
        moveX.target = target;
        moveX.property = "x";
        moveX.expr = IrExpr::binary("+", IrExpr::property(target, "x"), std::move(dx));
        IrStmt moveY = IrStmt::make(Kind::SetProperty);
        moveY.target = target;
        moveY.property = "y";
        moveY.expr = IrExpr::binary("+", IrExpr::property(target, "y"), std::move(dy));
        out.push_back(std::move(moveX));
        out.push_back(std::move(moveY));
        return out;
    }
    if (type == "scene_goto") {
        std::string scene;
        if (!requiredRawInput(block, "scene", scene, errors, context)) return out;
        IrStmt stmt = IrStmt::make(Kind::GotoScene);
        stmt.target = scene;
        out.push_back(std::move(stmt));
        return out;
    }
    if (type == "scene_next") {
        out.push_back(IrStmt::make(Kind::NextScene));
        return out;
    }
    if (type == "sound_play") {
        std::string sound;
        if (!requiredRawInput(block, "sound", sound, errors, context)) return out;
        IrStmt stmt = IrStmt::make(Kind::PlaySound);
        stmt.target = sound;
        out.push_back(std::move(stmt));
        return out;
    }
    if (type == "debug_log") {
        std::string raw;
        if (!readInput(block, "value", raw)) {
            errors.push_back(context + ": missing input 'value'");
            raw.clear();
        }
        IrStmt stmt = IrStmt::make(Kind::Log);
        IrExpr parsed;
        if (parseExpression(raw, parsed)) {
            stmt.expr = std::move(parsed);
        } else {
            // Plain text is allowed in debug_log and is logged as a string.
            stmt.expr = IrExpr::stringLiteral(raw);
        }
        out.push_back(std::move(stmt));
        return out;
    }
    if (type == "event_emit") {
        std::string message;
        if (!requiredRawInput(block, "message", message, errors, context)) return out;
        IrStmt stmt = IrStmt::make(Kind::Emit);
        stmt.target = message;
        std::string payload;
        if (readInput(block, "payload", payload) && !trim(payload).empty()) {
            stmt.flag = true;
            stmt.expr = parseOrZero(payload, errors, context + " input 'payload'");
        }
        out.push_back(std::move(stmt));
        return out;
    }
    if (type == "function_call") {
        std::string name;
        if (!requiredRawInput(block, "name", name, errors, context)) return out;
        if (!isIdentifier(name)) {
            errors.push_back(context + ": function name '" + name + "' is not a valid identifier");
            return out;
        }
        IrStmt stmt = IrStmt::make(Kind::CallFunction);
        stmt.target = name;
        std::string rawArgs;
        if (readInput(block, "args", rawArgs) && !trim(rawArgs).empty()) {
            std::vector<std::string> parts = splitList(rawArgs);
            for (std::size_t i = 0; i < parts.size(); ++i) {
                if (parts[i].empty()) {
                    errors.push_back(context + ": argument " + std::to_string(i + 1) + " is empty");
                    stmt.args.push_back(IrExpr::numberLiteral(0.0));
                    continue;
                }
                stmt.args.push_back(parseOrZero(parts[i], errors, context + " argument " + std::to_string(i + 1)));
            }
        }
        out.push_back(std::move(stmt));
        return out;
    }
    if (type == "control_return") {
        IrStmt stmt = IrStmt::make(Kind::Return);
        std::string value;
        if (readInput(block, "value", value) && !trim(value).empty()) {
            stmt.flag = true;
            stmt.expr = parseOrZero(value, errors, context + " input 'value'");
        }
        out.push_back(std::move(stmt));
        return out;
    }
    if (type == "control_break") {
        out.push_back(IrStmt::make(Kind::Break));
        return out;
    }
    if (type == "control_continue") {
        out.push_back(IrStmt::make(Kind::Continue));
        return out;
    }
    if (type.rfind("event_", 0) == 0 || type == "function_define") {
        errors.push_back(context + ": event and function blocks must be at the top level");
        return out;
    }
    errors.push_back(context + ": unknown block type '" + type + "'");
    return out;
}

std::vector<IrStmt> compileBlockList(const std::vector<VisualBlock>& blocks, std::vector<std::string>& errors,
                                     const std::string& where) {
    std::vector<IrStmt> out;
    for (const auto& block : blocks) {
        std::vector<IrStmt> compiled = compileStatement(block, errors, where);
        for (auto& stmt : compiled) out.push_back(std::move(stmt));
    }
    return out;
}

bool eventInput(const VisualBlock& block, const std::string& key, std::string& out, bool required,
                std::vector<std::string>& errors, const std::string& context) {
    if (readInput(block, key, out)) {
        out = trim(out);
        if (out.empty() && required) {
            errors.push_back(context + ": missing input '" + key + "'");
            return false;
        }
        return true;
    }
    if (required) {
        errors.push_back(context + ": missing input '" + key + "'");
        return false;
    }
    out.clear();
    return true;
}

void compileTopBlock(const VisualBlock& block, const std::string& scriptName, const std::string& selfName,
                     ScriptProgram& program, std::vector<std::string>& errors) {
    const std::string& type = block.type;
    const std::string context = blockContext(block, "top-level");

    if (type == "function_define") {
        IrFunction function;
        std::string name;
        if (!eventInput(block, "name", name, true, errors, context)) return;
        if (!isIdentifier(name)) {
            errors.push_back(context + ": function name '" + name + "' is not a valid identifier");
            return;
        }
        function.name = name;
        for (const auto& existing : program.functions) {
            if (existing.name == name) {
                errors.push_back(context + ": duplicate function '" + name + "'");
                return;
            }
        }
        std::string rawParams;
        if (readInput(block, "params", rawParams) && !trim(rawParams).empty()) {
            for (const auto& part : splitList(rawParams)) {
                if (!isIdentifier(part)) {
                    errors.push_back(context + ": parameter '" + part + "' is not a valid identifier");
                    continue;
                }
                function.params.push_back(part);
            }
        }
        function.body = compileBlockList(block.body, errors, context + " body");
        program.functions.push_back(std::move(function));
        return;
    }

    IrHandler handler;
    bool isEvent = true;
    if (type == "event_when_started") {
        handler.trigger = IrTrigger::OnStart;
    } else if (type == "event_every_update") {
        handler.trigger = IrTrigger::OnUpdate;
    } else if (type == "event_when_key") {
        std::string key;
        if (!eventInput(block, "key", key, true, errors, context)) return;
        handler.trigger = IrTrigger::OnKeyPressed;
        handler.subject = key;
    } else if (type == "event_when_clicked") {
        std::string object;
        if (!eventInput(block, "object", object, false, errors, context)) return;
        handler.trigger = IrTrigger::OnClick;
        handler.subject = selfNameFor(object, selfName);
    } else if (type == "event_when_collision") {
        std::string a;
        std::string b;
        if (!eventInput(block, "a", a, true, errors, context)) return;
        if (!eventInput(block, "b", b, true, errors, context)) return;
        handler.trigger = IrTrigger::OnCollision;
        handler.subject = selfNameFor(a, selfName);
        handler.other = selfNameFor(b, selfName);
    } else if (type == "event_when_message") {
        std::string message;
        if (!eventInput(block, "message", message, true, errors, context)) return;
        handler.trigger = IrTrigger::OnMessage;
        handler.subject = message;
    } else if (type == "event_every_seconds") {
        std::string raw;
        if (!eventInput(block, "seconds", raw, true, errors, context)) return;
        double seconds = 0.0;
        if (!parseDoubleLiteral(raw, seconds) || seconds <= 0.0) {
            errors.push_back(context + ": 'seconds' must be a positive number literal");
            return;
        }
        handler.trigger = IrTrigger::OnTimer;
        handler.subject = formatNumber(seconds);
    } else {
        isEvent = false;
    }
    if (!isEvent) {
        errors.push_back(context + ": statement blocks must be inside an event or function");
        return;
    }
    handler.source = "Blocks: " + scriptName + " / " + describeBlockTrigger(handler);
    handler.body = compileBlockList(block.body, errors, context + " body");
    program.handlers.push_back(std::move(handler));
}

} // namespace

CompileResult compileBlocks(const VisualScript& script, const std::string& selfName) {
    CompileResult result;
    result.program.selfName = selfName;
    compileVariables(result.program, script.variables, result.errors);
    for (const auto& block : script.blocks) {
        compileTopBlock(block, script.name, selfName, result.program, result.errors);
    }
    result.ok = result.errors.empty();
    return result;
}

} // namespace fbr::scripting
