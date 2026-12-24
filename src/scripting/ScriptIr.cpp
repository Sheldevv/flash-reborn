#include "flashreborn/scripting/ScriptIr.h"

#include <utility>

namespace fbr::scripting {

std::string toString(IrTrigger trigger) {
    switch (trigger) {
    case IrTrigger::OnStart: return "On Start";
    case IrTrigger::OnUpdate: return "On Update";
    case IrTrigger::OnKeyPressed: return "On Key Pressed";
    case IrTrigger::OnKeyReleased: return "On Key Released";
    case IrTrigger::OnClick: return "On Click";
    case IrTrigger::OnCollision: return "On Collision";
    case IrTrigger::OnMessage: return "On Message";
    case IrTrigger::OnTimer: return "On Timer";
    }
    return "On Update";
}

IrExpr IrExpr::numberLiteral(double v) {
    IrExpr expr;
    expr.kind = Kind::Number;
    expr.number = v;
    return expr;
}

IrExpr IrExpr::boolLiteral(bool v) {
    IrExpr expr;
    expr.kind = Kind::Bool;
    expr.flag = v;
    return expr;
}

IrExpr IrExpr::stringLiteral(std::string v) {
    IrExpr expr;
    expr.kind = Kind::String;
    expr.text = std::move(v);
    return expr;
}

IrExpr IrExpr::variable(std::string name) {
    IrExpr expr;
    expr.kind = Kind::Variable;
    expr.text = std::move(name);
    return expr;
}

IrExpr IrExpr::property(std::string object, std::string property) {
    IrExpr expr;
    expr.kind = Kind::Property;
    expr.object = std::move(object);
    expr.text = std::move(property);
    return expr;
}

IrExpr IrExpr::unary(std::string op, IrExpr operand) {
    IrExpr expr;
    expr.kind = Kind::Unary;
    expr.text = std::move(op);
    expr.args.push_back(std::move(operand));
    return expr;
}

IrExpr IrExpr::binary(std::string op, IrExpr lhs, IrExpr rhs) {
    IrExpr expr;
    expr.kind = Kind::Binary;
    expr.text = std::move(op);
    expr.args.push_back(std::move(lhs));
    expr.args.push_back(std::move(rhs));
    return expr;
}

IrExpr IrExpr::call(std::string fn, std::vector<IrExpr> arguments) {
    IrExpr expr;
    expr.kind = Kind::Call;
    expr.text = std::move(fn);
    expr.args = std::move(arguments);
    return expr;
}

IrExpr IrExpr::self() {
    IrExpr expr;
    expr.kind = Kind::Self;
    return expr;
}

IrStmt IrStmt::make(Kind kind) {
    IrStmt stmt;
    stmt.kind = kind;
    return stmt;
}

} // namespace fbr::scripting
