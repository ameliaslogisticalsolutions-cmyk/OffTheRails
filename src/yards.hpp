// Which of the player's own track is a running line, and which is yard or siding, from the shape of the track alone.
// Almost all of it is yard. A running line is a stretch without a switch that is longer than a siding is, and has no more than
// one other track beside it along most of it. Nothing in here calls the game.
#pragma once

#include "car_tracks.h"

#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace yards {

constexpr float longest_siding = 700;  // as in car_tracks: more is a line that leads somewhere
constexpr float beside = 30;           // tracks closer than this are the same yard

inline uint64_t step(uint32_t a, uint32_t b) { return a < b ? uint64_t(a) << 32 | b : uint64_t(b) << 32 | a; }

// The steps, from one point to the next, of the running lines.
inline std::unordered_set<uint64_t> running_lines(const car_tracks::Track &track) {
    using car_tracks::P;
    std::unordered_set<uint64_t> lines;
    std::unordered_map<int64_t, std::vector<P>> squares;
    const auto square = [](int x, int y) { return int64_t(x) * 100000 + y; };
    const auto part = [](float v) { return int(std::floor(v / 40)); };
    for (const auto &[id, n] : track)
        squares[square(part(n.at.x), part(n.at.y))].push_back(n.at);
    const auto abreast = [&](P a, P b) {  // how many tracks, this one too
        const float d = std::max(car_tracks::apart(a, b), .01f), dx = (b.x - a.x) / d, dy = (b.y - a.y) / d;
        std::vector<float> aside;
        for (int i = -1; i <= 1; ++i)
            for (int j = -1; j <= 1; ++j)
                if (const auto s = squares.find(square(part(a.x) + i, part(a.y) + j)); s != squares.end())
                    for (P p : s->second)
                        if (const float x = p.x - a.x, y = p.y - a.y, side = x * dy - y * dx; std::fabs(x * dx + y * dy) < 13 && std::fabs(side) < beside && std::fabs(p.z - a.z) < 8)
                            aside.push_back(side);
        std::sort(aside.begin(), aside.end());
        int n = 0;
        float last = -1e9f;
        for (float s : aside)
            if (s - last > 2.5f)
                ++n, last = s;
        return n;
    };
    for (const car_tracks::Piece &p : car_tracks::pieces_of(track, car_tracks::both_ways(track))) {
        if (!p.own || p.length <= longest_siding)
            continue;
        float all = 0, crowded = 0;
        for (size_t i = 1; i < p.line.size(); ++i) {
            const float d = car_tracks::apart(p.line[i], p.line[i - 1]);
            all += d, crowded += abreast(p.line[i - 1], p.line[i]) >= 3 ? d : 0;
        }
        if (crowded * 2 < all)
            for (size_t i = 1; i < p.ids.size(); ++i)
                lines.insert(step(p.ids[i - 1], p.ids[i]));
    }
    return lines;
}

}  // namespace yards
