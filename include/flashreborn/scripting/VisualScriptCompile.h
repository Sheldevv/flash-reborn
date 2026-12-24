#pragma once

#include "flashreborn/document/VisualScript.h"
#include "flashreborn/scripting/ScriptIr.h"

#include <optional>
#include <string>
#include <vector>

namespace fbr::scripting {

struct CompileResult {
    bool ok = false;
    ScriptProgram program;
    std::vector<std::string> errors;
};

// Shared expression parser used by all three visual compilers.
// Grammar: literals (number, "string", true/false), variables, object.property,
// self, calls (random, min, max, abs, floor, ceil, round, sqrt, pow, sin, cos, tan,
// atan2, clamp, lerp, distance, sign), unary ! and -, binary * / % + - < <= > >= == != && ||.
bool parseExpression(const std::string& source, IrExpr& out, std::string* error = nullptr);

// Compilers. selfName is the target object's name used for empty/"self" references.
CompileResult compileEventSheet(const VisualScript& script, const std::string& selfName = std::string());
CompileResult compileBlocks(const VisualScript& script, const std::string& selfName = std::string());
CompileResult compileNodes(const VisualScript& script, const std::string& selfName = std::string());
CompileResult compileVisualScript(const VisualScript& script, const std::string& selfName = std::string());

// ---- Node graph registry and validation -------------------------------------

struct NodePinDesc {
    std::string name;
    enum class Kind { Exec, Data } kind = Kind::Data;
    bool isOutput = false;
    std::string defaultValue; // inline default for unconnected data inputs
};

struct NodeTypeDesc {
    std::string type;
    std::string category;
    std::string label;
    std::vector<NodePinDesc> pins;
};

const std::vector<NodeTypeDesc>& nodeTypeRegistry();
const NodeTypeDesc* findNodeType(const std::string& type);

struct NodeIssue {
    std::string message;
    std::string nodeId;
    std::string linkId;
};

std::vector<NodeIssue> validateNodeGraph(const VisualScript& script);

// ---- Conversions between visual formats -------------------------------------

struct ConversionResult {
    bool ok = false;
    VisualScript script;
    std::vector<std::string> notes; // what changed or why conversion is not possible
};

// Practical conversions between the visual formats. Conversion is only offered when the
// source constructs have an equivalent in the target format; nothing is silently dropped.
ConversionResult convertVisualScript(const VisualScript& source, VisualScriptKind targetKind);

} // namespace fbr::scripting
