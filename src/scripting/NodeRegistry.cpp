#include "flashreborn/scripting/VisualScriptCompile.h"

#include "CompilerInternal.h"

#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <utility>

namespace fbr::scripting {

namespace {

using namespace detail;

NodePinDesc execIn(const std::string& name = "exec") {
    return NodePinDesc{name, NodePinDesc::Kind::Exec, false, ""};
}
NodePinDesc execOut(const std::string& name) {
    return NodePinDesc{name, NodePinDesc::Kind::Exec, true, ""};
}
NodePinDesc dataIn(const std::string& name, const std::string& defaultValue = "") {
    return NodePinDesc{name, NodePinDesc::Kind::Data, false, defaultValue};
}
NodePinDesc dataOut(const std::string& name) {
    return NodePinDesc{name, NodePinDesc::Kind::Data, true, ""};
}

std::vector<NodeTypeDesc> buildRegistry() {
    std::vector<NodeTypeDesc> registry;
    auto add = [&registry](const char* type, const char* category, const char* label, std::vector<NodePinDesc> pins) {
        registry.push_back(NodeTypeDesc{type, category, label, std::move(pins)});
    };

    add("event_start", "Events", "On Start", {execOut("exec")});
    add("event_update", "Events", "On Every Update", {execOut("exec")});
    add("event_key", "Events", "On Key Pressed", {dataIn("key", "Space"), execOut("exec")});
    add("event_click", "Events", "On Object Clicked", {dataIn("object", ""), execOut("exec")});
    add("event_collision", "Events", "On Collision", {dataIn("a"), dataIn("b"), execOut("exec")});
    add("event_message", "Events", "On Message", {dataIn("message"), execOut("exec")});
    add("event_timer", "Events", "Every N Seconds", {dataIn("seconds", "1"), execOut("exec")});

    add("function_entry", "Functions", "Function", {execOut("exec")});

    add("branch", "Flow", "Branch", {execIn(), execOut("then"), execOut("else"), dataIn("condition")});
    add("for_count", "Flow", "Repeat", {execIn(), execOut("body"), execOut("done"), dataIn("count")});
    add("return", "Flow", "Return", {execIn(), dataIn("value")});
    add("break", "Flow", "Break", {execIn()});
    add("continue", "Flow", "Continue", {execIn()});

    add("set_variable", "Actions", "Set Variable", {execIn(), execOut("exec"), dataIn("value")});
    add("add_variable", "Actions", "Change Variable", {execIn(), execOut("exec"), dataIn("value")});
    add("set_property", "Actions", "Set Property", {execIn(), execOut("exec"), dataIn("value")});
    add("destroy", "Actions", "Destroy Object", {execIn(), execOut("exec")});
    add("spawn", "Actions", "Spawn Object", {execIn(), execOut("exec"), dataIn("x", "0"), dataIn("y", "0")});
    add("goto_scene", "Actions", "Go To Scene", {execIn(), execOut("exec")});
    add("next_scene", "Actions", "Next Scene", {execIn(), execOut("exec")});
    add("goto_frame", "Actions", "Go To Frame", {execIn(), execOut("exec"), dataIn("frame")});
    add("play_sound", "Actions", "Play Sound", {execIn(), execOut("exec")});
    add("log", "Actions", "Log", {execIn(), execOut("exec"), dataIn("value")});
    add("emit", "Actions", "Emit Message", {execIn(), execOut("exec"), dataIn("payload")});
    add("call_function", "Actions", "Call Function",
        {execIn(), execOut("exec"), dataIn("arg1"), dataIn("arg2"), dataIn("arg3")});

    add("value", "Values", "Number", {dataOut("value")});
    add("text", "Values", "Text", {dataOut("value")});
    add("variable", "Values", "Variable", {dataOut("value")});
    add("self", "Values", "Self", {dataOut("value")});
    add("property", "Values", "Property", {dataOut("value")});
    add("add", "Values", "Add", {dataIn("a"), dataIn("b"), dataOut("result")});
    add("sub", "Values", "Subtract", {dataIn("a"), dataIn("b"), dataOut("result")});
    add("mul", "Values", "Multiply", {dataIn("a"), dataIn("b"), dataOut("result")});
    add("div", "Values", "Divide", {dataIn("a"), dataIn("b"), dataOut("result")});
    add("compare", "Values", "Compare", {dataIn("a"), dataIn("b"), dataOut("result")});
    add("and", "Values", "And", {dataIn("a"), dataIn("b"), dataOut("result")});
    add("or", "Values", "Or", {dataIn("a"), dataIn("b"), dataOut("result")});
    add("not", "Values", "Not", {dataIn("a"), dataOut("result")});
    return registry;
}

const NodePinDesc* findPin(const NodeTypeDesc& desc, const std::string& pinName, bool output) {
    for (const auto& pin : desc.pins) {
        if (pin.name == pinName && pin.isOutput == output) return &pin;
    }
    return nullptr;
}

bool pinNameExists(const NodeTypeDesc& desc, const std::string& pinName) {
    for (const auto& pin : desc.pins) {
        if (pin.name == pinName) return true;
    }
    return false;
}

const std::map<std::string, std::vector<std::string>>& requiredSettings() {
    static const std::map<std::string, std::vector<std::string>> table = {
        {"function_entry", {"name"}},
        {"set_variable", {"variable"}},
        {"add_variable", {"variable"}},
        {"set_property", {"property"}},
        {"spawn", {"name"}},
        {"goto_scene", {"scene"}},
        {"play_sound", {"sound"}},
        {"emit", {"message"}},
        {"call_function", {"function"}},
        {"variable", {"name"}},
        {"property", {"property"}},
    };
    return table;
}

bool isOptionalInput(const std::string& type, const std::string& pin) {
    if (type == "event_click" && pin == "object") return true;
    if (type == "return" && pin == "value") return true;
    if (type == "emit" && pin == "payload") return true;
    if (type == "call_function" && (pin == "arg1" || pin == "arg2" || pin == "arg3")) return true;
    return false;
}

bool isComparisonOperator(const std::string& op) {
    return op == "==" || op == "!=" || op == "<" || op == "<=" || op == ">" || op == ">=";
}

std::string kindName(NodePinDesc::Kind kind) {
    return kind == NodePinDesc::Kind::Exec ? "exec" : "data";
}

bool isEventType(const std::string& type) {
    return type == "event_start" || type == "event_update" || type == "event_key" || type == "event_click" ||
           type == "event_collision" || type == "event_message" || type == "event_timer";
}

std::string selfNameFor(const std::string& name, const std::string& selfName) {
    std::string t = trim(name);
    if (t == "self") return selfName;
    return t;
}

bool hasAnyEdgeCycle(const std::map<std::string, std::vector<std::string>>& graph, const std::string& startId,
                     std::string& cycleNode) {
    std::map<std::string, int> state; // 1 = on stack, 2 = done
    std::function<bool(const std::string&)> visit = [&](const std::string& id) -> bool {
        state[id] = 1;
        auto it = graph.find(id);
        if (it != graph.end()) {
            for (const auto& next : it->second) {
                if (state[next] == 1) {
                    cycleNode = next;
                    return true;
                }
                if (state[next] == 0 && visit(next)) return true;
            }
        }
        state[id] = 2;
        return false;
    };
    if (state[startId] == 0 && visit(startId)) return true;
    return false;
}

class NodeCompiler {
public:
    NodeCompiler(const VisualScript& script, const std::string& selfName, ScriptProgram& program,
                 std::vector<std::string>& errors)
        : script_(script), selfName_(selfName), program_(program), errors_(errors) {
        for (const auto& node : script_.nodes) nodes_[node.id] = &node;
        for (const auto& link : script_.links) {
            incoming_[{link.toNode, link.toPin}] = &link;
            auto it = nodes_.find(link.fromNode);
            if (it == nodes_.end()) continue;
            const NodeTypeDesc* desc = findNodeType(it->second->type);
            const NodePinDesc* pin = desc ? findPin(*desc, link.fromPin, true) : nullptr;
            if (pin && pin->kind == NodePinDesc::Kind::Exec) {
                outgoingExec_[{link.fromNode, link.fromPin}] = &link;
            }
        }
    }

    void compile() {
        for (const auto& node : script_.nodes) {
            if (isEventType(node.type)) {
                compileEvent(node);
            } else if (node.type == "function_entry") {
                compileFunction(node);
            }
        }
    }

private:
    const VisualScript& script_;
    std::string selfName_;
    ScriptProgram& program_;
    std::vector<std::string>& errors_;
    std::map<std::string, const VisualNode*> nodes_;
    std::map<std::pair<std::string, std::string>, const VisualLink*> incoming_;
    std::map<std::pair<std::string, std::string>, const VisualLink*> outgoingExec_;
    std::vector<std::string> execStack_;
    std::vector<std::string> dataStack_;

    struct StackGuard {
        std::vector<std::string>& stack;
        ~StackGuard() { stack.pop_back(); }
    };

    void compileEvent(const VisualNode& node) {
        IrHandler handler;
        if (node.type == "event_start") {
            handler.trigger = IrTrigger::OnStart;
        } else if (node.type == "event_update") {
            handler.trigger = IrTrigger::OnUpdate;
        } else if (node.type == "event_key") {
            handler.trigger = IrTrigger::OnKeyPressed;
            handler.subject = constData(node, "key", false);
        } else if (node.type == "event_click") {
            handler.trigger = IrTrigger::OnClick;
            handler.subject = selfNameFor(constData(node, "object", true), selfName_);
        } else if (node.type == "event_collision") {
            handler.trigger = IrTrigger::OnCollision;
            handler.subject = selfNameFor(constData(node, "a", false), selfName_);
            handler.other = selfNameFor(constData(node, "b", false), selfName_);
        } else if (node.type == "event_message") {
            handler.trigger = IrTrigger::OnMessage;
            handler.subject = constData(node, "message", false);
        } else if (node.type == "event_timer") {
            handler.trigger = IrTrigger::OnTimer;
            std::string raw = constData(node, "seconds", false);
            double seconds = 0.0;
            if (!parseDoubleLiteral(raw, seconds) || seconds <= 0.0) {
                errors_.push_back("node '" + node.id + "' (event_timer): 'seconds' must be a positive number literal");
                seconds = 1.0;
            }
            handler.subject = formatNumber(seconds);
        }
        const NodeTypeDesc* desc = findNodeType(node.type);
        handler.source = "Nodes: " + std::string(desc ? desc->label : node.type) + " (" + node.id + ")";
        handler.body = compileChain(node.id, "exec");
        program_.handlers.push_back(std::move(handler));
    }

    void compileFunction(const VisualNode& node) {
        IrFunction function;
        function.name = trim(settingOr(node.settings, "name"));
        if (!isIdentifier(function.name)) {
            errors_.push_back("node '" + node.id + "' (function_entry): function name '" + function.name +
                              "' is not a valid identifier");
            function.name = "unnamed_" + node.id;
        }
        std::string rawParams = settingOr(node.settings, "params");
        if (!trim(rawParams).empty()) {
            for (const auto& part : splitList(rawParams)) {
                if (!isIdentifier(part)) {
                    errors_.push_back("node '" + node.id + "' (function_entry): parameter '" + part +
                                      "' is not a valid identifier");
                    continue;
                }
                function.params.push_back(part);
            }
        }
        function.body = compileChain(node.id, "exec");
        program_.functions.push_back(std::move(function));
    }

    bool hasInput(const VisualNode& node, const std::string& pin) const {
        if (incoming_.count({node.id, pin}) > 0) return true;
        auto it = node.settings.find(pin);
        return it != node.settings.end() && !trim(it->second).empty();
    }

    IrExpr exprInput(const VisualNode& node, const std::string& pin) {
        auto linkIt = incoming_.find({node.id, pin});
        if (linkIt != incoming_.end()) {
            return dataExpr(linkIt->second->fromNode, linkIt->second->fromPin);
        }
        auto settingIt = node.settings.find(pin);
        if (settingIt != node.settings.end() && !trim(settingIt->second).empty()) {
            return parseOrZero(settingIt->second, errors_, "node '" + node.id + "' input '" + pin + "'");
        }
        const NodeTypeDesc* desc = findNodeType(node.type);
        const NodePinDesc* pinDesc = desc ? findPin(*desc, pin, false) : nullptr;
        if (pinDesc && !trim(pinDesc->defaultValue).empty()) {
            return parseOrZero(pinDesc->defaultValue, errors_, "node '" + node.id + "' input '" + pin + "'");
        }
        if (isOptionalInput(node.type, pin)) return IrExpr::stringLiteral("");
        errors_.push_back("node '" + node.id + "' (" + node.type + "): missing value for input '" + pin + "'");
        return IrExpr::numberLiteral(0.0);
    }

    // Literal-style inputs (keys, object names, messages, seconds) are raw text when edited
    // on the node, and must be constants when connected to a value node.
    std::string constData(const VisualNode& node, const std::string& pin, bool optional) {
        auto linkIt = incoming_.find({node.id, pin});
        if (linkIt != incoming_.end()) {
            IrExpr expr = dataExpr(linkIt->second->fromNode, linkIt->second->fromPin);
            if (expr.kind == IrExpr::Kind::String) return expr.text;
            if (expr.kind == IrExpr::Kind::Number) return formatNumber(expr.number);
            if (expr.kind == IrExpr::Kind::Bool) return expr.flag ? "true" : "false";
            errors_.push_back("node '" + node.id + "' (" + node.type + "): input '" + pin +
                              "' must be a constant value");
            return "";
        }
        auto settingIt = node.settings.find(pin);
        if (settingIt != node.settings.end()) return trim(settingIt->second);
        const NodeTypeDesc* desc = findNodeType(node.type);
        const NodePinDesc* pinDesc = desc ? findPin(*desc, pin, false) : nullptr;
        if (pinDesc && !trim(pinDesc->defaultValue).empty()) return trim(pinDesc->defaultValue);
        if (optional) return "";
        errors_.push_back("node '" + node.id + "' (" + node.type + "): missing value for input '" + pin + "'");
        return "";
    }

    IrExpr dataExpr(const std::string& nodeId, const std::string& outPin) {
        (void)outPin;
        auto it = nodes_.find(nodeId);
        if (it == nodes_.end()) {
            errors_.push_back("link references missing node '" + nodeId + "'");
            return IrExpr::numberLiteral(0.0);
        }
        const VisualNode& node = *it->second;
        if (std::find(dataStack_.begin(), dataStack_.end(), nodeId) != dataStack_.end()) {
            errors_.push_back("data flow contains a cycle at node '" + nodeId + "'");
            return IrExpr::numberLiteral(0.0);
        }
        StackGuard guard{dataStack_};
        dataStack_.push_back(nodeId);
        const std::string& type = node.type;
        if (type == "value") {
            std::string source = trim(settingOr(node.settings, "value", "0"));
            if (source.empty()) source = "0";
            return parseOrZero(source, errors_, "node '" + node.id + "' (value)");
        }
        if (type == "text") {
            return IrExpr::stringLiteral(settingOr(node.settings, "text"));
        }
        if (type == "variable") {
            std::string name = trim(settingOr(node.settings, "name"));
            if (name.empty()) {
                errors_.push_back("node '" + node.id + "' (variable): setting 'name' is empty");
                return IrExpr::numberLiteral(0.0);
            }
            return IrExpr::variable(name);
        }
        if (type == "self") {
            return IrExpr::self();
        }
        if (type == "property") {
            std::string property = trim(settingOr(node.settings, "property"));
            if (property.empty()) {
                errors_.push_back("node '" + node.id + "' (property): setting 'property' is empty");
                return IrExpr::numberLiteral(0.0);
            }
            return IrExpr::property(normalizeObjectName(settingOr(node.settings, "object")), property);
        }
        if (type == "add" || type == "sub" || type == "mul" || type == "div") {
            const char* op = type == "add" ? "+" : (type == "sub" ? "-" : (type == "mul" ? "*" : "/"));
            IrExpr a = exprInput(node, "a");
            IrExpr b = exprInput(node, "b");
            return IrExpr::binary(op, std::move(a), std::move(b));
        }
        if (type == "compare") {
            std::string op = trim(settingOr(node.settings, "op", "=="));
            if (op.empty()) op = "==";
            if (!isComparisonOperator(op)) {
                errors_.push_back("node '" + node.id + "' (compare): unknown operator '" + op + "'");
                op = "==";
            }
            IrExpr a = exprInput(node, "a");
            IrExpr b = exprInput(node, "b");
            return IrExpr::binary(op, std::move(a), std::move(b));
        }
        if (type == "and" || type == "or") {
            IrExpr a = exprInput(node, "a");
            IrExpr b = exprInput(node, "b");
            return IrExpr::binary(type == "and" ? "&&" : "||", std::move(a), std::move(b));
        }
        if (type == "not") {
            return IrExpr::unary("!", exprInput(node, "a"));
        }
        errors_.push_back("node '" + node.id + "' (" + node.type + ") does not produce a value");
        return IrExpr::numberLiteral(0.0);
    }

    // Compiles the statement starting after the exec output pin (fromNode, fromPin).
    std::vector<IrStmt> compileChain(const std::string& fromNode, const std::string& fromPin) {
        std::vector<IrStmt> out;
        auto linkIt = outgoingExec_.find({fromNode, fromPin});
        if (linkIt == outgoingExec_.end()) return out;
        const VisualLink* link = linkIt->second;
        const std::string& targetId = link->toNode;
        if (std::find(execStack_.begin(), execStack_.end(), targetId) != execStack_.end()) {
            errors_.push_back("execution flow contains a cycle at node '" + targetId + "'");
            return out;
        }
        auto it = nodes_.find(targetId);
        if (it == nodes_.end()) {
            errors_.push_back("link references missing node '" + targetId + "'");
            return out;
        }
        const VisualNode& target = *it->second;
        StackGuard guard{execStack_};
        execStack_.push_back(targetId);

        if (target.type == "branch") {
            IrStmt stmt = IrStmt::make(IrStmt::Kind::If);
            stmt.expr = exprInput(target, "condition");
            stmt.body = compileChain(targetId, "then");
            stmt.elseBody = compileChain(targetId, "else");
            out.push_back(std::move(stmt));
            return out;
        }
        if (target.type == "for_count") {
            IrStmt stmt = IrStmt::make(IrStmt::Kind::Repeat);
            stmt.expr = exprInput(target, "count");
            stmt.body = compileChain(targetId, "body");
            out.push_back(std::move(stmt));
            for (auto& rest : compileChain(targetId, "done")) out.push_back(std::move(rest));
            return out;
        }

        using Kind = IrStmt::Kind;
        IrStmt stmt;
        bool executable = true;
        bool continues = true;
        if (target.type == "set_variable" || target.type == "add_variable") {
            stmt = IrStmt::make(target.type == "set_variable" ? Kind::SetVar : Kind::AddVar);
            stmt.target = trim(settingOr(target.settings, "variable"));
            stmt.expr = exprInput(target, "value");
        } else if (target.type == "set_property") {
            stmt = IrStmt::make(Kind::SetProperty);
            stmt.target = normalizeObjectName(settingOr(target.settings, "object"));
            stmt.property = trim(settingOr(target.settings, "property"));
            stmt.expr = exprInput(target, "value");
        } else if (target.type == "destroy") {
            stmt = IrStmt::make(Kind::Destroy);
            stmt.target = normalizeObjectName(settingOr(target.settings, "object"));
        } else if (target.type == "spawn") {
            stmt = IrStmt::make(Kind::Spawn);
            stmt.target = trim(settingOr(target.settings, "name"));
            stmt.expr = exprInput(target, "x");
            stmt.expr2 = exprInput(target, "y");
        } else if (target.type == "goto_scene") {
            stmt = IrStmt::make(Kind::GotoScene);
            stmt.target = trim(settingOr(target.settings, "scene"));
        } else if (target.type == "next_scene") {
            stmt = IrStmt::make(Kind::NextScene);
        } else if (target.type == "goto_frame") {
            stmt = IrStmt::make(Kind::GotoFrame);
            stmt.target = normalizeObjectName(settingOr(target.settings, "object"));
            stmt.expr = exprInput(target, "frame");
            std::string play = trim(settingOr(target.settings, "play", "false"));
            if (play == "true" || play == "1") {
                stmt.flag = true;
            } else if (play == "false" || play == "0" || play.empty()) {
                stmt.flag = false;
            } else {
                errors_.push_back("node '" + target.id + "' (goto_frame): setting 'play' must be true or false");
                stmt.flag = false;
            }
        } else if (target.type == "play_sound") {
            stmt = IrStmt::make(Kind::PlaySound);
            stmt.target = trim(settingOr(target.settings, "sound"));
        } else if (target.type == "log") {
            stmt = IrStmt::make(Kind::Log);
            stmt.expr = exprInput(target, "value");
        } else if (target.type == "emit") {
            stmt = IrStmt::make(Kind::Emit);
            stmt.target = trim(settingOr(target.settings, "message"));
            if (hasInput(target, "payload")) {
                stmt.flag = true;
                stmt.expr = exprInput(target, "payload");
            }
        } else if (target.type == "call_function") {
            stmt = IrStmt::make(Kind::CallFunction);
            stmt.target = trim(settingOr(target.settings, "function"));
            for (const char* pin : {"arg1", "arg2", "arg3"}) {
                if (!hasInput(target, pin)) break;
                stmt.args.push_back(exprInput(target, pin));
            }
        } else if (target.type == "return") {
            stmt = IrStmt::make(Kind::Return);
            if (hasInput(target, "value")) {
                stmt.flag = true;
                stmt.expr = exprInput(target, "value");
            }
            continues = false;
        } else if (target.type == "break") {
            stmt = IrStmt::make(Kind::Break);
            continues = false;
        } else if (target.type == "continue") {
            stmt = IrStmt::make(Kind::Continue);
            continues = false;
        } else if (isEventType(target.type) || target.type == "function_entry") {
            errors_.push_back("node '" + target.id + "' (" + target.type +
                              ") cannot appear inside an execution chain");
            executable = false;
        } else {
            errors_.push_back("node '" + target.id + "' (" + target.type + ") is not an executable statement");
            executable = false;
        }
        if (!executable) return out;
        out.push_back(std::move(stmt));
        if (continues) {
            for (auto& rest : compileChain(targetId, "exec")) out.push_back(std::move(rest));
        }
        return out;
    }
};

} // namespace

const std::vector<NodeTypeDesc>& nodeTypeRegistry() {
    static const std::vector<NodeTypeDesc> registry = buildRegistry();
    return registry;
}

const NodeTypeDesc* findNodeType(const std::string& type) {
    for (const auto& desc : nodeTypeRegistry()) {
        if (desc.type == type) return &desc;
    }
    return nullptr;
}

std::vector<NodeIssue> validateNodeGraph(const VisualScript& script) {
    std::vector<NodeIssue> issues;
    std::map<std::string, const VisualNode*> nodes;
    for (const auto& node : script.nodes) {
        if (node.id.empty()) {
            issues.push_back({"node has an empty id", "", ""});
            continue;
        }
        if (!nodes.emplace(node.id, &node).second) {
            issues.push_back({"duplicate node id '" + node.id + "'", node.id, ""});
        }
    }

    for (const auto& node : script.nodes) {
        const NodeTypeDesc* desc = findNodeType(node.type);
        if (!desc) {
            issues.push_back({"unknown node type '" + node.type + "'", node.id, ""});
            continue;
        }
        auto requiredIt = requiredSettings().find(node.type);
        if (requiredIt != requiredSettings().end()) {
            for (const auto& key : requiredIt->second) {
                auto settingIt = node.settings.find(key);
                if (settingIt == node.settings.end() || trim(settingIt->second).empty()) {
                    issues.push_back({"node '" + node.id + "' (" + node.type + ") needs setting '" + key + "'",
                                      node.id, ""});
                }
            }
        }
        if (node.type == "compare") {
            std::string op = trim(settingOr(node.settings, "op", "=="));
            if (!op.empty() && !isComparisonOperator(op)) {
                issues.push_back({"node '" + node.id + "' (compare): unknown operator '" + op + "'", node.id, ""});
            }
        }
        if (node.type == "goto_frame") {
            std::string play = trim(settingOr(node.settings, "play", "false"));
            if (!play.empty() && play != "true" && play != "false" && play != "1" && play != "0") {
                issues.push_back({"node '" + node.id + "' (goto_frame): setting 'play' must be true or false",
                                  node.id, ""});
            }
        }
    }

    std::map<std::pair<std::string, std::string>, std::string> usedInputs;
    std::map<std::pair<std::string, std::string>, std::string> usedExecOutputs;
    std::set<std::pair<std::string, std::string>> linkedDataInputs;
    std::map<std::string, std::vector<std::string>> execEdges;
    std::map<std::string, std::vector<std::string>> dataEdges;

    for (const auto& link : script.links) {
        auto fromIt = nodes.find(link.fromNode);
        auto toIt = nodes.find(link.toNode);
        if (fromIt == nodes.end() || toIt == nodes.end()) {
            std::string missing = fromIt == nodes.end() ? link.fromNode : link.toNode;
            issues.push_back({"link references missing node '" + missing + "'",
                              fromIt == nodes.end() ? link.toNode : link.fromNode, link.id});
            continue;
        }
        const NodeTypeDesc* fromDesc = findNodeType(fromIt->second->type);
        const NodeTypeDesc* toDesc = findNodeType(toIt->second->type);
        if (!fromDesc || !toDesc) continue;
        const NodePinDesc* fromPin = findPin(*fromDesc, link.fromPin, true);
        const NodePinDesc* toPin = findPin(*toDesc, link.toPin, false);
        if (!fromPin || !toPin) {
            if (!fromPin) {
                std::string message = pinNameExists(*fromDesc, link.fromPin)
                                          ? "pin '" + link.fromPin + "' on node type '" + fromDesc->type +
                                                "' is an input pin and cannot be a link source"
                                          : "output pin '" + link.fromPin + "' does not exist on node type '" +
                                                fromDesc->type + "'";
                issues.push_back({message, link.fromNode, link.id});
            } else {
                std::string message = pinNameExists(*toDesc, link.toPin)
                                          ? "pin '" + link.toPin + "' on node type '" + toDesc->type +
                                                "' is an output pin and cannot be a link target"
                                          : "input pin '" + link.toPin + "' does not exist on node type '" +
                                                toDesc->type + "'";
                issues.push_back({message, link.toNode, link.id});
            }
            continue;
        }
        if (fromPin->kind != toPin->kind) {
            issues.push_back({"cannot connect " + kindName(fromPin->kind) + " pin '" + link.fromPin + "' to " +
                                  kindName(toPin->kind) + " pin '" + link.toPin + "'",
                              link.fromNode, link.id});
            continue;
        }
        auto inputKey = std::make_pair(link.toNode, link.toPin);
        if (usedInputs.count(inputKey) > 0) {
            issues.push_back({"input pin '" + link.toPin + "' on node '" + link.toNode +
                                  "' already has a connection",
                              link.toNode, link.id});
            continue;
        }
        usedInputs[inputKey] = link.id;
        if (fromPin->kind == NodePinDesc::Kind::Exec) {
            auto outputKey = std::make_pair(link.fromNode, link.fromPin);
            if (usedExecOutputs.count(outputKey) > 0) {
                issues.push_back({"exec output pin '" + link.fromPin + "' on node '" + link.fromNode +
                                      "' already has a connection",
                                  link.fromNode, link.id});
                continue;
            }
            usedExecOutputs[outputKey] = link.id;
            execEdges[link.fromNode].push_back(link.toNode);
        } else {
            linkedDataInputs.insert(inputKey);
            dataEdges[link.fromNode].push_back(link.toNode);
        }
    }

    for (const auto& node : script.nodes) {
        const NodeTypeDesc* desc = findNodeType(node.type);
        if (!desc) continue;
        for (const auto& pin : desc->pins) {
            if (pin.kind != NodePinDesc::Kind::Data || pin.isOutput) continue;
            if (isOptionalInput(node.type, pin.name)) continue;
            bool linked = linkedDataInputs.count({node.id, pin.name}) > 0;
            auto settingIt = node.settings.find(pin.name);
            bool hasSetting = settingIt != node.settings.end() && !trim(settingIt->second).empty();
            bool hasDefault = !trim(pin.defaultValue).empty();
            if (!linked && !hasSetting && !hasDefault) {
                issues.push_back({"required input '" + pin.name + "' on node '" + node.id + "' (" + node.type +
                                      ") is not connected and has no value",
                                  node.id, ""});
            }
        }
    }

    for (const auto& [id, node] : nodes) {
        (void)node;
        std::string cycleNode;
        if (hasAnyEdgeCycle(execEdges, id, cycleNode)) {
            issues.push_back({"execution flow contains a cycle at node '" + cycleNode + "'", cycleNode, ""});
            break;
        }
    }
    for (const auto& [id, node] : nodes) {
        (void)node;
        std::string cycleNode;
        if (hasAnyEdgeCycle(dataEdges, id, cycleNode)) {
            issues.push_back({"data flow contains a cycle at node '" + cycleNode + "'", cycleNode, ""});
            break;
        }
    }
    return issues;
}

CompileResult compileNodes(const VisualScript& script, const std::string& selfName) {
    CompileResult result;
    result.program.selfName = selfName;
    compileVariables(result.program, script.variables, result.errors);

    std::vector<NodeIssue> issues = validateNodeGraph(script);
    if (!issues.empty()) {
        for (const auto& issue : issues) {
            std::string text;
            if (!issue.nodeId.empty()) text += "node '" + issue.nodeId + "': ";
            text += issue.message;
            if (!issue.linkId.empty()) text += " (link '" + issue.linkId + "')";
            result.errors.push_back(text);
        }
        result.ok = false;
        return result;
    }

    NodeCompiler compiler(script, selfName, result.program, result.errors);
    compiler.compile();
    result.ok = result.errors.empty();
    return result;
}

} // namespace fbr::scripting
