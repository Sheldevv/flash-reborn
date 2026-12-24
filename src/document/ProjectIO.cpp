#include "flashreborn/document/ProjectIO.h"

#include "flashreborn/core/FileUtil.h"
#include "flashreborn/core/Zip.h"

#include <algorithm>
#include <chrono>
#include <set>
#include <cstdint>

namespace fbr {

void ValidationResult::add(Issue::Severity severity, const std::string& code, const std::string& message,
                           const std::string& path) {
    issues.push_back(Issue{severity, code, message, path});
}

bool ValidationResult::hasErrors() const {
    for (const auto& issue : issues) {
        if (issue.severity == Issue::Severity::Error) return true;
    }
    return false;
}

bool ValidationResult::hasWarnings() const {
    for (const auto& issue : issues) {
        if (issue.severity == Issue::Severity::Warning) return true;
    }
    return false;
}

std::string ValidationResult::summary() const {
    std::string text;
    for (const auto& issue : issues) {
        if (!text.empty()) text += "\n";
        text += issue.severity == Issue::Severity::Error ? "error: " : "warning: ";
        text += issue.message;
        if (!issue.path.empty()) text += " [" + issue.path + "]";
    }
    return text;
}

namespace projectio {

namespace {

constexpr const char* kFormat = "flashreborn";

std::string str(const Json& j, const std::string& key, const std::string& fallback = std::string()) {
    return j.value(key).isString() ? j.value(key).toString() : fallback;
}

double num(const Json& j, const std::string& key, double fallback) {
    return j.value(key).isNumber() ? j.value(key).toNumber() : fallback;
}

bool boolean(const Json& j, const std::string& key, bool fallback) {
    return j.value(key).isBool() ? j.value(key).toBool() : fallback;
}

Json colorToJson(const Color& c) { return Json(c.toHex()); }

Color colorFromJson(const Json& j, const Color& fallback) {
    if (j.isString()) return Color::fromHex(j.toString(), fallback);
    return fallback;
}

Json transformToJson(const Transform& t) {
    Json j = Json::object();
    j["x"] = t.x;
    j["y"] = t.y;
    j["rotation"] = t.rotation;
    j["scaleX"] = t.scaleX;
    j["scaleY"] = t.scaleY;
    j["alpha"] = t.alpha;
    return j;
}

Transform transformFromJson(const Json& j) {
    Transform t;
    t.x = num(j, "x", 0.0);
    t.y = num(j, "y", 0.0);
    t.rotation = num(j, "rotation", 0.0);
    t.scaleX = num(j, "scaleX", 1.0);
    t.scaleY = num(j, "scaleY", 1.0);
    t.alpha = num(j, "alpha", 1.0);
    return t;
}

Json pathsToJson(const std::vector<VectorPath>& paths) {
    Json arr = Json::array();
    for (const auto& path : paths) {
        Json pj = Json::object();
        Json subs = Json::array();
        for (const auto& sub : path.subpaths) {
            Json sj = Json::object();
            sj["closed"] = sub.closed;
            Json nodes = Json::array();
            for (const auto& node : sub.nodes) {
                Json nj = Json::object();
                nj["x"] = node.x;
                nj["y"] = node.y;
                if (node.hasIn) {
                    nj["inX"] = node.inX;
                    nj["inY"] = node.inY;
                }
                if (node.hasOut) {
                    nj["outX"] = node.outX;
                    nj["outY"] = node.outY;
                }
                nodes.push(std::move(nj));
            }
            sj["nodes"] = std::move(nodes);
            subs.push(std::move(sj));
        }
        pj["subpaths"] = std::move(subs);
        arr.push(std::move(pj));
    }
    return arr;
}

std::vector<VectorPath> pathsFromJson(const Json& j) {
    std::vector<VectorPath> paths;
    for (const auto& pj : j.items()) {
        VectorPath path;
        for (const auto& sj : pj.value("subpaths").items()) {
            SubPath sub;
            sub.closed = boolean(sj, "closed", false);
            for (const auto& nj : sj.value("nodes").items()) {
                PathNode node;
                node.x = num(nj, "x", 0.0);
                node.y = num(nj, "y", 0.0);
                node.hasIn = nj.contains("inX") || nj.contains("inY");
                node.hasOut = nj.contains("outX") || nj.contains("outY");
                node.inX = num(nj, "inX", node.x);
                node.inY = num(nj, "inY", node.y);
                node.outX = num(nj, "outX", node.x);
                node.outY = num(nj, "outY", node.y);
                sub.nodes.push_back(node);
            }
            path.subpaths.push_back(std::move(sub));
        }
        paths.push_back(std::move(path));
    }
    return paths;
}

Json fillToJson(const FillStyle& f) {
    Json j = Json::object();
    j["type"] = toString(f.type);
    j["color"] = colorToJson(f.color);
    j["color2"] = colorToJson(f.color2);
    j["angle"] = f.angle;
    return j;
}

FillStyle fillFromJson(const Json& j) {
    FillStyle f;
    f.type = fillTypeFromString(str(j, "type", "solid"), FillType::Solid);
    f.color = colorFromJson(j.value("color"), f.color);
    f.color2 = colorFromJson(j.value("color2"), f.color2);
    f.angle = num(j, "angle", f.angle);
    return f;
}

Json strokeToJson(const StrokeStyle& s) {
    Json j = Json::object();
    j["enabled"] = s.enabled;
    j["color"] = colorToJson(s.color);
    j["width"] = s.width;
    j["cap"] = toString(s.cap);
    j["join"] = toString(s.join);
    return j;
}

StrokeStyle strokeFromJson(const Json& j) {
    StrokeStyle s;
    s.enabled = boolean(j, "enabled", true);
    s.color = colorFromJson(j.value("color"), s.color);
    s.width = num(j, "width", s.width);
    s.cap = strokeCapFromString(str(j, "cap", "round"), s.cap);
    s.join = strokeJoinFromString(str(j, "join", "round"), s.join);
    return s;
}

Json textToJson(const TextStyle& t) {
    Json j = Json::object();
    j["content"] = t.content;
    j["fontFamily"] = t.fontFamily;
    j["fontSize"] = t.fontSize;
    j["bold"] = t.bold;
    j["italic"] = t.italic;
    j["align"] = toString(t.align);
    j["color"] = colorToJson(t.color);
    j["letterSpacing"] = t.letterSpacing;
    j["boxWidth"] = t.boxWidth;
    j["boxHeight"] = t.boxHeight;
    return j;
}

TextStyle textFromJson(const Json& j) {
    TextStyle t;
    t.content = str(j, "content", t.content);
    t.fontFamily = str(j, "fontFamily", t.fontFamily);
    t.fontSize = num(j, "fontSize", t.fontSize);
    t.bold = boolean(j, "bold", t.bold);
    t.italic = boolean(j, "italic", t.italic);
    t.align = textAlignFromString(str(j, "align", "left"), t.align);
    t.color = colorFromJson(j.value("color"), t.color);
    t.letterSpacing = num(j, "letterSpacing", t.letterSpacing);
    t.boxWidth = num(j, "boxWidth", t.boxWidth);
    t.boxHeight = num(j, "boxHeight", t.boxHeight);
    return t;
}

Json tweenToJson(const Tween& t) {
    Json j = Json::object();
    j["type"] = toString(t.type);
    j["easing"] = toString(t.easing);
    if (t.easing == EasingType::Custom) {
        Json curve = Json::array();
        curve.push(t.x1);
        curve.push(t.y1);
        curve.push(t.x2);
        curve.push(t.y2);
        j["curve"] = std::move(curve);
    }
    return j;
}

Tween tweenFromJson(const Json& j) {
    Tween t;
    t.type = tweenTypeFromString(str(j, "type", "none"), TweenType::None);
    t.easing = easingTypeFromString(str(j, "easing", "easeInOut"), t.easing);
    const Json& curve = j.value("curve");
    if (curve.isArray() && curve.size() == 4) {
        t.x1 = curve.at(0).toNumber(t.x1);
        t.y1 = curve.at(1).toNumber(t.y1);
        t.x2 = curve.at(2).toNumber(t.x2);
        t.y2 = curve.at(3).toNumber(t.y2);
    }
    return t;
}

Json objectToJson(const Object& o) {
    Json j = Json::object();
    j["id"] = o.id;
    j["name"] = o.name;
    j["type"] = toString(o.type);
    j["transform"] = transformToJson(o.transform);
    if (o.locked) j["locked"] = true;
    switch (o.type) {
    case ObjectType::Shape:
        j["paths"] = pathsToJson(o.paths);
        j["fill"] = fillToJson(o.fill);
        j["stroke"] = strokeToJson(o.stroke);
        break;
    case ObjectType::Text:
        j["text"] = textToJson(o.text);
        break;
    case ObjectType::Bitmap:
        j["assetId"] = o.assetId;
        j["width"] = o.width;
        j["height"] = o.height;
        break;
    case ObjectType::Instance:
        j["symbolId"] = o.symbolId;
        j["instanceName"] = o.instanceName;
        j["width"] = o.width;
        j["height"] = o.height;
        break;
    case ObjectType::Group: {
        Json children = Json::array();
        for (const auto& child : o.children) children.push(objectToJson(child));
        j["children"] = std::move(children);
        break;
    }
    }
    return j;
}

Object objectFromJson(const Json& j) {
    Object o;
    o.id = str(j, "id");
    o.name = str(j, "name", "Object");
    o.type = objectTypeFromString(str(j, "type", "shape"), ObjectType::Shape);
    o.transform = transformFromJson(j.value("transform"));
    o.locked = boolean(j, "locked", false);
    switch (o.type) {
    case ObjectType::Shape:
        o.paths = pathsFromJson(j.value("paths"));
        o.fill = fillFromJson(j.value("fill"));
        o.stroke = strokeFromJson(j.value("stroke"));
        break;
    case ObjectType::Text:
        o.text = textFromJson(j.value("text"));
        break;
    case ObjectType::Bitmap:
        o.assetId = str(j, "assetId");
        o.width = num(j, "width", 0.0);
        o.height = num(j, "height", 0.0);
        break;
    case ObjectType::Instance:
        o.symbolId = str(j, "symbolId");
        o.instanceName = str(j, "instanceName");
        o.width = num(j, "width", 0.0);
        o.height = num(j, "height", 0.0);
        break;
    case ObjectType::Group:
        for (const auto& cj : j.value("children").items()) o.children.push_back(objectFromJson(cj));
        break;
    }
    return o;
}

Json layersToJson(const std::vector<Layer>& layers) {
    Json arr = Json::array();
    for (const auto& layer : layers) {
        Json lj = Json::object();
        lj["id"] = layer.id;
        lj["name"] = layer.name;
        lj["visible"] = layer.visible;
        lj["locked"] = layer.locked;
        Json spans = Json::array();
        for (const auto& span : layer.spans) {
            Json sj = Json::object();
            sj["start"] = span.start;
            sj["length"] = span.length;
            if (!span.label.empty()) sj["label"] = span.label;
            sj["tween"] = tweenToJson(span.tween);
            Json objects = Json::array();
            for (const auto& object : span.objects) objects.push(objectToJson(object));
            sj["objects"] = std::move(objects);
            spans.push(std::move(sj));
        }
        lj["spans"] = std::move(spans);
        arr.push(std::move(lj));
    }
    return arr;
}

std::vector<Layer> layersFromJson(const Json& j) {
    std::vector<Layer> layers;
    for (const auto& lj : j.items()) {
        Layer layer;
        layer.id = str(lj, "id");
        layer.name = str(lj, "name", "Layer");
        layer.visible = boolean(lj, "visible", true);
        layer.locked = boolean(lj, "locked", false);
        for (const auto& sj : lj.value("spans").items()) {
            FrameSpan span;
            span.start = lj.value("spans").isArray() ? static_cast<int>(num(sj, "start", 0.0)) : 0;
            span.length = std::max(1, static_cast<int>(num(sj, "length", 1.0)));
            span.label = str(sj, "label");
            span.tween = tweenFromJson(sj.value("tween"));
            for (const auto& oj : sj.value("objects").items()) span.objects.push_back(objectFromJson(oj));
            layer.spans.push_back(std::move(span));
        }
        layers.push_back(std::move(layer));
    }
    return layers;
}

Json variablesToJson(const std::vector<VariableDef>& vars) {
    Json arr = Json::array();
    for (const auto& v : vars) {
        Json vj = Json::object();
        vj["name"] = v.name;
        vj["initial"] = v.initial;
        arr.push(std::move(vj));
    }
    return arr;
}

std::vector<VariableDef> variablesFromJson(const Json& j) {
    std::vector<VariableDef> vars;
    for (const auto& vj : j.items()) {
        VariableDef v;
        v.name = str(vj, "name", "variable");
        v.initial = str(vj, "initial", "0");
        vars.push_back(std::move(v));
    }
    return vars;
}

Json eventRowToJson(const EventRow& row) {
    Json j = Json::object();
    j["enabled"] = row.enabled;
    if (!row.comment.empty()) j["comment"] = row.comment;
    Json conditions = Json::array();
    for (const auto& c : row.conditions) {
        Json cj = Json::object();
        cj["type"] = c.type;
        cj["subject"] = c.subject;
        cj["op"] = c.op;
        cj["value"] = c.value;
        conditions.push(std::move(cj));
    }
    j["conditions"] = std::move(conditions);
    Json actions = Json::array();
    for (const auto& a : row.actions) {
        Json aj = Json::object();
        aj["type"] = a.type;
        aj["target"] = a.target;
        aj["property"] = a.property;
        aj["op"] = a.op;
        aj["value"] = a.value;
        if (!a.value2.empty()) aj["value2"] = a.value2;
        actions.push(std::move(aj));
    }
    j["actions"] = std::move(actions);
    Json subs = Json::array();
    for (const auto& sub : row.subEvents) subs.push(eventRowToJson(sub));
    j["subEvents"] = std::move(subs);
    return j;
}

EventRow eventRowFromJson(const Json& j) {
    EventRow row;
    row.enabled = boolean(j, "enabled", true);
    row.comment = str(j, "comment");
    for (const auto& cj : j.value("conditions").items()) {
        EventCondition c;
        c.type = str(cj, "type", "always");
        c.subject = str(cj, "subject");
        c.op = str(cj, "op", "==");
        c.value = str(cj, "value");
        row.conditions.push_back(std::move(c));
    }
    for (const auto& aj : j.value("actions").items()) {
        EventAction a;
        a.type = str(aj, "type", "set");
        a.target = str(aj, "target");
        a.property = str(aj, "property");
        a.op = str(aj, "op", "=");
        a.value = str(aj, "value");
        a.value2 = str(aj, "value2");
        row.actions.push_back(std::move(a));
    }
    for (const auto& sj : j.value("subEvents").items()) row.subEvents.push_back(eventRowFromJson(sj));
    return row;
}

Json blockToJson(const VisualBlock& block) {
    Json j = Json::object();
    j["id"] = block.id;
    j["type"] = block.type;
    Json inputs = Json::object();
    for (const auto& [key, value] : block.inputs) inputs[key] = value;
    j["inputs"] = std::move(inputs);
    Json body = Json::array();
    for (const auto& child : block.body) body.push(blockToJson(child));
    j["body"] = std::move(body);
    Json elseBody = Json::array();
    for (const auto& child : block.elseBody) elseBody.push(blockToJson(child));
    j["elseBody"] = std::move(elseBody);
    return j;
}

VisualBlock blockFromJson(const Json& j) {
    VisualBlock block;
    block.id = str(j, "id");
    block.type = str(j, "type", "event_when_started");
    for (const auto& [key, value] : j.value("inputs").members()) {
        if (value.isString()) block.inputs[key] = value.toString();
    }
    for (const auto& bj : j.value("body").items()) block.body.push_back(blockFromJson(bj));
    for (const auto& bj : j.value("elseBody").items()) block.elseBody.push_back(blockFromJson(bj));
    return block;
}

Json visualScriptToJson(const VisualScript& script) {
    Json j = Json::object();
    j["id"] = script.id;
    j["name"] = script.name;
    j["kind"] = toString(script.kind);
    j["targetObjectId"] = script.targetObjectId;
    j["sceneId"] = script.sceneId;
    j["variables"] = variablesToJson(script.variables);

    Json sheet = Json::object();
    Json groups = Json::array();
    for (const auto& group : script.eventSheet.groups) {
        Json gj = Json::object();
        gj["name"] = group.name;
        gj["enabled"] = group.enabled;
        Json rows = Json::array();
        for (const auto& row : group.rows) rows.push(eventRowToJson(row));
        gj["rows"] = std::move(rows);
        groups.push(std::move(gj));
    }
    sheet["groups"] = std::move(groups);
    j["eventSheet"] = std::move(sheet);

    Json blocks = Json::array();
    for (const auto& block : script.blocks) blocks.push(blockToJson(block));
    j["blocks"] = std::move(blocks);

    Json nodes = Json::array();
    for (const auto& node : script.nodes) {
        Json nj = Json::object();
        nj["id"] = node.id;
        nj["type"] = node.type;
        nj["x"] = node.x;
        nj["y"] = node.y;
        Json settings = Json::object();
        for (const auto& [key, value] : node.settings) settings[key] = value;
        nj["settings"] = std::move(settings);
        nodes.push(std::move(nj));
    }
    j["nodes"] = std::move(nodes);

    Json links = Json::array();
    for (const auto& link : script.links) {
        Json lj = Json::object();
        lj["id"] = link.id;
        lj["fromNode"] = link.fromNode;
        lj["fromPin"] = link.fromPin;
        lj["toNode"] = link.toNode;
        lj["toPin"] = link.toPin;
        links.push(std::move(lj));
    }
    j["links"] = std::move(links);
    return j;
}

VisualScript visualScriptFromJson(const Json& j) {
    VisualScript script;
    script.id = str(j, "id");
    script.name = str(j, "name", "Script");
    script.kind = visualScriptKindFromString(str(j, "kind", "eventSheet"), VisualScriptKind::EventSheet);
    script.targetObjectId = str(j, "targetObjectId");
    script.sceneId = str(j, "sceneId");
    script.variables = variablesFromJson(j.value("variables"));
    for (const auto& gj : j.value("eventSheet").value("groups").items()) {
        EventGroup group;
        group.name = str(gj, "name", "Events");
        group.enabled = boolean(gj, "enabled", true);
        for (const auto& rj : gj.value("rows").items()) group.rows.push_back(eventRowFromJson(rj));
        script.eventSheet.groups.push_back(std::move(group));
    }
    for (const auto& bj : j.value("blocks").items()) script.blocks.push_back(blockFromJson(bj));
    for (const auto& nj : j.value("nodes").items()) {
        VisualNode node;
        node.id = str(nj, "id");
        node.type = str(nj, "type");
        node.x = num(nj, "x", 0.0);
        node.y = num(nj, "y", 0.0);
        for (const auto& [key, value] : nj.value("settings").members()) {
            if (value.isString()) node.settings[key] = value.toString();
        }
        script.nodes.push_back(std::move(node));
    }
    for (const auto& lj : j.value("links").items()) {
        VisualLink link;
        link.id = str(lj, "id");
        link.fromNode = str(lj, "fromNode");
        link.fromPin = str(lj, "fromPin");
        link.toNode = str(lj, "toNode");
        link.toPin = str(lj, "toPin");
        script.links.push_back(std::move(link));
    }
    return script;
}

// ---- v0 -> v1 migration ------------------------------------------------------

Json migrateV0ToV1(Json json) {
    // Legacy draft layout: frame rate lived in meta, and layers stored their objects
    // directly instead of frame spans.
    if (json.value("meta").isObject()) {
        Json& meta = json["meta"];
        if (!json.contains("frameRate") && meta.contains("frameRate")) {
            json["frameRate"] = meta["frameRate"];
            meta.members().erase("frameRate");
        }
    }
    auto migrateLayers = [](Json& layers) {
        if (!layers.isArray()) return;
        for (auto& layer : layers.items()) {
            if (!layer.isObject() || layer.contains("spans") || !layer.contains("objects")) continue;
            Json span = Json::object();
            span["start"] = 0;
            span["length"] = std::max(1, static_cast<int>(num(layer, "length", 1.0)));
            span["objects"] = layer["objects"];
            if (layer.contains("tween")) span["tween"] = layer["tween"];
            Json spans = Json::array();
            spans.push(std::move(span));
            layer["spans"] = std::move(spans);
            layer.members().erase("objects");
            layer.members().erase("length");
            layer.members().erase("tween");
        }
    };
    if (json.value("scenes").isArray()) {
        for (auto& scene : json["scenes"].items()) {
            if (scene.isObject()) migrateLayers(scene["layers"]);
        }
    }
    if (json.value("symbols").isArray()) {
        for (auto& symbol : json["symbols"].items()) {
            if (symbol.isObject()) migrateLayers(symbol["layers"]);
        }
    }
    json["schemaVersion"] = 1;
    return json;
}

// ---- validation helpers ------------------------------------------------------

struct Validator {
    ValidationOptions options;
    ValidationResult result;
    std::set<std::string> sceneIds, symbolIds, assetIds, objectIds;
    std::set<std::string> usedObjectIds;
    std::set<std::string> scriptIds, visualIds, layerIds;

    void error(const std::string& code, const std::string& message, const std::string& path) {
        result.add(Issue::Severity::Error, code, message, path);
    }
    void warn(const std::string& code, const std::string& message, const std::string& path) {
        result.add(Issue::Severity::Warning, code, message, path);
    }

    void validateObjects(const Json& objects, const std::string& path) {
        if (!objects.isArray()) {
            error("invalid_objects", "objects must be an array", path);
            return;
        }
        int index = 0;
        for (const auto& object : objects.items()) {
            std::string p = path + "[" + std::to_string(index++) + "]";
            if (!object.isObject()) {
                error("invalid_object", "object must be a JSON object", p);
                continue;
            }
            std::string id = str(object, "id");
            if (id.empty()) {
                error("missing_id", "object has no id", p);
            } else if (!usedObjectIds.insert(id).second) {
                warn("duplicate_object_id", "duplicate object id '" + id + "'", p);
            }
            std::string typeName = str(object, "type", "shape");
            ObjectType type = objectTypeFromString(typeName, ObjectType::Shape);
            if (typeName != "shape" && typeName != "text" && typeName != "bitmap" && typeName != "instance" && typeName != "group") {
                error("unknown_object_type", "unknown object type '" + typeName + "'", p);
            }
            if (type == ObjectType::Instance) {
                std::string symbolId = str(object, "symbolId");
                if (symbolId.empty() || symbolIds.find(symbolId) == symbolIds.end()) {
                    warn("missing_symbol", "instance references missing symbol '" + symbolId + "'", p);
                }
            } else if (type == ObjectType::Bitmap) {
                std::string assetId = str(object, "assetId");
                if (assetId.empty() || assetIds.find(assetId) == assetIds.end()) {
                    warn("missing_asset_reference", "bitmap references missing asset '" + assetId + "'", p);
                }
            } else if (type == ObjectType::Group) {
                validateObjects(object.value("children"), p + ".children");
            } else if (type == ObjectType::Shape) {
                if (!object.value("paths").isArray()) {
                    error("invalid_paths", "shape has no paths array", p);
                }
            } else if (type == ObjectType::Text) {
                const Json& text = object.value("text");
                if (!text.isObject()) {
                    error("invalid_text", "text object has no text settings", p);
                } else if (num(text, "boxWidth", 1.0) <= 0.0 || num(text, "boxHeight", 1.0) <= 0.0) {
                    warn("invalid_text_box", "text box dimensions must be positive", p);
                }
            }
        }
    }

    void validateLayers(const Json& layers, const std::string& path) {
        if (!layers.isArray()) {
            error("invalid_layers", "layers must be an array", path);
            return;
        }
        int index = 0;
        for (const auto& layer : layers.items()) {
            std::string p = path + "[" + std::to_string(index++) + "]";
            if (!layer.isObject()) {
                error("invalid_layer", "layer must be a JSON object", p);
                continue;
            }
            std::string id = str(layer, "id");
            if (id.empty()) {
                warn("missing_id", "layer has no id", p);
            } else if (!layerIds.insert(id).second) {
                warn("duplicate_layer_id", "duplicate layer id '" + id + "'", p);
            }
            if (!layer.value("spans").isArray()) {
                error("invalid_spans", "layer has no spans array", p);
                continue;
            }
            int expectedStart = 0;
            int spanIndex = 0;
            for (const auto& span : layer.value("spans").items()) {
                std::string sp = p + ".spans[" + std::to_string(spanIndex++) + "]";
                if (!span.isObject()) {
                    error("invalid_span", "frame span must be a JSON object", sp);
                    continue;
                }
                int start = static_cast<int>(num(span, "start", -1.0));
                int length = static_cast<int>(num(span, "length", 0.0));
                if (start != expectedStart) {
                    error("frame_gap", "spans must be contiguous starting at frame 0 (expected start " +
                                           std::to_string(expectedStart) + ", found " + std::to_string(start) + ")", sp);
                    expectedStart = start;
                }
                if (length < 1) {
                    error("invalid_span_length", "frame span length must be at least 1", sp);
                    length = 1;
                }
                expectedStart = start + length;
                validateObjects(span.value("objects"), sp + ".objects");
            }
        }
    }

    void validateVariables(const Json& vars, const std::string& path) {
        if (vars.isNull()) return;
        if (!vars.isArray()) {
            error("invalid_variables", "variables must be an array", path);
            return;
        }
        for (const auto& v : vars.items()) {
            if (!v.isObject() || str(v, "name").empty()) {
                error("invalid_variable", "variable needs a non-empty name", path);
            }
        }
    }

    void validateVisualScript(const Json& script, const std::string& path) {
        std::string kindName = str(script, "kind", "eventSheet");
        if (kindName != "eventSheet" && kindName != "blocks" && kindName != "nodes") {
            error("unknown_visual_kind", "unknown visual script kind '" + kindName + "'", path);
        }
        validateVariables(script.value("variables"), path + ".variables");
        if (kindName == "eventSheet") {
            const Json& sheet = script.value("eventSheet");
            if (!sheet.isNull() && !sheet.value("groups").isArray()) {
                error("invalid_event_sheet", "eventSheet.groups must be an array", path + ".eventSheet");
            }
            for (const auto& group : sheet.value("groups").items()) {
                for (const auto& row : group.value("rows").items()) validateEventRow(row, path + ".rows");
            }
        }
        if (kindName == "nodes") {
            std::set<std::string> nodeIds;
            for (const auto& node : script.value("nodes").items()) {
                std::string id = str(node, "id");
                if (id.empty()) error("invalid_node", "node has no id", path + ".nodes");
                else if (!nodeIds.insert(id).second) error("duplicate_node", "duplicate node id '" + id + "'", path + ".nodes");
                if (str(node, "type").empty()) error("invalid_node", "node has no type", path + ".nodes");
            }
            std::set<std::string> linkIds;
            for (const auto& link : script.value("links").items()) {
                std::string lp = path + ".links";
                std::string from = str(link, "fromNode");
                std::string to = str(link, "toNode");
                if (nodeIds.find(from) == nodeIds.end() || nodeIds.find(to) == nodeIds.end()) {
                    error("dangling_link", "link references a missing node", lp);
                }
                std::string id = str(link, "id");
                if (!id.empty() && !linkIds.insert(id).second) {
                    error("duplicate_link", "duplicate link id '" + id + "'", lp);
                }
            }
        }
    }

    void validateEventRow(const Json& row, const std::string& path) {
        if (!row.isObject()) {
            error("invalid_event_row", "event row must be an object", path);
            return;
        }
        for (const auto& condition : row.value("conditions").items()) {
            if (str(condition, "type").empty()) {
                error("invalid_condition", "condition has no type", path);
            }
        }
        for (const auto& action : row.value("actions").items()) {
            if (str(action, "type").empty()) {
                error("invalid_action", "action has no type", path);
            }
        }
        for (const auto& sub : row.value("subEvents").items()) validateEventRow(sub, path + ".subEvents");
    }
};

} // namespace

// ---- JSON conversion ---------------------------------------------------------

Json toJson(const Project& project) {
    Json root = Json::object();
    root["format"] = kFormat;
    root["schemaVersion"] = project.schemaVersion;

    Json meta = Json::object();
    meta["id"] = project.meta.id;
    meta["name"] = project.meta.name;
    meta["author"] = project.meta.author;
    meta["description"] = project.meta.description;
    meta["createdAt"] = project.meta.createdAt;
    meta["modifiedAt"] = project.meta.modifiedAt;
    root["meta"] = std::move(meta);
    root["frameRate"] = project.frameRate;

    Json runtime = Json::object();
    runtime["backend"] = project.runtime.backend;
    runtime["entrySceneId"] = project.runtime.entrySceneId;
    runtime["viewportWidth"] = project.runtime.viewportWidth;
    runtime["viewportHeight"] = project.runtime.viewportHeight;
    runtime["windowTitle"] = project.runtime.windowTitle;
    root["runtime"] = std::move(runtime);

    Json exportConfig = Json::object();
    exportConfig["defaultTargetId"] = project.exportConfig.defaultTargetId;
    Json targets = Json::array();
    for (const auto& target : project.exportConfig.targets) {
        Json tj = Json::object();
        tj["id"] = target.id;
        tj["name"] = target.name;
        tj["platform"] = target.platform;
        tj["architecture"] = target.architecture;
        tj["enabled"] = target.enabled;
        Json settings = Json::object();
        for (const auto& [key, value] : target.settings) settings[key] = value;
        tj["settings"] = std::move(settings);
        targets.push(std::move(tj));
    }
    exportConfig["targets"] = std::move(targets);
    root["export"] = std::move(exportConfig);

    Json scenes = Json::array();
    for (const auto& scene : project.scenes) {
        Json sj = Json::object();
        sj["id"] = scene.id;
        sj["name"] = scene.name;
        sj["width"] = scene.width;
        sj["height"] = scene.height;
        sj["background"] = colorToJson(scene.background);
        sj["scriptId"] = scene.scriptId;
        Json guides = Json::array();
        for (const auto& guide : scene.guides) {
            Json gj = Json::object();
            gj["vertical"] = guide.vertical;
            gj["position"] = guide.position;
            guides.push(std::move(gj));
        }
        sj["guides"] = std::move(guides);
        sj["layers"] = layersToJson(scene.layers);
        scenes.push(std::move(sj));
    }
    root["scenes"] = std::move(scenes);

    Json symbols = Json::array();
    for (const auto& symbol : project.symbols) {
        Json sj = Json::object();
        sj["id"] = symbol.id;
        sj["name"] = symbol.name;
        sj["type"] = toString(symbol.type);
        sj["width"] = symbol.width;
        sj["height"] = symbol.height;
        sj["layers"] = layersToJson(symbol.layers);
        symbols.push(std::move(sj));
    }
    root["symbols"] = std::move(symbols);

    Json assets = Json::array();
    for (const auto& asset : project.assets) {
        Json aj = Json::object();
        aj["id"] = asset.id;
        aj["name"] = asset.name;
        aj["type"] = toString(asset.type);
        aj["path"] = asset.path;
        aj["width"] = asset.width;
        aj["height"] = asset.height;
        aj["duration"] = asset.duration;
        assets.push(std::move(aj));
    }
    root["assets"] = std::move(assets);

    Json scripts = Json::array();
    for (const auto& script : project.scripts) {
        Json sj = Json::object();
        sj["id"] = script.id;
        sj["name"] = script.name;
        sj["language"] = toString(script.language);
        sj["source"] = script.source;
        sj["targetObjectId"] = script.targetObjectId;
        sj["sceneId"] = script.sceneId;
        scripts.push(std::move(sj));
    }
    root["scripts"] = std::move(scripts);

    Json visualScripts = Json::array();
    for (const auto& script : project.visualScripts) visualScripts.push(visualScriptToJson(script));
    root["visualScripts"] = std::move(visualScripts);
    return root;
}

bool fromJson(const Json& json, Project& out, std::string* error) {
    if (!json.isObject()) {
        if (error) *error = "project document must be a JSON object";
        return false;
    }
    Project project;
    project.format = str(json, "format", kFormat);
    project.schemaVersion = static_cast<int>(num(json, "schemaVersion", kCurrentSchemaVersion));
    const Json& meta = json.value("meta");
    project.meta.id = str(meta, "id");
    project.meta.name = str(meta, "name", "Untitled");
    project.meta.author = str(meta, "author");
    project.meta.description = str(meta, "description");
    project.meta.createdAt = str(meta, "createdAt");
    project.meta.modifiedAt = str(meta, "modifiedAt", project.meta.createdAt);
    project.frameRate = num(json, "frameRate", 24.0);

    const Json& runtime = json.value("runtime");
    project.runtime.backend = str(runtime, "backend", "haxe-flixel");
    project.runtime.entrySceneId = str(runtime, "entrySceneId");
    project.runtime.viewportWidth = num(runtime, "viewportWidth", 0.0);
    project.runtime.viewportHeight = num(runtime, "viewportHeight", 0.0);
    project.runtime.windowTitle = str(runtime, "windowTitle");

    const Json& exportJson = json.value("export");
    project.exportConfig.defaultTargetId = str(exportJson, "defaultTargetId");
    for (const auto& tj : exportJson.value("targets").items()) {
        ExportTarget target;
        target.id = str(tj, "id");
        target.name = str(tj, "name", target.id);
        target.platform = str(tj, "platform", "linux");
        target.architecture = str(tj, "architecture", "x86_64");
        target.enabled = boolean(tj, "enabled", false);
        for (const auto& [key, value] : tj.value("settings").members()) {
            if (value.isString()) target.settings[key] = value.toString();
        }
        project.exportConfig.targets.push_back(std::move(target));
    }

    for (const auto& sj : json.value("scenes").items()) {
        Scene scene;
        scene.id = str(sj, "id");
        scene.name = str(sj, "name", "Scene");
        scene.width = num(sj, "width", 550.0);
        scene.height = num(sj, "height", 400.0);
        scene.background = colorFromJson(sj.value("background"), Color::fromHex("#ffffff"));
        scene.scriptId = str(sj, "scriptId");
        for (const auto& gj : sj.value("guides").items()) {
            Guide guide;
            guide.vertical = boolean(gj, "vertical", true);
            guide.position = num(gj, "position", 0.0);
            scene.guides.push_back(guide);
        }
        scene.layers = layersFromJson(sj.value("layers"));
        project.scenes.push_back(std::move(scene));
    }

    for (const auto& sj : json.value("symbols").items()) {
        Symbol symbol;
        symbol.id = str(sj, "id");
        symbol.name = str(sj, "name", "Symbol");
        symbol.type = symbolTypeFromString(str(sj, "type", "graphic"), SymbolType::Graphic);
        symbol.width = num(sj, "width", 100.0);
        symbol.height = num(sj, "height", 100.0);
        symbol.layers = layersFromJson(sj.value("layers"));
        project.symbols.push_back(std::move(symbol));
    }

    for (const auto& aj : json.value("assets").items()) {
        Asset asset;
        asset.id = str(aj, "id");
        asset.name = str(aj, "name", "Asset");
        asset.type = assetTypeFromString(str(aj, "type", "image"), AssetType::Image);
        asset.path = str(aj, "path");
        asset.width = num(aj, "width", 0.0);
        asset.height = num(aj, "height", 0.0);
        asset.duration = num(aj, "duration", 0.0);
        project.assets.push_back(std::move(asset));
    }

    for (const auto& sj : json.value("scripts").items()) {
        ScriptFile script;
        script.id = str(sj, "id");
        script.name = str(sj, "name", "Script");
        script.language = scriptLanguageFromString(str(sj, "language", "haxe"), ScriptLanguage::Haxe);
        script.source = str(sj, "source");
        script.targetObjectId = str(sj, "targetObjectId");
        script.sceneId = str(sj, "sceneId");
        project.scripts.push_back(std::move(script));
    }

    for (const auto& sj : json.value("visualScripts").items()) {
        project.visualScripts.push_back(visualScriptFromJson(sj));
    }

    if (!project.scenes.empty()) {
        if (project.runtime.entrySceneId.empty() || !findScene(project, project.runtime.entrySceneId)) {
            project.runtime.entrySceneId = project.scenes.front().id;
        }
    }
    if (project.meta.id.empty()) {
        project.meta.id = "proj_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    }
    out = std::move(project);
    return true;
}

std::string serializeProject(const Project& project) {
    return toJson(project).dump(2);
}

bool deserializeProject(const std::string& text, Project& out, std::vector<Issue>* issues, std::string* error) {
    std::string parseError;
    auto parsed = Json::parse(text, &parseError);
    if (!parsed) {
        if (error) *error = "JSON parse error: " + parseError;
        return false;
    }
    if (!parsed->isObject() || str(*parsed, "format") != kFormat) {
        if (error) *error = "not a Flash: Reborn project document (missing format marker)";
        return false;
    }
    int version = static_cast<int>(num(*parsed, "schemaVersion", 0.0));
    if (version > kCurrentSchemaVersion) {
        if (error) {
            *error = "project uses schema version " + std::to_string(version) +
                     ", but this build supports up to version " + std::to_string(kCurrentSchemaVersion);
        }
        return false;
    }
    Json json = version < kCurrentSchemaVersion ? migrate(*parsed, kCurrentSchemaVersion) : *parsed;
    ValidationResult validation = validate(json);
    if (issues) issues->insert(issues->end(), validation.issues.begin(), validation.issues.end());
    if (validation.hasErrors()) {
        if (error) *error = validation.summary();
        return false;
    }
    return fromJson(json, out, error);
}

// ---- Migration ---------------------------------------------------------------

Json migrate(Json projectJson, int targetVersion, std::vector<Issue>* notes) {
    if (!projectJson.isObject()) return projectJson;
    int version = static_cast<int>(num(projectJson, "schemaVersion", 0.0));
    if (version > kCurrentSchemaVersion) return projectJson;
    while (version < targetVersion) {
        switch (version) {
        case 0:
            projectJson = migrateV0ToV1(std::move(projectJson));
            if (notes) {
                notes->push_back(Issue{Issue::Severity::Warning, "migrated",
                                       "project migrated from legacy schema 0 to schema 1", ""});
            }
            break;
        default:
            version = targetVersion; // nothing else to apply
            break;
        }
        version = static_cast<int>(num(projectJson, "schemaVersion", version + 1.0));
    }
    return projectJson;
}

// ---- Validation --------------------------------------------------------------

ValidationResult validate(const Json& projectJson, const ValidationOptions& options) {
    Validator v;
    v.options = options;
    if (!projectJson.isObject()) {
        v.error("invalid_document", "project document must be a JSON object", "");
        return v.result;
    }
    if (str(projectJson, "format") != kFormat) {
        v.error("invalid_format", "format must be 'flashreborn'", "format");
    }
    const Json& versionJson = projectJson.value("schemaVersion");
    if (!versionJson.isNumber()) {
        v.error("missing_version", "schemaVersion is required", "schemaVersion");
    } else {
        int version = versionJson.toInt();
        if (version < 1) v.error("invalid_version", "schemaVersion must be at least 1", "schemaVersion");
        if (version > kCurrentSchemaVersion) {
            v.error("unsupported_version",
                    "schema version " + std::to_string(version) + " is newer than supported version " +
                        std::to_string(kCurrentSchemaVersion),
                    "schemaVersion");
        }
    }
    if (projectJson.contains("frameRate")) {
        double fps = num(projectJson, "frameRate", 24.0);
        if (fps < 1.0 || fps > 240.0) {
            v.error("invalid_frame_rate", "frameRate must be between 1 and 240", "frameRate");
        }
    }

    // Collect ids first so references can be resolved.
    for (const auto& asset : projectJson.value("assets").items()) {
        std::string id = str(asset, "id");
        if (id.empty()) {
            v.error("missing_id", "asset has no id", "assets");
        } else if (!v.assetIds.insert(id).second) {
            v.error("duplicate_asset_id", "duplicate asset id '" + id + "'", "assets");
        }
    }
    for (const auto& symbol : projectJson.value("symbols").items()) {
        std::string id = str(symbol, "id");
        if (id.empty()) {
            v.error("missing_id", "symbol has no id", "symbols");
        } else if (!v.symbolIds.insert(id).second) {
            v.error("duplicate_symbol_id", "duplicate symbol id '" + id + "'", "symbols");
        }
    }
    for (const auto& scene : projectJson.value("scenes").items()) {
        std::string id = str(scene, "id");
        if (id.empty()) {
            v.error("missing_id", "scene has no id", "scenes");
        } else if (!v.sceneIds.insert(id).second) {
            v.error("duplicate_scene_id", "duplicate scene id '" + id + "'", "scenes");
        }
    }

    // Assets.
    int assetIndex = 0;
    for (const auto& asset : projectJson.value("assets").items()) {
        std::string p = "assets[" + std::to_string(assetIndex++) + "]";
        std::string typeName = str(asset, "type", "image");
        if (typeName != "image" && typeName != "audio" && typeName != "font" && typeName != "other") {
            v.error("unknown_asset_type", "unknown asset type '" + typeName + "'", p);
        }
        std::string path = str(asset, "path");
        if (path.empty() || !fileutil::isSafeRelativePath(path)) {
            v.error("unsafe_asset_path", "asset path must be a safe relative path: '" + path + "'", p);
        } else if (!options.assetRoot.empty()) {
            std::error_code ec;
            bool exists = std::filesystem::exists(options.assetRoot / std::filesystem::path(path), ec);
            if (!exists) {
                if (options.missingAssetFileIsError) {
                    v.error("missing_asset_file", "asset file is missing: " + path, p);
                } else {
                    v.warn("missing_asset_file", "asset file is missing: " + path, p);
                }
            }
        }
    }

    // Symbols.
    int symbolIndex = 0;
    for (const auto& symbol : projectJson.value("symbols").items()) {
        std::string p = "symbols[" + std::to_string(symbolIndex++) + "]";
        std::string typeName = str(symbol, "type", "graphic");
        if (typeName != "graphic" && typeName != "movieClip" && typeName != "button") {
            v.error("unknown_symbol_type", "unknown symbol type '" + typeName + "'", p);
        }
        if (!symbol.value("layers").isArray()) {
            v.error("invalid_layers", "symbol has no layers array", p);
        } else {
            v.validateLayers(symbol.value("layers"), p + ".layers");
        }
    }

    // Scenes.
    const Json& scenes = projectJson.value("scenes");
    if (!scenes.isArray() || scenes.size() == 0) {
        v.error("no_scenes", "project must contain at least one scene", "scenes");
    } else {
        int sceneIdx = 0;
        for (const auto& scene : scenes.items()) {
            std::string p = "scenes[" + std::to_string(sceneIdx++) + "]";
            if (!scene.isObject()) {
                v.error("invalid_scene", "scene must be a JSON object", p);
                continue;
            }
            if (num(scene, "width", 0.0) <= 0.0 || num(scene, "height", 0.0) <= 0.0) {
                v.error("invalid_stage_size", "scene width and height must be positive", p);
            }
            if (!scene.value("layers").isArray()) {
                v.error("invalid_layers", "scene has no layers array", p);
            } else {
                v.validateLayers(scene.value("layers"), p + ".layers");
            }
            std::string scriptId = str(scene, "scriptId");
            if (!scriptId.empty()) {
                bool found = false;
                for (const auto& script : projectJson.value("scripts").items()) {
                    if (str(script, "id") == scriptId) found = true;
                }
                for (const auto& script : projectJson.value("visualScripts").items()) {
                    if (str(script, "id") == scriptId) found = true;
                }
                if (!found) v.warn("missing_scene_script", "scene references missing script '" + scriptId + "'", p);
            }
        }
    }

    // Scripts.
    for (const auto& script : projectJson.value("scripts").items()) {
        std::string language = str(script, "language", "haxe");
        if (language != "haxe" && language != "luau") {
            v.error("unknown_script_language", "unknown script language '" + language + "'", "scripts");
        }
        std::string id = str(script, "id");
        if (id.empty()) v.error("missing_id", "script has no id", "scripts");
        else if (!v.scriptIds.insert(id).second) v.error("duplicate_script_id", "duplicate script id '" + id + "'", "scripts");
    }

    // Visual scripts.
    int visualIndex = 0;
    for (const auto& script : projectJson.value("visualScripts").items()) {
        std::string p = "visualScripts[" + std::to_string(visualIndex++) + "]";
        std::string id = str(script, "id");
        if (id.empty()) v.error("missing_id", "visual script has no id", p);
        else if (!v.visualIds.insert(id).second) v.error("duplicate_visual_script_id", "duplicate visual script id '" + id + "'", p);
        v.validateVisualScript(script, p);
    }

    // Runtime entry scene.
    std::string entry = str(projectJson.value("runtime"), "entrySceneId");
    if (!entry.empty() && v.sceneIds.find(entry) == v.sceneIds.end()) {
        v.error("missing_entry_scene", "runtime entrySceneId references a missing scene: " + entry, "runtime.entrySceneId");
    } else if (entry.empty()) {
        v.warn("no_entry_scene", "runtime entrySceneId is empty; the first scene will be used", "runtime.entrySceneId");
    }

    // Export targets.
    std::set<std::string> targetIds;
    int targetIndex = 0;
    for (const auto& target : projectJson.value("export").value("targets").items()) {
        std::string p = "export.targets[" + std::to_string(targetIndex++) + "]";
        std::string platform = str(target, "platform");
        if (platform != "windows" && platform != "linux" && platform != "macos" && platform != "web" &&
            platform != "android" && platform != "ios") {
            v.error("unknown_platform", "unknown export platform '" + platform + "'", p);
        }
        std::string id = str(target, "id");
        if (id.empty()) v.error("missing_id", "export target has no id", p);
        else if (!targetIds.insert(id).second) v.error("duplicate_target_id", "duplicate export target id '" + id + "'", p);
    }
    return v.result;
}

// ---- File helpers ------------------------------------------------------------

fs::path assetRootFor(const fs::path& fbrPath) {
    return fbrPath.parent_path() / (fbrPath.stem().string() + ".assets");
}

fs::path autosavePathFor(const fs::path& fbrPath) {
    return fbrPath.parent_path() / (fbrPath.stem().string() + ".autosave.fbr");
}

fs::path backupPathFor(const fs::path& fbrPath) {
    fs::path p = fbrPath;
    p += ".bak";
    return p;
}

namespace {

LoadResult loadFromText(const std::string& text, const fs::path& fbrPath, const fs::path& assetRoot) {
    LoadResult result;
    result.assetRoot = assetRoot;
    std::string parseError;
    auto parsed = Json::parse(text, &parseError);
    if (!parsed) {
        result.error = "cannot parse project file: " + parseError;
        return result;
    }
    if (!parsed->isObject() || str(*parsed, "format") != kFormat) {
        result.error = "not a Flash: Reborn project file";
        return result;
    }
    int version = static_cast<int>(num(*parsed, "schemaVersion", 0.0));
    if (version > kCurrentSchemaVersion) {
        result.error = "project uses schema version " + std::to_string(version) + ", newer than supported version " +
                       std::to_string(kCurrentSchemaVersion);
        return result;
    }
    if (version < kCurrentSchemaVersion) {
        *parsed = migrate(*parsed, kCurrentSchemaVersion, &result.issues);
    }
    ValidationOptions options;
    options.assetRoot = assetRoot;
    ValidationResult validation = validate(*parsed, options);
    result.issues.insert(result.issues.end(), validation.issues.begin(), validation.issues.end());
    if (validation.hasErrors()) {
        result.error = validation.summary();
        return result;
    }
    std::string convertError;
    if (!fromJson(*parsed, result.project, &convertError)) {
        result.error = convertError;
        return result;
    }
    result.ok = true;
    return result;
}

} // namespace

LoadResult loadProject(const fs::path& fbrPath) {
    fs::path assetRoot = assetRootFor(fbrPath);
    std::string readError;
    auto text = fileutil::readText(fbrPath, &readError);
    LoadResult result;
    if (text) {
        result = loadFromText(*text, fbrPath, assetRoot);
        if (result.ok) return result;
    } else {
        result.error = readError;
        result.assetRoot = assetRoot;
    }
    // Interrupted writes never corrupt the main file, but a damaged main file can be
    // recovered from the backup that atomic saves keep.
    fs::path backup = backupPathFor(fbrPath);
    std::error_code ec;
    if (fs::exists(backup, ec)) {
        std::string backupError;
        auto backupText = fileutil::readText(backup, &backupError);
        if (backupText) {
            LoadResult fromBackup = loadFromText(*backupText, fbrPath, assetRoot);
            if (fromBackup.ok) {
                fromBackup.loadedFromBackup = true;
                std::string originalError = result.error;
                fromBackup.issues.insert(fromBackup.issues.begin(),
                                         Issue{Issue::Severity::Warning, "loaded_from_backup",
                                               "the project file could not be loaded (" + originalError +
                                                   "); loaded the previous backup instead. Save to repair the project file.",
                                               ""});
                return fromBackup;
            }
        }
    }
    return result;
}

bool saveProject(const Project& project, const fs::path& fbrPath, std::string* error) {
    Project copy = project;
    copy.schemaVersion = kCurrentSchemaVersion;
    copy.meta.modifiedAt = fileutil::timestampNow();
    if (copy.meta.createdAt.empty()) copy.meta.createdAt = copy.meta.modifiedAt;
    std::string text = serializeProject(copy);
    fs::path assetRoot = assetRootFor(fbrPath);
    std::error_code ec;
    if (fs::exists(assetRoot, ec)) {
        if (!fileutil::ensureDirectory(assetRoot, error)) return false;
    }
    return fileutil::writeTextAtomic(fbrPath, text, error);
}

std::optional<fs::path> findRecoverableAutosave(const fs::path& fbrPath) {
    fs::path autosave = autosavePathFor(fbrPath);
    std::error_code ec;
    if (!fs::exists(autosave, ec)) return std::nullopt;
    auto autosaveTime = fs::last_write_time(autosave, ec);
    if (ec) return std::nullopt;
    if (!fs::exists(fbrPath, ec)) return autosave;
    auto projectTime = fs::last_write_time(fbrPath, ec);
    if (ec) return autosave;
    if (autosaveTime > projectTime) return autosave;
    return std::nullopt;
}

bool packageProject(const Project& project, const fs::path& fbrPath, const fs::path& packagePath,
                    std::string* error) {
    fs::path assetRoot = assetRootFor(fbrPath);
    Json json = toJson(project);
    ValidationOptions options;
    options.assetRoot = assetRoot;
    options.missingAssetFileIsError = true;
    ValidationResult validation = validate(json, options);
    if (validation.hasErrors()) {
        if (error) *error = validation.summary();
        return false;
    }

    std::vector<ZipEntry> entries;
    Json manifest = Json::object();
    manifest["format"] = "flashreborn.package";
    manifest["packageVersion"] = 1;
    manifest["schemaVersion"] = kCurrentSchemaVersion;
    manifest["name"] = project.meta.name;
    manifest["projectId"] = project.meta.id;
    manifest["createdAt"] = fileutil::timestampNow();
    manifest["entry"] = "project.fbr";
    Json assetList = Json::array();
    for (const auto& asset : project.assets) assetList.push(asset.path);
    manifest["assets"] = std::move(assetList);
    std::string manifestText = manifest.dump(2);
    entries.push_back(ZipEntry{"manifest.json",
                               std::vector<std::uint8_t>(manifestText.begin(), manifestText.end())});

    Project copy = project;
    copy.schemaVersion = kCurrentSchemaVersion;
    std::string projectText = serializeProject(copy);
    entries.push_back(ZipEntry{"project.fbr", std::vector<std::uint8_t>(projectText.begin(), projectText.end())});

    std::set<std::string> added;
    for (const auto& asset : project.assets) {
        if (!added.insert(asset.path).second) continue;
        if (!fileutil::isSafeRelativePath(asset.path)) {
            if (error) *error = "unsafe asset path: " + asset.path;
            return false;
        }
        auto bytes = fileutil::readBinary(assetRoot / fs::path(asset.path), error);
        if (!bytes) return false;
        entries.push_back(ZipEntry{"assets/" + asset.path, std::move(*bytes)});
    }
    fs::path parent = packagePath.parent_path();
    if (!parent.empty()) {
        if (!fileutil::ensureDirectory(parent, error)) return false;
    }
    return writeZip(packagePath, entries, error);
}

bool unpackPackage(const fs::path& packagePath, const fs::path& targetFbrPath, std::string* error) {
    auto entries = readZip(packagePath, error);
    if (!entries) return false;
    const ZipEntry* manifestEntry = nullptr;
    const ZipEntry* projectEntry = nullptr;
    for (const auto& entry : *entries) {
        if (entry.name == "manifest.json") manifestEntry = &entry;
        if (entry.name == "project.fbr") projectEntry = &entry;
    }
    if (!manifestEntry || !projectEntry) {
        if (error) *error = "package is missing manifest.json or project.fbr";
        return false;
    }
    std::string manifestText(manifestEntry->data.begin(), manifestEntry->data.end());
    std::string parseError;
    auto manifest = Json::parse(manifestText, &parseError);
    if (!manifest || !manifest->isObject() || str(*manifest, "format") != "flashreborn.package") {
        if (error) *error = "package manifest is invalid: " + parseError;
        return false;
    }
    if (static_cast<int>(num(*manifest, "schemaVersion", 0.0)) > kCurrentSchemaVersion) {
        if (error) *error = "package was created by a newer version of Flash: Reborn";
        return false;
    }
    fs::path assetRoot = assetRootFor(targetFbrPath);
    if (!fileutil::ensureDirectory(assetRoot, error)) return false;
    for (const auto& entry : *entries) {
        if (entry.name.rfind("assets/", 0) != 0) continue;
        std::string relative = entry.name.substr(7);
        if (!fileutil::isSafeRelativePath(relative)) {
            if (error) *error = "package contains an unsafe asset path: " + entry.name;
            return false;
        }
        if (!fileutil::writeBinaryAtomic(assetRoot / fs::path(relative), entry.data.data(), entry.data.size(), error)) {
            return false;
        }
    }
    if (!fileutil::writeBinaryAtomic(targetFbrPath, projectEntry->data.data(), projectEntry->data.size(), error)) {
        return false;
    }
    return true;
}

} // namespace projectio
} // namespace fbr
