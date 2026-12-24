#include "flashreborn/scripting/VisualScriptCompile.h"

#include "CompilerInternal.h"

#include <utility>

namespace fbr::scripting {

namespace {

using namespace detail;

bool isTriggerType(const std::string& type) {
    return type == "start" || type == "update" || type == "keyPressed" || type == "keyReleased" ||
           type == "collision" || type == "objectClicked" || type == "message" || type == "timer";
}

bool isComparisonOp(const std::string& op) {
    return op == "==" || op == "!=" || op == "<" || op == "<=" || op == ">" || op == ">=";
}

std::string selfNameFor(const std::string& name, const std::string& selfName) {
    std::string t = trim(name);
    if (t == "self") return selfName;
    return t;
}

// Adds one non-trigger condition to a guard expression. Returns false and records an
// error when the condition cannot be compiled.
void appendGuardCondition(const EventCondition& condition, IrExpr& guard, std::vector<std::string>& errors,
                          const std::string& context) {
    if (condition.type == "always") return;
    if (condition.type == "variableCompare") {
        std::string variable = trim(condition.subject);
        if (variable.empty()) {
            errors.push_back(context + ": variableCompare condition needs a variable name");
            return;
        }
        if (!isComparisonOp(condition.op)) {
            errors.push_back(context + ": unknown comparison operator '" + condition.op + "'");
            return;
        }
        IrExpr rhs = parseOrZero(condition.value, errors, context + ": variableCompare '" + variable + "'");
        guard = logicalAnd(guard, IrExpr::binary(condition.op, IrExpr::variable(variable), std::move(rhs)));
        return;
    }
    if (condition.type == "expression") {
        IrExpr expr = parseOrZero(condition.value, errors, context + ": expression condition");
        guard = logicalAnd(guard, std::move(expr));
        return;
    }
    errors.push_back(context + ": unknown condition type '" + condition.type + "'");
}

void applyTrigger(const EventCondition& condition, IrHandler& handler, const std::string& selfName,
                  std::vector<std::string>& errors, const std::string& context) {
    if (condition.type == "start") {
        handler.trigger = IrTrigger::OnStart;
        handler.subject.clear();
        handler.other.clear();
    } else if (condition.type == "update") {
        handler.trigger = IrTrigger::OnUpdate;
        handler.subject.clear();
        handler.other.clear();
    } else if (condition.type == "keyPressed" || condition.type == "keyReleased") {
        std::string key = trim(condition.subject);
        if (key.empty()) {
            errors.push_back(context + ": '" + condition.type + "' trigger needs a key name");
            key = "?";
        }
        handler.trigger = condition.type == "keyPressed" ? IrTrigger::OnKeyPressed : IrTrigger::OnKeyReleased;
        handler.subject = key;
    } else if (condition.type == "collision") {
        std::string a = selfNameFor(condition.subject, selfName);
        std::string b = selfNameFor(condition.value, selfName);
        if (a.empty() || b.empty()) {
            errors.push_back(context + ": collision trigger needs two object names");
        }
        handler.trigger = IrTrigger::OnCollision;
        handler.subject = a;
        handler.other = b;
    } else if (condition.type == "objectClicked") {
        handler.trigger = IrTrigger::OnClick;
        handler.subject = selfNameFor(condition.subject, selfName);
    } else if (condition.type == "message") {
        std::string message = trim(condition.subject);
        if (message.empty()) {
            errors.push_back(context + ": message trigger needs a message name");
        }
        handler.trigger = IrTrigger::OnMessage;
        handler.subject = message;
    } else if (condition.type == "timer") {
        double seconds = 0.0;
        if (!parseDoubleLiteral(condition.subject, seconds) || seconds <= 0.0) {
            errors.push_back(context + ": timer trigger needs a positive number of seconds in the subject");
            seconds = 1.0;
        }
        handler.trigger = IrTrigger::OnTimer;
        handler.subject = formatNumber(seconds);
    }
}

std::string describeHandler(const IrHandler& handler) {
    std::string text = toString(handler.trigger);
    switch (handler.trigger) {
    case IrTrigger::OnKeyPressed:
    case IrTrigger::OnKeyReleased:
    case IrTrigger::OnMessage:
    case IrTrigger::OnTimer:
        text += " (" + handler.subject + ")";
        break;
    case IrTrigger::OnClick:
        text += handler.subject.empty() ? " (any)" : " (" + handler.subject + ")";
        break;
    case IrTrigger::OnCollision:
        text += " (" + handler.subject + ", " + handler.other + ")";
        break;
    case IrTrigger::OnStart:
    case IrTrigger::OnUpdate:
        break;
    }
    return text;
}

void compileEventAction(const EventAction& action, std::vector<IrStmt>& out, std::vector<std::string>& errors,
                        const std::string& context) {
    const std::string& type = action.type;
    auto valueExpr = [&](const std::string& source, const std::string& what) {
        return parseOrZero(source, errors, context + " action '" + type + "' " + what);
    };
    if (type == "set" || type == "add") {
        std::string variable = trim(action.target);
        if (variable.empty()) {
            errors.push_back(context + ": '" + type + "' action needs a variable name");
            return;
        }
        IrStmt stmt = IrStmt::make(type == "set" ? IrStmt::Kind::SetVar : IrStmt::Kind::AddVar);
        stmt.target = variable;
        stmt.expr = valueExpr(action.value, "value");
        out.push_back(std::move(stmt));
        return;
    }
    if (type == "setProperty") {
        std::string property = trim(action.property);
        if (property.empty()) {
            errors.push_back(context + ": setProperty action needs a property name");
            return;
        }
        IrStmt stmt = IrStmt::make(IrStmt::Kind::SetProperty);
        stmt.target = normalizeObjectName(action.target);
        stmt.property = property;
        stmt.expr = valueExpr(action.value, "value");
        out.push_back(std::move(stmt));
        return;
    }
    if (type == "destroy") {
        IrStmt stmt = IrStmt::make(IrStmt::Kind::Destroy);
        stmt.target = normalizeObjectName(action.target);
        out.push_back(std::move(stmt));
        return;
    }
    if (type == "spawn") {
        std::string name = trim(action.target);
        if (name.empty()) {
            errors.push_back(context + ": spawn action needs an object or symbol name");
            return;
        }
        IrStmt stmt = IrStmt::make(IrStmt::Kind::Spawn);
        stmt.target = name;
        stmt.expr = valueExpr(action.value, "x value");
        stmt.expr2 = valueExpr(action.value2, "y value");
        out.push_back(std::move(stmt));
        return;
    }
    if (type == "gotoScene") {
        std::string scene = trim(action.target);
        if (scene.empty()) {
            errors.push_back(context + ": gotoScene action needs a scene name");
            return;
        }
        IrStmt stmt = IrStmt::make(IrStmt::Kind::GotoScene);
        stmt.target = scene;
        out.push_back(std::move(stmt));
        return;
    }
    if (type == "nextScene") {
        out.push_back(IrStmt::make(IrStmt::Kind::NextScene));
        return;
    }
    if (type == "gotoFrame") {
        IrStmt stmt = IrStmt::make(IrStmt::Kind::GotoFrame);
        stmt.target = normalizeObjectName(action.target);
        stmt.expr = valueExpr(action.value, "frame value");
        std::string mode = trim(action.value2);
        if (mode.empty() || mode == "stop") {
            stmt.flag = false;
        } else if (mode == "play") {
            stmt.flag = true;
        } else {
            errors.push_back(context + ": gotoFrame second value must be 'play' or 'stop', got '" + action.value2 + "'");
            stmt.flag = false;
        }
        out.push_back(std::move(stmt));
        return;
    }
    if (type == "playSound") {
        std::string sound = trim(action.target);
        if (sound.empty()) {
            errors.push_back(context + ": playSound action needs an asset name");
            return;
        }
        IrStmt stmt = IrStmt::make(IrStmt::Kind::PlaySound);
        stmt.target = sound;
        out.push_back(std::move(stmt));
        return;
    }
    if (type == "log") {
        std::string first = trim(action.value);
        std::string second = trim(action.value2);
        IrStmt stmt = IrStmt::make(IrStmt::Kind::Log);
        if (first.empty() && second.empty()) {
            errors.push_back(context + ": log action needs a value expression");
            stmt.expr = IrExpr::stringLiteral("");
        } else if (first.empty()) {
            stmt.expr = parseOrZero(second, errors, context + " action 'log' value");
        } else {
            IrExpr base = parseOrZero(action.value, errors, context + " action 'log' value");
            if (!second.empty()) {
                IrExpr payload = parseOrZero(action.value2, errors, context + " action 'log' payload");
                base = IrExpr::binary("+", IrExpr::binary("+", std::move(base), IrExpr::stringLiteral(" ")),
                                      std::move(payload));
            }
            stmt.expr = std::move(base);
        }
        out.push_back(std::move(stmt));
        return;
    }
    if (type == "emit") {
        std::string message = trim(action.target);
        if (message.empty()) {
            errors.push_back(context + ": emit action needs a message name");
            return;
        }
        IrStmt stmt = IrStmt::make(IrStmt::Kind::Emit);
        stmt.target = message;
        std::string payloadSource = !trim(action.value).empty() ? action.value : action.value2;
        if (!trim(payloadSource).empty()) {
            stmt.flag = true;
            stmt.expr = parseOrZero(payloadSource, errors, context + " action 'emit' payload");
        }
        out.push_back(std::move(stmt));
        return;
    }
    errors.push_back(context + ": unknown action type '" + type + "'");
}

void compileSubEvent(const EventRow& row, std::vector<IrStmt>& out, std::vector<std::string>& errors,
                     const std::string& context);

void compileActionList(const std::vector<EventAction>& actions, std::vector<IrStmt>& out,
                       std::vector<std::string>& errors, const std::string& context) {
    for (const auto& action : actions) compileEventAction(action, out, errors, context);
}

void compileSubEvent(const EventRow& row, std::vector<IrStmt>& out, std::vector<std::string>& errors,
                     const std::string& context) {
    if (!row.enabled) return;
    IrExpr guard = IrExpr::trueValue();
    for (const auto& condition : row.conditions) {
        if (isTriggerType(condition.type)) {
            errors.push_back(context + ": trigger condition '" + condition.type + "' is not allowed in a sub-event");
            continue;
        }
        appendGuardCondition(condition, guard, errors, context);
    }
    IrStmt ifStmt = IrStmt::make(IrStmt::Kind::If);
    ifStmt.expr = std::move(guard);
    compileActionList(row.actions, ifStmt.body, errors, context);
    for (const auto& sub : row.subEvents) compileSubEvent(sub, ifStmt.body, errors, context + " > sub-event");
    out.push_back(std::move(ifStmt));
}

void compileTopRow(const EventGroup& group, const EventRow& row, int rowNumber, const std::string& selfName,
                   ScriptProgram& program, std::vector<std::string>& errors) {
    std::string context = "EventSheet group '" + group.name + "' row " + std::to_string(rowNumber);
    std::vector<const EventCondition*> triggers;
    IrHandler handler;
    std::vector<std::string> guardTexts;

    for (const auto& condition : row.conditions) {
        if (isTriggerType(condition.type)) {
            triggers.push_back(&condition);
        } else {
            appendGuardCondition(condition, handler.condition, errors, context);
            if (condition.type == "variableCompare") {
                guardTexts.push_back(condition.subject + " " + condition.op + " " + condition.value);
            } else if (condition.type == "expression") {
                guardTexts.push_back(condition.value);
            }
        }
    }
    if (triggers.size() > 1) {
        std::string names;
        for (const auto* trigger : triggers) {
            if (!names.empty()) names += ", ";
            names += trigger->type;
        }
        errors.push_back(context + ": a row can have only one trigger condition, found " + std::to_string(triggers.size()) +
                         " (" + names + "); split the row into separate rows");
    } else if (triggers.size() == 1) {
        applyTrigger(*triggers.front(), handler, selfName, errors, context);
    } else {
        handler.trigger = IrTrigger::OnUpdate;
    }
    for (const auto& text : guardTexts) {
        if (!handler.conditionText.empty()) handler.conditionText += " && ";
        handler.conditionText += text;
    }
    handler.source = "EventSheet: " + group.name + " / " + describeHandler(handler);

    compileActionList(row.actions, handler.body, errors, context);
    for (const auto& sub : row.subEvents) compileSubEvent(sub, handler.body, errors, context + " > sub-event");
    program.handlers.push_back(std::move(handler));
}

} // namespace

CompileResult compileEventSheet(const VisualScript& script, const std::string& selfName) {
    CompileResult result;
    result.program.selfName = selfName;
    compileVariables(result.program, script.variables, result.errors);

    for (const auto& group : script.eventSheet.groups) {
        if (!group.enabled) continue;
        int rowNumber = 0;
        for (const auto& row : group.rows) {
            ++rowNumber;
            if (!row.enabled) continue;
            compileTopRow(group, row, rowNumber, selfName, result.program, result.errors);
        }
    }
    result.ok = result.errors.empty();
    return result;
}

CompileResult compileVisualScript(const VisualScript& script, const std::string& selfName) {
    switch (script.kind) {
    case VisualScriptKind::EventSheet: return compileEventSheet(script, selfName);
    case VisualScriptKind::Blocks: return compileBlocks(script, selfName);
    case VisualScriptKind::Nodes: return compileNodes(script, selfName);
    }
    return compileEventSheet(script, selfName);
}

} // namespace fbr::scripting
