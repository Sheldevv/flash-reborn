#include "flashreborn/runtime/IrExecutor.h"

#include "flashreborn/core/Types.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <utility>
#include <cstdint>

namespace fbr::runtime {

std::string Value::numberToString(double v) {
    if (!std::isfinite(v)) return "0";
    if (v == 0.0) return "0";
    char buffer[64];
    auto result = std::to_chars(buffer, buffer + sizeof(buffer), v);
    if (result.ec != std::errc()) return "0";
    return std::string(buffer, result.ptr);
}

namespace {

constexpr int kMaxCallDepth = 64;
constexpr long long kMaxRepeatCount = 1000000;
constexpr int kMaxMessageDispatches = 1000;

bool isBuiltinName(const std::string& name) {
    static const char* names[] = {"random", "min", "max", "abs", "floor", "ceil", "round",
                                  "sqrt",   "pow", "sin", "cos", "tan", "atan2", "clamp",
                                  "lerp",   "distance", "sign"};
    for (const char* candidate : names) {
        if (name == candidate) return true;
    }
    return false;
}

} // namespace

IrExecutor::IrExecutor(scripting::ScriptProgram program, RuntimeApi& api)
    : program_(std::move(program)), api_(api) {
    timerAccumulators_.assign(program_.handlers.size(), 0.0);
    timerErrorsReported_.assign(program_.handlers.size(), false);
}

void IrExecutor::seedRandom(std::uint32_t seed) { rng_.seed(seed); }

void IrExecutor::recordError(const std::string& message) {
    if (currentSource_.empty()) {
        errors_.push_back(message);
    } else {
        errors_.push_back("[" + currentSource_ + "] " + message);
    }
}

std::vector<std::string> IrExecutor::takeErrors() {
    std::vector<std::string> out;
    out.swap(errors_);
    return out;
}

std::string IrExecutor::resolveObject(const std::string& name) const {
    if (name.empty() || name == "self") return program_.selfName;
    return name;
}

Value IrExecutor::readVariable(const std::string& name, const LocalFrame* frame) const {
    if (frame) {
        auto it = frame->find(name);
        if (it != frame->end()) return it->second;
    }
    return api_.getVariable(name);
}

void IrExecutor::writeVariable(const std::string& name, const Value& value, LocalFrame* frame) {
    if (frame) {
        auto it = frame->find(name);
        if (it != frame->end()) {
            it->second = value;
            return;
        }
    }
    api_.setVariable(name, value);
}

void IrExecutor::start() {
    for (const auto& var : program_.variables) {
        if (var.name.empty()) continue;
        if (!api_.hasVariable(var.name)) {
            api_.setVariable(var.name, evalExpr(var.initial, nullptr));
        }
    }
    for (const auto& handler : program_.handlers) {
        if (handler.enabled && handler.trigger == scripting::IrTrigger::OnStart) {
            runHandler(handler);
        }
    }
    pumpMessages();
}

void IrExecutor::postMessage(const std::string& message, const std::string& payload) {
    messageQueue_.emplace_back(message, payload);
}

void IrExecutor::pumpMessages() {
    int dispatched = 0;
    while (!messageQueue_.empty()) {
        if (dispatched >= kMaxMessageDispatches) {
            recordError("message dispatch limit of " + std::to_string(kMaxMessageDispatches) +
                        " exceeded (possible message loop)");
            messageQueue_.clear();
            return;
        }
        auto item = std::move(messageQueue_.front());
        messageQueue_.pop_front();
        ++dispatched;
        const std::string message = item.first;
        const std::string payload = item.second;
        for (const auto& handler : program_.handlers) {
            if (!handler.enabled) continue;
            if (handler.trigger != scripting::IrTrigger::OnMessage) continue;
            if (handler.subject != message) continue;
            std::string previousPayload = currentPayload_;
            currentPayload_ = payload;
            runHandler(handler);
            currentPayload_ = previousPayload;
        }
    }
}

void IrExecutor::update(double deltaSeconds) {
    for (std::size_t i = 0; i < program_.handlers.size(); ++i) {
        const scripting::IrHandler& handler = program_.handlers[i];
        if (!handler.enabled) continue;
        bool fire = false;
        switch (handler.trigger) {
        case scripting::IrTrigger::OnStart:
        case scripting::IrTrigger::OnMessage:
            break;
        case scripting::IrTrigger::OnUpdate:
            fire = true;
            break;
        case scripting::IrTrigger::OnKeyPressed:
            fire = api_.keyJustPressed(handler.subject);
            break;
        case scripting::IrTrigger::OnKeyReleased:
            fire = api_.keyJustReleased(handler.subject);
            break;
        case scripting::IrTrigger::OnClick:
            if (api_.mouseJustPressed()) {
                if (handler.subject.empty()) {
                    fire = true;
                } else {
                    double x = 0.0;
                    double y = 0.0;
                    api_.mousePosition(x, y);
                    fire = api_.pointInObject(handler.subject, x, y);
                }
            }
            break;
        case scripting::IrTrigger::OnCollision:
            fire = api_.objectsCollide(handler.subject, handler.other);
            break;
        case scripting::IrTrigger::OnTimer: {
            double interval = 0.0;
            std::string text = handler.subject;
            // Accept a plain number literal only; anything else is a script authoring error.
            const char* begin = text.data();
            const char* end = begin + text.size();
            auto parsed = std::from_chars(begin, end, interval);
            bool valid = parsed.ec == std::errc() && parsed.ptr == end && std::isfinite(interval) && interval > 0.0;
            if (!valid) {
                if (i < timerErrorsReported_.size() && !timerErrorsReported_[i]) {
                    timerErrorsReported_[i] = true;
                    std::string source = handler.source.empty() ? std::string("timer handler") : handler.source;
                    errors_.push_back("[" + source + "] invalid timer interval '" + handler.subject + "'");
                }
                break;
            }
            if (i < timerAccumulators_.size()) {
                if (deltaSeconds > 0.0) timerAccumulators_[i] += deltaSeconds;
                if (timerAccumulators_[i] + 1e-9 >= interval) {
                    timerAccumulators_[i] = std::fmod(timerAccumulators_[i], interval);
                    fire = true;
                }
            }
            break;
        }
        }
        if (fire) runHandler(handler);
    }
    pumpMessages();
}

void IrExecutor::runHandler(const scripting::IrHandler& handler) {
    if (!handler.enabled) return;
    std::string previousSource = currentSource_;
    currentSource_ = handler.source;
    if (evalCondition(handler.condition, nullptr)) {
        ExecState state;
        execStmts(handler.body, nullptr, state);
    }
    currentSource_ = previousSource;
}

bool IrExecutor::evalCondition(const scripting::IrExpr& expr, const LocalFrame* frame) {
    if (expr.kind == scripting::IrExpr::Kind::Bool && expr.flag) return true;
    return evalExpr(expr, frame).asBool();
}

Value IrExecutor::evalExpr(const scripting::IrExpr& expr, const LocalFrame* frame) {
    using Kind = scripting::IrExpr::Kind;
    switch (expr.kind) {
    case Kind::Number:
        return Value::fromNumber(expr.number);
    case Kind::Bool:
        return Value::fromBool(expr.flag);
    case Kind::String:
        return Value::fromString(expr.text);
    case Kind::Variable:
        return readVariable(expr.text, frame);
    case Kind::Property:
        return api_.getProperty(resolveObject(expr.object), expr.text);
    case Kind::Self:
        return Value::fromString(program_.selfName);
    case Kind::Unary: {
        if (expr.args.size() != 1) {
            recordError("malformed unary expression");
            return Value::fromNumber(0.0);
        }
        Value operand = evalExpr(expr.args[0], frame);
        if (expr.text == "!") return Value::fromBool(!operand.asBool());
        if (expr.text == "-") return Value::fromNumber(-operand.asNumber());
        recordError("unknown unary operator '" + expr.text + "'");
        return Value::fromNumber(0.0);
    }
    case Kind::Binary: {
        if (expr.args.size() != 2) {
            recordError("malformed binary expression");
            return Value::fromNumber(0.0);
        }
        const std::string& op = expr.text;
        if (op == "&&") {
            if (!evalExpr(expr.args[0], frame).asBool()) return Value::fromBool(false);
            return Value::fromBool(evalExpr(expr.args[1], frame).asBool());
        }
        if (op == "||") {
            if (evalExpr(expr.args[0], frame).asBool()) return Value::fromBool(true);
            return Value::fromBool(evalExpr(expr.args[1], frame).asBool());
        }
        Value lhs = evalExpr(expr.args[0], frame);
        Value rhs = evalExpr(expr.args[1], frame);
        if (op == "+") {
            if (lhs.kind == Value::Kind::String || rhs.kind == Value::Kind::String) {
                return Value::fromString(lhs.asString() + rhs.asString());
            }
            return Value::fromNumber(lhs.asNumber() + rhs.asNumber());
        }
        if (op == "-") return Value::fromNumber(lhs.asNumber() - rhs.asNumber());
        if (op == "*") return Value::fromNumber(lhs.asNumber() * rhs.asNumber());
        if (op == "/") {
            if (rhs.asNumber() == 0.0) {
                recordError("division by zero");
                return Value::fromNumber(0.0);
            }
            return Value::fromNumber(lhs.asNumber() / rhs.asNumber());
        }
        if (op == "%") {
            if (rhs.asNumber() == 0.0) {
                recordError("modulo by zero");
                return Value::fromNumber(0.0);
            }
            return Value::fromNumber(std::fmod(lhs.asNumber(), rhs.asNumber()));
        }
        if (op == "==" || op == "!=") {
            bool equal = false;
            if (lhs.kind == Value::Kind::String || rhs.kind == Value::Kind::String) {
                equal = lhs.asString() == rhs.asString();
            } else if (lhs.kind == Value::Kind::Bool && rhs.kind == Value::Kind::Bool) {
                equal = lhs.flag == rhs.flag;
            } else {
                equal = lhs.asNumber() == rhs.asNumber();
            }
            return Value::fromBool(op == "==" ? equal : !equal);
        }
        if (op == "<" || op == "<=" || op == ">" || op == ">=") {
            int cmp = 0;
            if (lhs.kind == Value::Kind::String && rhs.kind == Value::Kind::String) {
                if (lhs.text < rhs.text) cmp = -1;
                else if (lhs.text > rhs.text) cmp = 1;
            } else {
                double a = lhs.asNumber();
                double b = rhs.asNumber();
                cmp = (a < b) ? -1 : (a > b ? 1 : 0);
            }
            if (op == "<") return Value::fromBool(cmp < 0);
            if (op == "<=") return Value::fromBool(cmp <= 0);
            if (op == ">") return Value::fromBool(cmp > 0);
            return Value::fromBool(cmp >= 0);
        }
        recordError("unknown binary operator '" + op + "'");
        return Value::fromNumber(0.0);
    }
    case Kind::Call: {
        std::vector<Value> args;
        args.reserve(expr.args.size());
        for (const auto& arg : expr.args) args.push_back(evalExpr(arg, frame));
        bool handled = false;
        Value builtin = callBuiltin(expr.text, args, handled);
        if (handled) return builtin;
        return callFunction(expr.text, args);
    }
    }
    return Value::fromNumber(0.0);
}

Value IrExecutor::callBuiltin(const std::string& name, const std::vector<Value>& args, bool& handled) {
    if (!isBuiltinName(name)) {
        handled = false;
        return Value::fromNumber(0.0);
    }
    handled = true;
    auto checkArity = [&](std::size_t expected) -> bool {
        if (args.size() == expected) return true;
        recordError("function '" + name + "' expects " + std::to_string(expected) + " argument(s), got " +
                    std::to_string(args.size()));
        return false;
    };
    auto number = [&](std::size_t index) { return args[index].asNumber(); };

    if (name == "random") {
        if (!checkArity(2)) return Value::fromNumber(0.0);
        double a = number(0);
        double b = number(1);
        double low = std::min(a, b);
        double high = std::max(a, b);
        if (low == high) return Value::fromNumber(low);
        std::uniform_real_distribution<double> dist(low, high);
        return Value::fromNumber(dist(rng_));
    }
    if (name == "min") {
        if (!checkArity(2)) return Value::fromNumber(0.0);
        return Value::fromNumber(std::min(number(0), number(1)));
    }
    if (name == "max") {
        if (!checkArity(2)) return Value::fromNumber(0.0);
        return Value::fromNumber(std::max(number(0), number(1)));
    }
    if (name == "abs") {
        if (!checkArity(1)) return Value::fromNumber(0.0);
        return Value::fromNumber(std::abs(number(0)));
    }
    if (name == "floor") {
        if (!checkArity(1)) return Value::fromNumber(0.0);
        return Value::fromNumber(std::floor(number(0)));
    }
    if (name == "ceil") {
        if (!checkArity(1)) return Value::fromNumber(0.0);
        return Value::fromNumber(std::ceil(number(0)));
    }
    if (name == "round") {
        if (!checkArity(1)) return Value::fromNumber(0.0);
        return Value::fromNumber(std::round(number(0)));
    }
    if (name == "sqrt") {
        if (!checkArity(1)) return Value::fromNumber(0.0);
        return Value::fromNumber(std::sqrt(number(0)));
    }
    if (name == "pow") {
        if (!checkArity(2)) return Value::fromNumber(0.0);
        return Value::fromNumber(std::pow(number(0), number(1)));
    }
    if (name == "sin") {
        if (!checkArity(1)) return Value::fromNumber(0.0);
        return Value::fromNumber(std::sin(degToRad(number(0))));
    }
    if (name == "cos") {
        if (!checkArity(1)) return Value::fromNumber(0.0);
        return Value::fromNumber(std::cos(degToRad(number(0))));
    }
    if (name == "tan") {
        if (!checkArity(1)) return Value::fromNumber(0.0);
        return Value::fromNumber(std::tan(degToRad(number(0))));
    }
    if (name == "atan2") {
        if (!checkArity(2)) return Value::fromNumber(0.0);
        return Value::fromNumber(radToDeg(std::atan2(number(0), number(1))));
    }
    if (name == "clamp") {
        if (!checkArity(3)) return Value::fromNumber(0.0);
        double low = number(1);
        double high = number(2);
        if (low > high) std::swap(low, high);
        return Value::fromNumber(clampValue(number(0), low, high));
    }
    if (name == "lerp") {
        if (!checkArity(3)) return Value::fromNumber(0.0);
        return Value::fromNumber(lerp(number(0), number(1), number(2)));
    }
    if (name == "distance") {
        if (!checkArity(4)) return Value::fromNumber(0.0);
        double dx = number(2) - number(0);
        double dy = number(3) - number(1);
        return Value::fromNumber(std::sqrt(dx * dx + dy * dy));
    }
    if (name == "sign") {
        if (!checkArity(1)) return Value::fromNumber(0.0);
        double v = number(0);
        return Value::fromNumber(v > 0.0 ? 1.0 : (v < 0.0 ? -1.0 : 0.0));
    }
    handled = false;
    return Value::fromNumber(0.0);
}

Value IrExecutor::callFunction(const std::string& name, const std::vector<Value>& args) {
    const scripting::IrFunction* function = nullptr;
    for (const auto& candidate : program_.functions) {
        if (candidate.name == name) {
            function = &candidate;
            break;
        }
    }
    if (!function) {
        recordError("unknown function '" + name + "'");
        return Value::fromNumber(0.0);
    }
    if (args.size() != function->params.size()) {
        recordError("function '" + name + "' expects " + std::to_string(function->params.size()) +
                    " argument(s), got " + std::to_string(args.size()));
        return Value::fromNumber(0.0);
    }
    if (callDepth_ >= kMaxCallDepth) {
        recordError("function call depth limit exceeded while calling '" + name + "'");
        return Value::fromNumber(0.0);
    }
    LocalFrame frame;
    for (std::size_t i = 0; i < function->params.size(); ++i) {
        frame[function->params[i]] = args[i];
    }
    ++callDepth_;
    ExecState state;
    execStmts(function->body, &frame, state);
    --callDepth_;
    if (state.flow == Flow::Return && state.hasReturn) return state.returnValue;
    return Value::fromNumber(0.0);
}

void IrExecutor::execStmts(const std::vector<scripting::IrStmt>& stmts, LocalFrame* frame, ExecState& state) {
    for (const auto& stmt : stmts) {
        if (state.flow != Flow::Normal) break;
        execStmt(stmt, frame, state);
    }
}

void IrExecutor::execStmt(const scripting::IrStmt& stmt, LocalFrame* frame, ExecState& state) {
    using Kind = scripting::IrStmt::Kind;
    switch (stmt.kind) {
    case Kind::SetVar:
        writeVariable(stmt.target, evalExpr(stmt.expr, frame), frame);
        break;
    case Kind::AddVar: {
        Value current = readVariable(stmt.target, frame);
        Value delta = evalExpr(stmt.expr, frame);
        if (current.kind == Value::Kind::String || delta.kind == Value::Kind::String) {
            writeVariable(stmt.target, Value::fromString(current.asString() + delta.asString()), frame);
        } else {
            writeVariable(stmt.target, Value::fromNumber(current.asNumber() + delta.asNumber()), frame);
        }
        break;
    }
    case Kind::SetProperty:
        api_.setProperty(resolveObject(stmt.target), stmt.property, evalExpr(stmt.expr, frame));
        break;
    case Kind::Destroy:
        api_.destroyObject(resolveObject(stmt.target));
        break;
    case Kind::Spawn: {
        double x = evalExpr(stmt.expr, frame).asNumber();
        double y = evalExpr(stmt.expr2, frame).asNumber();
        if (!api_.spawnObject(stmt.target, x, y)) {
            recordError("cannot spawn '" + stmt.target + "'");
        }
        break;
    }
    case Kind::GotoScene:
        api_.gotoScene(stmt.target);
        break;
    case Kind::NextScene:
        api_.nextScene();
        break;
    case Kind::GotoFrame: {
        long long frameIndex = static_cast<long long>(std::llround(evalExpr(stmt.expr, frame).asNumber()));
        if (frameIndex < 0) frameIndex = 0;
        api_.gotoFrame(resolveObject(stmt.target), static_cast<int>(frameIndex), stmt.flag);
        break;
    }
    case Kind::PlaySound:
        api_.playSound(stmt.target);
        break;
    case Kind::Log:
        api_.log(evalExpr(stmt.expr, frame).asString());
        break;
    case Kind::Emit: {
        std::string payload = stmt.flag ? evalExpr(stmt.expr, frame).asString() : std::string();
        api_.emit(stmt.target, payload);
        messageQueue_.emplace_back(stmt.target, payload);
        break;
    }
    case Kind::If: {
        ExecState branchState;
        if (evalCondition(stmt.expr, frame)) {
            execStmts(stmt.body, frame, branchState);
        } else {
            execStmts(stmt.elseBody, frame, branchState);
        }
        if (branchState.flow != Flow::Normal) {
            state.flow = branchState.flow;
            state.returnValue = branchState.returnValue;
            state.hasReturn = branchState.hasReturn;
        }
        break;
    }
    case Kind::Repeat: {
        double raw = evalExpr(stmt.expr, frame).asNumber();
        long long count = 0;
        if (std::isfinite(raw) && raw > 0.0) {
            count = static_cast<long long>(raw);
            if (count > kMaxRepeatCount) count = kMaxRepeatCount;
        }
        for (long long i = 0; i < count; ++i) {
            ExecState iteration;
            execStmts(stmt.body, frame, iteration);
            if (iteration.flow == Flow::Break) break;
            if (iteration.flow == Flow::Continue) continue;
            if (iteration.flow == Flow::Return) {
                state.flow = Flow::Return;
                state.returnValue = iteration.returnValue;
                state.hasReturn = iteration.hasReturn;
                break;
            }
        }
        break;
    }
    case Kind::CallFunction: {
        std::vector<Value> args;
        args.reserve(stmt.args.size());
        for (const auto& arg : stmt.args) args.push_back(evalExpr(arg, frame));
        callFunction(stmt.target, args);
        break;
    }
    case Kind::Return:
        if (stmt.flag) {
            state.returnValue = evalExpr(stmt.expr, frame);
            state.hasReturn = true;
        }
        state.flow = Flow::Return;
        break;
    case Kind::Break:
        state.flow = Flow::Break;
        break;
    case Kind::Continue:
        state.flow = Flow::Continue;
        break;
    case Kind::Block:
        execStmts(stmt.body, frame, state);
        break;
    }
}

} // namespace fbr::runtime
