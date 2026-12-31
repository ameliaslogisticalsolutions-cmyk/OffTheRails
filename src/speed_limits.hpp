// Speed limits of the track, worked out from its shape: how fast a train may go through each curve, and no faster than the kind
// of track allows. Knows nothing of the game. A path is the points of the track in order, so a place on the track gets the same
// limit from wherever the train sees it.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace speed_limits {

struct Point {
    float x, y;
    enum Kind { LINE, SIDE, YARD } kind = LINE;  // of the piece of track up to here: the game's, a running line of the player's, a yard or siding
};
struct Rules {
    float push = .35f;      // how hard a curve may push sideways, in g. The warning for a corner that is too fast comes at .6
    float line = 80, side = 45, yard = 15, least = 15;  // in units: for each kind of track, and the lowest there is
    float between = 25;     // less is a place to crawl, such as a yard. A line between two of them is not brought down below this
    float step = 5;         // limits are multiples of this
    float unit = 2.23694f;  // units in one m/s
};
inline Rules rules(bool metric) {
    Rules r;
    if (metric)
        r.line = 130, r.side = 70, r.yard = r.least = 25, r.between = 40, r.step = 10, r.unit = 3.6f;
    return r;
}

// The same limit all along, from one distance on the path to another. In m/s.
struct Zone {
    float from, to, limit;
    bool yard = false;
};

constexpr float half_chord = 30;    // a curve is measured from this far before a place to this far after it
constexpr float lasts = 90;          // seconds that a faster stretch has to last at its limit, or it is not worth a board
constexpr float lasts_step = 135;    // and one that is only a step faster
constexpr float behind = 6000, before = 10000;  // how far a path should reach behind the train and ahead of it, to see such a stretch whole

inline std::vector<Zone> zones(const std::vector<Point> &path, const Rules &r) {
    std::vector<Zone> all;
    if (path.size() < 2)
        return all;
    std::vector<float> along{0};
    for (size_t i = 1; i < path.size(); ++i)
        along.push_back(along.back() + std::hypot(path[i].x - path[i - 1].x, path[i].y - path[i - 1].y));
    const float end = along.back();
    const auto place = [&](float s) {
        const size_t i = size_t(std::clamp<std::ptrdiff_t>(std::upper_bound(along.begin(), along.end(), s) - along.begin(), 1, std::ptrdiff_t(path.size()) - 1));
        const float t = (s - along[i - 1]) / std::max(along[i] - along[i - 1], .01f);
        return Point{path[i - 1].x + (path[i].x - path[i - 1].x) * t, path[i - 1].y + (path[i].y - path[i - 1].y) * t};
    };
    const auto curve = [&](float s) {  // the most for the curve at s, in units
        const float a = std::max(0.f, s - half_chord), c = std::min(end, s + half_chord);
        if (s - a < half_chord / 2 || c - s < half_chord / 2)
            return r.line;  // too close to where the path ends to tell
        const Point p = place(a), q = place(s), o = place(c);
        const float pq = std::hypot(q.x - p.x, q.y - p.y), qo = std::hypot(o.x - q.x, o.y - q.y), po = std::hypot(o.x - p.x, o.y - p.y);
        const float twice = std::fabs((q.x - p.x) * (o.y - p.y) - (q.y - p.y) * (o.x - p.x));  // the size of the triangle
        const float radius = twice < .01f ? 1e6f : pq * qo * po / (2 * twice);
        return std::sqrt(r.push * 9.81f * radius) * r.unit;
    };
    for (size_t i = 1; i < path.size(); ++i) {
        if (along[i] - along[i - 1] < .01f)
            continue;
        const float most = std::min({path[i].kind == Point::YARD ? r.yard : path[i].kind == Point::SIDE ? r.side : r.line, curve(along[i - 1]), curve(along[i])});
        const float limit = std::max(r.least, std::floor(most / r.step + .001f) * r.step) / r.unit;
        const bool yard = path[i].kind == Point::YARD;
        if (!all.empty() && std::fabs(all.back().limit - limit) < .01f && all.back().yard == yard)
            all.back().to = along[i];
        else
            all.push_back({along[i - 1], along[i], limit, yard});
    }
    // Limits have to be steady to be of use. A stretch that is too short for its limit takes the lower one beside it, the fastest
    // first, and no limit is ever raised. The first and the last go on beyond the path: they stay. A place to crawl, such as a yard
    // or a sharp switch, does not slow down the line beside it: that takes the limit on its other side. Between two such places it
    // gets a limit that lasts, or theirs if it is only a few hundred metres.
    const auto short_ = [&](const Zone &z, float lower) {
        return z.to - z.from < z.limit * ((z.limit - lower) * r.unit < r.step * 1.5f ? lasts_step : lasts);
    };
    const auto crawl = [&](const Zone &z) { return z.yard || z.limit * r.unit < r.between - .1f; };
    std::vector<bool> settled(all.size());
    for (;;) {
        size_t high = 0;
        float to = 0;
        for (size_t i = 1; i + 1 < all.size(); ++i) {
            const Zone &a = all[i - 1], &z = all[i], &b = all[i + 1];
            if (settled[i] || (high && z.limit <= all[high].limit))
                continue;
            const bool over_a = z.limit > a.limit + .01f, over_b = z.limit > b.limit + .01f;
            const bool to_a = over_a && (crawl(z) || !crawl(a)), to_b = over_b && (crawl(z) || !crawl(b));
            float lower = 0;
            if (to_a || to_b)
                lower = to_a && to_b ? std::min(a.limit, b.limit) : to_a ? a.limit : b.limit;
            else if (over_a && over_b && (z.to - z.from) * r.unit < r.between * lasts / 2)
                lower = std::min(a.limit, b.limit);  // only a way across, from one part of a yard to another
            else if (over_a && over_b)
                lower = std::min(z.limit, std::max(r.between, std::floor((z.to - z.from) / lasts * r.unit / r.step) * r.step) / r.unit);
            else
                continue;
            if (short_(z, to_a || to_b ? lower : 0))
                high = i, to = lower;
        }
        if (!high)
            return all;
        all[high].limit = to, settled[high] = true;
        for (size_t i = high + 1; i >= high && i > 0; --i)
            if (std::fabs(all[i].limit - all[i - 1].limit) < .01f && all[i].yard == all[i - 1].yard) {
                all[i - 1].to = all[i].to, settled[i - 1] = false;
                all.erase(all.begin() + std::ptrdiff_t(i)), settled.erase(settled.begin() + std::ptrdiff_t(i));
            }
    }
}

struct Now {
    float limit = -1;               // m/s for where the train is, or -1: not known
    float next = -1, next_far = -1;  // the next other one ahead and the metres to it, or -1
    bool slow_down = false;          // it is time to brake for that one
};
// For a train that reaches from `back` to `nose` on the path: a higher limit counts once the last car is there too. If a train
// at `speed` that slows down by `brakes` has to brake for a lower one ahead, the next one is the one to brake for first.
inline Now look(const std::vector<Zone> &all, float back, float nose, float speed, float brakes) {
    Now n;
    float soonest = speed * 6;  // seconds to notice it and to ease off
    for (const Zone &z : all) {
        if (z.to > back && z.from <= nose) {
            if (n.limit < 0 || z.limit < n.limit)
                n.limit = z.limit;
        } else if (z.from > nose && speed > z.limit + .5f) {
            const float left = z.from - nose - (speed * speed - z.limit * z.limit) / (2 * std::max(brakes, .1f));
            if (left < soonest)
                soonest = left, n.next = z.limit, n.next_far = z.from - nose, n.slow_down = true;
        }
    }
    for (const Zone &z : all)
        if (n.next < 0 && z.from > nose && z.from < nose + 2000 && std::fabs(z.limit - n.limit) > .01f)
            n.next = z.limit, n.next_far = z.from - nose;
    return n;
}

}  // namespace speed_limits
