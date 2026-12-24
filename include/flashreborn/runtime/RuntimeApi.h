#pragma once

#include <map>
#include <string>
#include <vector>

namespace fbr::runtime {

// A dynamic script value. Haxe, Luau, and the visual Script IR all use this small set
// of value kinds when they talk to the runtime.
struct Value {
    enum class Kind { Number, Bool, String };
    Kind kind = Kind::Number;
    double number = 0.0;
    bool flag = false;
    std::string text;

    static Value fromNumber(double v) {
        Value value;
        value.kind = Kind::Number;
        value.number = v;
        return value;
    }
    static Value fromBool(bool v) {
        Value value;
        value.kind = Kind::Bool;
        value.flag = v;
        return value;
    }
    static Value fromString(std::string v) {
        Value value;
        value.kind = Kind::String;
        value.text = std::move(v);
        return value;
    }

    double asNumber() const {
        switch (kind) {
        case Kind::Number: return number;
        case Kind::Bool: return flag ? 1.0 : 0.0;
        case Kind::String: return 0.0;
        }
        return 0.0;
    }
    bool asBool() const {
        switch (kind) {
        case Kind::Number: return number != 0.0;
        case Kind::Bool: return flag;
        case Kind::String: return !text.empty();
        }
        return false;
    }
    std::string asString() const {
        switch (kind) {
        case Kind::Number: return numberToString(number);
        case Kind::Bool: return flag ? "true" : "false";
        case Kind::String: return text;
        }
        return std::string();
    }

    static std::string numberToString(double v);
};

// Language-independent runtime API. The IR executor, tests, and the HaxeFlixel backend
// all program against this interface (Haxe and Luau bindings expose the same operations).
//
// Object names accept an instance name or an object name. The empty string means the
// script's own target object ("self").
class RuntimeApi {
public:
    virtual ~RuntimeApi() = default;

    // Game state
    virtual Value getVariable(const std::string& name) const = 0;
    virtual void setVariable(const std::string& name, const Value& value) = 0;
    virtual bool hasVariable(const std::string& name) const = 0;

    // Objects
    virtual bool objectExists(const std::string& name) const = 0;
    virtual Value getProperty(const std::string& object, const std::string& property) const = 0;
    virtual void setProperty(const std::string& object, const std::string& property, const Value& value) = 0;
    virtual void destroyObject(const std::string& object) = 0;
    virtual bool spawnObject(const std::string& name, double x, double y) = 0;

    // Scenes and timelines
    virtual void gotoScene(const std::string& sceneName) = 0;
    virtual void nextScene() = 0;
    virtual std::string currentScene() const = 0;
    virtual void gotoFrame(const std::string& object, int frame, bool play) = 0;

    // Audio
    virtual void playSound(const std::string& assetName) = 0;

    // Events
    virtual void emit(const std::string& message, const std::string& payload = std::string()) = 0;

    // Input
    virtual bool keyPressed(const std::string& key) const = 0;
    virtual bool keyJustPressed(const std::string& key) const = 0;
    virtual bool keyJustReleased(const std::string& key) const = 0;
    virtual bool mousePressed() const = 0;
    virtual bool mouseJustPressed() const = 0;
    virtual void mousePosition(double& x, double& y) const = 0;

    // Collision and picking
    virtual bool objectsCollide(const std::string& a, const std::string& b) const = 0;
    virtual bool pointInObject(const std::string& object, double x, double y) const = 0;

    // Debug and timing
    virtual void log(const std::string& message) = 0;
    virtual double deltaTime() const = 0;
    virtual double elapsedTime() const = 0;
};

} // namespace fbr::runtime
