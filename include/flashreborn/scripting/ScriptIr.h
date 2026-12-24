#pragma once

#include <string>
#include <vector>

namespace fbr::scripting {

// Shared Script IR. Event sheets, block scripts, and node graphs all compile into this
// tree, and IrExecutor runs it against any RuntimeApi implementation.

enum class IrTrigger { OnStart, OnUpdate, OnKeyPressed, OnKeyReleased, OnClick, OnCollision, OnMessage, OnTimer };

std::string toString(IrTrigger trigger);

struct IrExpr {
    enum class Kind { Number, Bool, String, Variable, Property, Unary, Binary, Call, Self };
    Kind kind = Kind::Number;
    double number = 0.0;
    bool flag = false;
    std::string text;   // string literal, variable name, property name, function name, or operator
    std::string object; // object name for Property; empty means self
    std::vector<IrExpr> args;

    static IrExpr numberLiteral(double v);
    static IrExpr boolLiteral(bool v);
    static IrExpr stringLiteral(std::string v);
    static IrExpr variable(std::string name);
    static IrExpr property(std::string object, std::string property);
    static IrExpr unary(std::string op, IrExpr operand);
    static IrExpr binary(std::string op, IrExpr lhs, IrExpr rhs);
    static IrExpr call(std::string fn, std::vector<IrExpr> args);
    static IrExpr self();
    static IrExpr trueValue() { return boolLiteral(true); }
};

struct IrStmt {
    enum class Kind {
        SetVar, AddVar, SetProperty, Destroy, Spawn, GotoScene, NextScene, GotoFrame, PlaySound,
        Log, Emit, If, Repeat, CallFunction, Return, Break, Continue, Block
    };
    Kind kind = Kind::Block;
    std::string target;   // variable / object / scene / sound / function / message / symbol name
    std::string property; // property name for SetProperty
    bool flag = false;    // GotoFrame: play; Return: has value
    IrExpr expr;          // value / condition / count / x for Spawn / frame for GotoFrame
    IrExpr expr2;         // y for Spawn
    std::vector<IrExpr> args; // CallFunction arguments
    std::vector<IrStmt> body;
    std::vector<IrStmt> elseBody;

    static IrStmt make(Kind kind);
};

struct IrHandler {
    IrTrigger trigger = IrTrigger::OnStart;
    std::string subject; // key name, message name, timer interval (seconds), clicked object, collision A
    std::string other;   // collision B
    IrExpr condition;    // optional guard; Bool(true) when unused
    std::string conditionText;
    std::vector<IrStmt> body;
    std::string source;  // human readable origin, e.g. "EventSheet: On Start"
    bool enabled = true;

    IrHandler() : condition(IrExpr::trueValue()) {}
};

struct IrFunction {
    std::string name;
    std::vector<std::string> params;
    std::vector<IrStmt> body;
};

struct IrVariable {
    std::string name;
    IrExpr initial;
    IrVariable() : initial(IrExpr::numberLiteral(0.0)) {}
};

struct ScriptProgram {
    std::string selfName; // target object name for "self"/empty object references
    std::vector<IrVariable> variables;
    std::vector<IrHandler> handlers;
    std::vector<IrFunction> functions;
};

} // namespace fbr::scripting
