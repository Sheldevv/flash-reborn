#include "TestHarness.h"

#include "flashreborn/animation/Easing.h"
#include "flashreborn/animation/Playback.h"
#include "flashreborn/animation/TimelineEval.h"
#include "flashreborn/core/CommandStack.h"
#include "flashreborn/core/FileUtil.h"
#include "flashreborn/core/Json.h"
#include "flashreborn/core/Types.h"
#include "flashreborn/core/Uuid.h"
#include "flashreborn/core/Zip.h"
#include "flashreborn/document/Document.h"
#include "flashreborn/document/Geometry.h"
#include "flashreborn/document/ObjectFactory.h"
#include "flashreborn/document/ProjectIO.h"
#include "flashreborn/document/TimelineOps.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <cstdint>
#include <sstream>

using namespace fbr;
namespace fs = std::filesystem;

namespace {

fs::path testDir(const std::string& name) {
    fs::path dir = fs::temp_directory_path() / "fbr_test_core" / name;
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    return dir;
}

void writeRaw(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

std::string readRaw(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

Object makeBox(double x, double y, double w, double h, const std::string& name) {
    FillStyle fill;
    fill.color = Color::fromHex("#ff0000");
    StrokeStyle stroke;
    stroke.enabled = false;
    return factory::createRect({x, y, w, h}, fill, stroke, 0.0, name);
}

} // namespace

// ---- JSON -------------------------------------------------------------------

FBR_TEST(json_roundtrip) {
    Json root = Json::object();
    root["name"] = "Flash: Reborn";
    root["version"] = 3;
    root["ratio"] = 0.125;
    root["enabled"] = true;
    root["missing"] = Json();
    root["escaped"] = "line1\nline2\t\"quoted\" \\ slash";
    root["unicode"] = "caf\xC3\xA9 \xE2\x9C\xA6";
    Json arr = Json::array();
    arr.push(1);
    arr.push("two");
    arr.push(Json::object());
    arr[2]["nested"] = Json::array();
    root["items"] = arr;

    std::string text = root.dump();
    std::string error;
    auto parsed = Json::parse(text, &error);
    REQUIRE(parsed.has_value());
    CHECK(error.empty());
    CHECK(*parsed == root);
    CHECK_EQ(parsed->value("name").toString(), std::string("Flash: Reborn"));
    CHECK_EQ(parsed->value("version").toInt(), 3);
    CHECK_NEAR(parsed->value("ratio").toNumber(), 0.125, 1e-12);
    CHECK(parsed->value("enabled").toBool());
    CHECK(parsed->value("missing").isNull());
    CHECK_EQ(parsed->value("items").size(), static_cast<std::size_t>(3));
    CHECK_EQ(parsed->value("items").at(2).value("nested").size(), static_cast<std::size_t>(0));

    // Pretty printing keeps the same data.
    auto pretty = Json::parse(root.dump(2), &error);
    REQUIRE(pretty.has_value());
    CHECK(*pretty == root);
}

FBR_TEST(json_unicode_escapes) {
    auto parsed = Json::parse("{\"text\":\"\\u0041\\u00e9\\u2713\\ud83d\\ude00\"}");
    REQUIRE(parsed.has_value());
    CHECK_EQ(parsed->value("text").toString(), std::string("A\xC3\xA9\xE2\x9C\x93\xF0\x9F\x98\x80"));
}

FBR_TEST(json_parse_errors) {
    std::string error;
    CHECK(!Json::parse("{", &error).has_value());
    CHECK(!error.empty());
    CHECK(!Json::parse("{\"a\":1,}", &error).has_value());
    CHECK(!Json::parse("[1,2", &error).has_value());
    CHECK(!Json::parse("{\"a\":01}", &error).has_value());
    CHECK(!Json::parse("{} trailing", &error).has_value());
    CHECK(!Json::parse("\"unterminated", &error).has_value());
    CHECK(!Json::parse("tru", &error).has_value());
    auto ok = Json::parse("  [ 1, -2.5e2, 3.0 ] ");
    REQUIRE(ok.has_value());
    CHECK_NEAR(ok->at(0).toNumber(), 1.0, 1e-12);
    CHECK_NEAR(ok->at(1).toNumber(), -250.0, 1e-12);
    CHECK_NEAR(ok->at(2).toNumber(), 3.0, 1e-12);
}

FBR_TEST(json_defaults_and_types) {
    Json j = Json::object();
    j["number"] = 5;
    j["text"] = "hello";
    CHECK_EQ(j.value("number").toInt(), 5);
    CHECK_EQ(j.value("text").toString(), std::string("hello"));
    CHECK_EQ(j.value("number").toString("fallback"), std::string("fallback"));
    CHECK_EQ(j.value("text").toInt(42), 42);
    CHECK_EQ(j.value("missing").toNumber(7.5), 7.5);
    CHECK(!j.value("missing").toBool(true) == false);
    CHECK(!j.contains("missing"));
    CHECK(j.contains("number"));
}

// ---- Command stack and transactions ----------------------------------------

FBR_TEST(command_stack_undo_redo) {
    CommandStack stack(3);
    std::string state = "a";
    auto push = [&](const std::string& next, const std::string& label) {
        std::string before = state;
        Command cmd;
        cmd.label = label;
        cmd.redo = [&state, next]() { state = next; };
        cmd.undo = [&state, before]() { state = before; };
        stack.push(std::move(cmd));
    };
    push("b", "to b");
    push("c", "to c");
    CHECK_EQ(state, std::string("c"));
    CHECK(stack.canUndo());
    CHECK(!stack.canRedo());
    CHECK(stack.undo());
    CHECK_EQ(state, std::string("b"));
    CHECK_EQ(stack.redoLabel(), std::string("to c"));
    CHECK(stack.redo());
    CHECK_EQ(state, std::string("c"));

    push("d", "to d"); // drops redo history
    CHECK(!stack.canRedo());
    CHECK(stack.undo());
    CHECK_EQ(state, std::string("c"));
    CHECK(stack.undo());
    CHECK_EQ(state, std::string("b"));
    CHECK(stack.undo());
    CHECK_EQ(state, std::string("a"));
    CHECK(!stack.canUndo());

    // Limit: pushing more commands than the limit drops the oldest ones.
    push("x", "x");
    push("y", "y");
    push("z", "z");
    push("w", "w");
    CHECK_EQ(stack.undoCount(), static_cast<std::size_t>(3));
    while (stack.undo()) {}
    CHECK_EQ(state, std::string("x"));
}

FBR_TEST(command_stack_saved_state) {
    CommandStack stack;
    std::string state = "a";
    auto push = [&](const std::string& next) {
        std::string before = state;
        Command cmd;
        cmd.redo = [&state, next]() { state = next; };
        cmd.undo = [&state, before]() { state = before; };
        stack.push(std::move(cmd));
    };
    CHECK(stack.isClean());
    push("b");
    CHECK(!stack.isClean());
    stack.markSaved();
    CHECK(stack.isClean());
    stack.undo();
    CHECK(!stack.isClean());
    stack.redo();
    CHECK(stack.isClean());
    stack.undo();
    push("c"); // diverges from the saved state
    CHECK(!stack.isClean());
    stack.redo();
    CHECK(!stack.isClean());
}

FBR_TEST(transaction_history_groups_and_merges) {
    std::string state = "0";
    TransactionHistory history([&]() { return state; }, [&](const std::string& s) { state = s; });
    CommandStack& stack = history.stack();

    history.begin("edit");
    history.begin("inner");
    state = "1";
    CHECK(!history.commit()); // inner commit: still inside the outer transaction
    CHECK(state == "1");
    CHECK(!stack.canUndo());
    state = "2";
    CHECK(history.commit());
    CHECK(stack.canUndo());
    CHECK_EQ(stack.undoLabel(), std::string("edit"));
    CHECK_EQ(stack.undoCount(), static_cast<std::size_t>(1));

    CHECK(stack.undo());
    CHECK_EQ(state, std::string("0"));
    CHECK(stack.redo());
    CHECK_EQ(state, std::string("2"));

    // No change: no new command.
    history.begin("noop");
    CHECK(!history.commit());
    CHECK_EQ(stack.undoCount(), static_cast<std::size_t>(1));

    // Merging with the same key.
    history.begin("move", "prop:x");
    state = "2.5";
    CHECK(history.commit());
    CHECK_EQ(stack.undoCount(), static_cast<std::size_t>(2));
    history.begin("move", "prop:x");
    state = "2.9";
    CHECK(history.commit());
    CHECK_EQ(stack.undoCount(), static_cast<std::size_t>(2)); // merged
    CHECK(stack.undo());
    CHECK_EQ(state, std::string("2")); // back to the state before the merged edits
    CHECK(stack.redo());
    CHECK_EQ(state, std::string("2.9"));

    // A different key does not merge.
    history.begin("other", "prop:y");
    state = "3";
    CHECK(history.commit());
    CHECK_EQ(stack.undoCount(), static_cast<std::size_t>(3));

    // Rollback restores the snapshot and pushes nothing.
    history.begin("rollback me");
    state = "garbage";
    history.rollback();
    CHECK_EQ(state, std::string("3"));
    CHECK_EQ(stack.undoCount(), static_cast<std::size_t>(3));
}

// ---- File utilities and ZIP -------------------------------------------------

FBR_TEST(safe_relative_paths) {
    CHECK(fileutil::isSafeRelativePath("images/hero.png"));
    CHECK(fileutil::isSafeRelativePath("a.png"));
    CHECK(!fileutil::isSafeRelativePath(""));
    CHECK(!fileutil::isSafeRelativePath("/abs/path.png"));
    CHECK(!fileutil::isSafeRelativePath("../escape.png"));
    CHECK(!fileutil::isSafeRelativePath("images/../../escape.png"));
    CHECK(!fileutil::isSafeRelativePath("images\\hero.png"));
    CHECK(!fileutil::isSafeRelativePath("C:/temp/a.png"));
    CHECK(!fileutil::isSafeRelativePath("images//hero.png"));
    CHECK(!fileutil::isSafeRelativePath("images/./hero.png"));
}

FBR_TEST(zip_roundtrip_and_corruption) {
    fs::path dir = testDir("zip");
    fs::path zipPath = dir / "test.zip";
    ZipEntry a{"manifest.json", {'{', '}', '\n'}};
    ZipEntry b{"assets/images/dot.png", {0, 1, 2, 3, 255}};
    std::string error;
    REQUIRE(writeZip(zipPath, {a, b}, &error));
    auto entries = readZip(zipPath, &error);
    REQUIRE(entries.has_value());
    CHECK_EQ(entries->size(), static_cast<std::size_t>(2));
    CHECK_EQ((*entries)[0].name, std::string("manifest.json"));
    CHECK((*entries)[0].data == a.data);
    CHECK_EQ((*entries)[1].name, std::string("assets/images/dot.png"));
    CHECK((*entries)[1].data == b.data);

    // Flip a data byte in the archive: CRC must fail.
    auto bytes = fileutil::readBinary(zipPath);
    REQUIRE(bytes.has_value());
    (*bytes)[45] ^= 0xFF; // first byte of the first entry's data
    fs::path badPath = dir / "bad.zip";
    REQUIRE(fileutil::writeBinaryAtomic(badPath, bytes->data(), bytes->size()));
    error.clear();
    CHECK(!readZip(badPath, &error).has_value());
    CHECK(!error.empty());

    // A non-zip file is rejected.
    fs::path junk = dir / "junk.zip";
    REQUIRE(fileutil::writeTextAtomic(junk, "not a zip"));
    CHECK(!readZip(junk, &error).has_value());
}

// ---- Timeline operations ----------------------------------------------------

FBR_TEST(timeline_insert_delete_frames) {
    Layer layer = timeline::makeLayer("Layer 1");
    CHECK_EQ(timeline::layerFrames(layer), 1);
    CHECK_EQ(timeline::spanAt(layer, 0)->objects.size(), static_cast<std::size_t>(0));

    CHECK(timeline::insertFrame(layer, 0));
    CHECK(timeline::insertFrame(layer, 0));
    CHECK_EQ(timeline::layerFrames(layer), 3);
    CHECK_EQ(layer.spans.size(), static_cast<std::size_t>(1));
    CHECK_EQ(layer.spans[0].length, 3);

    // Inserting at the end extends the last span.
    CHECK(timeline::insertFrame(layer, 3));
    CHECK_EQ(timeline::layerFrames(layer), 4);

    // Deleting a frame shrinks the span.
    CHECK(timeline::deleteFrame(layer, 3));
    CHECK_EQ(timeline::layerFrames(layer), 3);
    CHECK(!timeline::deleteFrame(layer, 99));
}

FBR_TEST(timeline_keyframes_and_blank_keyframes) {
    Layer layer = timeline::makeLayer("Layer 1");
    Object box = makeBox(10, 20, 50, 40, "Box");
    layer.spans[0].objects.push_back(box);
    layer.spans[0].length = 4;

    CHECK(!timeline::insertKeyframe(layer, 0)); // already a keyframe
    CHECK(timeline::insertKeyframe(layer, 2));
    CHECK_EQ(layer.spans.size(), static_cast<std::size_t>(2));
    CHECK_EQ(layer.spans[0].length, 2);
    CHECK_EQ(layer.spans[1].start, 2);
    CHECK_EQ(layer.spans[1].length, 2);
    CHECK_EQ(layer.spans[1].objects.size(), static_cast<std::size_t>(1));
    CHECK_EQ(layer.spans[1].objects[0].id, box.id);

    // The new objects are independent copies.
    layer.spans[1].objects[0].transform.x = 300;
    CHECK_NEAR(layer.spans[0].objects[0].transform.x, 35.0, 1e-9); // rect center of (10,20,50,40)

    // Blank keyframe at frame 3 has no objects and stops the tween.
    layer.spans[0].tween.type = TweenType::Motion;
    CHECK(timeline::insertBlankKeyframe(layer, 3));
    CHECK_EQ(layer.spans.size(), static_cast<std::size_t>(3));
    CHECK_EQ(layer.spans[1].tween.type, TweenType::None);
    CHECK_EQ(layer.spans[2].objects.size(), static_cast<std::size_t>(0));
    CHECK_EQ(layer.spans[2].start, 3);
    CHECK_EQ(timeline::layerFrames(layer), 4);

    // Keyframe at the end duplicates the previous span's content.
    CHECK(timeline::insertKeyframe(layer, 4));
    CHECK_EQ(layer.spans.size(), static_cast<std::size_t>(4));
    CHECK_EQ(layer.spans[3].objects.size(), static_cast<std::size_t>(0)); // previous span was blank
    CHECK_EQ(timeline::layerFrames(layer), 5);
}

FBR_TEST(timeline_delete_frame_shifts_spans) {
    Layer layer = timeline::makeLayer("Layer 1");
    layer.spans[0].length = 2; // frames 0-1
    FrameSpan second = timeline::makeSpan(2, 2);
    Object box = makeBox(0, 0, 10, 10, "Second");
    second.objects.push_back(box);
    layer.spans.push_back(second);
    layer.spans.push_back(timeline::makeSpan(4, 1));

    // Delete inside the first span.
    CHECK(timeline::deleteFrame(layer, 0));
    CHECK_EQ(layer.spans[0].length, 1);
    CHECK_EQ(layer.spans[1].start, 1);
    CHECK_EQ(layer.spans[2].start, 3);
    CHECK_EQ(timeline::layerFrames(layer), 4);

    // Deleting one frame of the second span (frames 1..2) leaves a one-frame span.
    CHECK(timeline::deleteFrame(layer, 1));
    CHECK_EQ(layer.spans.size(), static_cast<std::size_t>(3));
    CHECK_EQ(layer.spans[1].start, 1);
    CHECK_EQ(layer.spans[1].length, 1);
    CHECK_EQ(layer.spans[2].start, 2);
    CHECK_EQ(timeline::layerFrames(layer), 3);

    // Deleting its last frame removes the keyframe and shifts later spans left.
    CHECK(timeline::deleteFrame(layer, 1));
    CHECK_EQ(layer.spans.size(), static_cast<std::size_t>(2));
    CHECK_EQ(layer.spans[0].start, 0);
    CHECK_EQ(layer.spans[0].length, 1);
    CHECK_EQ(layer.spans[1].start, 1);
    CHECK_EQ(timeline::layerFrames(layer), 2);
}

FBR_TEST(timeline_clear_keyframe) {
    Layer layer = timeline::makeLayer("Layer 1");
    layer.spans[0].length = 2;
    layer.spans[0].objects.push_back(makeBox(0, 0, 10, 10, "A"));
    FrameSpan second = timeline::makeSpan(2, 3);
    second.objects.push_back(makeBox(50, 0, 10, 10, "B"));
    layer.spans.push_back(second);

    CHECK(!timeline::clearKeyframe(layer, 1)); // not a keyframe
    CHECK(timeline::clearKeyframe(layer, 2));
    CHECK_EQ(layer.spans.size(), static_cast<std::size_t>(1));
    CHECK_EQ(layer.spans[0].length, 5);
    CHECK_EQ(layer.spans[0].objects.size(), static_cast<std::size_t>(1));
    CHECK_EQ(layer.spans[0].objects[0].name, std::string("A"));

    // Clearing the first keyframe merges into the next span.
    CHECK(timeline::insertKeyframe(layer, 3));
    layer.spans[0].objects.clear();
    CHECK(timeline::clearKeyframe(layer, 0));
    CHECK_EQ(layer.spans.size(), static_cast<std::size_t>(1));
    CHECK_EQ(layer.spans[0].start, 0);
    CHECK_EQ(layer.spans[0].length, 5);
}

FBR_TEST(timeline_tween_creation) {
    Layer layer = timeline::makeLayer("Layer 1");
    CHECK(!timeline::createTween(layer, 0, TweenType::Motion)); // no next keyframe
    layer.spans.push_back(timeline::makeSpan(1, 1));
    CHECK(timeline::createTween(layer, 0, TweenType::Motion));
    CHECK_EQ(layer.spans[0].tween.type, TweenType::Motion);
    CHECK(timeline::removeTween(layer, 0));
    CHECK_EQ(layer.spans[0].tween.type, TweenType::None);
}

FBR_TEST(timeline_copy_paste_frames) {
    Layer source = timeline::makeLayer("Source");
    Object a = makeBox(0, 0, 10, 10, "A");
    Object b = makeBox(100, 0, 10, 10, "B");
    source.spans[0].objects = {a};
    source.spans[0].length = 2;
    source.spans[0].label = "intro";
    source.spans[0].tween.type = TweenType::Motion;
    FrameSpan second = timeline::makeSpan(2, 2);
    second.objects = {b};
    second.label = "outro";
    source.spans.push_back(second);

    timeline::FrameClip clip = timeline::copyFrames(source, 0, 3);
    CHECK_EQ(clip.totalLength, 4);
    REQUIRE(clip.spans.size() == 2);
    CHECK_EQ(clip.spans[0].start, 0);
    CHECK_EQ(clip.spans[0].length, 2);
    CHECK_EQ(clip.spans[0].label, std::string("intro"));
    CHECK_EQ(clip.spans[0].tween.type, TweenType::Motion); // target keyframe is inside the clip
    CHECK_EQ(clip.spans[1].start, 2);
    CHECK_EQ(clip.spans[1].tween.type, TweenType::None); // no dangling tween at the clip end

    // Paste into a fresh layer at frame 1.
    Layer target = timeline::makeLayer("Target");
    target.spans[0].objects = {makeBox(5, 5, 5, 5, "Old")};
    CHECK(timeline::pasteFrames(target, 1, clip));
    // Spans: [0,1) old content, pasted pieces at frames 1..4.
    CHECK_EQ(timeline::layerFrames(target), 5);
    REQUIRE(target.spans.size() == 3);
    CHECK_EQ(target.spans[0].start, 0);
    CHECK_EQ(target.spans[0].length, 1);
    CHECK_EQ(target.spans[0].objects[0].name, std::string("Old"));
    CHECK_EQ(target.spans[0].tween.type, TweenType::None);
    CHECK_EQ(target.spans[1].start, 1);
    CHECK_EQ(target.spans[1].length, 2);
    CHECK_EQ(target.spans[1].label, std::string("intro"));
    CHECK_EQ(target.spans[1].objects[0].name, std::string("A"));
    CHECK_EQ(target.spans[1].tween.type, TweenType::Motion);
    CHECK_EQ(target.spans[2].start, 3);
    CHECK_EQ(target.spans[2].length, 2);
    CHECK_EQ(target.spans[2].objects[0].name, std::string("B"));

    // Paste over existing frames keeps the suffix and stays contiguous.
    Layer overwrite = timeline::makeLayer("Overwrite");
    Object tail = makeBox(50, 50, 10, 10, "Tail");
    overwrite.spans[0].objects = {tail};
    overwrite.spans[0].length = 6;
    CHECK(timeline::pasteFrames(overwrite, 1, clip));
    int expectedStart = 0;
    for (const auto& span : overwrite.spans) {
        CHECK_EQ(span.start, expectedStart);
        expectedStart += span.length;
    }
    CHECK_EQ(timeline::layerFrames(overwrite), 6);
    CHECK_EQ(timeline::spanAt(overwrite, 5)->objects[0].name, std::string("Tail"));
    CHECK_EQ(timeline::spanAt(overwrite, 1)->objects[0].name, std::string("A"));
    CHECK_EQ(timeline::spanAt(overwrite, 3)->objects[0].name, std::string("B"));
}

FBR_TEST(timeline_layer_ops) {
    std::vector<Layer> layers;
    timeline::addLayer(layers, timeline::makeLayer("Layer 1"));
    timeline::addLayer(layers, timeline::makeLayer("Layer 2"), 0); // insert on top
    CHECK_EQ(layers[0].name, std::string("Layer 2"));
    CHECK_EQ(layers[1].name, std::string("Layer 1"));
    CHECK(timeline::moveLayer(layers, 0, 1));
    CHECK_EQ(layers[0].name, std::string("Layer 1"));
    CHECK_EQ(layers[1].name, std::string("Layer 2"));
    CHECK(!timeline::moveLayer(layers, 5, 0));
    CHECK(timeline::removeLayer(layers, 0));
    CHECK_EQ(layers.size(), static_cast<std::size_t>(1));
    CHECK_EQ(timeline::uniqueLayerName(layers, "Layer 2"), std::string("Layer 2 2"));
    CHECK_EQ(timeline::totalFrames(layers), 1);
}

// ---- Easing, timeline evaluation, playback ---------------------------------

FBR_TEST(easing_curves) {
    Tween linear;
    linear.type = TweenType::Motion;
    linear.easing = EasingType::Linear;
    CHECK_NEAR(animation::applyEasing(linear, 0.25), 0.25, 1e-9);

    Tween easeIn;
    easeIn.type = TweenType::Motion;
    easeIn.easing = EasingType::EaseIn;
    CHECK_NEAR(animation::applyEasing(easeIn, 0.0), 0.0, 1e-9);
    CHECK_NEAR(animation::applyEasing(easeIn, 1.0), 1.0, 1e-9);
    CHECK(animation::applyEasing(easeIn, 0.5) < 0.5);

    Tween easeOut;
    easeOut.type = TweenType::Motion;
    easeOut.easing = EasingType::EaseOut;
    CHECK(animation::applyEasing(easeOut, 0.5) > 0.5);

    Tween custom;
    custom.type = TweenType::Motion;
    custom.easing = EasingType::Custom;
    custom.x1 = 0.0;
    custom.y1 = 0.0;
    custom.x2 = 1.0;
    custom.y2 = 1.0;
    CHECK_NEAR(animation::applyEasing(custom, 0.3), 0.3, 1e-4);

    custom.x1 = 0.0;
    custom.y1 = 1.0;
    custom.x2 = 0.0;
    custom.y2 = 1.0; // steep start
    CHECK(animation::applyEasing(custom, 0.2) > 0.7);
}

FBR_TEST(timeline_evaluation_interpolates_tweens) {
    Layer layer = timeline::makeLayer("Layer 1");
    Object start = makeBox(0, 0, 20, 20, "Mover");
    start.transform.x = 0;
    start.transform.rotation = 350;
    start.transform.alpha = 1.0;
    layer.spans[0].objects = {start};
    layer.spans[0].length = 10; // frames 0..9, tweening toward the keyframe at frame 10
    layer.spans[0].tween.type = TweenType::Motion;
    layer.spans[0].tween.easing = EasingType::Linear;

    Object end = start;
    end.transform.x = 100;
    end.transform.rotation = 10;
    end.transform.alpha = 0.0;
    FrameSpan next = timeline::makeSpan(10, 1);
    next.objects = {end};
    layer.spans.push_back(next);

    auto at0 = animation::layerObjectsAt(layer, 0);
    REQUIRE(at0.size() == 1);
    CHECK_NEAR(at0[0].transform.x, 0.0, 1e-9);

    auto at5 = animation::layerObjectsAt(layer, 5);
    REQUIRE(at5.size() == 1);
    CHECK_NEAR(at5[0].transform.x, 50.0, 1e-6);
    CHECK_NEAR(at5[0].transform.alpha, 0.5, 1e-6);
    // Shortest arc from 350 to 10 degrees passes through 0.
    CHECK_NEAR(at5[0].transform.rotation, 0.0, 1e-6);

    auto at10 = animation::layerObjectsAt(layer, 10);
    REQUIRE(at10.size() == 1);
    CHECK_NEAR(at10[0].transform.x, 100.0, 1e-9);

    auto outside = animation::layerObjectsAt(layer, 11);
    CHECK(outside.empty());

    CHECK(animation::hasTweenableObjects(layer.spans[0], layer.spans[1]));
}

FBR_TEST(playback_state_machine) {
    animation::Playback playback;
    playback.setFrameRate(10.0);
    playback.setTotalFrames(5);
    playback.setLooping(true);
    CHECK_EQ(playback.currentFrame(), 0);
    playback.play();
    CHECK(playback.isPlaying());
    CHECK(!playback.advance(0.05)); // still frame 0
    CHECK(playback.advance(0.05));  // frame 1
    CHECK_EQ(playback.currentFrame(), 1);
    playback.seek(4);
    CHECK(playback.advance(0.1)); // wraps to frame 0
    CHECK(playback.isPlaying());
    CHECK_EQ(playback.currentFrame(), 0);

    playback.setLooping(false);
    playback.seek(3);
    CHECK(playback.advance(0.2)); // frame 3 -> stops on the last frame
    CHECK(!playback.isPlaying());
    CHECK_EQ(playback.currentFrame(), 4);
    CHECK(!playback.advance(0.2)); // stopped: no further movement
    playback.play(); // restarts from 0 when not looping and at the end
    CHECK(playback.isPlaying());
    CHECK_EQ(playback.currentFrame(), 0);
    playback.stop();
    CHECK(!playback.advance(1.0));
}

// ---- Geometry and object factory -------------------------------------------

FBR_TEST(object_factory_and_geometry) {
    FillStyle fill;
    fill.color = Color::fromHex("#336699");
    StrokeStyle stroke;
    stroke.enabled = true;
    stroke.width = 4.0;
    Object rect = factory::createRect({100, 50, 80, 40}, fill, stroke, 0.0, "Rect");
    CHECK_EQ(rect.type, ObjectType::Shape);
    CHECK_NEAR(rect.transform.x, 140.0, 1e-9);
    CHECK_NEAR(rect.transform.y, 70.0, 1e-9);
    Rect local = geometry::localBounds(rect);
    CHECK_NEAR(local.x, -42.0, 1e-9);
    CHECK_NEAR(local.width, 84.0, 1e-9); // 80 + stroke width
    Rect world = geometry::worldBounds(rect);
    CHECK_NEAR(world.x, 98.0, 1e-9);
    CHECK_NEAR(world.width, 84.0, 1e-9);
    CHECK(geometry::hitTest(rect, nullptr, {140, 70}));
    CHECK(!geometry::hitTest(rect, nullptr, {300, 300}));

    // Moving the object moves its bounds.
    rect.transform.x = 200;
    CHECK(geometry::hitTest(rect, nullptr, {200, 70}));
    CHECK(!geometry::hitTest(rect, nullptr, {140, 70}));

    // Ellipse normalizes around its center.
    Object ellipse = factory::createEllipse({10, 20, 100, 60}, fill, stroke, "Ellipse");
    CHECK_NEAR(ellipse.transform.x, 60.0, 1e-9);
    CHECK_NEAR(ellipse.transform.y, 50.0, 1e-9);
    CHECK(ellipse.fill.type == FillType::Solid);
    CHECK_EQ(ellipse.paths[0].subpaths[0].nodes.size(), static_cast<std::size_t>(4));
    CHECK(ellipse.paths[0].subpaths[0].closed);

    // Rounded rectangle has eight nodes with handles.
    Object rounded = factory::createRect({0, 0, 100, 60}, fill, stroke, 10.0, "Rounded");
    CHECK_EQ(rounded.paths[0].subpaths[0].nodes.size(), static_cast<std::size_t>(8));
    CHECK(rounded.paths[0].subpaths[0].closed);

    // Rotation expands the axis-aligned world bounds.
    Object rotated = factory::createRect({0, 0, 100, 20}, fill, stroke, 0.0, "Rotated");
    Rect unrotated = geometry::worldBounds(rotated);
    rotated.transform.rotation = 90;
    Rect turned = geometry::worldBounds(rotated);
    CHECK(turned.height > unrotated.height);
    CHECK(turned.width < unrotated.width + 1e-6);

    // Group transform applies to children, and ungrouping bakes it.
    Object child = factory::createRect({0, 0, 10, 10}, fill, stroke, 0.0, "Child");
    child.transform.x = 5;
    child.transform.y = 5;
    Object group = factory::createGroup({child}, "Group");
    group.transform.x = 100;
    group.transform.y = 50;
    Rect groupBounds = geometry::worldBounds(group);
    CHECK_NEAR(groupBounds.center().x, 105.0, 1e-6);
    CHECK_NEAR(groupBounds.center().y, 55.0, 1e-6);
    CHECK(geometry::hitTest(group, nullptr, {105, 55}));
    std::vector<Object> flat;
    geometry::flattenGroup(group, flat);
    REQUIRE(flat.size() == 1);
    CHECK_NEAR(flat[0].transform.x, 105.0, 1e-9);
    CHECK_NEAR(flat[0].transform.y, 55.0, 1e-9);
}

// ---- Project format ---------------------------------------------------------

FBR_TEST(project_roundtrip_json) {
    Project project = makeDefaultProject("Roundtrip", 800, 600);
    Scene& scene = project.scenes[0];
    Object box = makeBox(100, 100, 80, 60, "Box");
    scene.layers[0].spans[0].objects.push_back(box);

    Scene second;
    second.id = ids::generate("scene");
    second.name = "Scene 2";
    second.layers.push_back(timeline::makeLayer("Layer 1"));
    project.scenes.push_back(second);

    Symbol symbol;
    symbol.id = ids::generate("sym");
    symbol.name = "Hero";
    symbol.type = SymbolType::MovieClip;
    Layer symLayer = timeline::makeLayer("Layer 1");
    symLayer.spans[0].objects.push_back(makeBox(-20, -20, 40, 40, "Body"));
    symbol.layers.push_back(symLayer);
    project.symbols.push_back(symbol);

    Asset asset;
    asset.id = ids::generate("asset");
    asset.name = "logo.png";
    asset.type = AssetType::Image;
    asset.path = "images/logo.png";
    asset.width = 64;
    asset.height = 64;
    project.assets.push_back(asset);

    ScriptFile script;
    script.id = ids::generate("script");
    script.name = "player.hx";
    script.language = ScriptLanguage::Haxe;
    script.source = "class Player { static function main() {} }";
    project.scripts.push_back(script);

    VisualScript visual;
    visual.id = ids::generate("vscript");
    visual.name = "Controls";
    visual.kind = VisualScriptKind::EventSheet;
    VariableDef score;
    score.name = "score";
    score.initial = "0";
    visual.variables.push_back(score);
    EventGroup group;
    group.name = "Movement";
    EventRow row;
    EventCondition condition;
    condition.type = "keyPressed";
    condition.subject = "ArrowRight";
    row.conditions.push_back(condition);
    EventAction action;
    action.type = "setProperty";
    action.target = "Box";
    action.property = "x";
    action.value = "self.x + 5";
    row.actions.push_back(action);
    EventRow sub;
    EventCondition subCondition;
    subCondition.type = "variableCompare";
    subCondition.subject = "score";
    subCondition.op = ">=";
    subCondition.value = "10";
    sub.conditions.push_back(subCondition);
    EventAction subAction;
    subAction.type = "log";
    subAction.value = "\"done\"";
    sub.actions.push_back(subAction);
    row.subEvents.push_back(sub);
    group.rows.push_back(row);
    visual.eventSheet.groups.push_back(group);
    project.visualScripts.push_back(visual);

    std::string text = projectio::serializeProject(project);
    Project loaded;
    std::vector<Issue> issues;
    std::string error;
    REQUIRE(projectio::deserializeProject(text, loaded, &issues, &error));
    for (const auto& issue : issues) {
        CHECK(issue.severity != Issue::Severity::Error);
    }
    CHECK_EQ(loaded.meta.name, std::string("Roundtrip"));
    CHECK_EQ(loaded.scenes.size(), static_cast<std::size_t>(2));
    CHECK_EQ(loaded.scenes[0].width, 800.0);
    CHECK_EQ(loaded.scenes[0].layers[0].spans[0].objects.size(), static_cast<std::size_t>(1));
    CHECK_EQ(loaded.scenes[0].layers[0].spans[0].objects[0].name, std::string("Box"));
    CHECK_EQ(loaded.symbols.size(), static_cast<std::size_t>(1));
    CHECK(loaded.symbols[0].type == SymbolType::MovieClip);
    CHECK_EQ(loaded.assets.size(), static_cast<std::size_t>(1));
    CHECK_EQ(loaded.assets[0].path, std::string("images/logo.png"));
    CHECK_EQ(loaded.scripts.size(), static_cast<std::size_t>(1));
    CHECK(loaded.scripts[0].language == ScriptLanguage::Haxe);
    CHECK_EQ(loaded.visualScripts.size(), static_cast<std::size_t>(1));
    const VisualScript& lv = loaded.visualScripts[0];
    REQUIRE(lv.variables.size() == 1);
    CHECK_EQ(lv.variables[0].name, std::string("score"));
    REQUIRE(lv.eventSheet.groups.size() == 1);
    REQUIRE(lv.eventSheet.groups[0].rows.size() == 1);
    CHECK_EQ(lv.eventSheet.groups[0].rows[0].conditions[0].type, std::string("keyPressed"));
    CHECK_EQ(lv.eventSheet.groups[0].rows[0].actions[0].value, std::string("self.x + 5"));
    REQUIRE(lv.eventSheet.groups[0].rows[0].subEvents.size() == 1);
    CHECK_EQ(lv.eventSheet.groups[0].rows[0].subEvents[0].actions[0].value, std::string("\"done\""));

    // Serializing again gives the same document.
    CHECK_EQ(projectio::serializeProject(loaded), text);
}

FBR_TEST(project_validation_reports_problems) {
    Project project = makeDefaultProject("Validate");
    Json json = projectio::toJson(project);
    auto okResult = projectio::validate(json);
    CHECK(okResult.ok());

    Json badFormat = json;
    badFormat["format"] = "something-else";
    auto badResult = projectio::validate(badFormat);
    CHECK(badResult.hasErrors());
    CHECK(!badResult.summary().empty());

    Json unsupported = json;
    unsupported["schemaVersion"] = 99;
    CHECK(projectio::validate(unsupported).hasErrors());

    Json noScenes = json;
    noScenes["scenes"] = Json::array();
    CHECK(projectio::validate(noScenes).hasErrors());

    Json badEntry = json;
    badEntry["runtime"]["entrySceneId"] = "scene_missing";
    CHECK(projectio::validate(badEntry).hasErrors());

    Json unsafeAsset = json;
    Json asset = Json::object();
    asset["id"] = "asset_1";
    asset["name"] = "evil";
    asset["type"] = "image";
    asset["path"] = "../evil.png";
    unsafeAsset["assets"].push(asset);
    CHECK(projectio::validate(unsafeAsset).hasErrors());

    Json gap = json;
    Json& spans = gap["scenes"].at(0)["layers"].at(0)["spans"];
    Json span = Json::object();
    span["start"] = 5;
    span["length"] = 1;
    span["objects"] = Json::array();
    spans.push(span);
    CHECK(projectio::validate(gap).hasErrors());

    Json missingSymbol = json;
    Json instJson = Json::object();
    instJson["id"] = "obj_inst";
    instJson["name"] = "Ghost";
    instJson["type"] = "instance";
    instJson["symbolId"] = "sym_missing";
    instJson["transform"] = Json::object();
    missingSymbol["scenes"].at(0)["layers"].at(0)["spans"].at(0)["objects"].push(instJson);
    auto symResult = projectio::validate(missingSymbol);
    CHECK(symResult.hasWarnings());
    CHECK(symResult.ok()); // editors can still open the project and show the warning

    Json badScene = json;
    badScene["scenes"].at(0)["width"] = 0;
    CHECK(projectio::validate(badScene).hasErrors());

    Json unknownPlatform = json;
    unknownPlatform["export"]["targets"].at(0)["platform"] = "dreamcast";
    CHECK(projectio::validate(unknownPlatform).hasErrors());
}

FBR_TEST(project_migration_from_legacy_schema) {
    // Legacy schema 0: frame rate inside meta, layers holding objects directly.
    const std::string legacy = R"({
      "format": "flashreborn",
      "meta": { "id": "proj_legacy", "name": "Legacy", "frameRate": 30 },
      "scenes": [{
        "id": "scene_1", "name": "Scene 1", "width": 640, "height": 480, "background": "#ffffff",
        "layers": [{
          "id": "layer_1", "name": "Layer 1", "visible": true, "locked": false,
          "objects": [{
            "id": "obj_1", "name": "Box", "type": "shape", "transform": { "x": 10, "y": 20 },
            "paths": [{ "subpaths": [{ "closed": true, "nodes": [
              { "x": 0, "y": 0 }, { "x": 20, "y": 0 }, { "x": 20, "y": 20 }, { "x": 0, "y": 20 }
            ] }] }],
            "fill": { "type": "solid", "color": "#ff8800" }, "stroke": { "enabled": false }
          }]
        }]
      }]
    })";

    auto parsed = Json::parse(legacy);
    REQUIRE(parsed.has_value());
    std::vector<Issue> notes;
    Json migrated = projectio::migrate(*parsed, kCurrentSchemaVersion, &notes);
    CHECK_EQ(migrated.value("schemaVersion").toInt(), 1);
    CHECK_EQ(migrated.value("frameRate").toInt(), 30);
    CHECK(!migrated.value("meta").contains("frameRate"));
    CHECK(migrated["scenes"].at(0)["layers"].at(0).contains("spans"));
    CHECK(!migrated["scenes"].at(0)["layers"].at(0).contains("objects"));
    CHECK(!notes.empty());

    ValidationResult validation = projectio::validate(migrated);
    if (!validation.ok()) std::cerr << validation.summary() << "\n";
    CHECK(validation.ok());

    Project project;
    std::string error;
    REQUIRE(projectio::fromJson(migrated, project, &error));
    CHECK_EQ(project.frameRate, 30.0);
    REQUIRE(project.scenes.size() == 1);
    REQUIRE(project.scenes[0].layers[0].spans.size() == 1);
    CHECK_EQ(project.scenes[0].layers[0].spans[0].objects.size(), static_cast<std::size_t>(1));
    CHECK_EQ(project.scenes[0].layers[0].spans[0].objects[0].name, std::string("Box"));

    // Deserializing the legacy JSON directly also migrates it.
    Project direct;
    REQUIRE(projectio::deserializeProject(legacy, direct, nullptr, &error));
    CHECK_EQ(direct.frameRate, 30.0);

    // Future schema versions are rejected with a clear error.
    Json future = migrated;
    future["schemaVersion"] = kCurrentSchemaVersion + 1;
    Project rejected;
    CHECK(!projectio::deserializeProject(future.dump(), rejected, nullptr, &error));
    CHECK(error.find("newer") != std::string::npos || error.find("supports") != std::string::npos);
}

FBR_TEST(project_save_load_and_backup_recovery) {
    fs::path dir = testDir("save_load");
    fs::path fbr = dir / "demo.fbr";
    Project project = makeDefaultProject("Saved Project");
    Scene& scene = project.scenes[0];
    scene.layers[0].spans[0].objects.push_back(makeBox(10, 20, 30, 40, "Box"));

    std::string error;
    REQUIRE(projectio::saveProject(project, fbr, &error));

    auto loaded = projectio::loadProject(fbr);
    if (!loaded.ok) std::cerr << loaded.error << "\n";
    REQUIRE(loaded.ok);
    CHECK_EQ(loaded.project.meta.name, std::string("Saved Project"));
    CHECK_EQ(loaded.assetRoot, projectio::assetRootFor(fbr));
    CHECK_EQ(loaded.project.scenes[0].layers[0].spans[0].objects.size(), static_cast<std::size_t>(1));

    // Second save keeps the first as a backup; then corrupt the main file.
    project.meta.name = "Second Version";
    REQUIRE(projectio::saveProject(project, fbr, &error));
    REQUIRE(fs::exists(projectio::backupPathFor(fbr)));
    writeRaw(fbr, "{ this is not valid json");
    auto recovered = projectio::loadProject(fbr);
    CHECK(recovered.ok);
    CHECK(recovered.loadedFromBackup);
    CHECK_EQ(recovered.project.meta.name, std::string("Saved Project"));
    bool backupNotice = false;
    for (const auto& issue : recovered.issues) {
        if (issue.code == "loaded_from_backup") backupNotice = true;
    }
    CHECK(backupNotice);

    // Atomic save leaves no temporary file behind.
    CHECK(!fs::exists(fbr.string() + ".tmp"));
}

FBR_TEST(project_autosave_detection) {
    fs::path dir = testDir("autosave");
    fs::path fbr = dir / "anim.fbr";
    Project project = makeDefaultProject("Autosave");
    std::string error;
    REQUIRE(projectio::saveProject(project, fbr, &error));
    CHECK(!projectio::findRecoverableAutosave(fbr).has_value());

    fs::path autosave = projectio::autosavePathFor(fbr);
    project.meta.name = "Recovered Draft";
    REQUIRE(projectio::saveProject(project, autosave, &error));
    // Make the autosave newer than the project file regardless of file system timestamp resolution.
    fs::last_write_time(autosave, fs::last_write_time(fbr) + std::chrono::seconds(10));
    auto found = projectio::findRecoverableAutosave(fbr);
    REQUIRE(found.has_value());
    CHECK_EQ(*found, autosave);
    auto loaded = projectio::loadProject(autosave);
    REQUIRE(loaded.ok);
    CHECK_EQ(loaded.project.meta.name, std::string("Recovered Draft"));
}

FBR_TEST(project_assets_and_package) {
    fs::path dir = testDir("package");
    fs::path fbr = dir / "game.fbr";
    Project project = makeDefaultProject("Game");
    fs::path assetRoot = projectio::assetRootFor(fbr);
    std::vector<std::uint8_t> pngBytes = {0x89, 'P', 'N', 'G', 1, 2, 3, 4};
    REQUIRE(fileutil::ensureDirectory(assetRoot / "images"));
    REQUIRE(fileutil::writeBinaryAtomic(assetRoot / "images" / "hero.png", pngBytes.data(), pngBytes.size()));

    Asset asset;
    asset.id = ids::generate("asset");
    asset.name = "hero.png";
    asset.type = AssetType::Image;
    asset.path = "images/hero.png";
    asset.width = 16;
    asset.height = 16;
    project.assets.push_back(asset);

    Object instance = factory::createBitmap(asset.id, 16, 16, {100, 100}, "HeroImage");
    project.scenes[0].layers[0].spans[0].objects.push_back(instance);

    std::string error;
    REQUIRE(projectio::saveProject(project, fbr, &error));
    auto loaded = projectio::loadProject(fbr);
    REQUIRE(loaded.ok);
    CHECK(!loaded.issues.empty() == false); // asset exists, so loading produces no issues
    bool missing = false;
    for (const auto& issue : loaded.issues) {
        if (issue.code == "missing_asset_file") missing = true;
    }
    CHECK(!missing);

    // Missing asset file produces a warning on load, and an error for packaging.
    fs::path pkg = dir / "game.fbrpkg";
    REQUIRE(projectio::packageProject(project, fbr, pkg, &error));
    auto entries = readZip(pkg, &error);
    REQUIRE(entries.has_value());
    bool hasManifest = false, hasProject = false, hasAsset = false;
    for (const auto& entry : *entries) {
        if (entry.name == "manifest.json") hasManifest = true;
        if (entry.name == "project.fbr") hasProject = true;
        if (entry.name == "assets/images/hero.png") {
            hasAsset = true;
            CHECK(entry.data == pngBytes);
        }
    }
    CHECK(hasManifest);
    CHECK(hasProject);
    CHECK(hasAsset);

    // Unpack into a different folder and load it.
    fs::path unpackedDir = dir / "unpacked";
    fs::path unpackedFbr = unpackedDir / "restored.fbr";
    REQUIRE(projectio::unpackPackage(pkg, unpackedFbr, &error));
    auto restored = projectio::loadProject(unpackedFbr);
    REQUIRE(restored.ok);
    CHECK_EQ(restored.project.meta.name, std::string("Game"));
    auto assetBytes = fileutil::readBinary(projectio::assetRootFor(unpackedFbr) / "images" / "hero.png");
    REQUIRE(assetBytes.has_value());
    CHECK(*assetBytes == pngBytes);

    // Delete the original asset: load warns, packaging fails.
    fs::remove(assetRoot / "images" / "hero.png");
    auto withMissing = projectio::loadProject(fbr);
    CHECK(withMissing.ok);
    bool missingWarning = false;
    for (const auto& issue : withMissing.issues) {
        if (issue.code == "missing_asset_file" && issue.severity == Issue::Severity::Warning) missingWarning = true;
    }
    CHECK(missingWarning);
    fs::path badPkg = dir / "broken.fbrpkg";
    error.clear();
    CHECK(!projectio::packageProject(project, fbr, badPkg, &error));
    CHECK(error.find("missing") != std::string::npos);
    CHECK(!fs::exists(badPkg));

    // Unsafe package entries are rejected during extraction.
    ZipEntry evil{"assets/../../evil.txt", {'x'}};
    ZipEntry evilManifest{"manifest.json", {'{', '"', 'f', 'o', 'r', 'm', 'a', 't', '"', ':', '"', 'f', 'l', 'a', 's', 'h', 'r', 'e', 'b', 'o', 'r', 'n', '.', 'p', 'a', 'c', 'k', 'a', 'g', 'e', '"', '}'}};
    ZipEntry projectEntry{"project.fbr", {'{', '}'}};
    fs::path evilPkg = dir / "evil.fbrpkg";
    REQUIRE(writeZip(evilPkg, {evilManifest, projectEntry, evil}, &error));
    CHECK(!projectio::unpackPackage(evilPkg, dir / "evil" / "x.fbr", &error));
}

FBR_TEST(types_and_colors) {
    CHECK(Color::fromHex("#ff8000") == Color::fromRGBA8(255, 128, 0, 255));
    CHECK(Color::fromHex("#f80").toHex() == std::string("#ff8800"));
    Color half = Color::fromHex("#11223380");
    CHECK_NEAR(half.a, 128.0 / 255.0, 1e-9);
    CHECK_EQ(half.toHex(), std::string("#11223380"));
    CHECK(Color::fromHex("nope", Color::fromHex("#123456")).toHex() == std::string("#123456"));
    CHECK_NEAR(lerpAngle(350.0, 10.0, 0.5), 0.0, 1e-9);
    CHECK_NEAR(lerpAngle(10.0, 350.0, 0.5), 0.0, 1e-9);
    CHECK_NEAR(lerpAngle(0.0, 90.0, 0.5), 45.0, 1e-9);

    Transform parent;
    parent.x = 100;
    parent.y = 50;
    parent.rotation = 90;
    parent.scaleX = 2;
    parent.scaleY = 2;
    Transform child;
    child.x = 10;
    child.y = 0;
    Transform combined = composeTransform(parent, child);
    Point p = transformPoint(combined, {0, 0});
    CHECK_NEAR(p.x, 100.0, 1e-6);
    CHECK_NEAR(p.y, 70.0, 1e-6);
    Point back = inverseTransformPoint(combined, p);
    CHECK_NEAR(back.x, 0.0, 1e-6);
    CHECK_NEAR(back.y, 0.0, 1e-6);

    Rect a{0, 0, 10, 10};
    Rect b{5, 5, 10, 10};
    CHECK(a.intersects(b));
    Rect u = a.united(b);
    CHECK_EQ(u.width, 15.0);
    CHECK_EQ(u.height, 15.0);
    CHECK(u.contains({5, 5}));
    CHECK(!u.contains({100, 100}));
}

FBR_TEST_MAIN("fbr_core tests")
