#include "flashreborn/document/ObjectFactory.h"

#include "flashreborn/core/Uuid.h"

#include <algorithm>
#include <cmath>

namespace fbr::factory {

namespace {
constexpr double kKappa = 0.5522847498307936;

Object baseObject(ObjectType type, const std::string& name, const std::string& prefix) {
    Object object;
    object.id = ids::generate(prefix);
    object.name = name;
    object.type = type;
    return object;
}

void translatePaths(std::vector<VectorPath>& paths, double dx, double dy) {
    for (auto& path : paths) {
        for (auto& sub : path.subpaths) {
            for (auto& node : sub.nodes) {
                node.x += dx;
                node.y += dy;
                node.inX += dx;
                node.inY += dy;
                node.outX += dx;
                node.outY += dy;
            }
        }
    }
}
} // namespace

Rect pathBounds(const std::vector<VectorPath>& paths, double strokeWidth) {
    bool any = false;
    double minX = 0, maxX = 0, minY = 0, maxY = 0;
    auto include = [&](double x, double y) {
        if (!any) {
            minX = maxX = x;
            minY = maxY = y;
            any = true;
        } else {
            minX = std::min(minX, x);
            maxX = std::max(maxX, x);
            minY = std::min(minY, y);
            maxY = std::max(maxY, y);
        }
    };
    for (const auto& path : paths) {
        for (const auto& sub : path.subpaths) {
            for (const auto& node : sub.nodes) {
                include(node.x, node.y);
                if (node.hasIn) include(node.inX, node.inY);
                if (node.hasOut) include(node.outX, node.outY);
            }
        }
    }
    if (!any) return Rect{};
    Rect rect{minX, minY, maxX - minX, maxY - minY};
    return strokeWidth > 0.0 ? rect.expanded(strokeWidth * 0.5) : rect;
}

void normalizeShape(Object& shape) {
    Rect bounds = pathBounds(shape.paths, 0.0);
    if (bounds.isEmpty() && bounds.width == 0.0 && bounds.height == 0.0) return;
    Point center = bounds.center();
    translatePaths(shape.paths, -center.x, -center.y);
    shape.transform.x += center.x;
    shape.transform.y += center.y;
}

Object createShape(const std::vector<VectorPath>& paths, const FillStyle& fill, const StrokeStyle& stroke,
                   const std::string& name) {
    Object object = baseObject(ObjectType::Shape, name, "obj");
    object.paths = paths;
    object.fill = fill;
    object.stroke = stroke;
    normalizeShape(object);
    return object;
}

Object createRect(const Rect& rect, const FillStyle& fill, const StrokeStyle& stroke, double cornerRadius,
                  const std::string& name) {
    Rect r = rect.normalized();
    double radius = std::clamp(cornerRadius, 0.0, std::min(r.width, r.height) * 0.5);
    SubPath sub;
    sub.closed = true;
    auto addNode = [&](double x, double y, bool hasIn, double inX, double inY, bool hasOut, double outX, double outY) {
        PathNode n;
        n.x = x;
        n.y = y;
        n.hasIn = hasIn;
        n.inX = inX;
        n.inY = inY;
        n.hasOut = hasOut;
        n.outX = outX;
        n.outY = outY;
        sub.nodes.push_back(n);
    };
    if (radius <= 0.001) {
        addNode(r.left(), r.top(), false, 0, 0, false, 0, 0);
        addNode(r.right(), r.top(), false, 0, 0, false, 0, 0);
        addNode(r.right(), r.bottom(), false, 0, 0, false, 0, 0);
        addNode(r.left(), r.bottom(), false, 0, 0, false, 0, 0);
    } else {
        double k = radius * (1.0 - kKappa);
        double l = r.left(), t = r.top(), rr = r.right(), b = r.bottom();
        addNode(l + radius, t, true, l + k, t, false, 0, 0);
        addNode(rr - radius, t, false, 0, 0, true, rr - k, t);
        addNode(rr, t + radius, true, rr, t + k, false, 0, 0);
        addNode(rr, b - radius, false, 0, 0, true, rr, b - k);
        addNode(rr - radius, b, true, rr - k, b, false, 0, 0);
        addNode(l + radius, b, false, 0, 0, true, l + k, b);
        addNode(l, b - radius, true, l, b - k, false, 0, 0);
        addNode(l, t + radius, false, 0, 0, true, l, t + k);
    }
    VectorPath path;
    path.subpaths.push_back(std::move(sub));
    return createShape({path}, fill, stroke, name);
}

Object createEllipse(const Rect& rect, const FillStyle& fill, const StrokeStyle& stroke, const std::string& name) {
    Rect r = rect.normalized();
    double cx = r.x + r.width * 0.5;
    double cy = r.y + r.height * 0.5;
    double rx = r.width * 0.5;
    double ry = r.height * 0.5;
    double kx = rx * kKappa;
    double ky = ry * kKappa;
    SubPath sub;
    sub.closed = true;
    auto addNode = [&](double x, double y, double inX, double inY, double outX, double outY) {
        PathNode n;
        n.x = x;
        n.y = y;
        n.hasIn = true;
        n.inX = inX;
        n.inY = inY;
        n.hasOut = true;
        n.outX = outX;
        n.outY = outY;
        sub.nodes.push_back(n);
    };
    addNode(cx + rx, cy, cx + rx, cy - ky, cx + rx, cy + ky);
    addNode(cx, cy + ry, cx + kx, cy + ry, cx - kx, cy + ry);
    addNode(cx - rx, cy, cx - rx, cy + ky, cx - rx, cy - ky);
    addNode(cx, cy - ry, cx - kx, cy - ry, cx + kx, cy - ry);
    VectorPath path;
    path.subpaths.push_back(std::move(sub));
    return createShape({path}, fill, stroke, name);
}

Object createLine(const Point& a, const Point& b, const StrokeStyle& stroke, const std::string& name) {
    SubPath sub;
    sub.closed = false;
    PathNode na;
    na.x = a.x;
    na.y = a.y;
    PathNode nb;
    nb.x = b.x;
    nb.y = b.y;
    sub.nodes.push_back(na);
    sub.nodes.push_back(nb);
    VectorPath path;
    path.subpaths.push_back(std::move(sub));
    FillStyle fill;
    fill.type = FillType::None;
    return createShape({path}, fill, stroke, name);
}

Object createPencil(const std::vector<Point>& points, const FillStyle& fill, const StrokeStyle& stroke,
                    const std::string& name) {
    SubPath sub;
    sub.closed = false;
    if (points.size() == 1) {
        PathNode n;
        n.x = points[0].x;
        n.y = points[0].y;
        sub.nodes.push_back(n);
    } else {
        for (std::size_t i = 0; i < points.size(); ++i) {
            PathNode n;
            n.x = points[i].x;
            n.y = points[i].y;
            const Point& prev = points[i == 0 ? 0 : i - 1];
            const Point& next = points[i + 1 >= points.size() ? points.size() - 1 : i + 1];
            double dx = (next.x - prev.x) / 6.0;
            double dy = (next.y - prev.y) / 6.0;
            if (i > 0) {
                n.hasIn = true;
                n.inX = n.x - dx;
                n.inY = n.y - dy;
            }
            if (i + 1 < points.size()) {
                n.hasOut = true;
                n.outX = n.x + dx;
                n.outY = n.y + dy;
            }
            sub.nodes.push_back(n);
        }
    }
    VectorPath path;
    path.subpaths.push_back(std::move(sub));
    return createShape({path}, fill, stroke, name);
}

Object createText(const Point& center, const std::string& content, const std::string& name) {
    Object object = baseObject(ObjectType::Text, name, "obj");
    object.text.content = content;
    object.text.boxWidth = std::max(120.0, static_cast<double>(content.size()) * 14.0 + 24.0);
    object.text.boxHeight = 44.0;
    object.transform.x = center.x;
    object.transform.y = center.y;
    object.width = object.text.boxWidth;
    object.height = object.text.boxHeight;
    return object;
}

Object createBitmap(const std::string& assetId, double width, double height, const Point& center,
                    const std::string& name) {
    Object object = baseObject(ObjectType::Bitmap, name, "obj");
    object.assetId = assetId;
    object.width = width > 0.0 ? width : 100.0;
    object.height = height > 0.0 ? height : 100.0;
    object.transform.x = center.x;
    object.transform.y = center.y;
    return object;
}

Object createInstance(const std::string& symbolId, double width, double height, const Point& center,
                      const std::string& name) {
    Object object = baseObject(ObjectType::Instance, name, "obj");
    object.symbolId = symbolId;
    object.width = width > 0.0 ? width : 100.0;
    object.height = height > 0.0 ? height : 100.0;
    object.transform.x = center.x;
    object.transform.y = center.y;
    return object;
}

Object createGroup(std::vector<Object> children, const std::string& name) {
    Object object = baseObject(ObjectType::Group, name, "grp");
    object.children = std::move(children);
    return object;
}

} // namespace fbr::factory
