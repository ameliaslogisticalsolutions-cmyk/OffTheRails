// Shapes that the parts of the mod place in the game's world: worked out on a script, drawn with the overlay. In fractions of
// the view. One that was not shown again for a moment is gone, such as while the game is paused.
#pragma once

#include <pengvin_mod.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <vector>

namespace world {

struct Quad {
    float x[4], y[4];  // around it, in order
    uint32_t rgba;
};
enum Layer { TRACK_NODES, STOP_HERE, PLACED, LAYERS };  // the later ones on top

struct Shown {
    std::vector<Quad> quads;
    std::chrono::steady_clock::time_point at;
};
inline std::mutex lock;
inline Shown layers[LAYERS];

inline void show(Layer layer, std::vector<Quad> quads) {
    std::lock_guard<std::mutex> hold(lock);
    layers[layer] = {std::move(quads), std::chrono::steady_clock::now()};
}

// A line on the screen, `wide` thick by the height of the view. The view is `aspect` times as wide as high.
inline Quad stroke(float ax, float ay, float bx, float by, float wide, float aspect, uint32_t rgba) {
    const float dx = (bx - ax) * aspect, dy = by - ay, d = std::max(std::hypot(dx, dy), 1e-6f);
    const float ox = -dy / d * wide / 2 / aspect, oy = dx / d * wide / 2;
    return {{ax + ox, bx + ox, bx - ox, ax - ox}, {ay + oy, by + oy, by - oy, ay - oy}, rgba};
}
inline Quad dot(float x, float y, float size, float aspect, uint32_t rgba) {
    const float w = size / aspect / 2, h = size / 2;
    return {{x, x + w, x, x - w}, {y - h, y, y + h, y}, rgba};
}
inline std::atomic<bool> behind{false};  // a menu of the game, such as its map, is over the picture: nothing of the mod is drawn, and no key is its own
inline std::atomic<float> aspect{16.f / 9};  // of the view, as it was drawn last

inline void draw(const pengvin_overlay_t *surface) {
    if (surface->width > 0 && surface->height > 0)
        aspect = float(surface->width) / float(surface->height);
    if (!surface->triangle)
        return;
    std::vector<Quad> now;
    {
        std::lock_guard<std::mutex> hold(lock);
        for (const Shown &s : layers)
            if (std::chrono::steady_clock::now() - s.at < std::chrono::milliseconds(150))
                now.insert(now.end(), s.quads.begin(), s.quads.end());
    }
    const float w = float(surface->width), h = float(surface->height);
    for (const Quad &q : now) {
        const auto part = [&](int shift) { return float(q.rgba >> shift & 255) / 255; };
        for (const int third : {1, 2})
            surface->triangle(surface->ctx, q.x[0] * w, q.y[0] * h, q.x[third] * w, q.y[third] * h, q.x[third + 1] * w, q.y[third + 1] * h,
                              part(24), part(16), part(8), part(0));
    }
}

}  // namespace world
