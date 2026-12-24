#include "flashreborn/document/Document.h"

#include "flashreborn/core/FileUtil.h"
#include "flashreborn/core/Uuid.h"

#include <algorithm>
#include <set>

namespace fbr {

std::string toString(ObjectType value) {
    switch (value) {
    case ObjectType::Shape: return "shape";
    case ObjectType::Text: return "text";
    case ObjectType::Bitmap: return "bitmap";
    case ObjectType::Instance: return "instance";
    case ObjectType::Group: return "group";
    }
    return "shape";
}

std::string toString(FillType value) {
    switch (value) {
    case FillType::None: return "none";
    case FillType::Solid: return "solid";
    case FillType::LinearGradient: return "linearGradient";
    case FillType::RadialGradient: return "radialGradient";
    }
    return "solid";
}

std::string toString(StrokeCap value) {
    switch (value) {
    case StrokeCap::Butt: return "butt";
    case StrokeCap::Round: return "round";
    case StrokeCap::Square: return "square";
    }
    return "round";
}

std::string toString(StrokeJoin value) {
    switch (value) {
    case StrokeJoin::Miter: return "miter";
    case StrokeJoin::Round: return "round";
    case StrokeJoin::Bevel: return "bevel";
    }
    return "round";
}

std::string toString(TextAlign value) {
    switch (value) {
    case TextAlign::Left: return "left";
    case TextAlign::Center: return "center";
    case TextAlign::Right: return "right";
    }
    return "left";
}

std::string toString(SymbolType value) {
    switch (value) {
    case SymbolType::Graphic: return "graphic";
    case SymbolType::MovieClip: return "movieClip";
    case SymbolType::Button: return "button";
    }
    return "graphic";
}

std::string toString(TweenType value) {
    switch (value) {
    case TweenType::None: return "none";
    case TweenType::Motion: return "motion";
    }
    return "none";
}

std::string toString(EasingType value) {
    switch (value) {
    case EasingType::Linear: return "linear";
    case EasingType::EaseIn: return "easeIn";
    case EasingType::EaseOut: return "easeOut";
    case EasingType::EaseInOut: return "easeInOut";
    case EasingType::Custom: return "custom";
    }
    return "linear";
}

std::string toString(AssetType value) {
    switch (value) {
    case AssetType::Image: return "image";
    case AssetType::Audio: return "audio";
    case AssetType::Font: return "font";
    case AssetType::Other: return "other";
    }
    return "image";
}

std::string toString(ScriptLanguage value) {
    switch (value) {
    case ScriptLanguage::Haxe: return "haxe";
    case ScriptLanguage::Luau: return "luau";
    }
    return "haxe";
}

std::string toString(VisualScriptKind kind) {
    switch (kind) {
    case VisualScriptKind::EventSheet: return "eventSheet";
    case VisualScriptKind::Blocks: return "blocks";
    case VisualScriptKind::Nodes: return "nodes";
    }
    return "eventSheet";
}

ObjectType objectTypeFromString(const std::string& value, ObjectType fallback) {
    if (value == "shape") return ObjectType::Shape;
    if (value == "text") return ObjectType::Text;
    if (value == "bitmap") return ObjectType::Bitmap;
    if (value == "instance") return ObjectType::Instance;
    if (value == "group") return ObjectType::Group;
    return fallback;
}

FillType fillTypeFromString(const std::string& value, FillType fallback) {
    if (value == "none") return FillType::None;
    if (value == "solid") return FillType::Solid;
    if (value == "linearGradient") return FillType::LinearGradient;
    if (value == "radialGradient") return FillType::RadialGradient;
    return fallback;
}

StrokeCap strokeCapFromString(const std::string& value, StrokeCap fallback) {
    if (value == "butt") return StrokeCap::Butt;
    if (value == "round") return StrokeCap::Round;
    if (value == "square") return StrokeCap::Square;
    return fallback;
}

StrokeJoin strokeJoinFromString(const std::string& value, StrokeJoin fallback) {
    if (value == "miter") return StrokeJoin::Miter;
    if (value == "round") return StrokeJoin::Round;
    if (value == "bevel") return StrokeJoin::Bevel;
    return fallback;
}

TextAlign textAlignFromString(const std::string& value, TextAlign fallback) {
    if (value == "left") return TextAlign::Left;
    if (value == "center") return TextAlign::Center;
    if (value == "right") return TextAlign::Right;
    return fallback;
}

SymbolType symbolTypeFromString(const std::string& value, SymbolType fallback) {
    if (value == "graphic") return SymbolType::Graphic;
    if (value == "movieClip") return SymbolType::MovieClip;
    if (value == "button") return SymbolType::Button;
    return fallback;
}

TweenType tweenTypeFromString(const std::string& value, TweenType fallback) {
    if (value == "none") return TweenType::None;
    if (value == "motion") return TweenType::Motion;
    return fallback;
}

EasingType easingTypeFromString(const std::string& value, EasingType fallback) {
    if (value == "linear") return EasingType::Linear;
    if (value == "easeIn") return EasingType::EaseIn;
    if (value == "easeOut") return EasingType::EaseOut;
    if (value == "easeInOut") return EasingType::EaseInOut;
    if (value == "custom") return EasingType::Custom;
    return fallback;
}

AssetType assetTypeFromString(const std::string& value, AssetType fallback) {
    if (value == "image") return AssetType::Image;
    if (value == "audio") return AssetType::Audio;
    if (value == "font") return AssetType::Font;
    if (value == "other") return AssetType::Other;
    return fallback;
}

ScriptLanguage scriptLanguageFromString(const std::string& value, ScriptLanguage fallback) {
    if (value == "haxe") return ScriptLanguage::Haxe;
    if (value == "luau") return ScriptLanguage::Luau;
    return fallback;
}

VisualScriptKind visualScriptKindFromString(const std::string& value, VisualScriptKind fallback) {
    if (value == "eventSheet") return VisualScriptKind::EventSheet;
    if (value == "blocks") return VisualScriptKind::Blocks;
    if (value == "nodes") return VisualScriptKind::Nodes;
    return fallback;
}

Project makeDefaultProject(const std::string& name, double width, double height) {
    Project project;
    project.schemaVersion = kCurrentSchemaVersion;
    project.meta.id = ids::generate("proj");
    project.meta.name = name;
    project.meta.createdAt = fileutil::timestampNow();
    project.meta.modifiedAt = project.meta.createdAt;
    project.frameRate = 24.0;

    Scene scene;
    scene.id = ids::generate("scene");
    scene.name = "Scene 1";
    scene.width = width;
    scene.height = height;
    scene.background = Color::fromHex("#ffffff");

    Layer layer;
    layer.id = ids::generate("layer");
    layer.name = "Layer 1";
    FrameSpan span;
    span.start = 0;
    span.length = 1;
    layer.spans.push_back(span);
    scene.layers.push_back(layer);

    project.scenes.push_back(scene);
    project.runtime.entrySceneId = scene.id;

    auto addTarget = [&](const std::string& id, const std::string& targetName, const std::string& platform,
                         const std::string& arch, bool enabled) {
        ExportTarget target;
        target.id = id;
        target.name = targetName;
        target.platform = platform;
        target.architecture = arch;
        target.enabled = enabled;
        project.exportConfig.targets.push_back(target);
    };
    addTarget("windows-x86_64", "Windows x86_64", "windows", "x86_64", true);
    addTarget("linux-x86_64", "Linux x86_64", "linux", "x86_64", true);
    addTarget("linux-aarch64", "Linux aarch64", "linux", "arm64", true);
    addTarget("macos-x86_64", "macOS x86_64", "macos", "x86_64", true);
    addTarget("macos-arm64", "macOS arm64", "macos", "arm64", true);
    addTarget("web", "Web (HTML5)", "web", "any", true);
    addTarget("android-arm64", "Android arm64", "android", "arm64", false);
    addTarget("ios-arm64", "iOS arm64", "ios", "arm64", false);
    project.exportConfig.defaultTargetId = "linux-x86_64";
    return project;
}

Scene* findScene(Project& project, const std::string& id) {
    for (auto& scene : project.scenes) {
        if (scene.id == id) return &scene;
    }
    return nullptr;
}

const Scene* findScene(const Project& project, const std::string& id) {
    for (const auto& scene : project.scenes) {
        if (scene.id == id) return &scene;
    }
    return nullptr;
}

int sceneIndex(const Project& project, const std::string& id) {
    for (std::size_t i = 0; i < project.scenes.size(); ++i) {
        if (project.scenes[i].id == id) return static_cast<int>(i);
    }
    return -1;
}

Symbol* findSymbol(Project& project, const std::string& id) {
    for (auto& symbol : project.symbols) {
        if (symbol.id == id) return &symbol;
    }
    return nullptr;
}

const Symbol* findSymbol(const Project& project, const std::string& id) {
    for (const auto& symbol : project.symbols) {
        if (symbol.id == id) return &symbol;
    }
    return nullptr;
}

Asset* findAsset(Project& project, const std::string& id) {
    for (auto& asset : project.assets) {
        if (asset.id == id) return &asset;
    }
    return nullptr;
}

const Asset* findAsset(const Project& project, const std::string& id) {
    for (const auto& asset : project.assets) {
        if (asset.id == id) return &asset;
    }
    return nullptr;
}

ScriptFile* findScript(Project& project, const std::string& id) {
    for (auto& script : project.scripts) {
        if (script.id == id) return &script;
    }
    return nullptr;
}

const ScriptFile* findScript(const Project& project, const std::string& id) {
    for (const auto& script : project.scripts) {
        if (script.id == id) return &script;
    }
    return nullptr;
}

VisualScript* findVisualScript(Project& project, const std::string& id) {
    for (auto& script : project.visualScripts) {
        if (script.id == id) return &script;
    }
    return nullptr;
}

const VisualScript* findVisualScript(const Project& project, const std::string& id) {
    for (const auto& script : project.visualScripts) {
        if (script.id == id) return &script;
    }
    return nullptr;
}

std::string uniqueName(const std::vector<std::string>& existing, const std::string& base) {
    std::set<std::string> taken(existing.begin(), existing.end());
    if (taken.find(base) == taken.end()) return base;
    for (int i = 2; i < 100000; ++i) {
        std::string candidate = base + " " + std::to_string(i);
        if (taken.find(candidate) == taken.end()) return candidate;
    }
    return base + " " + std::to_string(existing.size() + 1);
}

} // namespace fbr
