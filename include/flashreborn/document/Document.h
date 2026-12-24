#pragma once

#include "flashreborn/core/Types.h"
#include "flashreborn/document/VisualScript.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace fbr {

// ---- Enumerations -----------------------------------------------------------

enum class ObjectType { Shape, Text, Bitmap, Instance, Group };
enum class FillType { None, Solid, LinearGradient, RadialGradient };
enum class StrokeCap { Butt, Round, Square };
enum class StrokeJoin { Miter, Round, Bevel };
enum class TextAlign { Left, Center, Right };
enum class SymbolType { Graphic, MovieClip, Button };
enum class TweenType { None, Motion };
enum class EasingType { Linear, EaseIn, EaseOut, EaseInOut, Custom };
enum class AssetType { Image, Audio, Font, Other };
enum class ScriptLanguage { Haxe, Luau };

std::string toString(ObjectType value);
std::string toString(FillType value);
std::string toString(StrokeCap value);
std::string toString(StrokeJoin value);
std::string toString(TextAlign value);
std::string toString(SymbolType value);
std::string toString(TweenType value);
std::string toString(EasingType value);
std::string toString(AssetType value);
std::string toString(ScriptLanguage value);

ObjectType objectTypeFromString(const std::string& value, ObjectType fallback = ObjectType::Shape);
FillType fillTypeFromString(const std::string& value, FillType fallback = FillType::Solid);
StrokeCap strokeCapFromString(const std::string& value, StrokeCap fallback = StrokeCap::Round);
StrokeJoin strokeJoinFromString(const std::string& value, StrokeJoin fallback = StrokeJoin::Round);
TextAlign textAlignFromString(const std::string& value, TextAlign fallback = TextAlign::Left);
SymbolType symbolTypeFromString(const std::string& value, SymbolType fallback = SymbolType::Graphic);
TweenType tweenTypeFromString(const std::string& value, TweenType fallback = TweenType::None);
EasingType easingTypeFromString(const std::string& value, EasingType fallback = EasingType::Linear);
AssetType assetTypeFromString(const std::string& value, AssetType fallback = AssetType::Image);
ScriptLanguage scriptLanguageFromString(const std::string& value, ScriptLanguage fallback = ScriptLanguage::Haxe);

// ---- Styles and geometry ----------------------------------------------------

struct FillStyle {
    FillType type = FillType::Solid;
    Color color = Color::fromHex("#4a90d9");
    Color color2 = Color::fromHex("#1f4e79");
    double angle = 45.0; // gradient direction in degrees
};

struct StrokeStyle {
    bool enabled = true;
    Color color = Color::fromHex("#1c1c1c");
    double width = 1.0;
    StrokeCap cap = StrokeCap::Round;
    StrokeJoin join = StrokeJoin::Round;
};

// A node on a vector path. Handles are stored in the same local coordinate space
// as the anchor and are absolute positions, not offsets.
struct PathNode {
    double x = 0.0;
    double y = 0.0;
    double inX = 0.0;
    double inY = 0.0;
    double outX = 0.0;
    double outY = 0.0;
    bool hasIn = false;
    bool hasOut = false;
};

struct SubPath {
    std::vector<PathNode> nodes;
    bool closed = false;
};

struct VectorPath {
    std::vector<SubPath> subpaths;
};

struct TextStyle {
    std::string content = "Text";
    std::string fontFamily = "DejaVu Sans";
    double fontSize = 24.0;
    bool bold = false;
    bool italic = false;
    TextAlign align = TextAlign::Left;
    Color color = Color::fromHex("#e8e8e8");
    double letterSpacing = 0.0;
    double boxWidth = 200.0;
    double boxHeight = 60.0;
};

// ---- Objects ----------------------------------------------------------------

struct Object {
    std::string id;
    std::string name;
    ObjectType type = ObjectType::Shape;
    Transform transform; // x and y are the object's position in parent space
    bool locked = false;

    // Shape
    std::vector<VectorPath> paths;
    FillStyle fill;
    StrokeStyle stroke;

    // Text
    TextStyle text;

    // Bitmap
    std::string assetId;
    double width = 0.0;  // natural size for bitmaps, fallback size for instances/groups
    double height = 0.0;

    // Symbol instance
    std::string symbolId;
    std::string instanceName;

    // Group (children are in the group's local space)
    std::vector<Object> children;
};

// ---- Timeline ---------------------------------------------------------------

struct Tween {
    TweenType type = TweenType::None;
    EasingType easing = EasingType::EaseInOut;
    double x1 = 0.42;
    double y1 = 0.0;
    double x2 = 0.58;
    double y2 = 1.0;
};

// A keyframe and the frames it covers. Spans in a layer are sorted and contiguous
// starting at frame 0. A tween interpolates this span's objects toward the objects
// of the next span, matching objects by id.
struct FrameSpan {
    int start = 0;
    int length = 1;
    std::string label;
    std::vector<Object> objects;
    Tween tween;

    int end() const { return start + length; } // exclusive
    bool contains(int frame) const { return frame >= start && frame < start + length; }
};

struct Layer {
    std::string id;
    std::string name = "Layer";
    bool visible = true;
    bool locked = false;
    std::vector<FrameSpan> spans;
};

// ---- Scenes, symbols, assets, scripts ---------------------------------------

struct Guide {
    bool vertical = true;
    double position = 0.0;
};

struct Scene {
    std::string id;
    std::string name = "Scene 1";
    double width = 550.0;
    double height = 400.0;
    Color background = Color::fromHex("#ffffff");
    std::vector<Layer> layers;
    std::vector<Guide> guides;
    std::string scriptId; // optional scene-level script
};

struct Symbol {
    std::string id;
    std::string name = "Symbol";
    SymbolType type = SymbolType::Graphic;
    double width = 100.0; // fallback size when the symbol has no visible content
    double height = 100.0;
    std::vector<Layer> layers;
};

struct Asset {
    std::string id;
    std::string name;
    AssetType type = AssetType::Image;
    std::string path; // relative to the project asset root, e.g. "images/hero.png"
    double width = 0.0;
    double height = 0.0;
    double duration = 0.0;
};

struct ScriptFile {
    std::string id;
    std::string name = "Script.hx";
    ScriptLanguage language = ScriptLanguage::Haxe;
    std::string source;
    std::string targetObjectId; // optional; empty means global
    std::string sceneId;        // optional scene scope
};

struct RuntimeConfig {
    std::string backend = "haxe-flixel";
    std::string entrySceneId;
    double viewportWidth = 0.0;  // 0 means use the scene size
    double viewportHeight = 0.0;
    std::string windowTitle;
};

struct ExportTarget {
    std::string id;
    std::string name;
    std::string platform;     // windows | linux | macos | web | android | ios
    std::string architecture; // x86_64 | arm64 | universal | any
    bool enabled = false;
    std::map<std::string, std::string> settings;
};

struct ExportConfig {
    std::string defaultTargetId;
    std::vector<ExportTarget> targets;
};

struct ProjectMeta {
    std::string id;
    std::string name = "Untitled";
    std::string author;
    std::string description;
    std::string createdAt;
    std::string modifiedAt;
};

struct Project {
    std::string format = "flashreborn";
    int schemaVersion = 1;
    ProjectMeta meta;
    double frameRate = 24.0;
    std::vector<Scene> scenes;
    std::vector<Symbol> symbols;
    std::vector<Asset> assets;
    std::vector<ScriptFile> scripts;
    std::vector<VisualScript> visualScripts;
    RuntimeConfig runtime;
    ExportConfig exportConfig;
};

// ---- Project helpers --------------------------------------------------------

constexpr int kCurrentSchemaVersion = 1;

Project makeDefaultProject(const std::string& name = "Untitled", double width = 550.0, double height = 400.0);

Scene* findScene(Project& project, const std::string& id);
const Scene* findScene(const Project& project, const std::string& id);
int sceneIndex(const Project& project, const std::string& id);

Symbol* findSymbol(Project& project, const std::string& id);
const Symbol* findSymbol(const Project& project, const std::string& id);

Asset* findAsset(Project& project, const std::string& id);
const Asset* findAsset(const Project& project, const std::string& id);

ScriptFile* findScript(Project& project, const std::string& id);
const ScriptFile* findScript(const Project& project, const std::string& id);

VisualScript* findVisualScript(Project& project, const std::string& id);
const VisualScript* findVisualScript(const Project& project, const std::string& id);

// Returns "base", "base 2", "base 3", ... avoiding names already in use.
std::string uniqueName(const std::vector<std::string>& existing, const std::string& base);

} // namespace fbr
