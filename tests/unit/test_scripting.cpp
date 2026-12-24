#include "TestHarness.h"

#include "flashreborn/runtime/IrExecutor.h"
#include "flashreborn/scripting/ScriptIr.h"
#include "flashreborn/scripting/VisualScriptCompile.h"

#include <cmath>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace fbr;
using namespace fbr::scripting;
namespace rt = fbr::runtime;

namespace {

// In-memory RuntimeApi used to exercise compiled programs without a renderer.
class TestRuntime : public rt::RuntimeApi {
public:
    using Value = rt::Value;
    std::map<std::string, Value> variables;
    std::map<std::string, std::map<std::string, Value>> objects;
    std::vector<std::string> destroyed;
    std::set<std::string> keysDown, keysJustPressedNow, keysJustReleasedNow;
    bool mouseDown = false;
    bool mouseJust = false;
    double mouseX = 0.0;
    double mouseY = 0.0;
    std::set<std::string> collisions;
    std::vector<std::string> logs;
    std::vector<std::string> sounds;
    std::vector<std::string> emittedMessages;
    std::vector<std::string> sceneCalls;
    std::vector<std::string> frameCalls;
    std::string scene = "Scene 1";
    double dt = 0.0;
    double elapsed = 0.0;

    void addObject(const std::string& name, double x, double y, double width = 100.0, double height = 100.0) {
        auto& props = objects[name];
        props["x"] = Value::fromNumber(x);
        props["y"] = Value::fromNumber(y);
        props["width"] = Value::fromNumber(width);
        props["height"] = Value::fromNumber(height);
        props["rotation"] = Value::fromNumber(0.0);
        props["speed"] = Value::fromNumber(0.0);
        props["visible"] = Value::fromBool(true);
    }

    double number(const std::string& object, const std::string& property) const {
        auto objectIt = objects.find(object);
        if (objectIt == objects.end()) return 0.0;
        auto propIt = objectIt->second.find(property);
        if (propIt == objectIt->second.end()) return 0.0;
        return propIt->second.asNumber();
    }

    double number(const std::string& variableName) const { return getVariable(variableName).asNumber(); }

    void tick(rt::IrExecutor& executor, double delta = 1.0 / 60.0) {
        dt = delta;
        executor.update(delta);
        elapsed += delta;
        keysJustPressedNow.clear();
        keysJustReleasedNow.clear();
        mouseJust = false;
    }

    Value getVariable(const std::string& name) const override {
        auto it = variables.find(name);
        return it == variables.end() ? Value::fromNumber(0.0) : it->second;
    }
    void setVariable(const std::string& name, const Value& value) override { variables[name] = value; }
    bool hasVariable(const std::string& name) const override { return variables.count(name) > 0; }

    bool objectExists(const std::string& name) const override { return objects.count(name) > 0; }
    Value getProperty(const std::string& object, const std::string& property) const override {
        auto objectIt = objects.find(object);
        if (objectIt == objects.end()) return Value::fromNumber(0.0);
        auto propIt = objectIt->second.find(property);
        return propIt == objectIt->second.end() ? Value::fromNumber(0.0) : propIt->second;
    }
    void setProperty(const std::string& object, const std::string& property, const Value& value) override {
        auto it = objects.find(object);
        if (it == objects.end()) return;
        it->second[property] = value;
    }
    void destroyObject(const std::string& object) override {
        if (objects.erase(object) > 0) destroyed.push_back(object);
    }
    bool spawnObject(const std::string& name, double x, double y) override {
        if (objects.count(name) == 0) return false;
        std::string instance = name + "#spawned" + std::to_string(destroyed.size() + objects.size());
        addObject(instance, x, y);
        return true;
    }

    void gotoScene(const std::string& sceneName) override {
        scene = sceneName;
        sceneCalls.push_back("goto:" + sceneName);
    }
    void nextScene() override {
        scene = "Next";
        sceneCalls.push_back("next");
    }
    std::string currentScene() const override { return scene; }
    void gotoFrame(const std::string& object, int frame, bool play) override {
        frameCalls.push_back(object + ":" + std::to_string(frame) + ":" + (play ? "play" : "stop"));
    }

    void playSound(const std::string& assetName) override { sounds.push_back(assetName); }
    void emit(const std::string& message, const std::string& payload) override {
        emittedMessages.push_back(payload.empty() ? message : message + "|" + payload);
    }

    bool keyPressed(const std::string& key) const override { return keysDown.count(key) > 0; }
    bool keyJustPressed(const std::string& key) const override { return keysJustPressedNow.count(key) > 0; }
    bool keyJustReleased(const std::string& key) const override { return keysJustReleasedNow.count(key) > 0; }
    bool mousePressed() const override { return mouseDown; }
    bool mouseJustPressed() const override { return mouseJust; }
    void mousePosition(double& x, double& y) const override {
        x = mouseX;
        y = mouseY;
    }

    bool objectsCollide(const std::string& a, const std::string& b) const override {
        if (objects.count(a) == 0 || objects.count(b) == 0) return false;
        return collisions.count(a + "|" + b) > 0 || collisions.count(b + "|" + a) > 0;
    }
    bool pointInObject(const std::string& object, double x, double y) const override {
        auto it = objects.find(object);
        if (it == objects.end()) return false;
        double ox = 0.0, oy = 0.0, w = 100.0, h = 100.0;
        auto prop = [&](const char* name, double fallback) {
            auto found = it->second.find(name);
            return found == it->second.end() ? fallback : found->second.asNumber();
        };
        ox = prop("x", 0.0);
        oy = prop("y", 0.0);
        w = prop("width", 100.0);
        h = prop("height", 100.0);
        return std::abs(x - ox) <= w * 0.5 && std::abs(y - oy) <= h * 0.5;
    }

    void log(const std::string& message) override { logs.push_back(message); }
    double deltaTime() const override { return dt; }
    double elapsedTime() const override { return elapsed; }
};

EventCondition makeCond(const std::string& type, const std::string& subject = "", const std::string& op = "==",
                        const std::string& value = "") {
    EventCondition condition;
    condition.type = type;
    condition.subject = subject;
    condition.op = op;
    condition.value = value;
    return condition;
}

EventAction makeAct(const std::string& type, const std::string& target = "", const std::string& property = "",
                    const std::string& value = "", const std::string& value2 = "") {
    EventAction action;
    action.type = type;
    action.target = target;
    action.property = property;
    action.value = value;
    action.value2 = value2;
    return action;
}

VisualBlock makeBlock(const std::string& type, const std::string& id,
                      std::map<std::string, std::string> inputs = {}, std::vector<VisualBlock> body = {},
                      std::vector<VisualBlock> elseBody = {}) {
    VisualBlock block;
    block.type = type;
    block.id = id;
    block.inputs = std::move(inputs);
    block.body = std::move(body);
    block.elseBody = std::move(elseBody);
    return block;
}

VisualScript makeScript(VisualScriptKind kind, const std::string& name = "Test Script") {
    VisualScript script;
    script.id = "vs_test";
    script.name = name;
    script.kind = kind;
    return script;
}

struct GraphBuilder {
    VisualScript script;
    int linkCounter = 0;

    explicit GraphBuilder(const std::string& name = "Graph") : script(makeScript(VisualScriptKind::Nodes, name)) {}

    VisualNode& node(const std::string& id, const std::string& type, std::map<std::string, std::string> settings = {}) {
        VisualNode node;
        node.id = id;
        node.type = type;
        node.settings = std::move(settings);
        script.nodes.push_back(std::move(node));
        return script.nodes.back();
    }

    void link(const std::string& from, const std::string& fromPin, const std::string& to, const std::string& toPin) {
        VisualLink link;
        link.id = "link_" + std::to_string(++linkCounter);
        link.fromNode = from;
        link.fromPin = fromPin;
        link.toNode = to;
        link.toPin = toPin;
        script.links.push_back(std::move(link));
    }
};

bool containsText(const std::vector<std::string>& lines, const std::string& needle) {
    for (const auto& line : lines) {
        if (line.find(needle) != std::string::npos) return true;
    }
    return false;
}

IrVariable makeIrVar(const std::string& name, IrExpr initial) {
    IrVariable variable;
    variable.name = name;
    variable.initial = std::move(initial);
    return variable;
}

} // namespace

// ---- Expression parser -------------------------------------------------------

FBR_TEST(expression_parsing_precedence_and_shapes) {
    IrExpr expr;
    std::string error;

    REQUIRE(parseExpression("1 + 2 * 3", expr, &error));
    CHECK(expr.kind == IrExpr::Kind::Binary);
    CHECK_EQ(expr.text, std::string("+"));
    REQUIRE(expr.args.size() == 2);
    CHECK_EQ(expr.args[0].number, 1.0);
    CHECK(expr.args[1].kind == IrExpr::Kind::Binary);
    CHECK_EQ(expr.args[1].text, std::string("*"));

    REQUIRE(parseExpression("10 - 4 - 3", expr, &error));
    CHECK_EQ(expr.text, std::string("-"));
    CHECK(expr.args[0].kind == IrExpr::Kind::Binary);
    CHECK_EQ(expr.args[0].text, std::string("-"));
    CHECK_EQ(expr.args[0].args[0].number, 10.0);
    CHECK_EQ(expr.args[1].number, 3.0);

    REQUIRE(parseExpression("2 * (3 + 4)", expr, &error));
    CHECK_EQ(expr.text, std::string("*"));
    CHECK(expr.args[1].kind == IrExpr::Kind::Binary);
    CHECK_EQ(expr.args[1].text, std::string("+"));

    REQUIRE(parseExpression("-5 + 1", expr, &error));
    CHECK_EQ(expr.text, std::string("+"));
    CHECK_EQ(expr.args[0].number, -5.0);

    REQUIRE(parseExpression("--4", expr, &error));
    CHECK_EQ(expr.number, 4.0);

    REQUIRE(parseExpression("1 + 2 == 3 && 4 < 5", expr, &error));
    CHECK_EQ(expr.text, std::string("&&"));
    CHECK(expr.args[0].kind == IrExpr::Kind::Binary);
    CHECK_EQ(expr.args[0].text, std::string("=="));
    CHECK_EQ(expr.args[0].args[0].text, std::string("+"));

    REQUIRE(parseExpression("a || b && c", expr, &error));
    CHECK_EQ(expr.text, std::string("||"));
    CHECK_EQ(expr.args[1].text, std::string("&&"));

    REQUIRE(parseExpression("!self.visible", expr, &error));
    CHECK(expr.kind == IrExpr::Kind::Unary);
    CHECK_EQ(expr.text, std::string("!"));
    CHECK(expr.args[0].kind == IrExpr::Kind::Property);
    CHECK_EQ(expr.args[0].object, std::string(""));
    CHECK_EQ(expr.args[0].text, std::string("visible"));

    REQUIRE(parseExpression("player.x + other.y * 2", expr, &error));
    CHECK_EQ(expr.args[0].kind, IrExpr::Kind::Property);
    CHECK_EQ(expr.args[0].object, std::string("player"));
    CHECK_EQ(expr.args[0].text, std::string("x"));
    CHECK_EQ(expr.args[1].args[0].object, std::string("other"));

    REQUIRE(parseExpression("self", expr, &error));
    CHECK(expr.kind == IrExpr::Kind::Self);

    REQUIRE(parseExpression("random(1, 2 + 3)", expr, &error));
    CHECK(expr.kind == IrExpr::Kind::Call);
    CHECK_EQ(expr.text, std::string("random"));
    REQUIRE(expr.args.size() == 2);
    CHECK_EQ(expr.args[1].text, std::string("+"));

    REQUIRE(parseExpression("noArgs()", expr, &error));
    CHECK(expr.kind == IrExpr::Kind::Call);
    CHECK(expr.args.empty());

    REQUIRE(parseExpression("\"hello\\n\\\"world\\\"\"", expr, &error));
    CHECK(expr.kind == IrExpr::Kind::String);
    CHECK_EQ(expr.text, std::string("hello\n\"world\""));

    REQUIRE(parseExpression("'single'", expr, &error));
    CHECK_EQ(expr.text, std::string("single"));

    REQUIRE(parseExpression("12.5e1", expr, &error));
    CHECK_NEAR(expr.number, 125.0, 1e-12);

    REQUIRE(parseExpression("true", expr, &error));
    CHECK(expr.kind == IrExpr::Kind::Bool);
    CHECK(expr.flag);
    REQUIRE(parseExpression("false", expr, &error));
    CHECK(!expr.flag);

    REQUIRE(parseExpression("score", expr, &error));
    CHECK(expr.kind == IrExpr::Kind::Variable);
    CHECK_EQ(expr.text, std::string("score"));
}

FBR_TEST(expression_parsing_reports_errors) {
    IrExpr expr;
    std::string error;
    const char* bad[] = {"", "1 +", "(1 + 2", "1 2", "foo.", "a.b.c", "\"unterminated", "1 @ 2", "a + * b",
                         "random(1, )", "random(1 2)", "1..2", ".5"};
    for (const char* source : bad) {
        error.clear();
        bool ok = parseExpression(source, expr, &error);
        if (ok) {
            std::cerr << "expression should fail: '" << source << "'\n";
        }
        CHECK(!ok);
        CHECK(!error.empty());
    }
    error.clear();
    CHECK(!parseExpression("1 + ", expr, &error));
    CHECK(error.find("position") != std::string::npos);
}

// ---- Event sheet compilation -------------------------------------------------

FBR_TEST(event_sheet_compiles_triggers_guards_and_variables) {
    VisualScript script = makeScript(VisualScriptKind::EventSheet, "Game");
    script.variables.push_back(VariableDef{"score", "10"});
    script.variables.push_back(VariableDef{"title", "\"hero\""});
    script.variables.push_back(VariableDef{"bad", "1 + "});

    EventGroup group;
    group.name = "Main";

    EventRow start;
    start.conditions = {makeCond("start")};
    start.actions = {makeAct("set", "started", "", "1")};
    group.rows.push_back(start);

    EventRow key;
    key.conditions = {makeCond("keyPressed", "ArrowRight")};
    key.actions = {makeAct("setProperty", "Player", "x", "self.x + 5")};
    group.rows.push_back(key);

    EventRow guarded;
    guarded.conditions = {makeCond("variableCompare", "score", ">=", "5")};
    guarded.actions = {makeAct("log", "", "", "\"guarded\"")};
    group.rows.push_back(guarded);

    EventRow collision;
    collision.conditions = {makeCond("collision", "Player", "", "Enemy")};
    collision.actions = {makeAct("destroy", "Enemy")};
    group.rows.push_back(collision);

    EventRow click;
    click.conditions = {makeCond("objectClicked", "Button")};
    click.actions = {makeAct("add", "score", "", "1")};
    group.rows.push_back(click);

    EventRow message;
    message.conditions = {makeCond("message", "ping")};
    message.actions = {makeAct("emit", "pong", "", "")};
    group.rows.push_back(message);

    EventRow timer;
    timer.conditions = {makeCond("timer", "0.5")};
    timer.actions = {makeAct("add", "ticks", "", "1")};
    group.rows.push_back(timer);

    EventRow disabled;
    disabled.enabled = false;
    disabled.conditions = {makeCond("start")};
    disabled.actions = {makeAct("set", "disabledRan", "", "1")};
    group.rows.push_back(disabled);

    EventRow withSub;
    withSub.conditions = {makeCond("keyPressed", "Space")};
    withSub.actions = {makeAct("add", "score", "", "1")};
    EventRow sub;
    sub.conditions = {makeCond("variableCompare", "score", ">=", "10")};
    sub.actions = {makeAct("set", "bonus", "", "1")};
    withSub.subEvents.push_back(sub);
    group.rows.push_back(withSub);
    script.eventSheet.groups.push_back(group);

    EventGroup disabledGroup;
    disabledGroup.name = "Off";
    disabledGroup.enabled = false;
    disabledGroup.rows.push_back(start);
    script.eventSheet.groups.push_back(disabledGroup);

    CompileResult result = compileEventSheet(script);
    // Only the invalid variable initializer should fail.
    CHECK(!result.ok);
    REQUIRE(result.errors.size() == 1);
    CHECK(result.errors[0].find("bad") != std::string::npos);

    // Remove the broken variable and recompile cleanly.
    script.variables.pop_back();
    result = compileEventSheet(script, "Hero");
    if (!result.ok) {
        for (const auto& e : result.errors) std::cerr << "  compile error: " << e << "\n";
    }
    REQUIRE(result.ok);
    CHECK_EQ(result.program.selfName, std::string("Hero"));
    REQUIRE(result.program.variables.size() == 2);
    CHECK_EQ(result.program.variables[0].name, std::string("score"));
    CHECK_NEAR(result.program.variables[0].initial.number, 10.0, 1e-12);
    CHECK_EQ(result.program.variables[1].initial.text, std::string("hero"));

    // 8 enabled rows in Main (disabled row and disabled group are skipped).
    REQUIRE(result.program.handlers.size() == 8);
    const IrHandler* onStart = result.program.handlers[0].trigger == IrTrigger::OnStart ? &result.program.handlers[0] : nullptr;
    REQUIRE(onStart != nullptr);
    CHECK(onStart->source.find("EventSheet: Main / On Start") != std::string::npos);
    REQUIRE(onStart->body.size() == 1);
    CHECK(onStart->body[0].kind == IrStmt::Kind::SetVar);
    CHECK_EQ(onStart->body[0].target, std::string("started"));

    const IrHandler* onKey = result.program.handlers[1].trigger == IrTrigger::OnKeyPressed ? &result.program.handlers[1] : nullptr;
    REQUIRE(onKey != nullptr);
    CHECK_EQ(onKey->subject, std::string("ArrowRight"));
    REQUIRE(onKey->body.size() == 1);
    CHECK(onKey->body[0].kind == IrStmt::Kind::SetProperty);
    CHECK_EQ(onKey->body[0].target, std::string("Player"));
    CHECK_EQ(onKey->body[0].property, std::string("x"));
    CHECK_EQ(onKey->body[0].expr.text, std::string("+"));
    CHECK(onKey->body[0].expr.args[0].kind == IrExpr::Kind::Property);
    CHECK_EQ(onKey->body[0].expr.args[0].object, std::string(""));

    const IrHandler* onUpdate = result.program.handlers[2].trigger == IrTrigger::OnUpdate ? &result.program.handlers[2] : nullptr;
    REQUIRE(onUpdate != nullptr);
    CHECK(onUpdate->condition.kind == IrExpr::Kind::Binary);
    CHECK_EQ(onUpdate->condition.text, std::string(">="));
    CHECK_EQ(onUpdate->condition.args[0].text, std::string("score"));
    CHECK_NEAR(onUpdate->condition.args[1].number, 5.0, 1e-12);

    const IrHandler* onCollision = result.program.handlers[3].trigger == IrTrigger::OnCollision ? &result.program.handlers[3] : nullptr;
    REQUIRE(onCollision != nullptr);
    CHECK_EQ(onCollision->subject, std::string("Player"));
    CHECK_EQ(onCollision->other, std::string("Enemy"));

    const IrHandler* onClick = result.program.handlers[4].trigger == IrTrigger::OnClick ? &result.program.handlers[4] : nullptr;
    REQUIRE(onClick != nullptr);
    CHECK_EQ(onClick->subject, std::string("Button"));

    const IrHandler* onMessage = result.program.handlers[5].trigger == IrTrigger::OnMessage ? &result.program.handlers[5] : nullptr;
    REQUIRE(onMessage != nullptr);
    CHECK_EQ(onMessage->subject, std::string("ping"));
    REQUIRE(onMessage->body.size() == 1);
    CHECK(onMessage->body[0].kind == IrStmt::Kind::Emit);
    CHECK_EQ(onMessage->body[0].target, std::string("pong"));

    const IrHandler* onTimer = result.program.handlers[6].trigger == IrTrigger::OnTimer ? &result.program.handlers[6] : nullptr;
    REQUIRE(onTimer != nullptr);
    CHECK_EQ(onTimer->subject, std::string("0.5"));

    const IrHandler* withSubHandler = result.program.handlers[7].trigger == IrTrigger::OnKeyPressed ? &result.program.handlers[7] : nullptr;
    REQUIRE(withSubHandler != nullptr);
    CHECK_EQ(withSubHandler->subject, std::string("Space"));
    REQUIRE(withSubHandler->body.size() == 2);
    CHECK(withSubHandler->body[0].kind == IrStmt::Kind::AddVar);
    CHECK(withSubHandler->body[1].kind == IrStmt::Kind::If);
    CHECK_EQ(withSubHandler->body[1].expr.text, std::string(">="));
}

FBR_TEST(event_sheet_reports_row_errors) {
    VisualScript script = makeScript(VisualScriptKind::EventSheet);
    EventGroup group;
    group.name = "Broken";

    EventRow twoTriggers;
    twoTriggers.conditions = {makeCond("start"), makeCond("keyPressed", "A")};
    twoTriggers.actions = {makeAct("set", "x", "", "1")};
    group.rows.push_back(twoTriggers);

    EventRow unknownAction;
    unknownAction.conditions = {makeCond("start")};
    unknownAction.actions = {makeAct("teleport", "Player", "", "1")};
    group.rows.push_back(unknownAction);

    EventRow unknownCondition;
    unknownCondition.conditions = {makeCond("whenever")};
    group.rows.push_back(unknownCondition);

    EventRow badGuard;
    badGuard.conditions = {makeCond("variableCompare", "score", "~=", "5")};
    group.rows.push_back(badGuard);

    EventRow badSub;
    badSub.conditions = {makeCond("start")};
    EventRow subWithTrigger;
    subWithTrigger.conditions = {makeCond("keyPressed", "B")};
    badSub.subEvents.push_back(subWithTrigger);
    group.rows.push_back(badSub);

    EventRow emptyKey;
    emptyKey.conditions = {makeCond("keyPressed", "")};
    group.rows.push_back(emptyKey);

    EventRow badTimer;
    badTimer.conditions = {makeCond("timer", "-2")};
    group.rows.push_back(badTimer);

    EventRow badExpr;
    badExpr.conditions = {makeCond("start")};
    badExpr.actions = {makeAct("set", "x", "", "1 +")};
    group.rows.push_back(badExpr);

    script.eventSheet.groups.push_back(group);
    CompileResult result = compileEventSheet(script);
    CHECK(!result.ok);
    CHECK(containsText(result.errors, "only one trigger"));
    CHECK(containsText(result.errors, "unknown action type 'teleport'"));
    CHECK(containsText(result.errors, "unknown condition type 'whenever'"));
    CHECK(containsText(result.errors, "unknown comparison operator '~='"));
    CHECK(containsText(result.errors, "not allowed in a sub-event"));
    CHECK(containsText(result.errors, "needs a key name"));
    CHECK(containsText(result.errors, "positive number of seconds"));
    CHECK(containsText(result.errors, "expression"));
    for (const auto& error : result.errors) {
        CHECK(error.find("row") != std::string::npos);
    }
}

// ---- Executor: event sheet programs -----------------------------------------

FBR_TEST(event_sheet_execution_start_update_and_keys) {
    VisualScript script = makeScript(VisualScriptKind::EventSheet);
    script.variables = {VariableDef{"speed", "200"}, VariableDef{"score", "0"}, VariableDef{"released", "0"}};

    EventGroup group;
    group.name = "Main";
    EventRow start;
    start.conditions = {makeCond("start")};
    start.actions = {makeAct("setProperty", "Player", "speed", "speed")};
    group.rows.push_back(start);

    EventRow right;
    right.conditions = {makeCond("keyPressed", "ArrowRight")};
    right.actions = {makeAct("setProperty", "Player", "x", "self.x + speed * 0.05")};
    group.rows.push_back(right);

    EventRow released;
    released.conditions = {makeCond("keyReleased", "ArrowRight")};
    released.actions = {makeAct("add", "released", "", "1")};
    group.rows.push_back(released);

    EventRow guard;
    guard.conditions = {makeCond("variableCompare", "score", ">=", "10")};
    guard.actions = {makeAct("add", "score", "", "1")};
    group.rows.push_back(guard);
    script.eventSheet.groups.push_back(group);

    CompileResult compiled = compileEventSheet(script, "Player");
    REQUIRE(compiled.ok);

    TestRuntime runtime;
    runtime.addObject("Player", 100, 100);
    rt::IrExecutor executor(compiled.program, runtime);
    executor.start();
    CHECK_NEAR(runtime.number("Player", "speed"), 200.0, 1e-9);
    CHECK_NEAR(runtime.number("Player", "x"), 100.0, 1e-9);

    // Guard blocks updates while score < 10.
    runtime.variables["score"] = rt::Value::fromNumber(9);
    runtime.tick(executor);
    CHECK_NEAR(runtime.number("score"), 9.0, 1e-9);

    runtime.keysJustPressedNow.insert("ArrowRight");
    runtime.tick(executor);
    CHECK_NEAR(runtime.number("Player", "x"), 110.0, 1e-9); // 100 + 200 * 0.05
    runtime.tick(executor);                                  // key no longer "just pressed"
    CHECK_NEAR(runtime.number("Player", "x"), 110.0, 1e-9);

    runtime.keysJustReleasedNow.insert("ArrowRight");
    runtime.tick(executor);
    CHECK_NEAR(runtime.number("released"), 1.0, 1e-9);

    runtime.variables["score"] = rt::Value::fromNumber(10);
    runtime.tick(executor);
    CHECK_NEAR(runtime.number("score"), 11.0, 1e-9);
    CHECK(!executor.hasErrors());
}

FBR_TEST(event_sheet_execution_collision_click_timer_and_messages) {
    VisualScript script = makeScript(VisualScriptKind::EventSheet);
    script.variables = {VariableDef{"score", "0"}, VariableDef{"ticks", "0"}, VariableDef{"pings", "0"},
                        VariableDef{"pongs", "0"}};
    EventGroup group;
    group.name = "Main";

    EventRow collision;
    collision.conditions = {makeCond("collision", "Player", "", "Enemy")};
    collision.actions = {makeAct("destroy", "Enemy"), makeAct("add", "score", "", "1")};
    group.rows.push_back(collision);

    EventRow click;
    click.conditions = {makeCond("objectClicked", "Button")};
    click.actions = {makeAct("log", "", "", "\"clicked\"")};
    group.rows.push_back(click);

    EventRow timer;
    timer.conditions = {makeCond("timer", "0.5")};
    timer.actions = {makeAct("add", "ticks", "", "1")};
    group.rows.push_back(timer);

    EventRow ping;
    ping.conditions = {makeCond("message", "ping")};
    ping.actions = {makeAct("add", "pings", "", "1"), makeAct("emit", "pong", "", "\"data\"")};
    group.rows.push_back(ping);

    EventRow pong;
    pong.conditions = {makeCond("message", "pong")};
    pong.actions = {makeAct("add", "pongs", "", "1")};
    group.rows.push_back(pong);
    script.eventSheet.groups.push_back(group);

    CompileResult compiled = compileEventSheet(script);
    REQUIRE(compiled.ok);

    TestRuntime runtime;
    runtime.addObject("Player", 0, 0);
    runtime.addObject("Enemy", 10, 0);
    runtime.addObject("Button", 50, 60, 40, 20);
    rt::IrExecutor executor(compiled.program, runtime);
    executor.start();

    // Collision: the enemy is destroyed and the score grows once (no more collision after destruction).
    runtime.collisions.insert("Player|Enemy");
    runtime.tick(executor);
    CHECK(runtime.objects.count("Enemy") == 0);
    CHECK_NEAR(runtime.number("score"), 1.0, 1e-9);
    runtime.tick(executor);
    CHECK_NEAR(runtime.number("score"), 1.0, 1e-9);
    CHECK(containsText(runtime.destroyed, "Enemy"));

    // Click inside the button fires; a click outside does not.
    runtime.mouseJust = true;
    runtime.mouseX = 55;
    runtime.mouseY = 62;
    runtime.tick(executor);
    CHECK_EQ(runtime.logs.size(), static_cast<std::size_t>(1));
    CHECK_EQ(runtime.logs[0], std::string("clicked"));

    runtime.mouseJust = true;
    runtime.mouseX = -200;
    runtime.mouseY = -200;
    runtime.tick(executor);
    CHECK_EQ(runtime.logs.size(), static_cast<std::size_t>(1));

    // Timer fires every 0.5 seconds.
    runtime.tick(executor, 0.3);
    CHECK_NEAR(runtime.number("ticks"), 0.0, 1e-9);
    runtime.tick(executor, 0.3);
    CHECK_NEAR(runtime.number("ticks"), 1.0, 1e-9);
    runtime.tick(executor, 0.4);
    CHECK_NEAR(runtime.number("ticks"), 2.0, 1e-9);

    // Local message delivery: emit from "ping" reaches the "pong" handler in the same update.
    executor.postMessage("ping", "hello");
    executor.pumpMessages();
    CHECK_NEAR(runtime.number("pings"), 1.0, 1e-9);
    CHECK_NEAR(runtime.number("pongs"), 1.0, 1e-9);
    CHECK(containsText(runtime.emittedMessages, "pong|data"));
    CHECK(!executor.hasErrors());
}

FBR_TEST(event_sheet_execution_sub_events_and_actions) {
    VisualScript script = makeScript(VisualScriptKind::EventSheet);
    script.variables = {VariableDef{"score", "0"}, VariableDef{"bonus", "0"}, VariableDef{"flag", "0"},
                        VariableDef{"greeting", "\"hello\""}};
    EventGroup group;
    group.name = "Main";

    EventRow actions;
    actions.conditions = {makeCond("start")};
    actions.actions = {
        makeAct("set", "flag", "", "1"),
        makeAct("add", "greeting", "", "\" world\""),
        makeAct("spawn", "Bullet", "", "10", "20"),
        makeAct("gotoScene", "Level 2"),
        makeAct("nextScene"),
        makeAct("playSound", "jump"),
        makeAct("gotoFrame", "Player", "", "3", "play"),
        makeAct("log", "", "", "\"score\"", "score"),
        makeAct("emit", "boot", "", "\"ready\""),
    };
    EventRow sub;
    sub.conditions = {makeCond("variableCompare", "score", ">=", "5")};
    sub.actions = {makeAct("set", "bonus", "", "1")};
    EventRow subSub;
    subSub.conditions = {makeCond("variableCompare", "score", ">=", "10")};
    subSub.actions = {makeAct("set", "bonus", "", "2")};
    sub.subEvents.push_back(subSub);
    actions.subEvents.push_back(sub);
    group.rows.push_back(actions);
    script.eventSheet.groups.push_back(group);

    CompileResult compiled = compileEventSheet(script, "Player");
    REQUIRE(compiled.ok);

    TestRuntime runtime;
    runtime.addObject("Player", 0, 0);
    runtime.addObject("Bullet", 0, 0);
    rt::IrExecutor executor(compiled.program, runtime);
    executor.start();

    CHECK_NEAR(runtime.number("flag"), 1.0, 1e-9);
    CHECK_EQ(runtime.getVariable("greeting").asString(), std::string("hello world"));
    CHECK_NEAR(runtime.number("bonus"), 0.0, 1e-9); // score is 0, sub-events do not run
    CHECK_EQ(runtime.sceneCalls.size(), static_cast<std::size_t>(2));
    CHECK_EQ(runtime.sceneCalls[0], std::string("goto:Level 2"));
    CHECK_EQ(runtime.sceneCalls[1], std::string("next"));
    CHECK_EQ(runtime.scene, std::string("Next"));
    REQUIRE(runtime.sounds.size() == 1);
    CHECK_EQ(runtime.sounds[0], std::string("jump"));
    REQUIRE(runtime.frameCalls.size() == 1);
    CHECK_EQ(runtime.frameCalls[0], std::string("Player:3:play"));
    CHECK(containsText(runtime.logs, "score 0"));
    CHECK(containsText(runtime.emittedMessages, "boot|ready"));
    bool spawned = false;
    for (const auto& [name, props] : runtime.objects) {
        if (name.find("Bullet#spawned") == 0) {
            spawned = true;
            CHECK_NEAR(props.at("x").asNumber(), 10.0, 1e-9);
            CHECK_NEAR(props.at("y").asNumber(), 20.0, 1e-9);
        }
    }
    CHECK(spawned);

    // Sub-events evaluate in order and nest.
    runtime.variables["score"] = rt::Value::fromNumber(7);
    executor.runHandler(compiled.program.handlers[0]);
    CHECK_NEAR(runtime.number("bonus"), 1.0, 1e-9);
    runtime.variables["bonus"] = rt::Value::fromNumber(0);
    runtime.variables["score"] = rt::Value::fromNumber(12);
    executor.runHandler(compiled.program.handlers[0]);
    CHECK_NEAR(runtime.number("bonus"), 2.0, 1e-9);
    CHECK(!executor.hasErrors());
}

// ---- Executor: core semantics ------------------------------------------------

FBR_TEST(executor_operators_and_builtins) {
    VisualScript script = makeScript(VisualScriptKind::EventSheet);
    EventGroup group;
    group.name = "Math";
    EventRow row;
    row.conditions = {makeCond("start")};
    row.actions = {
        makeAct("set", "add", "", "-3 + 2 * 4"),
        makeAct("set", "div", "", "10 / 4"),
        makeAct("set", "mod", "", "10 % 3"),
        makeAct("set", "eq", "", "2 + 3 == 5"),
        makeAct("set", "logic", "", "!false && (1 < 2)"),
        makeAct("set", "orExpr", "", "1 > 2 || 3 >= 3"),
        makeAct("set", "concat", "", "\"a\" + \"b\""),
        makeAct("set", "strEq", "", "\"a\" == \"a\""),
        makeAct("set", "strNe", "", "\"a\" != \"b\""),
        makeAct("set", "strLt", "", "\"a\" < \"b\""),
        makeAct("set", "unaryMinus", "", "-x + 1"),
        makeAct("set", "bMin", "", "min(3, 1)"),
        makeAct("set", "bMax", "", "max(3, 1)"),
        makeAct("set", "bAbs", "", "abs(-4)"),
        makeAct("set", "bFloor", "", "floor(2.7)"),
        makeAct("set", "bCeil", "", "ceil(2.1)"),
        makeAct("set", "bRound", "", "round(2.5)"),
        makeAct("set", "bSqrt", "", "sqrt(16)"),
        makeAct("set", "bPow", "", "pow(2, 10)"),
        makeAct("set", "bSin", "", "sin(30)"),
        makeAct("set", "bCos", "", "cos(60)"),
        makeAct("set", "bAtan2", "", "atan2(1, 1)"),
        makeAct("set", "bClamp", "", "clamp(15, 0, 10)"),
        makeAct("set", "bLerp", "", "lerp(0, 10, 0.25)"),
        makeAct("set", "bDistance", "", "distance(0, 0, 3, 4)"),
        makeAct("set", "bSign", "", "sign(-9)"),
        makeAct("set", "bSignZero", "", "sign(0)"),
        makeAct("set", "r1", "", "random(5, 10)"),
        makeAct("set", "r2", "", "random(5, 10)"),
    };
    group.rows.push_back(row);
    script.eventSheet.groups.push_back(group);
    script.variables = {VariableDef{"x", "5"}};

    CompileResult compiled = compileEventSheet(script);
    REQUIRE(compiled.ok);

    TestRuntime runtime;
    rt::IrExecutor executor(compiled.program, runtime);
    executor.start();
    CHECK(!executor.hasErrors());

    auto var = [&](const char* name) { return runtime.getVariable(name); };
    CHECK_NEAR(var("add").asNumber(), 5.0, 1e-9);
    CHECK_NEAR(var("div").asNumber(), 2.5, 1e-9);
    CHECK_NEAR(var("mod").asNumber(), 1.0, 1e-9);
    CHECK(var("eq").asBool());
    CHECK(var("logic").asBool());
    CHECK(var("orExpr").asBool());
    CHECK_EQ(var("concat").asString(), std::string("ab"));
    CHECK(var("strEq").asBool());
    CHECK(var("strNe").asBool());
    CHECK(var("strLt").asBool());
    CHECK_NEAR(var("unaryMinus").asNumber(), -4.0, 1e-9);
    CHECK_NEAR(var("bMin").asNumber(), 1.0, 1e-9);
    CHECK_NEAR(var("bMax").asNumber(), 3.0, 1e-9);
    CHECK_NEAR(var("bAbs").asNumber(), 4.0, 1e-9);
    CHECK_NEAR(var("bFloor").asNumber(), 2.0, 1e-9);
    CHECK_NEAR(var("bCeil").asNumber(), 3.0, 1e-9);
    CHECK_NEAR(var("bRound").asNumber(), 3.0, 1e-9);
    CHECK_NEAR(var("bSqrt").asNumber(), 4.0, 1e-9);
    CHECK_NEAR(var("bPow").asNumber(), 1024.0, 1e-9);
    CHECK_NEAR(var("bSin").asNumber(), 0.5, 1e-9);
    CHECK_NEAR(var("bCos").asNumber(), 0.5, 1e-9);
    CHECK_NEAR(var("bAtan2").asNumber(), 45.0, 1e-9);
    CHECK_NEAR(var("bClamp").asNumber(), 10.0, 1e-9);
    CHECK_NEAR(var("bLerp").asNumber(), 2.5, 1e-9);
    CHECK_NEAR(var("bDistance").asNumber(), 5.0, 1e-9);
    CHECK_NEAR(var("bSign").asNumber(), -1.0, 1e-9);
    CHECK_NEAR(var("bSignZero").asNumber(), 0.0, 1e-9);
    CHECK(var("r1").asNumber() >= 5.0 && var("r1").asNumber() <= 10.0);
    CHECK(var("r2").asNumber() >= 5.0 && var("r2").asNumber() <= 10.0);
    CHECK(var("r1").asNumber() != var("r2").asNumber());

    // Two executors with the same seed generate the same random sequence.
    TestRuntime runtimeA;
    TestRuntime runtimeB;
    rt::IrExecutor executorA(compiled.program, runtimeA);
    rt::IrExecutor executorB(compiled.program, runtimeB);
    executorA.seedRandom(123);
    executorB.seedRandom(123);
    executorA.start();
    executorB.start();
    CHECK_NEAR(runtimeA.getVariable("r1").asNumber(), runtimeB.getVariable("r1").asNumber(), 1e-12);
    CHECK_NEAR(runtimeA.getVariable("r2").asNumber(), runtimeB.getVariable("r2").asNumber(), 1e-12);
    CHECK(runtimeA.getVariable("r1").asNumber() >= 5.0 && runtimeA.getVariable("r1").asNumber() <= 10.0);
}

FBR_TEST(executor_records_errors) {
    VisualScript script = makeScript(VisualScriptKind::EventSheet);
    EventGroup group;
    group.name = "Errors";
    EventRow row;
    row.conditions = {makeCond("start")};
    row.actions = {
        makeAct("set", "divZero", "", "1 / 0"),
        makeAct("set", "modZero", "", "1 % 0"),
        makeAct("set", "afterZero", "", "7"),
        makeAct("set", "unknownCall", "", "foo(1)"),
        makeAct("set", "badArity", "", "lerp(1, 2)"),
        makeAct("spawn", "MissingThing", "", "0", "0"),
    };
    group.rows.push_back(row);
    script.eventSheet.groups.push_back(group);

    CompileResult compiled = compileEventSheet(script);
    REQUIRE(compiled.ok);

    TestRuntime runtime;
    rt::IrExecutor executor(compiled.program, runtime);
    executor.start();
    CHECK(executor.hasErrors());
    auto errors = executor.takeErrors();
    CHECK(containsText(errors, "division by zero"));
    CHECK(containsText(errors, "modulo by zero"));
    CHECK(containsText(errors, "unknown function 'foo'"));
    CHECK(containsText(errors, "expects 3 argument(s), got 2"));
    CHECK(containsText(errors, "cannot spawn 'MissingThing'"));
    CHECK(!executor.hasErrors()); // takeErrors clears

    CHECK_NEAR(runtime.getVariable("divZero").asNumber(), 0.0, 1e-9);
    CHECK_NEAR(runtime.getVariable("afterZero").asNumber(), 7.0, 1e-9); // execution continues after a recorded error
}

FBR_TEST(executor_functions_params_and_recursion) {
    VisualScript script = makeScript(VisualScriptKind::Blocks);
    script.variables = {VariableDef{"x", "5"}};

    VisualBlock addOne = makeBlock("function_define", "f1", {{"name", "addOne"}, {"params", "n"}},
                                   {makeBlock("control_return", "r1", {{"value", "n + x"}})});
    VisualBlock setter = makeBlock("function_define", "f2", {{"name", "setter"}, {"params", "n"}},
                                   {makeBlock("variables_set", "s1", {{"variable", "n"}, {"value", "n + 1"}}),
                                    makeBlock("variables_set", "s2", {{"variable", "x"}, {"value", "7"}}),
                                    makeBlock("control_return", "r2")});
    VisualBlock fact = makeBlock("function_define", "f3", {{"name", "fact"}, {"params", "n"}},
                                 {makeBlock("control_if", "i1", {{"condition", "n <= 1"}},
                                            {makeBlock("control_return", "r3", {{"value", "1"}})}),
                                  makeBlock("control_return", "r4", {{"value", "n * fact(n - 1)"}})});
    VisualBlock forever = makeBlock("function_define", "f4", {{"name", "forever"}},
                                    {makeBlock("control_return", "r5", {{"value", "forever()"}})});
    VisualBlock start = makeBlock("event_when_started", "e1", {},
                                  {makeBlock("variables_set", "v1", {{"variable", "result"}, {"value", "addOne(10)"}}),
                                   makeBlock("variables_set", "v2", {{"variable", "factorial"}, {"value", "fact(5)"}}),
                                   makeBlock("variables_set", "v3", {{"variable", "noValue"}, {"value", "setter(1)"}}),
                                   makeBlock("variables_set", "v4", {{"variable", "n"}, {"value", "999"}}),
                                   makeBlock("variables_set", "v5", {{"variable", "keptLocal"}, {"value", "n"}}),
                                   makeBlock("function_call", "c1", {{"name", "addOne"}, {"args", "1"}})});
    script.blocks = {addOne, setter, fact, forever, start};

    CompileResult compiled = compileBlocks(script);
    if (!compiled.ok) {
        for (const auto& e : compiled.errors) std::cerr << "  compile error: " << e << "\n";
    }
    REQUIRE(compiled.ok);

    TestRuntime runtime;
    rt::IrExecutor executor(compiled.program, runtime);
    executor.start();
    CHECK_NEAR(runtime.getVariable("result").asNumber(), 15.0, 1e-9);    // n = 10 local, x = 5 global
    CHECK_NEAR(runtime.getVariable("factorial").asNumber(), 120.0, 1e-9);
    CHECK_NEAR(runtime.getVariable("x").asNumber(), 7.0, 1e-9);          // setter changed the global x
    CHECK_NEAR(runtime.getVariable("noValue").asNumber(), 0.0, 1e-9);    // return without value yields 0
    // The local parameter n does not leak into the runtime variables; the explicit global n = 999 stays.
    CHECK_NEAR(runtime.getVariable("n").asNumber(), 999.0, 1e-9);

    // Recursion limit: call forever() through a handler and check the error, not a crash.
    VisualScript script2 = makeScript(VisualScriptKind::EventSheet);
    EventGroup group;
    EventRow row;
    row.conditions = {makeCond("start")};
    row.actions = {makeAct("set", "boom", "", "forever()")};
    group.rows.push_back(row);
    script2.eventSheet.groups.push_back(group);
    CompileResult compiled2 = compileEventSheet(script2);
    REQUIRE(compiled2.ok);
    for (const auto& function : compiled.program.functions) {
        if (function.name == "forever") {
            // Add the recursive function compiled from the block script above.
            compiled2.program.functions.push_back(function);
        }
    }
    REQUIRE(!compiled2.program.functions.empty());
    TestRuntime runtime2;
    rt::IrExecutor recursion(compiled2.program, runtime2);
    recursion.start();
    auto errors = recursion.takeErrors();
    CHECK(containsText(errors, "depth"));
    CHECK_NEAR(runtime2.getVariable("boom").asNumber(), 0.0, 1e-9);
}

FBR_TEST(executor_message_loop_and_invalid_timers) {
    VisualScript script = makeScript(VisualScriptKind::EventSheet);
    EventGroup group;
    group.name = "Loops";
    EventRow loop;
    loop.conditions = {makeCond("message", "loop")};
    loop.actions = {makeAct("emit", "loop", "", "\"again\"")};
    group.rows.push_back(loop);

        EventRow guard;
    guard.conditions = {makeCond("start")};
    guard.actions = {makeAct("set", "guarded", "", "1")};
    guard.enabled = false;
    group.rows.push_back(guard);
    script.eventSheet.groups.push_back(group);
    CompileResult compiled = compileEventSheet(script);
    REQUIRE(compiled.ok);

    // The compiler rejects non-numeric timer intervals. A hand-built program with a
    // malformed interval must still be reported once at runtime instead of every frame.
    IrHandler badTimer;
    badTimer.trigger = IrTrigger::OnTimer;
    badTimer.subject = "notanumber";
    badTimer.source = "hand-built timer";
    IrStmt timerSet = IrStmt::make(IrStmt::Kind::SetVar);
    timerSet.target = "timerRan";
    timerSet.expr = IrExpr::numberLiteral(1.0);
    badTimer.body.push_back(timerSet);
    compiled.program.handlers.push_back(badTimer);

    TestRuntime runtime;
    rt::IrExecutor executor(compiled.program, runtime);
    executor.start();
    runtime.tick(executor);
    runtime.tick(executor);
    auto timerErrors = executor.takeErrors();
    CHECK(containsText(timerErrors, "invalid timer interval"));
    CHECK_EQ(timerErrors.size(), static_cast<std::size_t>(1)); // reported once, not every frame
    CHECK_NEAR(runtime.getVariable("timerRan").asNumber(), 0.0, 1e-9);

    executor.postMessage("loop");
    executor.pumpMessages();
    auto loopErrors = executor.takeErrors();
    CHECK(containsText(loopErrors, "message dispatch limit"));
    CHECK(runtime.emittedMessages.size() <= 1001);
    CHECK(containsText(runtime.emittedMessages, "loop|again"));
    CHECK_NEAR(runtime.getVariable("guarded").asNumber(), 0.0, 1e-9);
}

FBR_TEST(executor_hand_checked_program_semantics) {
    // Hand-built IR: verifies the executor independent of any compiler.
    ScriptProgram program;
    program.selfName = "Hero";
    program.variables.push_back(makeIrVar("counter", IrExpr::numberLiteral(0.0)));
    program.variables.push_back(makeIrVar("text", IrExpr::stringLiteral("start")));

    IrHandler start;
    start.trigger = IrTrigger::OnStart;
    start.source = "manual";
    IrStmt setSelf = IrStmt::make(IrStmt::Kind::SetProperty);
    setSelf.target = ""; // self
    setSelf.property = "label";
    setSelf.expr = IrExpr::self();
    start.body.push_back(setSelf);
    IrStmt readProp = IrStmt::make(IrStmt::Kind::SetVar);
    readProp.target = "counter";
    readProp.expr = IrExpr::property("", "x");
    start.body.push_back(readProp);
    program.handlers.push_back(start);

    TestRuntime runtime;
    runtime.addObject("Hero", 42, 0);
    runtime.variables["text"] = rt::Value::fromString("kept");
    rt::IrExecutor executor(program, runtime);
    executor.start();
    CHECK_EQ(runtime.getProperty("Hero", "label").asString(), std::string("Hero"));
    CHECK_NEAR(runtime.number("counter"), 42.0, 1e-9);
    // Variables with existing values are not re-initialized.
    CHECK_EQ(runtime.getVariable("text").asString(), std::string("kept"));
    CHECK(!executor.hasErrors());

    // Posting an external message before pumping queues it.
    IrHandler onMessage;
    onMessage.trigger = IrTrigger::OnMessage;
    onMessage.subject = "hello";
    IrStmt log = IrStmt::make(IrStmt::Kind::Log);
    log.expr = IrExpr::stringLiteral("got hello");
    onMessage.body.push_back(log);
    program.handlers.push_back(onMessage);
    rt::IrExecutor executor2(program, runtime);
    executor2.postMessage("hello");
    CHECK(runtime.logs.empty());
    executor2.pumpMessages();
    CHECK_EQ(runtime.logs.size(), static_cast<std::size_t>(1));
    CHECK_EQ(runtime.logs[0], std::string("got hello"));
}

// ---- Block compiler ----------------------------------------------------------

FBR_TEST(blocks_compile_and_run) {
    VisualScript script = makeScript(VisualScriptKind::Blocks, "Blocks Demo");
    script.variables = {VariableDef{"i", "0"}, VariableDef{"total", "0"}, VariableDef{"doubled", "0"}};

    VisualBlock onStart = makeBlock(
        "event_when_started", "start", {},
        {
            makeBlock("control_repeat", "loop", {{"times", "5"}},
                      {
                          makeBlock("variables_set", "inc", {{"variable", "i"}, {"value", "i + 1"}}),
                          makeBlock("control_if", "skipTwo", {{"condition", "i == 2"}},
                                    {makeBlock("control_continue", "cont")}),
                          makeBlock("control_if", "stopFour", {{"condition", "i == 4"}},
                                    {makeBlock("control_break", "brk")}),
                          makeBlock("variables_change", "addI", {{"variable", "total"}, {"value", "i"}}),
                      }),
            makeBlock("variables_set", "callDouble", {{"variable", "doubled"}, {"value", "double(21)"}}),
            makeBlock("function_call", "callLog", {{"name", "double"}, {"args", "5"}}),
            makeBlock("debug_log", "rawLog", {{"value", "Plain text!"}}),
            makeBlock("debug_log", "exprLog", {{"value", "total * 2"}}),
        });

    VisualBlock doubleFn = makeBlock("function_define", "doubleFn", {{"name", "double"}, {"params", "n"}},
                                     {makeBlock("control_return", "ret", {{"value", "n * 2"}})});

    VisualBlock onKey = makeBlock("event_when_key", "onKey", {{"key", "Space"}},
                                  {makeBlock("object_move_by", "move", {{"object", "Player"}, {"dx", "5"}, {"dy", "-2"}})});

    VisualBlock everySecond = makeBlock("event_every_seconds", "tick", {{"seconds", "0.25"}},
                                        {makeBlock("object_set_property", "speed",
                                                   {{"object", ""}, {"property", "speed"}, {"value", "42"}})});

    VisualBlock onMessage = makeBlock("event_when_message", "onPing", {{"message", "ping"}},
                                      {makeBlock("event_emit", "reply", {{"message", "pong"}, {"payload", "\"ok\""}})});

    script.blocks = {onStart, doubleFn, onKey, everySecond, onMessage};
    CompileResult compiled = compileBlocks(script, "Player");
    if (!compiled.ok) {
        for (const auto& e : compiled.errors) std::cerr << "  compile error: " << e << "\n";
    }
    REQUIRE(compiled.ok);
    CHECK_EQ(compiled.program.selfName, std::string("Player"));
    REQUIRE(compiled.program.functions.size() == 1);
    CHECK_EQ(compiled.program.functions[0].name, std::string("double"));
    REQUIRE(compiled.program.functions[0].params.size() == 1);
    CHECK_EQ(compiled.program.functions[0].params[0], std::string("n"));

    TestRuntime runtime;
    runtime.addObject("Player", 100, 100);
    rt::IrExecutor executor(compiled.program, runtime);
    executor.start();
    if (executor.hasErrors()) {
        for (const auto& e : executor.takeErrors()) std::cerr << "  runtime error: " << e << "\n";
    }
    CHECK(!executor.hasErrors());
    CHECK_NEAR(runtime.getVariable("i").asNumber(), 4.0, 1e-9);
    CHECK_NEAR(runtime.getVariable("total").asNumber(), 4.0, 1e-9); // 1 + 3 (iterations 2 and 4 skipped/stopped)
    CHECK_NEAR(runtime.getVariable("doubled").asNumber(), 42.0, 1e-9);
    REQUIRE(runtime.logs.size() == 2);
    CHECK_EQ(runtime.logs[0], std::string("Plain text!"));
    CHECK_EQ(runtime.logs[1], std::string("8"));

    runtime.keysJustPressedNow.insert("Space");
    runtime.tick(executor);
    CHECK_NEAR(runtime.number("Player", "x"), 105.0, 1e-9);
    CHECK_NEAR(runtime.number("Player", "y"), 98.0, 1e-9);

    runtime.tick(executor, 0.2);
    CHECK_NEAR(runtime.number("Player", "speed"), 0.0, 1e-9);
    runtime.tick(executor, 0.1);
    CHECK_NEAR(runtime.number("Player", "speed"), 42.0, 1e-9);

    executor.postMessage("ping");
    executor.pumpMessages();
    CHECK(containsText(runtime.emittedMessages, "pong|ok"));
}

FBR_TEST(blocks_report_errors) {
    VisualScript script = makeScript(VisualScriptKind::Blocks, "Broken");
    script.blocks = {
        makeBlock("variables_set", "loose", {{"variable", "x"}, {"value", "1"}}),
        makeBlock("event_when_started", "e1", {},
                  {
                      makeBlock("variables_set", "noVar", {{"value", "1"}}),
                      makeBlock("control_if", "ifNoCond", {}, {}),
                      makeBlock("variables_set", "badExpr", {{"variable", "y"}, {"value", "1 +"}}),
                      makeBlock("variables_change", "badName", {{"variable", "not valid"}, {"value", "1"}}),
                      makeBlock("unknown_block", "mystery"),
                      makeBlock("function_call", "badCall", {{"name", "noSuch"}, {"args", "1, , 3"}}),
                  }),
        makeBlock("event_when_key", "e2", {}),
        makeBlock("event_every_seconds", "e3", {{"seconds", "zero"}}),
        makeBlock("function_define", "f1", {{"name", "9bad"}}),
        makeBlock("function_define", "f2", {{"name", "ok"}, {"params", "a, 2bad"}}),
    };
    CompileResult result = compileBlocks(script);
    CHECK(!result.ok);
    CHECK(containsText(result.errors, "must be inside an event or function"));
    CHECK(containsText(result.errors, "missing input 'variable'"));
    CHECK(containsText(result.errors, "missing input 'condition'"));
    CHECK(containsText(result.errors, "expression"));
    CHECK(containsText(result.errors, "not a valid identifier"));
    CHECK(containsText(result.errors, "unknown block type 'unknown_block'"));
    CHECK(containsText(result.errors, "missing input 'key'"));
    CHECK(containsText(result.errors, "positive number literal"));
    CHECK(containsText(result.errors, "argument 2 is empty"));
    for (const auto& error : result.errors) {
        CHECK(error.find("block '") != std::string::npos);
    }
}

// ---- Node registry, validation, compilation ---------------------------------

FBR_TEST(node_registry_describes_types_and_pins) {
    const auto& registry = nodeTypeRegistry();
    CHECK(registry.size() > 20);
    std::set<std::string> seen;
    for (const auto& desc : registry) {
        CHECK(!desc.type.empty());
        CHECK(!desc.category.empty());
        CHECK(!desc.label.empty());
        CHECK(seen.insert(desc.type).second);
        std::set<std::string> pins;
        for (const auto& pin : desc.pins) {
            CHECK(!pin.name.empty());
            CHECK(pins.insert((pin.isOutput ? "out:" : "in:") + pin.name).second); // unique per direction
        }
    }
    const NodeTypeDesc* start = findNodeType("event_start");
    REQUIRE(start != nullptr);
    CHECK_EQ(start->category, std::string("Events"));
    bool hasExecOut = false;
    for (const auto& pin : start->pins) {
        if (pin.name == "exec" && pin.isOutput && pin.kind == NodePinDesc::Kind::Exec) hasExecOut = true;
    }
    CHECK(hasExecOut);
    const NodeTypeDesc* branch = findNodeType("branch");
    REQUIRE(branch != nullptr);
    CHECK_EQ(branch->pins.size(), static_cast<std::size_t>(4));
    CHECK(findNodeType("does_not_exist") == nullptr);
}

FBR_TEST(node_graph_validation_reports_problems) {
    {
        GraphBuilder g;
        g.node("x", "bogus_type");
        auto issues = validateNodeGraph(g.script);
        CHECK(!issues.empty());
        CHECK(issues[0].message.find("unknown node type") != std::string::npos);
    }
    {
        GraphBuilder g;
        g.node("start", "event_start");
        g.link("start", "exec", "missingNode", "exec");
        auto issues = validateNodeGraph(g.script);
        CHECK(!issues.empty());
        CHECK(containsText({issues[0].message}, "missing node"));
        CHECK_EQ(issues[0].linkId, std::string("link_1"));
    }
    {
        GraphBuilder g;
        g.node("start", "event_start");
        g.node("branch1", "branch", {{"condition", "true"}});
        g.link("start", "nope", "branch1", "exec"); // missing output pin
        auto issues = validateNodeGraph(g.script);
        CHECK(!issues.empty());
        CHECK(issues[0].message.find("does not exist") != std::string::npos);

        GraphBuilder wrongSide;
        wrongSide.node("start", "event_start");
        wrongSide.node("branch1", "branch", {{"condition", "true"}});
        wrongSide.link("start", "exec", "branch1", "then"); // "then" is an output, not an input
        auto sideIssues = validateNodeGraph(wrongSide.script);
        CHECK(!sideIssues.empty());
        CHECK(sideIssues[0].message.find("cannot be a link target") != std::string::npos);
    }
    {
        GraphBuilder g;
        g.node("start", "event_start");
        g.node("branch1", "branch", {{"condition", "true"}});
        g.node("setA", "set_variable", {{"variable", "a"}, {"value", "1"}});
        g.node("setB", "set_variable", {{"variable", "b"}, {"value", "1"}});
        g.link("start", "exec", "branch1", "exec");
        g.link("branch1", "then", "setA", "exec");
        g.link("branch1", "else", "setB", "exec");
        g.link("start", "exec", "setB", "value"); // exec pin into data input
        auto issues = validateNodeGraph(g.script);
        bool mismatch = false;
        for (const auto& issue : issues) {
            if (issue.message.find("cannot connect exec pin") != std::string::npos) mismatch = true;
        }
        CHECK(mismatch);
    }
    {
        GraphBuilder g;
        g.node("start", "event_start");
        g.node("branch1", "branch", {{"condition", "true"}});
        g.node("setA", "set_variable", {{"variable", "a"}, {"value", "1"}});
        g.link("start", "exec", "branch1", "exec");
        g.link("branch1", "then", "setA", "exec");
        g.link("branch1", "else", "setA", "exec"); // same exec input twice
        auto issues = validateNodeGraph(g.script);
        CHECK(!issues.empty());
        CHECK(containsText({issues[0].message}, "already has a connection"));
        CHECK_EQ(issues[0].linkId, std::string("link_3"));
    }
    {
        GraphBuilder g;
        g.node("a", "set_variable", {{"variable", "a"}, {"value", "1"}});
        g.node("b", "next_scene");
        g.link("a", "exec", "b", "exec");
        g.link("b", "exec", "a", "exec");
        auto issues = validateNodeGraph(g.script);
        bool cycle = false;
        for (const auto& issue : issues) {
            if (issue.message.find("execution flow contains a cycle") != std::string::npos) cycle = true;
        }
        CHECK(cycle);
    }
    {
        GraphBuilder g;
        g.node("start", "event_start");
        g.node("setA", "set_variable", {{"variable", "a"}}); // value is required
        g.node("setB", "set_variable", {{"value", "1"}});    // variable setting is required
        auto issues = validateNodeGraph(g.script);
        bool requiredInput = false;
        bool requiredSetting = false;
        for (const auto& issue : issues) {
            if (issue.message.find("required input 'value'") != std::string::npos && issue.nodeId == "setA") requiredInput = true;
            if (issue.message.find("needs setting 'variable'") != std::string::npos && issue.nodeId == "setB") requiredSetting = true;
        }
        CHECK(requiredInput);
        CHECK(requiredSetting);
    }
    {
        GraphBuilder g;
        g.node("start", "event_start");
        g.node("adder", "add");
        g.link("start", "exec", "adder", "exec"); // exec into a data node: input pin does not exist
        g.link("adder", "result", "adder", "a");  // data cycle
        auto issues = validateNodeGraph(g.script);
        bool dataCycle = false;
        for (const auto& issue : issues) {
            if (issue.message.find("data flow contains a cycle") != std::string::npos) dataCycle = true;
        }
        CHECK(dataCycle);
    }
    {
        GraphBuilder g;
        g.node("start", "event_start");
        g.node("setA", "set_variable", {{"variable", "a"}, {"value", "1"}});
        g.link("start", "exec", "setA", "exec");
        CHECK(validateNodeGraph(g.script).empty());
    }
}

FBR_TEST(node_compiler_executes_branch_loop_and_functions) {
    GraphBuilder g;
    g.node("start", "event_start");
    g.node("setScore", "set_variable", {{"variable", "score"}});
    g.node("val5", "value", {{"value", "5"}});
    g.node("branch1", "branch");
    g.node("cmp1", "compare", {{"op", ">="}});
    g.node("varScore1", "variable", {{"name", "score"}});
    g.node("val10a", "value", {{"value", "10"}});
    g.node("logHigh", "log");
    g.node("logLow", "log");
    g.node("textHigh", "text", {{"text", "high"}});
    g.node("textLow", "text", {{"text", "low"}});

    g.link("start", "exec", "setScore", "exec");
    g.link("val5", "value", "setScore", "value");
    g.link("setScore", "exec", "branch1", "exec");
    g.link("cmp1", "result", "branch1", "condition");
    g.link("varScore1", "value", "cmp1", "a");
    g.link("val10a", "value", "cmp1", "b");
    g.link("branch1", "then", "logHigh", "exec");
    g.link("branch1", "else", "logLow", "exec");
    g.link("textHigh", "value", "logHigh", "value");
    g.link("textLow", "value", "logLow", "value");

    g.node("onKey", "event_key", {{"key", "Space"}});
    g.node("addScore", "add_variable", {{"variable", "score"}});
    g.node("val10b", "value", {{"value", "10"}});
    g.node("branch2", "branch");
    g.node("cmp2", "compare", {{"op", ">="}});
    g.node("varScore2", "variable", {{"name", "score"}});
    g.node("val10c", "value", {{"value", "10"}});
    g.node("logReached", "log");
    g.node("textReached", "text", {{"text", "reached"}});
    g.link("onKey", "exec", "addScore", "exec");
    g.link("val10b", "value", "addScore", "value");
    g.link("addScore", "exec", "branch2", "exec");
    g.link("cmp2", "result", "branch2", "condition");
    g.link("varScore2", "value", "cmp2", "a");
    g.link("val10c", "value", "cmp2", "b");
    g.link("branch2", "then", "logReached", "exec");
    g.link("textReached", "value", "logReached", "value");

    // Loop + function: sumTo(n) sets acc = 0 and adds 1 "n" times.
    g.node("fnSum", "function_entry", {{"name", "sumTo"}, {"params", "n"}});
    g.node("setAcc", "set_variable", {{"variable", "acc"}});
    g.node("val0", "value", {{"value", "0"}});
    g.node("loop", "for_count");
    g.node("varN", "variable", {{"name", "n"}});
    g.node("addAcc", "add_variable", {{"variable", "acc"}});
    g.node("val1", "value", {{"value", "1"}});
    g.node("fnReturn", "return");
    g.node("varAcc", "variable", {{"name", "acc"}});
    g.link("fnSum", "exec", "setAcc", "exec");
    g.link("val0", "value", "setAcc", "value");
    g.link("setAcc", "exec", "loop", "exec");
    g.link("varN", "value", "loop", "count");
    g.link("loop", "body", "addAcc", "exec");
    g.link("val1", "value", "addAcc", "value");
    g.link("loop", "done", "fnReturn", "exec");
    g.link("varAcc", "value", "fnReturn", "value");

    g.node("callSum", "call_function", {{"function", "sumTo"}});
    g.node("val3", "value", {{"value", "3"}});
    g.node("logAfter", "log");
    g.node("textAfter", "text", {{"text", "after"}});
    // Hook the call into a second start event by using its own event node.
    g.node("start2", "event_start");
    g.link("start2", "exec", "callSum", "exec");
    g.link("val3", "value", "callSum", "arg1");
    g.link("callSum", "exec", "logAfter", "exec");
    g.link("textAfter", "value", "logAfter", "value");

    auto issues = validateNodeGraph(g.script);
    if (!issues.empty()) {
        for (const auto& issue : issues) std::cerr << "  issue: " << issue.message << " (" << issue.nodeId << ")\n";
    }
    REQUIRE(issues.empty());

    CompileResult compiled = compileNodes(g.script);
    if (!compiled.ok) {
        for (const auto& e : compiled.errors) std::cerr << "  compile error: " << e << "\n";
    }
    REQUIRE(compiled.ok);
    REQUIRE(compiled.program.functions.size() == 1);
    CHECK_EQ(compiled.program.functions[0].name, std::string("sumTo"));
    REQUIRE(compiled.program.handlers.size() == 3);

    TestRuntime runtime;
    rt::IrExecutor executor(compiled.program, runtime);
    executor.start();
    if (executor.hasErrors()) {
        for (const auto& e : executor.takeErrors()) std::cerr << "  runtime error: " << e << "\n";
    }
    CHECK(!executor.hasErrors());
    CHECK_NEAR(runtime.getVariable("score").asNumber(), 5.0, 1e-9);
    CHECK_NEAR(runtime.getVariable("acc").asNumber(), 3.0, 1e-9);
    REQUIRE(runtime.logs.size() == 2);
    CHECK(containsText(runtime.logs, "low"));
    CHECK(containsText(runtime.logs, "after"));

    runtime.keysJustPressedNow.insert("Space");
    runtime.tick(executor);
    CHECK_NEAR(runtime.getVariable("score").asNumber(), 15.0, 1e-9);
    CHECK(containsText(runtime.logs, "reached"));
    CHECK_EQ(runtime.logs.size(), static_cast<std::size_t>(3));
}

FBR_TEST(node_compile_errors_are_reported) {
    {
        GraphBuilder g;
        g.node("bad", "unknown_node");
        CompileResult result = compileNodes(g.script);
        CHECK(!result.ok);
        CHECK(containsText(result.errors, "unknown node type"));
    }
    {
        GraphBuilder g;
        g.node("start", "event_start");
        g.node("setA", "set_variable", {{"variable", "a"}, {"value", "1 +"}});
        g.link("start", "exec", "setA", "exec");
        CompileResult result = compileNodes(g.script);
        CHECK(!result.ok);
        CHECK(containsText(result.errors, "setA"));
    }
    {
        // Dynamic subject values are rejected because trigger subjects must be constant.
        GraphBuilder g;
        g.node("start", "event_key");
        g.node("varKey", "variable", {{"name", "nextKey"}});
        g.link("varKey", "value", "start", "key");
        CompileResult result = compileNodes(g.script);
        CHECK(!result.ok);
        CHECK(containsText(result.errors, "constant"));
    }
    {
        GraphBuilder g;
        g.node("fn", "function_entry", {{"name", "bad name"}});
        CompileResult result = compileNodes(g.script);
        CHECK(!result.ok);
        CHECK(containsText(result.errors, "not a valid identifier"));
    }
}

// ---- Conversions -------------------------------------------------------------

FBR_TEST(conversion_event_sheet_to_blocks_and_back_runs_identically) {
    VisualScript original = makeScript(VisualScriptKind::EventSheet, "Convertible");
    original.targetObjectId = "obj_player";
    original.sceneId = "scene_1";
    original.variables = {VariableDef{"score", "0"}, VariableDef{"ticks", "0"}};
    EventGroup group;
    group.name = "Main";

    EventRow start;
    start.conditions = {makeCond("start")};
    start.actions = {makeAct("set", "score", "", "10"), makeAct("setProperty", "Player", "x", "self.x + 5"),
                     makeAct("log", "", "", "\"started\""), makeAct("emit", "boot", "", "\"go\"")};
    group.rows.push_back(start);

    EventRow key;
    key.conditions = {makeCond("keyPressed", "ArrowRight"), makeCond("variableCompare", "score", ">=", "5")};
    key.actions = {makeAct("add", "score", "", "1")};
    EventRow sub;
    sub.conditions = {makeCond("variableCompare", "score", ">=", "12")};
    sub.actions = {makeAct("setProperty", "Player", "rotation", "90"), makeAct("log", "", "", "\"max\"")};
    key.subEvents.push_back(sub);
    group.rows.push_back(key);

    EventRow collision;
    collision.conditions = {makeCond("collision", "Player", "", "Enemy")};
    collision.actions = {makeAct("destroy", "Enemy"), makeAct("add", "score", "", "1")};
    group.rows.push_back(collision);

    EventRow timer;
    timer.conditions = {makeCond("timer", "0.5")};
    timer.actions = {makeAct("add", "ticks", "", "1")};
    group.rows.push_back(timer);

    EventRow click;
    click.conditions = {makeCond("objectClicked", "Button")};
    click.actions = {makeAct("log", "", "", "\"clicked\"")};
    group.rows.push_back(click);

    EventRow disabled;
    disabled.enabled = false;
    disabled.conditions = {makeCond("start")};
    disabled.actions = {makeAct("set", "score", "", "999")};
    group.rows.push_back(disabled);

    original.eventSheet.groups.push_back(group);
    original.eventSheet.groups.push_back(EventGroup{"Disabled", false, {start}});

    CompileResult originalCompiled = compileEventSheet(original, "Player");
    REQUIRE(originalCompiled.ok);

    ConversionResult toBlocks = convertVisualScript(original, VisualScriptKind::Blocks);
    if (!toBlocks.ok) {
        for (const auto& note : toBlocks.notes) std::cerr << "  note: " << note << "\n";
    }
    REQUIRE(toBlocks.ok);
    CHECK(toBlocks.script.kind == VisualScriptKind::Blocks);
    CHECK_EQ(toBlocks.script.name, std::string("Convertible"));
    CHECK_EQ(toBlocks.script.targetObjectId, std::string("obj_player"));
    CHECK_EQ(toBlocks.script.sceneId, std::string("scene_1"));
    CHECK_EQ(toBlocks.script.variables.size(), static_cast<std::size_t>(2));
    CHECK(!toBlocks.script.blocks.empty());
    CHECK(containsText(toBlocks.notes, "skipped"));
    CHECK_EQ(toBlocks.script.blocks[0].type, std::string("event_when_started"));
    // The guarded key row becomes an event block wrapped in control_if.
    bool foundKeyBlock = false;
    for (const auto& block : toBlocks.script.blocks) {
        if (block.type == "event_when_key") {
            foundKeyBlock = true;
            CHECK_EQ(block.inputs.at("key"), std::string("ArrowRight"));
            REQUIRE(block.body.size() == 1);
            CHECK_EQ(block.body[0].type, std::string("control_if"));
            CHECK(block.body[0].inputs.at("condition").find("score") != std::string::npos);
        }
    }
    CHECK(foundKeyBlock);

    CompileResult blocksCompiled = compileBlocks(toBlocks.script, "Player");
    if (!blocksCompiled.ok) {
        for (const auto& e : blocksCompiled.errors) std::cerr << "  compile error: " << e << "\n";
    }
    REQUIRE(blocksCompiled.ok);

    ConversionResult backToSheet = convertVisualScript(toBlocks.script, VisualScriptKind::EventSheet);
    if (!backToSheet.ok) {
        for (const auto& note : backToSheet.notes) std::cerr << "  note: " << note << "\n";
    }
    REQUIRE(backToSheet.ok);
    CHECK(backToSheet.script.kind == VisualScriptKind::EventSheet);
    CHECK_EQ(backToSheet.script.name, std::string("Convertible"));
    CHECK_EQ(backToSheet.script.targetObjectId, std::string("obj_player"));
    CHECK_EQ(backToSheet.script.sceneId, std::string("scene_1"));
    CHECK_EQ(backToSheet.script.variables.size(), static_cast<std::size_t>(2));
    REQUIRE(backToSheet.script.eventSheet.groups.size() == 1);
    CHECK_EQ(backToSheet.script.eventSheet.groups[0].rows.size(), static_cast<std::size_t>(5));

    CompileResult roundtripCompiled = compileEventSheet(backToSheet.script, "Player");
    if (!roundtripCompiled.ok) {
        for (const auto& e : roundtripCompiled.errors) std::cerr << "  compile error: " << e << "\n";
    }
    REQUIRE(roundtripCompiled.ok);

    // Run the same scenario against three programs and compare their effects.
    auto runScenario = [](const ScriptProgram& program) {
        TestRuntime runtime;
        runtime.addObject("Player", 100, 100);
        runtime.addObject("Enemy", 200, 100);
        runtime.addObject("Button", 50, 60, 40, 20);
        rt::IrExecutor executor(program, runtime);
        executor.start();
        runtime.tick(executor);                                    // OnStart
        runtime.keysJustPressedNow.insert("ArrowRight");
        runtime.tick(executor);                                    // score 10 -> 11, guard 11 >= 12 false
        runtime.keysJustPressedNow.insert("ArrowRight");
        runtime.tick(executor);                                    // score 11 -> 12, guard 12 >= 12 true on next press
        runtime.collisions.insert("Player|Enemy");
        runtime.tick(executor);                                    // sub-event of key no longer runs; collision adds score
        runtime.tick(executor, 0.5);                               // timer
        runtime.mouseJust = true;
        runtime.mouseX = 50;
        runtime.mouseY = 60;
        runtime.tick(executor);                                    // click
        runtime.keysJustPressedNow.insert("ArrowRight");
        runtime.tick(executor);                                    // score >= 12: sub-event rotates and logs "max"
        return runtime;
    };

    TestRuntime base = runScenario(originalCompiled.program);
    TestRuntime viaBlocks = runScenario(blocksCompiled.program);
    TestRuntime roundtrip = runScenario(roundtripCompiled.program);
    for (const TestRuntime* other : {&viaBlocks, &roundtrip}) {
        CHECK_NEAR(other->getVariable("score").asNumber(), base.getVariable("score").asNumber(), 1e-9);
        CHECK_NEAR(other->getVariable("ticks").asNumber(), base.getVariable("ticks").asNumber(), 1e-9);
        CHECK_NEAR(other->number("Player", "x"), base.number("Player", "x"), 1e-9);
        CHECK_NEAR(other->number("Player", "rotation"), base.number("Player", "rotation"), 1e-9);
        CHECK(std::abs(other->number("Player", "rotation") - 90.0) < 1e-9); // the sub-event ran
        CHECK(other->destroyed == base.destroyed);
        CHECK(other->logs == base.logs);
        CHECK(other->emittedMessages == base.emittedMessages);
    }
    CHECK(containsText(base.logs, "max"));
    CHECK_NEAR(base.number("score"), 14.0, 1e-9); // 10 + 1 + 1 (first two presses) + 1 (collision) + 1 (last press)
    CHECK_NEAR(base.number("ticks"), 1.0, 1e-9);
}

FBR_TEST(conversion_blocks_to_event_sheet_simple_and_refusals) {
    // Simple, representable blocks convert and run.
    VisualScript blocks = makeScript(VisualScriptKind::Blocks, "Simple Blocks");
    blocks.variables = {VariableDef{"total", "0"}};
    blocks.blocks = {
        makeBlock("event_when_started", "start", {},
                  {
                      makeBlock("variables_set", "a", {{"variable", "total"}, {"value", "3"}}),
                      makeBlock("variables_change", "b", {{"variable", "total"}, {"value", "4"}}),
                      makeBlock("object_move_by", "move", {{"object", "Player"}, {"dx", "5"}, {"dy", "-2"}}),
                      makeBlock("debug_log", "raw", {{"value", "hello there"}}),
                      makeBlock("control_if", "cond", {{"condition", "total >= 7"}},
                                {makeBlock("variables_change", "c", {{"variable", "total"}, {"value", "100"}}),
                                 makeBlock("control_if", "nested", {{"condition", "total > 100"}},
                                           {makeBlock("variables_set", "d", {{"variable", "deep"}, {"value", "1"}})})}),
                  }),
        makeBlock("event_every_seconds", "timer", {{"seconds", "0.5"}},
                  {makeBlock("event_emit", "emit1", {{"message", "tick"}, {"payload", "\"p\""}})}),
    };
    CompileResult blocksCompiled = compileBlocks(blocks, "Player");
    REQUIRE(blocksCompiled.ok);

    ConversionResult converted = convertVisualScript(blocks, VisualScriptKind::EventSheet);
    if (!converted.ok) {
        for (const auto& note : converted.notes) std::cerr << "  note: " << note << "\n";
    }
    REQUIRE(converted.ok);
    CHECK(converted.script.kind == VisualScriptKind::EventSheet);
    CHECK_EQ(converted.script.name, std::string("Simple Blocks"));
    REQUIRE(converted.script.eventSheet.groups.size() == 1);
    CHECK_EQ(converted.script.eventSheet.groups[0].rows.size(), static_cast<std::size_t>(2));
    const EventRow& row = converted.script.eventSheet.groups[0].rows[0];
    CHECK_EQ(row.conditions[0].type, std::string("start"));
    CHECK_EQ(row.actions.size(), static_cast<std::size_t>(5)); // set, add, move x, move y, log
    REQUIRE(row.subEvents.size() == 1);
    CHECK_EQ(row.subEvents[0].conditions[0].type, std::string("expression"));
    REQUIRE(row.subEvents[0].subEvents.size() == 1);

    CompileResult convertedCompiled = compileEventSheet(converted.script, "Player");
    if (!convertedCompiled.ok) {
        for (const auto& e : convertedCompiled.errors) std::cerr << "  compile error: " << e << "\n";
    }
    REQUIRE(convertedCompiled.ok);

    auto run = [](const ScriptProgram& program) {
        TestRuntime runtime;
        runtime.addObject("Player", 10, 20);
        rt::IrExecutor executor(program, runtime);
        executor.start();
        runtime.tick(executor, 0.6);
        return runtime;
    };
    TestRuntime a = run(blocksCompiled.program);
    TestRuntime b = run(convertedCompiled.program);
    CHECK_NEAR(a.getVariable("total").asNumber(), 107.0, 1e-9);
    CHECK_NEAR(b.getVariable("total").asNumber(), a.getVariable("total").asNumber(), 1e-9);
    CHECK_NEAR(b.number("Player", "x"), 15.0, 1e-9);
    CHECK_NEAR(b.number("Player", "y"), 18.0, 1e-9);
    // total = 3 + 4 + 100 = 107, so the nested condition total > 100 is true in both programs.
    CHECK_NEAR(a.getVariable("deep").asNumber(), 1.0, 1e-9);
    CHECK_NEAR(b.getVariable("deep").asNumber(), 1.0, 1e-9);

    // Refusals: loops, if/else, statements after a conditional, functions, events in chain.
    VisualScript looping = makeScript(VisualScriptKind::Blocks);
    looping.blocks = {makeBlock("event_when_started", "s", {},
                                {makeBlock("control_repeat", "loop", {{"times", "3"}},
                                            {makeBlock("variables_change", "i", {{"variable", "i"}, {"value", "1"}})} )})};
    ConversionResult loopResult = convertVisualScript(looping, VisualScriptKind::EventSheet);
    CHECK(!loopResult.ok);
    CHECK(containsText(loopResult.notes, "loop"));

    VisualScript ifElse = makeScript(VisualScriptKind::Blocks);
    ifElse.blocks = {makeBlock("event_when_started", "s", {},
                               {makeBlock("control_if", "c", {{"condition", "true"}}, {}, {makeBlock("scene_next", "n")})})};
    ConversionResult ifElseResult = convertVisualScript(ifElse, VisualScriptKind::EventSheet);
    CHECK(!ifElseResult.ok);
    CHECK(containsText(ifElseResult.notes, "else"));

    VisualScript afterConditional = makeScript(VisualScriptKind::Blocks);
    afterConditional.blocks = {makeBlock(
        "event_when_started", "s", {},
        {makeBlock("control_if", "c", {{"condition", "true"}}, {makeBlock("scene_next", "n")}),
         makeBlock("variables_set", "v", {{"variable", "x"}, {"value", "1"}})})};
    ConversionResult afterResult = convertVisualScript(afterConditional, VisualScriptKind::EventSheet);
    CHECK(!afterResult.ok);
    CHECK(containsText(afterResult.notes, "after a conditional block"));

    VisualScript withFunction = makeScript(VisualScriptKind::Blocks);
    withFunction.blocks = {makeBlock("function_define", "f", {{"name", "foo"}},
                                     {makeBlock("control_return", "r", {{"value", "1"}})}),
                           makeBlock("event_when_started", "s", {},
                                     {makeBlock("function_call", "c", {{"name", "foo"}})})};
    ConversionResult functionResult = convertVisualScript(withFunction, VisualScriptKind::EventSheet);
    CHECK(!functionResult.ok);
    CHECK(containsText(functionResult.notes, "functions"));

    // EventSheet with keyReleased cannot become blocks.
    VisualScript released = makeScript(VisualScriptKind::EventSheet);
    EventRow releasedRow;
    releasedRow.conditions = {makeCond("keyReleased", "A")};
    released.eventSheet.groups.push_back(EventGroup{"Main", true, {releasedRow}});
    ConversionResult releasedResult = convertVisualScript(released, VisualScriptKind::Blocks);
    CHECK(!releasedResult.ok);
    CHECK(containsText(releasedResult.notes, "keyReleased"));

    // EventSheet actions without block equivalents are refused.
    VisualScript gotoFrameScript = makeScript(VisualScriptKind::EventSheet);
    EventRow frameRow;
    frameRow.conditions = {makeCond("start")};
    frameRow.actions = {makeAct("gotoFrame", "Player", "", "2", "play")};
    gotoFrameScript.eventSheet.groups.push_back(EventGroup{"Main", true, {frameRow}});
    ConversionResult frameResult = convertVisualScript(gotoFrameScript, VisualScriptKind::Blocks);
    CHECK(!frameResult.ok);
    CHECK(containsText(frameResult.notes, "gotoFrame"));
}

FBR_TEST(conversion_nodes_and_same_kind) {
    VisualScript sheet = makeScript(VisualScriptKind::EventSheet);
    sheet.variables = {VariableDef{"x", "1"}};

    ConversionResult same = convertVisualScript(sheet, VisualScriptKind::EventSheet);
    CHECK(same.ok);
    CHECK(same.script.kind == VisualScriptKind::EventSheet);
    CHECK_EQ(same.script.variables.size(), static_cast<std::size_t>(1));
    CHECK(!same.notes.empty());

    GraphBuilder g;
    g.node("start", "event_start");
    ConversionResult toNodes = convertVisualScript(sheet, VisualScriptKind::Nodes);
    CHECK(!toNodes.ok);
    CHECK(containsText(toNodes.notes, "not implemented"));

    ConversionResult fromNodes = convertVisualScript(g.script, VisualScriptKind::EventSheet);
    CHECK(!fromNodes.ok);
    CHECK(containsText(fromNodes.notes, "not implemented"));

    ConversionResult fromNodesToBlocks = convertVisualScript(g.script, VisualScriptKind::Blocks);
    CHECK(!fromNodesToBlocks.ok);
    CHECK(containsText(fromNodesToBlocks.notes, "not implemented"));

    // compileVisualScript dispatches by kind and forwards selfName.
    VisualScript blocks = makeScript(VisualScriptKind::Blocks);
    blocks.blocks = {makeBlock("event_when_started", "s", {},
                               {makeBlock("object_destroy", "d", {{"object", ""}})})};
    CompileResult compiledBlocks = compileVisualScript(blocks, "Player");
    REQUIRE(compiledBlocks.ok);
    CHECK_EQ(compiledBlocks.program.selfName, std::string("Player"));
    REQUIRE(compiledBlocks.program.handlers.size() == 1);
    REQUIRE(compiledBlocks.program.handlers[0].body.size() == 1);
    CHECK(compiledBlocks.program.handlers[0].body[0].kind == IrStmt::Kind::Destroy);
    CHECK(compiledBlocks.program.handlers[0].body[0].target.empty());

    CompileResult compiledNodes = compileVisualScript(g.script, "Hero");
    REQUIRE(compiledNodes.ok);
    CHECK_EQ(compiledNodes.program.selfName, std::string("Hero"));
}

FBR_TEST(ir_trigger_names) {
    CHECK_EQ(toString(IrTrigger::OnStart), std::string("On Start"));
    CHECK_EQ(toString(IrTrigger::OnUpdate), std::string("On Update"));
    CHECK_EQ(toString(IrTrigger::OnKeyPressed), std::string("On Key Pressed"));
    CHECK_EQ(toString(IrTrigger::OnKeyReleased), std::string("On Key Released"));
    CHECK_EQ(toString(IrTrigger::OnClick), std::string("On Click"));
    CHECK_EQ(toString(IrTrigger::OnCollision), std::string("On Collision"));
    CHECK_EQ(toString(IrTrigger::OnMessage), std::string("On Message"));
    CHECK_EQ(toString(IrTrigger::OnTimer), std::string("On Timer"));
}

FBR_TEST_MAIN("fbr_scripting tests")
