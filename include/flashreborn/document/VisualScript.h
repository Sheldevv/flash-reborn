#pragma once

#include <map>
#include <string>
#include <vector>

namespace fbr {

// Visual scripting data model. Three editors share these resources through the
// project format, and each compiles to the common Script IR in the scripting library.
// Expression inputs are stored as source strings in the small FBR expression language
// (numbers, "strings", true/false, variables, object properties, parenthesised math,
// comparisons, && || !, and built-in calls such as random(a, b) or distance(a, b)).

enum class VisualScriptKind { EventSheet, Blocks, Nodes };

std::string toString(VisualScriptKind kind);
VisualScriptKind visualScriptKindFromString(const std::string& value, VisualScriptKind fallback = VisualScriptKind::EventSheet);

struct VariableDef {
    std::string name = "variable";
    std::string initial = "0";
};

// ---- Event / behavior sheet -------------------------------------------------

struct EventCondition {
    // always | keyPressed | keyReleased | collision | variableCompare | objectClicked | message
    std::string type = "always";
    std::string subject; // key name, variable name, object A, message name
    std::string op = "=="; // for variableCompare: == != < <= > >=
    std::string value;     // comparison expression, object B, ...
};

struct EventAction {
    // set | add | setProperty | destroy | spawn | gotoScene | nextScene | gotoFrame | playSound | log | emit
    std::string type = "set";
    std::string target;   // variable, object name, scene name, asset name, message name
    std::string property; // object property for setProperty / gotoFrame
    std::string op = "=";
    std::string value;  // expression / literal
    std::string value2; // second operand where needed (y for spawn, payload for log/emit)
};

struct EventRow {
    std::vector<EventCondition> conditions;
    std::vector<EventAction> actions;
    std::vector<EventRow> subEvents;
    bool enabled = true;
    std::string comment;
};

struct EventGroup {
    std::string name = "Events";
    bool enabled = true;
    std::vector<EventRow> rows;
};

struct EventSheet {
    std::vector<EventGroup> groups;
};

// ---- Block scripting --------------------------------------------------------

struct VisualBlock {
    std::string id;
    // event_when_started, event_when_key, event_when_clicked, event_when_collision,
    // event_when_message, event_every_update, control_if, control_repeat,
    // variables_set, variables_change, object_set_property, object_destroy,
    // object_move_by, scene_goto, scene_next, sound_play, debug_log, event_emit,
    // function_define, function_call, control_return, control_break, control_continue
    std::string type;
    std::map<std::string, std::string> inputs;
    std::vector<VisualBlock> body;     // statements for C-blocks (if branch, loop body, function body)
    std::vector<VisualBlock> elseBody; // else branch of control_if
};

// ---- Node scripting ---------------------------------------------------------

struct VisualNode {
    std::string id;
    std::string type;
    double x = 0.0;
    double y = 0.0;
    std::map<std::string, std::string> settings; // inline values for data inputs, e.g. "value" -> "10"
};

struct VisualLink {
    std::string id;
    std::string fromNode;
    std::string fromPin;
    std::string toNode;
    std::string toPin;
};

struct VisualScript {
    std::string id;
    std::string name = "Script";
    VisualScriptKind kind = VisualScriptKind::EventSheet;
    std::string targetObjectId; // optional; empty means global
    std::string sceneId;        // optional scene scope
    std::vector<VariableDef> variables;
    EventSheet eventSheet;
    std::vector<VisualBlock> blocks;
    std::vector<VisualNode> nodes;
    std::vector<VisualLink> links;
};

} // namespace fbr
