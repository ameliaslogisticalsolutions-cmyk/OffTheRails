// Finds the way over the track to a place: how far it is, which way each switch has to be set for it, and where it runs.
// Knows nothing of the game. The graph is made from the points that are known, by whoever knows how a train can go on from one.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <queue>
#include <unordered_map>
#include <utility>
#include <vector>

namespace route {

constexpr uint32_t nowhere = 0xFFFFFFFF;
constexpr float unreachable = 1e9f;

struct Place {
    float x, y, z;
};
inline float apart(Place a, Place b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

// A train that comes from one point to the next is in the state of that step. A train goes on from one step to others, never
// back the way it came.
class Net {
public:
    // Where a train can go on to from `here` when it came from `back`, with every switch set either way.
    using Ways = std::function<void(uint32_t back, uint32_t here, std::vector<uint32_t> &on)>;

    void clear() { *this = {}; }
    // Every point with those beside it, then link(). A place that `barred` is true for is left out.
    void add(uint32_t id, Place at, const std::vector<uint32_t> &beside) {
        const int n = number(id);
        points[size_t(n)].at = at, points[size_t(n)].known = true;
        for (uint32_t to : beside)
            if (to != id)
                step(n, number(to));
    }
    void link(const Ways &ways, const std::function<bool(Place)> &barred) {
        // Steps may be named from one side only, and the ways on may name others.
        std::vector<uint32_t> on;
        std::vector<std::vector<int>> next;
        for (size_t s = 0; s < steps.size(); ++s) {
            const Step now = steps[s];
            next.resize(steps.size());
            if (!points[size_t(now.to)].known || !points[size_t(now.from)].known || barred(points[size_t(now.to)].at))
                continue;
            on.clear();
            ways(points[size_t(now.from)].id, points[size_t(now.to)].id, on);
            std::vector<int> found;
            for (uint32_t to : on)
                if (const auto p = numbers.find(to); p != numbers.end() && p->second != now.from && points[size_t(p->second)].known)
                    found.push_back(step(now.to, p->second));
            next.resize(steps.size());
            next[s] = std::move(found);
        }
        next.resize(steps.size());
        onward = std::move(next);
        before.assign(steps.size(), {});
        for (size_t s = 0; s < steps.size(); ++s)
            for (int to : onward[s])
                before[size_t(to)].push_back(int(s));
    }
    size_t size() const { return points.size(); }

    // From here on far() and way() are about reaching one of these places, from any side. False if none is on known track.
    bool aim(const std::vector<Place> &goals) {
        const bool any = spread(goals, far_, false);
        spread(goals, turned_, true);
        return any;
    }
    // The same for a train that may also stop and go back the other way, as when it backs into a siding past a switch.
    // Each time counts as `turning` metres: the whole train has to be past the switch first.
    float far_turning(uint32_t back, uint32_t here, Place at) const { return far_in(turned_, back, here, at); }
    std::vector<Place> way_turning(uint32_t back, uint32_t here, float most = 60000) const { return way_in(turned_, back, here, most, true); }
    static constexpr float turning = 150;
    // Metres to go for a train at `at` on its way from one point to the next.
    float far(uint32_t back, uint32_t here, Place at) const { return far_in(far_, back, here, at); }
    // The points on the shortest way from there, the first one included.
    std::vector<Place> way(uint32_t back, uint32_t here, float most = 60000) const { return way_in(far_, back, here, most, false); }

private:
    bool spread(const std::vector<Place> &goals, std::vector<float> &far_, bool may_turn) const {
        far_.assign(steps.size(), unreachable);
        std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> todo;
        for (Place g : goals) {
            float best = 12;
            for (const Step &s : steps)
                best = std::min(best, beside(s, g).first);
            if (best >= 12)
                continue;
            for (size_t s = 0; s < steps.size(); ++s)
                if (const auto [aside, rest] = beside(steps[s], g); aside < best + .3f && rest < far_[s])
                    far_[s] = rest, todo.push({rest, int(s)});
        }
        const bool any = !todo.empty();
        while (!todo.empty()) {
            const auto [now, s] = todo.top();
            todo.pop();
            if (now > far_[size_t(s)])
                continue;
            for (int b : before[size_t(s)])
                if (const float d = now + long_(steps[size_t(b)]); d < far_[size_t(b)])
                    far_[size_t(b)] = d, todo.push({d, b});
            if (may_turn)
                if (const int b = back_of(s); b >= 0)
                    if (const float d = now + long_(steps[size_t(b)]) + turning; d < far_[size_t(b)])
                        far_[size_t(b)] = d, todo.push({d, b});
        }
        return any;
    }
    float far_in(const std::vector<float> &far_, uint32_t back, uint32_t here, Place at) const {
        const int s = find(back, here);
        if (s < 0 || size_t(s) >= far_.size() || far_[size_t(s)] >= unreachable)
            return unreachable;
        return std::max(0.f, far_[size_t(s)] - (long_(steps[size_t(s)]) - apart(at, points[size_t(steps[size_t(s)].to)].at)));
    }
    std::vector<Place> way_in(const std::vector<float> &far_, uint32_t back, uint32_t here, float most, bool may_turn) const {
        std::vector<Place> all;
        int s = find(back, here);
        if (s < 0 || size_t(s) >= far_.size() || far_[size_t(s)] >= unreachable)
            return all;
        for (float gone = 0; gone < most && all.size() < steps.size();) {
            all.push_back(points[size_t(steps[size_t(s)].to)].at);
            int best = -1;
            for (int to : onward[size_t(s)])
                if (far_[size_t(to)] < far_[size_t(s)] && (best < 0 || far_[size_t(to)] < far_[size_t(best)]))
                    best = to;
            if (may_turn)
                if (const int b = back_of(s); b >= 0 && far_[size_t(b)] < far_[size_t(s)] && (best < 0 || far_[size_t(b)] + turning < far_[size_t(best)]))
                    best = b;
            if (best < 0)
                break;
            s = best, gone += long_(steps[size_t(s)]);
        }
        return all;
    }

    struct Point {
        uint32_t id = nowhere;
        Place at{};
        bool known = false;
        std::vector<std::pair<int, int>> out;  // to that point, by that step
    };
    struct Step {
        int from, to;
    };
    std::vector<Point> points;
    std::vector<Step> steps;
    std::unordered_map<uint32_t, int> numbers;
    std::vector<std::vector<int>> onward, before;
    std::vector<float> far_, turned_;

    int number(uint32_t id) {
        const auto [p, fresh] = numbers.try_emplace(id, int(points.size()));
        if (fresh)
            points.push_back({id, {}, false, {}});
        return p->second;
    }
    int find(uint32_t a, uint32_t b) const {
        const auto p = numbers.find(a), q = numbers.find(b);
        if (p == numbers.end() || q == numbers.end())
            return -1;
        for (const auto &[to, s] : points[size_t(p->second)].out)
            if (to == q->second)
                return s;
        return -1;
    }
    int back_of(int s) const {
        for (const auto &[to, b] : points[size_t(steps[size_t(s)].to)].out)
            if (to == steps[size_t(s)].from)
                return b;
        return -1;
    }
    int one_way(int a, int b) {
        for (const auto &[to, s] : points[size_t(a)].out)
            if (to == b)
                return s;
        points[size_t(a)].out.push_back({b, int(steps.size())});
        steps.push_back({a, b});
        return int(steps.size()) - 1;
    }
    int step(int a, int b) {
        const int s = one_way(a, b);
        one_way(b, a);
        return s;
    }
    float long_(const Step &s) const { return apart(points[size_t(s.from)].at, points[size_t(s.to)].at); }
    // How far a place is beside a step, and how much of the step is left up to there from its start.
    std::pair<float, float> beside(const Step &s, Place g) const {
        const Point &a = points[size_t(s.from)], &b = points[size_t(s.to)];
        if (!a.known || !b.known)
            return {unreachable, 0.f};
        const float dx = b.at.x - a.at.x, dy = b.at.y - a.at.y, size = std::max(dx * dx + dy * dy, .01f);
        const float t = std::clamp(((g.x - a.at.x) * dx + (g.y - a.at.y) * dy) / size, 0.f, 1.f);
        const Place on{a.at.x + dx * t, a.at.y + dy * t, a.at.z + (b.at.z - a.at.z) * t};
        if (std::fabs(on.z - g.z) > 8)
            return {unreachable, 0.f};
        return {std::hypot(on.x - g.x, on.y - g.y), std::sqrt(size) * t};
    }
};

// Places along a way, evenly, so that a mark on each of them shows it on the map. No more than `most`, at least `least` apart.
inline std::vector<Place> marks(const std::vector<Place> &way, float least, size_t most) {
    float whole = 0;
    for (size_t i = 1; i < way.size(); ++i)
        whole += apart(way[i], way[i - 1]);
    const float every = std::max(least, whole / float(std::max<size_t>(most, 1)));
    std::vector<Place> all;
    float to_next = every / 2;
    for (size_t i = 1; i < way.size(); ++i) {
        const float size = apart(way[i], way[i - 1]);
        for (; to_next <= size && size > 0 && all.size() < most; to_next += every) {
            const float t = to_next / size;
            all.push_back({way[i - 1].x + (way[i].x - way[i - 1].x) * t, way[i - 1].y + (way[i].y - way[i - 1].y) * t, way[i - 1].z + (way[i].z - way[i - 1].z) * t});
        }
        to_next -= size;
    }
    return all;
}

}  // namespace route
