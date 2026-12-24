#pragma once

#include "flashreborn/runtime/RuntimeApi.h"
#include "flashreborn/scripting/ScriptIr.h"

#include <cstdint>
#include <deque>
#include <map>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace fbr::runtime {

// Executes a compiled visual ScriptProgram against any RuntimeApi implementation.
// It is used by unit tests and by the Studio debugger/simulator. The Haxe runtime
// implements the same semantics for published projects.
class IrExecutor {
public:
    IrExecutor(scripting::ScriptProgram program, RuntimeApi& api);

    // Initializes declared variables, runs OnStart handlers, and pumps messages.
    void start();
    // Advances timers and runs polling triggers (OnUpdate, key/click/collision/timer),
    // then dispatches queued messages. One-shot input state (just pressed/released) is
    // owned by the RuntimeApi implementation and is not cleared here.
    void update(double deltaSeconds);

    // Queues a message for OnMessage handlers. Call pumpMessages() or update() to dispatch.
    void postMessage(const std::string& message, const std::string& payload = std::string());
    void pumpMessages();

    // Runs one handler if it is enabled and its guard condition holds.
    void runHandler(const scripting::IrHandler& handler);

    // Returns and clears collected errors. Errors are never silently dropped.
    std::vector<std::string> takeErrors();
    bool hasErrors() const { return !errors_.empty(); }

    const scripting::ScriptProgram& program() const { return program_; }

    // Built-in random() uses a fixed seed so tests and replays are repeatable.
    void seedRandom(std::uint32_t seed);

private:
    using LocalFrame = std::map<std::string, Value>;

    enum class Flow { Normal, Break, Continue, Return };
    struct ExecState {
        Flow flow = Flow::Normal;
        Value returnValue;
        bool hasReturn = false;
    };

    scripting::ScriptProgram program_;
    RuntimeApi& api_;
    std::vector<std::string> errors_;
    std::deque<std::pair<std::string, std::string>> messageQueue_;
    std::vector<double> timerAccumulators_;
    std::vector<bool> timerErrorsReported_;
    std::mt19937 rng_{0x5EED1234u};
    int callDepth_ = 0;
    std::string currentSource_;
    std::string currentPayload_;

    Value evalExpr(const scripting::IrExpr& expr, const LocalFrame* frame);
    bool evalCondition(const scripting::IrExpr& expr, const LocalFrame* frame);
    Value callBuiltin(const std::string& name, const std::vector<Value>& args, bool& handled);
    Value callFunction(const std::string& name, const std::vector<Value>& args);
    void execStmts(const std::vector<scripting::IrStmt>& stmts, LocalFrame* frame, ExecState& state);
    void execStmt(const scripting::IrStmt& stmt, LocalFrame* frame, ExecState& state);
    Value readVariable(const std::string& name, const LocalFrame* frame) const;
    void writeVariable(const std::string& name, const Value& value, LocalFrame* frame);
    std::string resolveObject(const std::string& name) const;
    void recordError(const std::string& message);
};

} // namespace fbr::runtime
