#include "flashreborn/scripting/VisualScriptCompile.h"

#include "CompilerInternal.h"

#include <utility>

namespace fbr::scripting {

namespace {

using namespace detail;

struct BlockIdGenerator {
    int counter = 0;
    std::string next() { return "blk_" + std::to_string(++counter); }
};

bool isEventTriggerType(const std::string& type) {
    return type == "start" || type == "update" || type == "keyPressed" || type == "keyReleased" ||
           type == "collision" || type == "objectClicked" || type == "message" || type == "timer";
}

std::string guardConditionText(const EventCondition& condition) {
    if (condition.type == "variableCompare") {
        return "(" + trim(condition.subject) + " " + trim(condition.op) + " " + trim(condition.value) + ")";
    }
    if (condition.type == "expression") return "(" + trim(condition.value) + ")";
    return std::string();
}

std::string quoteStringLiteral(const std::string& text) {
    std::string out = "\"";
    for (char c : text) {
        switch (c) {
        case '\\': out += "\\\\"; break;
        case '"': out += "\\\""; break;
        case '\n': out += "\\n"; break;
        case '\t': out += "\\t"; break;
        case '\r': out += "\\r"; break;
        default: out.push_back(c); break;
        }
    }
    out.push_back('"');
    return out;
}

// ---- Event sheet -> blocks ---------------------------------------------------

bool actionToBlock(const EventAction& action, VisualBlock& out, std::vector<std::string>& notes) {
    const std::string& type = action.type;
    if (type == "set") {
        out.type = "variables_set";
        out.inputs = {{"variable", action.target}, {"value", action.value}};
        return true;
    }
    if (type == "add") {
        out.type = "variables_change";
        out.inputs = {{"variable", action.target}, {"value", action.value}};
        return true;
    }
    if (type == "setProperty") {
        out.type = "object_set_property";
        out.inputs = {{"object", action.target}, {"property", action.property}, {"value", action.value}};
        return true;
    }
    if (type == "destroy") {
        out.type = "object_destroy";
        out.inputs = {{"object", action.target}};
        return true;
    }
    if (type == "spawn") {
        out.type = "object_spawn";
        out.inputs = {{"name", action.target}, {"x", action.value}, {"y", action.value2}};
        return true;
    }
    if (type == "gotoScene") {
        out.type = "scene_goto";
        out.inputs = {{"scene", action.target}};
        return true;
    }
    if (type == "nextScene") {
        out.type = "scene_next";
        return true;
    }
    if (type == "playSound") {
        out.type = "sound_play";
        out.inputs = {{"sound", action.target}};
        return true;
    }
    if (type == "log") {
        out.type = "debug_log";
        std::string first = trim(action.value);
        std::string second = trim(action.value2);
        if (!first.empty() && !second.empty()) {
            out.inputs = {{"value", "(" + action.value + ") + \" \" + (" + action.value2 + ")"}};
        } else {
            out.inputs = {{"value", !first.empty() ? action.value : action.value2}};
        }
        return true;
    }
    if (type == "emit") {
        out.type = "event_emit";
        out.inputs = {{"message", action.target}};
        std::string payload = !trim(action.value).empty() ? action.value : action.value2;
        if (!trim(payload).empty()) out.inputs["payload"] = payload;
        return true;
    }
    notes.push_back("action '" + type + "' has no block equivalent");
    return false;
}

bool subRowToBlocks(const EventRow& row, std::vector<VisualBlock>& out, BlockIdGenerator& ids,
                    std::vector<std::string>& notes, const std::string& where) {
    if (!row.enabled) {
        notes.push_back(where + ": disabled sub-event was skipped (blocks have no disabled state)");
        return true;
    }
    std::string guard;
    for (const auto& condition : row.conditions) {
        if (condition.type == "always") continue;
        if (condition.type == "variableCompare" || condition.type == "expression") {
            std::string text = guardConditionText(condition);
            if (!text.empty()) guard = guard.empty() ? text : guard + " && " + text;
            continue;
        }
        notes.push_back(where + ": condition '" + condition.type + "' cannot be represented in a block sub-event");
        return false;
    }
    VisualBlock ifBlock;
    ifBlock.id = ids.next();
    ifBlock.type = "control_if";
    ifBlock.inputs["condition"] = guard.empty() ? "true" : guard;
    for (const auto& action : row.actions) {
        VisualBlock block;
        if (!actionToBlock(action, block, notes)) return false;
        block.id = ids.next();
        ifBlock.body.push_back(std::move(block));
    }
    for (const auto& sub : row.subEvents) {
        if (!subRowToBlocks(sub, ifBlock.body, ids, notes, where + " > sub-event")) return false;
    }
    out.push_back(std::move(ifBlock));
    return true;
}

bool rowToBlocks(const EventRow& row, std::vector<VisualBlock>& scriptBlocks, BlockIdGenerator& ids,
                 std::vector<std::string>& notes, const std::string& where) {
    if (!row.enabled) {
        notes.push_back(where + ": disabled event row was skipped (blocks have no disabled state)");
        return true;
    }
    const EventCondition* trigger = nullptr;
    std::string guard;
    for (const auto& condition : row.conditions) {
        if (condition.type == "always") continue;
        if (condition.type == "variableCompare" || condition.type == "expression") {
            std::string text = guardConditionText(condition);
            if (!text.empty()) guard = guard.empty() ? text : guard + " && " + text;
            continue;
        }
        if (isEventTriggerType(condition.type)) {
            if (trigger) {
                notes.push_back(where + ": row has more than one trigger condition");
                return false;
            }
            trigger = &condition;
            continue;
        }
        notes.push_back(where + ": unknown condition type '" + condition.type + "'");
        return false;
    }

    VisualBlock event;
    event.id = ids.next();
    if (!trigger || trigger->type == "update") {
        event.type = "event_every_update";
    } else if (trigger->type == "start") {
        event.type = "event_when_started";
    } else if (trigger->type == "keyPressed") {
        event.type = "event_when_key";
        event.inputs["key"] = trigger->subject;
    } else if (trigger->type == "objectClicked") {
        event.type = "event_when_clicked";
        event.inputs["object"] = trigger->subject;
    } else if (trigger->type == "collision") {
        event.type = "event_when_collision";
        event.inputs["a"] = trigger->subject;
        event.inputs["b"] = trigger->value;
    } else if (trigger->type == "message") {
        event.type = "event_when_message";
        event.inputs["message"] = trigger->subject;
    } else if (trigger->type == "timer") {
        event.type = "event_every_seconds";
        event.inputs["seconds"] = trigger->subject;
    } else if (trigger->type == "keyReleased") {
        notes.push_back(where + ": trigger 'keyReleased' has no block equivalent");
        return false;
    } else {
        notes.push_back(where + ": trigger '" + trigger->type + "' has no block equivalent");
        return false;
    }

    std::vector<VisualBlock> body;
    for (const auto& action : row.actions) {
        VisualBlock block;
        if (!actionToBlock(action, block, notes)) return false;
        block.id = ids.next();
        body.push_back(std::move(block));
    }
    for (const auto& sub : row.subEvents) {
        if (!subRowToBlocks(sub, body, ids, notes, where + " > sub-event")) return false;
    }
    if (!guard.empty()) {
        VisualBlock ifBlock;
        ifBlock.id = ids.next();
        ifBlock.type = "control_if";
        ifBlock.inputs["condition"] = guard;
        ifBlock.body = std::move(body);
        event.body.push_back(std::move(ifBlock));
    } else {
        event.body = std::move(body);
    }
    scriptBlocks.push_back(std::move(event));
    return true;
}

ConversionResult eventSheetToBlocks(const VisualScript& source) {
    ConversionResult result;
    result.script = source;
    result.script.kind = VisualScriptKind::Blocks;
    result.script.blocks.clear();
    result.script.nodes.clear();
    result.script.links.clear();
    result.script.eventSheet = EventSheet{};

    BlockIdGenerator ids;
    for (const auto& group : source.eventSheet.groups) {
        if (!group.enabled) {
            result.notes.push_back("disabled group '" + group.name + "' was skipped (blocks have no disabled state)");
            continue;
        }
        int rowNumber = 0;
        for (const auto& row : group.rows) {
            ++rowNumber;
            std::string where = "group '" + group.name + "' row " + std::to_string(rowNumber);
            if (!rowToBlocks(row, result.script.blocks, ids, result.notes, where)) {
                result.ok = false;
                return result;
            }
        }
    }
    result.ok = true;
    result.notes.push_back("converted " + std::to_string(result.script.blocks.size()) +
                           " event(s) to blocks; new block ids were generated");
    return result;
}

// ---- Blocks -> event sheet ---------------------------------------------------

bool logExpression(const std::string& raw) {
    IrExpr ignored;
    return parseExpression(raw, ignored);
}

bool blockToAction(const VisualBlock& block, EventAction& out, std::vector<std::string>& notes,
                   const std::string& where) {
    const std::string& type = block.type;
    if (type == "variables_set") {
        out.type = "set";
        out.target = settingOr(block.inputs, "variable");
        out.value = settingOr(block.inputs, "value");
        return true;
    }
    if (type == "variables_change") {
        out.type = "add";
        out.target = settingOr(block.inputs, "variable");
        out.value = settingOr(block.inputs, "value");
        return true;
    }
    if (type == "object_set_property") {
        out.type = "setProperty";
        out.target = settingOr(block.inputs, "object");
        out.property = settingOr(block.inputs, "property");
        out.value = settingOr(block.inputs, "value");
        return true;
    }
    if (type == "object_destroy") {
        out.type = "destroy";
        out.target = settingOr(block.inputs, "object");
        return true;
    }
    if (type == "object_spawn") {
        out.type = "spawn";
        out.target = settingOr(block.inputs, "name");
        out.value = settingOr(block.inputs, "x", "0");
        out.value2 = settingOr(block.inputs, "y", "0");
        return true;
    }
    if (type == "scene_goto") {
        out.type = "gotoScene";
        out.target = settingOr(block.inputs, "scene");
        return true;
    }
    if (type == "scene_next") {
        out.type = "nextScene";
        return true;
    }
    if (type == "sound_play") {
        out.type = "playSound";
        out.target = settingOr(block.inputs, "sound");
        return true;
    }
    if (type == "debug_log") {
        out.type = "log";
        std::string raw = settingOr(block.inputs, "value");
        if (logExpression(raw)) {
            out.value = raw;
        } else {
            // debug_log accepts plain text, so quote it to keep it a valid log expression.
            out.value = quoteStringLiteral(raw);
        }
        return true;
    }
    if (type == "event_emit") {
        out.type = "emit";
        out.target = settingOr(block.inputs, "message");
        out.value = settingOr(block.inputs, "payload");
        return true;
    }
    if (type == "control_repeat") {
        notes.push_back(where + ": loops ('repeat') cannot be represented in an event sheet");
    } else if (type == "function_call" || type == "function_define") {
        notes.push_back(where + ": functions cannot be represented in an event sheet");
    } else if (type == "control_return") {
        notes.push_back(where + ": 'return' cannot be represented in an event sheet");
    } else if (type == "control_break" || type == "control_continue") {
        notes.push_back(where + ": '" + type + "' cannot be represented in an event sheet");
    } else if (type.rfind("event_", 0) == 0) {
        notes.push_back(where + ": event blocks must be at the top level");
    } else {
        notes.push_back(where + ": block type '" + type + "' has no event sheet equivalent");
    }
    return false;
}

bool statementListToRow(const std::vector<VisualBlock>& blocks, EventRow& row, std::vector<std::string>& notes,
                        const std::string& where) {
    bool seenConditional = false;
    for (const auto& block : blocks) {
        if (block.type == "control_if") {
            if (!block.elseBody.empty()) {
                notes.push_back(where + ": 'if/else' has no event sheet equivalent (event sub-events have no else branch)");
                return false;
            }
            std::string condition = trim(settingOr(block.inputs, "condition"));
            if (condition.empty()) {
                notes.push_back(where + ": 'if' block has an empty condition");
                return false;
            }
            seenConditional = true;
            EventRow sub;
            EventCondition cond;
            cond.type = "expression";
            cond.subject.clear();
            cond.op.clear();
            cond.value = condition;
            sub.conditions.push_back(std::move(cond));
            if (!statementListToRow(block.body, sub, notes, where + " > if")) return false;
            row.subEvents.push_back(std::move(sub));
            continue;
        }
        if (seenConditional) {
            notes.push_back(where + ": statement '" + block.type +
                            "' after a conditional block cannot be represented in an event sheet "
                            "(event sheet actions always run before sub-events)");
            return false;
        }
        if (block.type == "object_move_by") {
            std::string object = trim(settingOr(block.inputs, "object"));
            std::string subject = object.empty() || object == "self" ? std::string("self") : object;
            EventAction moveX;
            moveX.type = "setProperty";
            moveX.target = object;
            moveX.property = "x";
            moveX.value = "(" + subject + ".x) + (" + settingOr(block.inputs, "dx", "0") + ")";
            EventAction moveY;
            moveY.type = "setProperty";
            moveY.target = object;
            moveY.property = "y";
            moveY.value = "(" + subject + ".y) + (" + settingOr(block.inputs, "dy", "0") + ")";
            row.actions.push_back(std::move(moveX));
            row.actions.push_back(std::move(moveY));
            continue;
        }
        EventAction action;
        if (!blockToAction(block, action, notes, where)) return false;
        row.actions.push_back(std::move(action));
    }
    return true;
}

ConversionResult blocksToEventSheet(const VisualScript& source) {
    ConversionResult result;
    result.script = source;
    result.script.kind = VisualScriptKind::EventSheet;
    result.script.blocks.clear();
    result.script.nodes.clear();
    result.script.links.clear();
    result.script.eventSheet = EventSheet{};

    EventGroup group;
    group.name = "Events";
    group.enabled = true;
    int index = 0;
    for (const auto& block : source.blocks) {
        ++index;
        std::string where = "top-level block " + std::to_string(index) + " ('" + block.type + "')";
        if (block.type == "function_define") {
            result.notes.push_back(where + ": functions cannot be represented in an event sheet");
            result.ok = false;
            return result;
        }
        EventRow row;
        EventCondition condition;
        if (block.type == "event_when_started") {
            condition.type = "start";
        } else if (block.type == "event_every_update") {
            condition.type = "update";
        } else if (block.type == "event_when_key") {
            condition.type = "keyPressed";
            condition.subject = trim(settingOr(block.inputs, "key"));
            if (condition.subject.empty()) {
                result.notes.push_back(where + ": missing input 'key'");
                result.ok = false;
                return result;
            }
        } else if (block.type == "event_when_clicked") {
            condition.type = "objectClicked";
            condition.subject = trim(settingOr(block.inputs, "object"));
        } else if (block.type == "event_when_collision") {
            condition.type = "collision";
            condition.subject = trim(settingOr(block.inputs, "a"));
            condition.value = trim(settingOr(block.inputs, "b"));
            if (condition.subject.empty() || condition.value.empty()) {
                result.notes.push_back(where + ": collision events need two object names");
                result.ok = false;
                return result;
            }
        } else if (block.type == "event_when_message") {
            condition.type = "message";
            condition.subject = trim(settingOr(block.inputs, "message"));
            if (condition.subject.empty()) {
                result.notes.push_back(where + ": missing input 'message'");
                result.ok = false;
                return result;
            }
        } else if (block.type == "event_every_seconds") {
            condition.type = "timer";
            condition.subject = trim(settingOr(block.inputs, "seconds"));
            double seconds = 0.0;
            if (!parseDoubleLiteral(condition.subject, seconds) || seconds <= 0.0) {
                result.notes.push_back(where + ": 'seconds' must be a positive number literal");
                result.ok = false;
                return result;
            }
        } else {
            result.notes.push_back(where + ": only event blocks can be converted to event sheet rows");
            result.ok = false;
            return result;
        }
        row.conditions.push_back(std::move(condition));
        if (!statementListToRow(block.body, row, result.notes, where + " body")) {
            result.ok = false;
            return result;
        }
        group.rows.push_back(std::move(row));
    }
    const std::size_t rowCount = group.rows.size();
    result.script.eventSheet.groups.push_back(std::move(group));
    result.ok = true;
    result.notes.push_back("converted " + std::to_string(rowCount) + " event(s) to event sheet rows");
    return result;
}

} // namespace

ConversionResult convertVisualScript(const VisualScript& source, VisualScriptKind targetKind) {
    if (source.kind == targetKind) {
        ConversionResult result;
        result.ok = true;
        result.script = source;
        result.notes.push_back("source already uses " + toString(targetKind) + "; returned a copy");
        return result;
    }
    if (source.kind == VisualScriptKind::EventSheet && targetKind == VisualScriptKind::Blocks) {
        return eventSheetToBlocks(source);
    }
    if (source.kind == VisualScriptKind::Blocks && targetKind == VisualScriptKind::EventSheet) {
        return blocksToEventSheet(source);
    }
    ConversionResult result;
    result.script = source;
    result.ok = false;
    result.notes.push_back("conversion from " + toString(source.kind) + " to " + toString(targetKind) +
                           " is not implemented (node graphs have no lossless visual equivalent)");
    return result;
}

} // namespace fbr::scripting
