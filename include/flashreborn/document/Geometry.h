#pragma once

#include "flashreborn/document/Document.h"

#include <vector>

namespace fbr::geometry {

// Bounds are computed in the object's parent space unless stated otherwise.
// The depth argument stops infinite recursion for cyclic symbol references.
Rect localBounds(const Object& object, const Project* project = nullptr, int depth = 0);
Rect symbolBounds(const Symbol& symbol, const Project* project = nullptr, int depth = 0);
Rect worldBounds(const Object& object, const Project* project = nullptr,
                 const Transform& parent = Transform{}, int depth = 0);
Rect worldBoundsWithTransform(const Object& object, const Project* project, const Transform& worldTransform,
                              int depth = 0);

Point toWorld(const Object& object, const Point& local, const Transform& parent = Transform{});
Point toLocal(const Object& object, const Point& world, const Transform& parent = Transform{});

bool hitTest(const Object& object, const Project* project, const Point& world, double tolerance = 0.0,
             const Transform& parent = Transform{}, int depth = 0);

// Bakes a group's transform into its children so they can be inserted into the parent list.
void flattenGroup(const Object& group, std::vector<Object>& out);

// Recursively applies fn to every object in a list (including group children).
template <typename Fn>
void forEachObject(std::vector<Object>& objects, Fn&& fn) {
    for (auto& object : objects) {
        fn(object);
        if (object.type == ObjectType::Group) {
            forEachObject(object.children, fn);
        }
    }
}

template <typename Fn>
void forEachObjectConst(const std::vector<Object>& objects, Fn&& fn) {
    for (const auto& object : objects) {
        fn(object);
        if (object.type == ObjectType::Group) {
            forEachObjectConst(object.children, fn);
        }
    }
}

} // namespace fbr::geometry
