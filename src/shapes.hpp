// Smooth shapes for the display. The launcher draws rectangles and triangles with hard edges, so round things are worked out here
// as triangles whose outermost pixel fades away. They are not pictures (canvases) on purpose: the launcher has only 64 of those for
// all mods together, and gives none when they are taken.
//
// Like pengvin::rect, a shape lasts one frame: say it every frame. All of them lie under pengvin::rect and pengvin::text.
#pragma once

#include <pengvin_mod.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <utility>
#include <vector>

namespace shapes {

enum Kind : int { ROUND, RING, ARC, STROKE };  // a rectangle with round corners, a circle's line, a part of one, a straight line
struct Shape {
    Kind kind;
    float x, y, w, h;  // fractions of the view
    // ROUND: the radius of the corners. RING: how thick. ARC: how thick, from and to in degrees, 0 at the right, clockwise.
    // STROKE: how thick, then both ends as parts of the box. Radius and thickness are fractions of the view's height.
    float a, b, c, d, e;
    uint32_t rgba;
};

inline std::atomic<float> aspect{16.f / 9};  // of the view, as it was drawn last
inline std::vector<Shape> pending, shown;
inline std::mutex lock;

// Widths here are fractions of the view's HEIGHT, so that round things are round on every screen.
inline float wide(float by_height) { return by_height / aspect; }

inline void round(float x, float y, float w, float h, float radius, uint32_t rgba) { pending.push_back({ROUND, x, y, w, h, radius, 0, 0, 0, 0, rgba}); }
inline void disc(float x, float y, float radius, uint32_t rgba) { round(x - wide(radius), y - radius, 2 * wide(radius), 2 * radius, radius, rgba); }
inline void ring(float x, float y, float radius, float thick, uint32_t rgba) {
    pending.push_back({RING, x - wide(radius), y - radius, 2 * wide(radius), 2 * radius, thick, 0, 0, 0, 0, rgba});
}
inline void arc(float x, float y, float radius, float thick, float from, float to, uint32_t rgba) {
    if (to > from)
        pending.push_back({ARC, x - wide(radius), y - radius, 2 * wide(radius), 2 * radius, thick, from, to, 0, 0, rgba});
}
// A line in a box in the middle of x and y, `size` high and wide. The ends are parts of the box, 0 to 1.
inline void stroke(float x, float y, float size, float thick, float x0, float y0, float x1, float y1, uint32_t rgba) {
    pending.push_back({STROKE, x - wide(size) / 2, y - size / 2, wide(size), size, thick, x0, y0, x1, y1, rgba});
}

// The frame is complete: what was said since the last one is what to draw.
inline void frame() {
    std::lock_guard<std::mutex> hold(lock);
    shown.swap(pending);
    pending.clear();
}

using Mesh = std::pair<std::vector<pengvin_mesh_vertex_t>, std::vector<uint32_t>>;
constexpr float turn = 3.14159265f / 180;
struct Way { float x, y, dx, dy; };  // a middle, and the direction to the edge from there, 1 long

inline uint32_t point(Mesh &m, float x, float y, uint32_t rgba, float strength) {
    const auto part = [&](int shift) { return float(rgba >> shift & 255) / 255; };
    m.first.push_back({x, y, 0, 0, part(24), part(16), part(8), part(0) * strength});
    return uint32_t(m.first.size() - 1);
}
inline void square(Mesh &m, uint32_t a, uint32_t b, uint32_t c, uint32_t d) { m.second.insert(m.second.end(), {a, b, c, a, c, d}); }
// Degrees between two points of a circle, so that the straight line between them is less than a tenth of a pixel off.
inline float step(float radius) { return std::clamp(2 * std::acos(1 - .1f / std::max(radius, .2f)) / turn, 1.f, 45.f); }
inline void around(std::vector<Way> &out, float x, float y, float from, float to, float radius) {
    const int n = std::max(1, int(std::ceil((to - from) / step(radius))));
    for (int i = 0; i <= n; ++i) {
        const float a = (from + (to - from) * float(i) / float(n)) * turn;
        out.push_back({x, y, std::cos(a), std::sin(a)});
    }
}
// All that is nearer to the hub than the edge, which is `radius` from the middles. What is thinner than a pixel is fainter instead.
inline void fill(Mesh &m, const std::vector<Way> &edge, float radius, float hub_x, float hub_y, uint32_t rgba) {
    const float in = std::max(radius - .5f, 0.f), strength = std::min(1.f, 2 * radius);
    const uint32_t hub = point(m, hub_x, hub_y, rgba, strength);
    for (size_t i = 0; i < edge.size(); ++i) {
        const Way &e = edge[i];
        const uint32_t inner = point(m, e.x + e.dx * in, e.y + e.dy * in, rgba, strength);
        const uint32_t outer = point(m, e.x + e.dx * (radius + .5f), e.y + e.dy * (radius + .5f), rgba, 0);
        if (i) {
            m.second.insert(m.second.end(), {hub, inner - 2, inner});
            square(m, inner - 2, outer - 2, outer, inner);
        }
    }
}
// A part of a circle's line, `thick` wide around `radius`. Its ends are cut straight.
inline void bow(Mesh &m, float x, float y, float radius, float thick, float from, float to, uint32_t rgba) {
    const bool whole = to - from >= 360;
    const float half = thick / 2, full = std::max(half - .5f, 0.f), pixel = 1 / (std::max(radius, 1.f) * turn), most = (to - from) / pixel;
    const float strength = std::min(1.f, thick) * (whole ? 1 : std::min(1.f, most)), soft = whole ? 0 : std::min(.5f, most / 2) * pixel;
    std::vector<std::pair<float, float>> cuts;  // the angle, and how strong it is there
    if (!whole)
        cuts.push_back({from - pixel / 2, 0.f});
    const float a = from + soft, b = to - soft;
    const int n = std::max(1, int(std::ceil((b - a) / step(radius + half))));
    for (int i = 0; i <= n; ++i)
        cuts.push_back({a + (b - a) * float(i) / float(n), strength});
    if (!whole)
        cuts.push_back({to + pixel / 2, 0.f});
    const float at[] = {std::max(radius - half - .5f, 0.f), radius - full, radius + full, radius + half + .5f};
    for (size_t i = 0; i < cuts.size(); ++i) {
        const float c = std::cos(cuts[i].first * turn), s = std::sin(cuts[i].first * turn);
        uint32_t last = 0;
        for (int k = 0; k < 4; ++k)
            last = point(m, x + c * at[k], y + s * at[k], rgba, k == 1 || k == 2 ? cuts[i].second : 0);
        if (i)
            for (uint32_t k = last - 3; k < last; ++k)
                square(m, k - 4, k - 3, k + 1, k);
    }
}

inline void draw(const pengvin_overlay_t *surface) {
    const float vw = surface->width, vh = surface->height;
    if (!(vw > 0 && vh > 0 && std::isfinite(vw) && std::isfinite(vh)))
        return;
    aspect = vw / vh;
    static std::vector<Shape> now;
    {
        std::lock_guard<std::mutex> hold(lock);
        now = shown;
    }
    const bool can = surface->size >= offsetof(pengvin_overlay_t, draw_mesh) + sizeof(surface->draw_mesh) && surface->draw_mesh;
    static Mesh mesh;
    static std::vector<Way> edge;
    for (const Shape &s : now) {
        // On whole pixels, so that straight sides are sharp.
        const float left = std::round(s.x * vw), top = std::round(s.y * vh);
        const float w = std::round((s.x + s.w) * vw) - left, h = std::round((s.y + s.h) * vh) - top;
        if (!(w >= 1 && h >= 1 && w <= 8192 && h <= 8192))
            continue;
        const auto part = [&](int shift) { return float(s.rgba >> shift & 255) / 255; };
        const auto rect = [&](float x, float y, float wide, float high) {
            if (wide > 0 && high > 0)
                surface->rect(surface->ctx, x, y, wide, high, part(24), part(16), part(8), part(0), 0);
        };
        mesh.first.clear(), mesh.second.clear(), edge.clear();
        const float mx = left + w / 2, my = top + h / 2, small = std::min(w, h) / 2, thick = s.a * vh;
        if (s.kind == ROUND) {
            if (thick < .5f || !can) {  // no soft edges: square corners
                rect(left, top, w, h);
                continue;
            }
            if (thick >= small - .5f && std::fabs(w - h) <= 1) {
                around(edge, mx, my, 0, 360, small);
                fill(mesh, edge, small, mx, my, s.rgba);
            } else {
                const float r = std::max(1.f, std::floor(std::min(std::round(thick), small)));
                if (2 * r > std::min(w, h)) {  // a line of one pixel
                    rect(left, top, w, h);
                    continue;
                }
                rect(left + r, top, w - 2 * r, r);
                rect(left, top + r, w, h - 2 * r);
                rect(left + r, top + h - r, w - 2 * r, r);
                for (int k = 0; k < 4; ++k) {  // bottom right, bottom left, top left, top right
                    const float x = k == 0 || k == 3 ? left + w - r : left + r, y = k < 2 ? top + h - r : top + r;
                    edge.clear();
                    around(edge, x, y, 90 * float(k), 90 * float(k + 1), r);
                    fill(mesh, edge, r, x, y, s.rgba);
                }
            }
        } else if (s.kind == STROKE) {
            const float ax = left + s.b * w, ay = top + s.c * h, bx = left + s.d * w, by = top + s.e * h;
            const float angle = std::atan2(by - ay, bx - ax) / turn;
            around(edge, bx, by, angle - 90, angle + 90, thick / 2);
            around(edge, ax, ay, angle + 90, angle + 270, thick / 2);
            edge.push_back(edge.front());
            fill(mesh, edge, thick / 2, (ax + bx) / 2, (ay + by) / 2, s.rgba);
        } else {
            bow(mesh, mx, my, small - thick / 2, thick, s.kind == RING ? 0 : s.b, s.kind == RING ? 360 : std::min(s.c, s.b + 360), s.rgba);
        }
        if (can && !mesh.second.empty())
            surface->draw_mesh(surface->ctx, 0, mesh.first.data(), mesh.first.size(), mesh.second.data(), mesh.second.size());
    }
}

}  // namespace shapes
