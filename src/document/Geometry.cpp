#include "flashreborn/document/Geometry.h"

#include <algorithm>
#include <cmath>

namespace fbr::geometry {

namespace {

constexpr int kMaxDepth = 16;

Rect boundsOfPoints(const std::vector<Point>& points) {
    if (points.empty()) return Rect{};
    double minX = points[0].x, maxX = points[0].x;
    double minY = points[0].y, maxY = points[0].y;
    for (const auto& p : points) {
        minX = std::min(minX, p.x);
        maxX = std::max(maxX, p.x);
        minY = std::min(minY, p.y);
        maxY = std::max(maxY, p.y);
    }
    return {minX, minY, maxX - minX, maxY - minY};
}

Rect fallbackSize(const Object& object, double fallback) {
    double w = object.width > 0.0 ? object.width : fallback;
    double h = object.height > 0.0 ? object.height : fallback;
    return Rect::fromCenter({0.0, 0.0}, w, h);
}

} // namespace

Rect localBounds(const Object& object, const Project* project, int depth) {
    if (depth > kMaxDepth) return Rect{};
    switch (object.type) {
    case ObjectType::Shape: {
        std::vector<Point> points;
        for (const auto& path : object.paths) {
            for (const auto& sub : path.subpaths) {
                for (const auto& node : sub.nodes) {
                    points.push_back({node.x, node.y});
                    if (node.hasIn) points.push_back({node.inX, node.inY});
                    if (node.hasOut) points.push_back({node.outX, node.outY});
                }
            }
        }
        Rect r = boundsOfPoints(points);
        if (object.stroke.enabled && object.stroke.width > 0.0) {
            r = r.expanded(object.stroke.width * 0.5);
        }
        return r;
    }
    case ObjectType::Text: {
        double w = std::max(1.0, object.text.boxWidth);
        double h = std::max(1.0, object.text.boxHeight);
        return Rect::fromCenter({0.0, 0.0}, w, h);
    }
    case ObjectType::Bitmap:
        return fallbackSize(object, 100.0);
    case ObjectType::Instance: {
        if (project) {
            if (const Symbol* symbol = findSymbol(*project, object.symbolId)) {
                Rect sb = symbolBounds(*symbol, project, depth + 1);
                if (!sb.isEmpty()) {
                    return Rect::fromCenter({0.0, 0.0}, sb.width, sb.height);
                }
            }
        }
        return fallbackSize(object, 100.0);
    }
    case ObjectType::Group: {
        Rect result;
        bool any = false;
        for (const auto& child : object.children) {
            Rect cb = worldBounds(child, project, Transform{}, depth + 1);
            result = any ? result.united(cb) : cb;
            any = true;
        }
        if (!any) {
            if (object.width > 0.0 || object.height > 0.0) return fallbackSize(object, 100.0);
            return Rect{};
        }
        return result;
    }
    }
    return Rect{};
}

Rect symbolBounds(const Symbol& symbol, const Project* project, int depth) {
    if (depth > kMaxDepth) return Rect{};
    Rect result;
    bool any = false;
    for (const auto& layer : symbol.layers) {
        if (layer.spans.empty()) continue;
        for (const auto& object : layer.spans.front().objects) {
            Rect ob = worldBounds(object, project, Transform{}, depth + 1);
            if (ob.isEmpty()) continue;
            result = any ? result.united(ob) : ob;
            any = true;
        }
    }
    if (!any) {
        double w = symbol.width > 0.0 ? symbol.width : 100.0;
        double h = symbol.height > 0.0 ? symbol.height : 100.0;
        return Rect::fromCenter({0.0, 0.0}, w, h);
    }
    return result;
}

Rect worldBoundsWithTransform(const Object& object, const Project* project, const Transform& t, int depth) {
    Rect local = localBounds(object, project, depth);
    if (local.isEmpty()) {
        return {t.x, t.y, 0.0, 0.0};
    }
    std::vector<Point> corners = {
        transformPoint(t, {local.left(), local.top()}),
        transformPoint(t, {local.right(), local.top()}),
        transformPoint(t, {local.right(), local.bottom()}),
        transformPoint(t, {local.left(), local.bottom()}),
    };
    return boundsOfPoints(corners);
}

Rect worldBounds(const Object& object, const Project* project, const Transform& parent, int depth) {
    return worldBoundsWithTransform(object, project, composeTransform(parent, object.transform), depth);
}

Point toWorld(const Object& object, const Point& local, const Transform& parent) {
    return transformPoint(composeTransform(parent, object.transform), local);
}

Point toLocal(const Object& object, const Point& world, const Transform& parent) {
    return inverseTransformPoint(composeTransform(parent, object.transform), world);
}

bool hitTest(const Object& object, const Project* project, const Point& world, double tolerance,
             const Transform& parent, int depth) {
    if (depth > kMaxDepth) return false;
    Transform worldTransform = composeTransform(parent, object.transform);
    if (object.type == ObjectType::Group) {
        for (const auto& child : object.children) {
            if (hitTest(child, project, world, tolerance, worldTransform, depth + 1)) return true;
        }
        return false;
    }
    Point local = inverseTransformPoint(worldTransform, world);
    Rect bounds = localBounds(object, project, depth);
    if (bounds.isEmpty()) return false;
    // Convert tolerance into local units (approximate, uses the larger scale).
    double scale = std::max(std::abs(worldTransform.scaleX), std::abs(worldTransform.scaleY));
    double localTolerance = scale > 1e-9 ? tolerance / scale : tolerance;
    return bounds.expanded(localTolerance).contains(local);
}

void flattenGroup(const Object& group, std::vector<Object>& out) {
    for (const auto& child : group.children) {
        Object baked = child;
        baked.transform = composeTransform(group.transform, child.transform);
        if (baked.type == ObjectType::Group) {
            flattenGroup(baked, out);
        } else {
            out.push_back(std::move(baked));
        }
    }
}

} // namespace fbr::geometry
