// Generates the example projects in examples/*.fbr.
//
// Build and run from the repository root:
//   g++ -std=c++23 -Iinclude src/core/*.cpp src/document/*.cpp examples/make_examples.cpp -o /tmp/make_examples
//   /tmp/make_examples
//
// The generated .fbr files are committed; this program only rebuilds them after
// document-model changes. tests/unit/test_export.cpp loads and compiles every example.

#include "flashreborn/core/Uuid.h"
#include "flashreborn/document/Document.h"
#include "flashreborn/document/ObjectFactory.h"
#include "flashreborn/document/ProjectIO.h"
#include "flashreborn/document/TimelineOps.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

using namespace fbr;
namespace fs = std::filesystem;

namespace {

FillStyle solid(const char* hex) {
    FillStyle f;
    f.type = FillType::Solid;
    f.color = Color::fromHex(hex);
    return f;
}

FillStyle gradient(const char* from, const char* to, double angle = 90.0) {
    FillStyle f;
    f.type = FillType::LinearGradient;
    f.color = Color::fromHex(from);
    f.color2 = Color::fromHex(to);
    f.angle = angle;
    return f;
}

FillStyle noFill() {
    FillStyle f;
    f.type = FillType::None;
    return f;
}

StrokeStyle outline(const char* hex, double width) {
    StrokeStyle s;
    s.enabled = true;
    s.color = Color::fromHex(hex);
    s.width = width;
    return s;
}

StrokeStyle noStroke() {
    StrokeStyle s;
    s.enabled = false;
    return s;
}

Object rect(double x, double y, double w, double h, const FillStyle& fill, const std::string& name,
            double radius = 0.0, const StrokeStyle& stroke = noStroke()) {
    return factory::createRect(Rect{x, y, w, h}, fill, stroke, radius, name);
}

Object ellipse(double cx, double cy, double rx, double ry, const FillStyle& fill, const std::string& name,
               const StrokeStyle& stroke = noStroke()) {
    return factory::createEllipse(Rect{cx - rx, cy - ry, rx * 2.0, ry * 2.0}, fill, stroke, name);
}

Object text(double cx, double cy, const std::string& content, const std::string& name, double fontSize,
            const char* hex, bool bold = false, double boxWidth = 520.0) {
    Object object = factory::createText({cx, cy}, content, name);
    object.text.fontSize = fontSize;
    object.text.bold = bold;
    object.text.align = TextAlign::Center;
    object.text.color = Color::fromHex(hex);
    object.text.boxWidth = boxWidth;
    object.text.boxHeight = fontSize * 1.8;
    object.width = boxWidth;
    object.height = object.text.boxHeight;
    return object;
}

FrameSpan span(int start, int length, std::vector<Object> objects = {}, const std::string& label = std::string()) {
    FrameSpan s;
    s.start = start;
    s.length = length;
    s.objects = std::move(objects);
    s.label = label;
    return s;
}

void tween(FrameSpan& s, EasingType easing = EasingType::EaseInOut) {
    s.tween.type = TweenType::Motion;
    s.tween.easing = easing;
}

Layer makeNamedLayer(const std::string& name, std::vector<FrameSpan> spans) {
    Layer layer = timeline::makeLayer(name);
    layer.spans = std::move(spans);
    return layer;
}

EventCondition cond(const std::string& type, const std::string& subject = std::string(),
                    const std::string& op = "==", const std::string& value = std::string()) {
    EventCondition c;
    c.type = type;
    c.subject = subject;
    c.op = op;
    c.value = value;
    return c;
}

EventAction act(const std::string& type, const std::string& target = std::string(),
                const std::string& property = std::string(), const std::string& value = std::string(),
                const std::string& value2 = std::string()) {
    EventAction a;
    a.type = type;
    a.target = target;
    a.property = property;
    a.value = value;
    a.value2 = value2;
    return a;
}

EventRow row(std::vector<EventCondition> conditions, std::vector<EventAction> actions) {
    EventRow r;
    r.conditions = std::move(conditions);
    r.actions = std::move(actions);
    return r;
}

VisualBlock block(const std::string& type, const std::string& id, std::map<std::string, std::string> inputs = {},
                  std::vector<VisualBlock> body = {}) {
    VisualBlock b;
    b.type = type;
    b.id = id;
    b.inputs = std::move(inputs);
    b.body = std::move(body);
    return b;
}

Project newProject(const std::string& name, double width, double height, const char* background) {
    Project project = makeDefaultProject(name, width, height);
    project.meta.author = "Flash: Reborn examples";
    project.meta.description = "Example project shipped with Flash: Reborn.";
    project.frameRate = 24.0;
    Scene& scene = project.scenes.front();
    scene.name = "Main";
    scene.background = Color::fromHex(background);
    scene.layers.clear();
    scene.guides.clear();
    project.runtime.entrySceneId = scene.id;
    return project;
}

Scene& sceneByName(Project& project, const std::string& name) {
    for (auto& scene : project.scenes) {
        if (scene.name == name) return scene;
    }
    return project.scenes.front();
}

std::string generatedId(const char* prefix) { return ids::generate(prefix); }

// ----------------------------------------------------------------------------

void makeAnimationBasics(const fs::path& dir) {
    Project project = newProject("Animation Basics", 800, 480, "#0e1420");
    Scene& scene = project.scenes.front();

    Layer titles = makeNamedLayer("Titles", {span(0, 36,
        {text(400, 54, "Animation Basics", "Title", 32, "#eef4ff", true, 640),
         text(400, 92, "Motion tweens, easing, frame labels and looped playback", "Subtitle", 14, "#8fb7ff", false, 640)},
        "intro")});

    const double r = 34.0;
    Object ball = ellipse(74, 232, r, r, gradient("#ffb347", "#ff5e62", 120), "Ball", outline("#7a2c12", 2));
    Object ballB = ball;
    ballB.transform.x = 400;
    ballB.transform.y = 150;
    Object ballC = ball;
    ballC.transform.x = 700;
    ballC.transform.y = 236;
    FrameSpan ballA = span(0, 12, {ball}, "launch");
    tween(ballA, EasingType::EaseInOut);
    FrameSpan ballMid = span(12, 12, {ballB}, "arc");
    tween(ballMid, EasingType::EaseOut);
    FrameSpan ballEnd = span(24, 12, {ballC}, "land");
    Layer motion = makeNamedLayer("Motion", {ballA, ballMid, ballEnd});

    Object square = rect(360, 330, 80, 80, gradient("#4a90d9", "#1f4e79", 45), "Square", 16, outline("#9fc4ff", 2));
    square.transform.rotation = 0.0;
    square.transform.alpha = 0.55;
    Object squareMid = square;
    squareMid.transform.rotation = 180.0;
    squareMid.transform.alpha = 1.0;
    Object squareEnd = square;
    squareEnd.transform.rotation = 360.0;
    squareEnd.transform.alpha = 0.6;
    FrameSpan sqA = span(0, 12, {square}, "spin 1");
    tween(sqA, EasingType::Linear);
    FrameSpan sqB = span(12, 12, {squareMid}, "spin 2");
    tween(sqB, EasingType::Linear);
    FrameSpan sqC = span(24, 12, {squareEnd}, "settle");
    Layer spin = makeNamedLayer("Rotation", {sqA, sqB, sqC});

    Layer backdrop = makeNamedLayer("Backdrop", {span(0, 36,
        {rect(28, 22, 744, 436, gradient("#1c2d4d", "#0d1628", 90), "Card", 20, outline("#2f4568", 1.5))})});

    scene.layers = {titles, motion, spin, backdrop};
    project.scripts.clear();
    project.visualScripts.clear();
    projectio::saveProject(project, dir / "animation_basics.fbr");
}

void makeCharacterAnimation(const fs::path& dir) {
    Project project = newProject("Character Animation", 640, 480, "#101826");
    Scene& scene = project.scenes.front();

    Symbol hero;
    hero.id = generatedId("sym");
    hero.name = "Hero";
    hero.type = SymbolType::MovieClip;
    hero.width = 140;
    hero.height = 170;

    Object head = ellipse(0, -54, 26, 26, solid("#ffd1a6"), "Head", outline("#3a2a20", 2));
    Object headMid = head;
    headMid.transform.y = -60;
    Object headLow = head;
    headLow.transform.y = -52;
    FrameSpan headA = span(0, 8, {head});
    tween(headA);
    FrameSpan headB = span(8, 8, {headMid});
    tween(headB);
    FrameSpan headC = span(16, 8, {headLow});

    Object body = rect(-29, -24, 58, 78, gradient("#4a90d9", "#2a5c9e"), "Body", 16, outline("#17335c", 2));
    Object bodyMid = body;
    bodyMid.transform.y += 5;
    Object bodyLow = body;
    bodyLow.transform.y -= 2;
    FrameSpan bodyA = span(0, 8, {body});
    tween(bodyA);
    FrameSpan bodyB = span(8, 8, {bodyMid});
    tween(bodyB);
    FrameSpan bodyC = span(16, 8, {bodyLow});

    hero.layers = {makeNamedLayer("Head", {headA, headB, headC}), makeNamedLayer("Body", {bodyA, bodyB, bodyC})};
    project.symbols.push_back(hero);

    const std::string heroId = hero.id;
    Layer titles = makeNamedLayer("Titles", {span(0, 24,
        {text(320, 42, "Character Animation", "Title", 26, "#eef4ff", true, 560),
         text(320, 72, "A MovieClip symbol with 3 tweened keyframes for head and body", "Subtitle", 13, "#8fb7ff", false, 560)})});
    Layer character = makeNamedLayer("Character", {span(0, 24,
        {factory::createInstance(heroId, 140, 170, {320, 250}, "Hero")})});
    Layer props = makeNamedLayer("Stage", {
        span(0, 24,
             {ellipse(320, 402, 110, 16, solid("#0b1220"), "Shadow"),
              rect(40, 396, 560, 14, solid("#22344f"), "Ground", 7)},
             "stage")});
    Layer backdrop = makeNamedLayer("Backdrop", {span(0, 24,
        {rect(24, 14, 592, 452, gradient("#1b2d47", "#0d1626", 90), "Card", 18, outline("#2c4264", 1.5))})});
    scene.layers = {titles, character, props, backdrop};
    project.scripts.clear();
    project.visualScripts.clear();
    projectio::saveProject(project, dir / "character_animation.fbr");
}

void makeInteractiveButton(const fs::path& dir) {
    Project project = newProject("Interactive Button", 640, 400, "#0f1722");
    Scene& scene = project.scenes.front();

    Symbol button;
    button.id = generatedId("sym");
    button.name = "PlayButton";
    button.type = SymbolType::Button;
    button.width = 200;
    button.height = 64;

    Object up = rect(-100, -32, 200, 64, gradient("#3d82d8", "#2a63ad", 90), "Background", 14, outline("#9fc4ff", 2));
    Object over = up;
    over.fill = gradient("#5a9bea", "#3d82d8", 90);
    over.stroke.color = Color::fromHex("#ffffff");
    Object down = up;
    down.fill = solid("#1f4f99");
    down.transform.y = 2;
    Object disabled = up;
    disabled.fill = solid("#3a4250");
    disabled.stroke.color = Color::fromHex("#566074");
    Layer bg = makeNamedLayer("Background", {span(0, 1, {up}, "up"), span(1, 1, {over}, "over"),
                                             span(2, 1, {down}, "down"), span(3, 1, {disabled}, "disabled")});
    Layer label = makeNamedLayer("Label", {span(0, 4,
        {text(0, 0, "PLAY", "Label", 24, "#ffffff", true, 180)}, "states")});
    button.layers = {label, bg};
    project.symbols.push_back(button);

    const std::string buttonId = button.id;
    Layer ui = makeNamedLayer("UI", {span(0, 12,
        {text(320, 62, "Interactive Button", "Title", 28, "#eef4ff", true, 540),
         text(320, 96, "A Button symbol (Up / Over / Down / Disabled) with an event sheet", "Subtitle", 13, "#8fb7ff", false, 560),
         text(320, 318, "Click PLAY or press Enter", "Hint", 14, "#a8c6f5", false, 400)})});
    Layer buttonLayer = makeNamedLayer("Button", {span(0, 12,
        {factory::createInstance(buttonId, 200, 64, {320, 204}, "PlayButton")})});
    Layer backdrop = makeNamedLayer("Backdrop", {span(0, 12,
        {rect(36, 22, 568, 356, gradient("#1b2b47", "#101a2e", 90), "Card", 18, outline("#2c4264", 1.5))})});
    scene.layers = {ui, buttonLayer, backdrop};

    VisualScript script;
    script.id = generatedId("vs");
    script.name = "ButtonEvents";
    script.kind = VisualScriptKind::EventSheet;
    EventGroup input;
    input.name = "Input";
    input.rows.push_back(row({cond("objectClicked", "PlayButton")},
                             {act("log", "", "", "\"Button clicked!\""),
                              act("setProperty", "PlayButton", "scaleX", "1.08"),
                              act("setProperty", "PlayButton", "scaleY", "1.08")}));
    input.rows.push_back(row({cond("keyPressed", "Enter")},
                             {act("log", "", "", "\"Enter pressed\""), act("emit", "play", "", "\"clicked\"")}));
    EventGroup messages;
    messages.name = "Messages";
    messages.rows.push_back(row({cond("message", "play")},
                                {act("set", "started", "", "1"), act("log", "", "", "\"Game started\"")}));
    script.eventSheet.groups = {input, messages};
    script.variables = {{"started", "0"}};
    project.scripts.clear();
    project.visualScripts = {script};
    projectio::saveProject(project, dir / "interactive_button.fbr");
}

void makePlatformer(const fs::path& dir) {
    Project project = newProject("Platformer Demo", 800, 480, "#0d1524");
    // Reserve before taking a reference: adding Level 2 below must not reallocate scenes.
    project.scenes.reserve(2);
    Scene& level1 = project.scenes.front();
    level1.name = "Level 1";

    Scene level2;
    level2.id = generatedId("scene");
    level2.name = "Level 2";
    level2.width = 800;
    level2.height = 480;
    level2.background = Color::fromHex("#101c2f");

    Layer hud = makeNamedLayer("HUD", {span(0, 24,
        {text(150, 30, "Platformer Demo", "Title", 20, "#eef4ff", true, 280),
         text(400, 56, "Arrow keys move the player. Touch the coin, then reach the exit.", "Subtitle", 13, "#9fc4ff", false, 620)})});
    Object player = rect(78, 352, 44, 56, gradient("#ffd166", "#f59f00", 90), "Player", 8, outline("#7a4f00", 2));
    Object coin = ellipse(420, 280, 14, 14, gradient("#fff3a0", "#ffd43b", 90), "Coin", outline("#b58900", 2));
    Object exitDoor = rect(670, 322, 60, 90, gradient("#4ad9a4", "#1f8f66", 90), "Exit", 8, outline("#d7fff0", 2));
    Layer actors = makeNamedLayer("Actors", {span(0, 24, {player, coin, exitDoor})});
    Layer world = makeNamedLayer("World", {span(0, 24,
        {ellipse(90, 90, 38, 38, gradient("#ffe08a", "#ffb347", 90), "Sun"),
         rect(0, 420, 800, 60, solid("#233a56"), "Ground", 0, outline("#34567d", 1.5)),
         rect(280, 336, 170, 20, solid("#2e4a6a"), "Platform 1", 6, outline("#43678f", 1.5)),
         rect(560, 256, 160, 20, solid("#2e4a6a"), "Platform 2", 6, outline("#43678f", 1.5))})});
    level1.layers = {hud, actors, world};

    Layer goal = makeNamedLayer("Goal", {span(0, 12,
        {text(400, 100, "Level 2", "Title", 38, "#ffe066", true, 520),
         text(400, 146, "You reached the exit. nextScene() wraps back to Level 1.", "Subtitle", 15, "#a8c6f5", false, 620),
         ellipse(400, 300, 70, 70, gradient("#4ad9a4", "#1f8f66", 90), "Goal Orb", outline("#d7fff0", 2))})});
    level2.layers = {goal};
    project.scenes.push_back(level2);

    VisualScript controls;
    controls.id = generatedId("vs");
    controls.name = "PlatformerControls";
    controls.kind = VisualScriptKind::EventSheet;
    controls.variables = {{"speed", "6"}, {"coins", "0"}};
    EventGroup movement;
    movement.name = "Movement";
    movement.rows.push_back(row({cond("keyPressed", "Left")},
                                {act("setProperty", "Player", "x", "Player.x - speed")}));
    movement.rows.push_back(row({cond("keyPressed", "Right")},
                                {act("setProperty", "Player", "x", "Player.x + speed")}));
    movement.rows.push_back(row({cond("keyPressed", "Up")},
                                {act("setProperty", "Player", "y", "Player.y - speed")}));
    movement.rows.push_back(row({cond("keyPressed", "Down")},
                                {act("setProperty", "Player", "y", "Player.y + speed")}));
    EventGroup pickups;
    pickups.name = "Pickups";
    pickups.rows.push_back(row({cond("collision", "Player", "==", "Coin")},
                               {act("destroy", "Coin"), act("add", "coins", "", "1"),
                                act("log", "", "", "\"Coin collected!\""), act("emit", "coin", "", "coins")}));
    pickups.rows.push_back(row({cond("collision", "Player", "==", "Exit")},
                               {act("log", "", "", "\"Exit reached!\""), act("nextScene")}));
    EventGroup jumping;
    jumping.name = "Jumping";
    jumping.rows.push_back(row({cond("keyPressed", "Space")}, {act("emit", "jump", "", "\"Player\"")}));
    jumping.rows.push_back(row({cond("message", "jump")}, {act("log", "", "", "\"Jump!\"")}));
    controls.eventSheet.groups = {movement, pickups, jumping};

    project.scripts.clear();
    project.visualScripts = {controls};
    projectio::saveProject(project, dir / "platformer.fbr");
}

void makeHaxeScript(const fs::path& dir) {
    Project project = newProject("Haxe Script", 640, 400, "#101826");
    Scene& scene = project.scenes.front();

    // Five-point star built as a real vector path.
    SubPath starPath;
    starPath.closed = true;
    for (int i = 0; i < 10; ++i) {
        const double angle = -M_PI / 2.0 + i * M_PI / 5.0;
        const double radius = (i % 2 == 0) ? 78.0 : 34.0;
        PathNode node;
        node.x = 220.0 + std::cos(angle) * radius;
        node.y = 220.0 + std::sin(angle) * radius;
        starPath.nodes.push_back(node);
    }
    VectorPath starVector;
    starVector.subpaths.push_back(starPath);
    Object star = factory::createShape({starVector}, gradient("#ffd166", "#ff8a3d", 60), outline("#7a4a00", 2), "Star");
    Object orb = ellipse(500, 290, 22, 22, gradient("#4a90d9", "#2a5c9e", 90), "Orb", outline("#9fc4ff", 2));

    Layer titles = makeNamedLayer("Titles", {span(0, 24,
        {text(320, 42, "Haxe Script", "Title", 28, "#eef4ff", true, 540),
         text(320, 74, "Spin.hx rotates the star and bobs the orb with the shared runtime API", "Subtitle", 13, "#8fb7ff", false, 580)})});
    Layer hero = makeNamedLayer("Hero", {span(0, 24, {star, orb})});
    Layer backdrop = makeNamedLayer("Backdrop", {span(0, 24,
        {rect(28, 18, 584, 364, gradient("#1b2b47", "#101a2e", 90), "Card", 18, outline("#2c4264", 1.5))})});
    scene.layers = {titles, hero, backdrop};

    ScriptFile script;
    script.id = "spin01";
    script.name = "Spin.hx";
    script.language = ScriptLanguage::Haxe;
    script.targetObjectId = star.id;
    script.source =
        "package project.scripts;\n"
        "\n"
        "import flashreborn.Script;\n"
        "\n"
        "// The exporter writes this file as Script_<id>.hx and registers it in\n"
        "// flashreborn.generated.ScriptRegistry. Keep the class name unchanged.\n"
        "class Script_spin01 extends Script\n"
        "{\n"
        "\tvar time:Float = 0;\n"
        "\n"
        "\toverride public function onStart():Void\n"
        "\t{\n"
        "\t\tlog(\"Spin.hx started\");\n"
        "\t}\n"
        "\n"
        "\toverride public function onUpdate(dt:Float):Void\n"
        "\t{\n"
        "\t\ttime += dt;\n"
        "\t\tif (exists(\"Star\")) setProp(\"Star\", \"rotation\", time * 60);\n"
        "\t\tif (exists(\"Orb\")) setProp(\"Orb\", \"y\", 290 + Math.sin(time * 3) * 24);\n"
        "\t}\n"
        "}\n";
    project.scripts = {script};
    project.visualScripts.clear();
    projectio::saveProject(project, dir / "haxe_script.fbr");
}

void makeLuauScript(const fs::path& dir) {
    Project project = newProject("Luau Script", 640, 400, "#101826");
    Scene& scene = project.scenes.front();

    Layer titles = makeNamedLayer("Titles", {span(0, 24,
        {text(320, 42, "Luau Script", "Title", 28, "#eef4ff", true, 540),
         text(320, 74, "Pulse.luau targets native (cpp) builds through hxluau", "Subtitle", 13, "#8fb7ff", false, 560)})});
    Object orb = ellipse(320, 220, 40, 40, gradient("#4ad9a4", "#1f8f66", 90), "Orb", outline("#d7fff0", 2));
    Object ring = ellipse(320, 220, 66, 66, noFill(), "Ring", outline("#4fd1a1", 3));
    Layer hero = makeNamedLayer("Hero", {span(0, 24, {orb, ring})});
    Layer backdrop = makeNamedLayer("Backdrop", {span(0, 24,
        {rect(28, 18, 584, 364, gradient("#142b2a", "#0d1b1e", 90), "Card", 18, outline("#28514b", 1.5))})});
    scene.layers = {titles, hero, backdrop};

    ScriptFile script;
    script.id = "pulse01";
    script.name = "Pulse.luau";
    script.language = ScriptLanguage::Luau;
    script.targetObjectId = orb.id;
    script.source =
        "-- Flash: Reborn Luau script. The exporter writes the source as <id>.luau and\n"
        "-- copies it into the Luau runtime folder. Luau needs a native (cpp) Lime target\n"
        "-- with hxluau; HTML5 builds report that Luau is unavailable.\n"
        "local time = 0.0\n"
        "\n"
        "function onStart()\n"
        "    log(\"Pulse.luau started\")\n"
        "end\n"
        "\n"
        "function onUpdate(dt)\n"
        "    time = time + dt\n"
        "    if exists(\"Orb\") then\n"
        "        setProperty(\"Orb\", \"alpha\", 0.55 + 0.45 * math.sin(time * 3.0))\n"
        "    end\n"
        "    if exists(\"Ring\") then\n"
        "        setProperty(\"Ring\", \"rotation\", time * 40.0)\n"
        "    end\n"
        "end\n";
    project.scripts = {script};
    project.visualScripts.clear();
    projectio::saveProject(project, dir / "luau_script.fbr");
}

void makeEventScripting(const fs::path& dir) {
    Project project = newProject("Event Scripting", 800, 520, "#0f1722");
    Scene& scene = project.scenes.front();

    Layer ui = makeNamedLayer("UI", {span(0, 24,
        {text(400, 46, "Event Scripting", "Title", 30, "#eef4ff", true, 600),
         text(400, 82, "An event sheet and a block script compile to the same Script IR", "Subtitle", 13, "#8fb7ff", false, 640),
         text(400, 350, "Press Enter, click START, or click RESET", "Hint", 14, "#a8c6f5", false, 480)})});
    Object startButton = rect(180, 200, 180, 60, gradient("#4ad9a4", "#1f8f66", 90), "StartButton", 12, outline("#b8ffe6", 2));
    Object startLabel = text(270, 230, "START", "StartLabel", 22, "#ffffff", true, 160);
    Object resetButton = rect(440, 200, 180, 60, gradient("#4a6b9c", "#2e4a70", 90), "ResetButton", 12, outline("#9fc4ff", 2));
    Object resetLabel = text(530, 230, "RESET", "ResetLabel", 22, "#ffffff", true, 160);
    Layer widgets = makeNamedLayer("Widgets", {span(0, 24, {startButton, startLabel, resetButton, resetLabel})});
    Layer backdrop = makeNamedLayer("Backdrop", {span(0, 24,
        {rect(32, 20, 736, 480, gradient("#1b2b47", "#101a2e", 90), "Card", 20, outline("#2c4264", 1.5))})});
    scene.layers = {ui, widgets, backdrop};

    VisualScript sheet;
    sheet.id = generatedId("vs");
    sheet.name = "EventSheetDemo";
    sheet.kind = VisualScriptKind::EventSheet;
    sheet.variables = {{"started", "0"}, {"clicks", "0"}};
    EventGroup input;
    input.name = "Input";
    input.rows.push_back(row({cond("keyPressed", "Enter")},
                             {act("set", "started", "", "1"), act("log", "", "", "\"Event sheet: Enter pressed\""),
                              act("emit", "started", "", "\"keyboard\"")}));
    input.rows.push_back(row({cond("objectClicked", "StartButton")},
                             {act("add", "clicks", "", "1"), act("set", "started", "", "1"),
                              act("log", "", "", "\"Event sheet: Start clicked\""),
                              act("emit", "started", "", "\"click\"")}));
    input.rows.push_back(row({cond("objectClicked", "ResetButton")},
                             {act("set", "started", "", "0"), act("set", "clicks", "", "0"),
                              act("log", "", "", "\"Event sheet: Reset\"")}));
    EventGroup messages;
    messages.name = "Messages";
    messages.rows.push_back(row({cond("message", "started")},
                                {act("log", "", "", "\"Event sheet: message started, clicks =\"", "clicks")}));
    sheet.eventSheet.groups = {input, messages};

    VisualScript blocks;
    blocks.id = generatedId("vs");
    blocks.name = "BlockCounter";
    blocks.kind = VisualScriptKind::Blocks;
    blocks.blocks = {
        block("event_when_started", "b1", {},
              {block("variables_set", "b2", {{"variable", "counter"}, {"value", "0"}}),
               block("debug_log", "b3", {{"value", "\"Blocks: ready\""}})}),
        block("event_when_message", "b4", {{"message", "started"}},
              {block("variables_change", "b5", {{"variable", "counter"}, {"value", "1"}}),
               block("debug_log", "b6", {{"value", "counter"}})}),
        block("event_when_key", "b7", {{"key", "Space"}},
              {block("debug_log", "b8", {{"value", "\"Blocks: Space pressed\""}})}),
        block("event_when_clicked", "b9", {{"object", "ResetButton"}},
              {block("variables_set", "b10", {{"variable", "counter"}, {"value", "0"}}),
               block("debug_log", "b11", {{"value", "\"Blocks: counter reset\""}})}),
    };

    project.scripts.clear();
    project.visualScripts = {sheet, blocks};
    projectio::saveProject(project, dir / "event_scripting.fbr");
}

} // namespace

int main() {
    const fs::path dir = fs::current_path() / "examples";
    std::error_code ec;
    fs::create_directories(dir, ec);
    makeAnimationBasics(dir);
    makeCharacterAnimation(dir);
    makeInteractiveButton(dir);
    makePlatformer(dir);
    makeHaxeScript(dir);
    makeLuauScript(dir);
    makeEventScripting(dir);
    for (const auto& entry : fs::directory_iterator(dir)) {
        if (entry.path().extension() == ".fbr") {
            std::printf("wrote %s\n", entry.path().filename().string().c_str());
        }
    }
    return 0;
}
