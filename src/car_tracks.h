// Which tracks of a yard are good for cars to wait on, from the shape of the track alone.
//
// A track is taken only if
// - it is the player's own, from switch to switch or from a switch to its end, and no longer than a siding is,
// - a cut of two cars and its locomotive fit on it, clear of the switches, of the end and of the tracks beside it,
// - a train gets from it to the game's track,
// - trains can still get past: around a track that is open at both ends another free one of the player's own leads close by,
// - it leaves at least half of the tracks around it free. So a track that is alone is never taken.
// What is marked by hand, or needed for something else, is given as taken or as kept free, and comes first.
//
// Nothing in here calls the game.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <queue>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>

namespace car_tracks {

struct P {
    float x = 0, y = 0, z = 0;
};
inline float apart(P a, P b) { return std::hypot(a.x - b.x, a.y - b.y); }
struct Node {
    P at;
    bool own = false;
    std::vector<uint32_t> next;  // one way is enough
};
using Track = std::unordered_map<uint32_t, Node>;
using Line = std::vector<P>;

struct Rules {
    float shortest = 68;      // two cars and the locomotive that brings them
    float longest = 700;      // more is a line that leads somewhere
    float off_switch = 25, off_end = 25;
    float beside = 3.4f;      // from the middle of one track to the next
    float steepest = .02f;
    float around = 150;       // how much longer than the track the way around it may be: it runs right beside it
    float near_by = 150;      // the tracks that count as the same yard
    float most = 300;         // of one track
};

inline float beside_line(P p, const Line &l) {
    float least = 1e9f;
    for (size_t i = 1; i < l.size(); ++i) {
        const P a = l[i - 1], d{l[i].x - a.x, l[i].y - a.y, 0};
        if (a.z != 0 && std::fabs(p.z - a.z) > 8)  // some lines are given without heights
            continue;
        const float t = std::clamp(((p.x - a.x) * d.x + (p.y - a.y) * d.y) / std::max(d.x * d.x + d.y * d.y, .01f), 0.f, 1.f);
        least = std::min(least, apart(p, {a.x + d.x * t, a.y + d.y * t, 0}));
    }
    return least;
}

// A stretch of track without a switch in it.
struct Piece {
    std::vector<uint32_t> ids;
    Line line;
    float length = 0;
    bool own = true, open[2] = {true, true};  // it goes on at that end
    bool taken = false, kept = false;
    Line good;  // where cars can stand
};

using Links = std::unordered_map<uint32_t, std::vector<uint32_t>>;
inline Links both_ways(const Track &track) {
    Links next;
    const auto link = [&](uint32_t a, uint32_t b) {
        auto &l = next[a];
        if (std::find(l.begin(), l.end(), b) == l.end())
            l.push_back(b);
    };
    for (const auto &[id, n] : track)
        for (uint32_t to : n.next)
            if (track.count(to) && to != id)
                link(id, to), link(to, id);
    return next;
}
inline std::vector<Piece> pieces_of(const Track &track, Links next) {
    std::vector<Piece> all;
    // The second time without the last few metres of a track that another line goes on from: those are no way to go.
    for (int round = 0; round < 2; ++round) {
        all.clear();
        std::map<std::pair<uint32_t, uint32_t>, bool> done;
        std::vector<uint32_t> ends;
        for (const auto &[id, l] : next)
            if (l.size() != 2 && !l.empty())
                ends.push_back(id);
        std::sort(ends.begin(), ends.end());
        for (uint32_t end : ends)
            for (uint32_t first : next[end]) {
                if (done.count({end, first}))
                    continue;
                Piece p;
                p.ids = {end, first};
                while (next[p.ids.back()].size() == 2 && p.ids.back() != end) {
                    const auto &l = next[p.ids.back()];
                    p.ids.push_back(l[0] == p.ids[p.ids.size() - 2] ? l[1] : l[0]);
                }
                done[{p.ids[p.ids.size() - 1], p.ids[p.ids.size() - 2]}] = true;
                for (size_t i = 0; i < p.ids.size(); ++i) {
                    const Node &n = track.at(p.ids[i]);
                    p.line.push_back(n.at);
                    if (i)
                        p.length += apart(p.line[i], p.line[i - 1]);
                    if (i && i + 1 < p.ids.size())
                        p.own = p.own && n.own;
                }
                // Of the two ends one may be a point of the game's, where ours begins.
                p.own = p.own && (p.ids.size() > 2 || (track.at(p.ids[0]).own && track.at(p.ids[1]).own));
                p.open[0] = next[p.ids.front()].size() > 1, p.open[1] = next[p.ids.back()].size() > 1;
                all.push_back(std::move(p));
            }
        if (round)
            break;
        for (const Piece &p : all)
            if (p.length < 12 && p.open[0] != p.open[1])
                for (size_t i = 1; i < p.ids.size(); ++i) {
                    auto &a = next[p.ids[i - 1]], &b = next[p.ids[i]];
                    a.erase(std::remove(a.begin(), a.end(), p.ids[i]), a.end());
                    b.erase(std::remove(b.begin(), b.end(), p.ids[i - 1]), b.end());
                }
    }
    return all;
}

// The longest part of it where cars are clear of everything, the open side first.
inline Line good_part(const Piece &p, const std::vector<Piece> &all, const Rules &r) {
    Line points;  // every 3 m
    for (size_t i = 1; i < p.line.size(); ++i) {
        const P a = p.line[i - 1], b = p.line[i];
        const int n = std::max(1, int(std::ceil(apart(a, b) / 3)));
        for (int k = i == 1 ? 0 : 1; k <= n; ++k) {
            const float t = float(k) / float(n);
            points.push_back({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t});
        }
    }
    P low = points[0], high = low;
    for (P q : points)
        low = {std::min(low.x, q.x), std::min(low.y, q.y), 0}, high = {std::max(high.x, q.x), std::max(high.y, q.y), 0};
    std::vector<std::pair<P, P>> others;
    for (const Piece &o : all)
        if (&o != &p)
            for (size_t i = 1; i < o.line.size(); ++i) {
                const P a = o.line[i - 1], b = o.line[i];
                if (std::max(a.x, b.x) > low.x - 5 && std::min(a.x, b.x) < high.x + 5 && std::max(a.y, b.y) > low.y - 5 && std::min(a.y, b.y) < high.y + 5)
                    others.emplace_back(a, b);
            }
    std::vector<float> gone(points.size());
    for (size_t i = 1; i < points.size(); ++i)
        gone[i] = gone[i - 1] + apart(points[i], points[i - 1]);
    const float from = p.open[0] ? r.off_switch : r.off_end, to = gone.back() - (p.open[1] ? r.off_switch : r.off_end);
    size_t best = 0, best_n = 0, begin = 0;
    float best_length = 0;
    for (size_t i = 0; i <= points.size(); ++i) {
        const bool clear = i < points.size() && gone[i] >= from && gone[i] <= to &&
                           (!i || std::fabs(points[i].z - points[i - 1].z) <= r.steepest * std::max(gone[i] - gone[i - 1], 1.f)) &&
                           std::none_of(others.begin(), others.end(), [&](const auto &o) { return beside_line(points[i], {o.first, o.second}) < r.beside; });
        if (clear)
            continue;
        if (i > begin && gone[i - 1] - gone[begin] > best_length)
            best = begin, best_n = i - begin, best_length = gone[i - 1] - gone[begin];
        begin = i + 1;
    }
    Line good(points.begin() + long(best), points.begin() + long(best + best_n));
    // The locomotive of a new cut stands at the last point: on a track with an end, that is the closed side.
    if (!p.open[0])
        std::reverse(good.begin(), good.end());
    float length = 0;
    for (size_t i = good.size(); i-- > 1;)
        if ((length += apart(good[i], good[i - 1])) >= r.most) {
            good.erase(good.begin(), good.begin() + long(i - 1));
            break;
        }
    return length >= r.shortest ? good : Line{};
}

// Whether a train can get from one end of it to the other without it, close by and on free track of the player's own.
inline bool way_around(const Piece &p, const std::vector<Piece> &all, const std::unordered_map<uint32_t, std::vector<size_t>> &at, const Rules &r) {
    if (!p.open[0] || !p.open[1])
        return true;
    std::unordered_map<uint32_t, float> least;
    std::priority_queue<std::pair<float, uint32_t>> open;
    open.emplace(0.f, p.ids.front());
    while (!open.empty()) {
        const auto [minus, id] = open.top();
        open.pop();
        if (id == p.ids.back())
            return true;
        if (!least.emplace(id, -minus).second)
            continue;
        for (size_t k : at.at(id)) {
            const Piece &o = all[k];
            if (&o == &p || o.taken || !o.own)
                continue;
            const float far = o.length - minus;
            if (far <= 1.2f * p.length + r.around)
                open.emplace(-far, o.ids.front() == id ? o.ids.back() : o.ids.front());
        }
    }
    return false;
}

// Whether a train gets from there to the game's own track, and a good way along it. It may stop and go back, but it cannot
// take a sharp turn, so tracks that only touch do not count.
inline bool reaches_the_line(const Piece &p, const Track &track, const Links &next, float enough = 1000) {
    const size_t half = p.ids.size() / 2;
    std::vector<std::pair<uint32_t, uint32_t>> open{{p.ids[half - 1], p.ids[half]}, {p.ids[half], p.ids[half - 1]}};
    std::set<std::pair<uint32_t, uint32_t>> done(open.begin(), open.end());
    float on_it = 0;
    for (size_t i = 0; i < open.size(); ++i) {
        const auto [from, id] = open[i];
        const P a = track.at(from).at, b = track.at(id).at;
        if (!track.at(from).own && !track.at(id).own && (on_it += apart(a, b) / 2) >= enough)
            return true;
        for (uint32_t to : next.at(id)) {
            const P c = track.at(to).at;
            const float x = b.x - a.x, y = b.y - a.y, u = c.x - b.x, v = c.y - b.y;
            if (to == from || std::atan2(std::fabs(x * v - y * u), x * u + y * v) > .6f)
                continue;
            if (done.insert({id, to}).second)
                open.emplace_back(id, to);
            if (done.insert({to, id}).second)
                open.emplace_back(to, id);
        }
    }
    return false;
}

// taken: tracks that have cars already, because they were marked so. kept: tracks that have to stay without.
inline std::vector<Line> choose(const Track &track, const std::vector<Line> &taken, const std::vector<Line> &kept, const Rules &r = {}) {
    const Links next = both_ways(track);
    std::vector<Piece> all = pieces_of(track, next);
    std::unordered_map<uint32_t, std::vector<size_t>> at;
    for (size_t i = 0; i < all.size(); ++i)
        at[all[i].ids.front()].push_back(i), at[all[i].ids.back()].push_back(i);
    std::vector<size_t> fit;
    for (size_t i = 0; i < all.size(); ++i) {
        Piece &p = all[i];
        if (!p.own || p.length > r.longest || p.length < r.shortest || p.ids.front() == p.ids.back() || (!p.open[0] && !p.open[1]))
            continue;
        p.good = good_part(p, all, r);
        if (p.good.empty() || !reaches_the_line(p, track, next))
            continue;
        // Marked, if a car's length of it is: a mark that only crosses it at a switch is on another track.
        const auto on = [&](const std::vector<Line> &marks) {
            return std::any_of(marks.begin(), marks.end(), [&](const Line &m) {
                return std::count_if(p.good.begin(), p.good.end(), [&](P q) { return beside_line(q, m) < 1.9f; }) > 5;
            });
        };
        p.taken = on(taken), p.kept = on(kept);
        fit.push_back(i);
    }
    const auto middle = [&](size_t i) { return all[i].good[all[i].good.size() / 2]; };
    std::sort(fit.begin(), fit.end(), [&](size_t a, size_t b) { return all[a].good.size() != all[b].good.size() ? all[a].good.size() > all[b].good.size() : all[a].ids < all[b].ids; });
    std::vector<size_t> chosen;
    const auto room = [&](size_t i) {  // half of those around it stay free
        size_t tracks = 0, full = 0;
        for (size_t k : fit)
            if (apart(middle(i), middle(k)) < r.near_by)
                ++tracks, full += all[k].taken;
        return full * 2 <= tracks;
    };
    for (size_t i : fit) {
        Piece &p = all[i];
        if (p.taken || p.kept)
            continue;
        p.taken = true;
        if (way_around(p, all, at, r) && std::all_of(fit.begin(), fit.end(), [&](size_t k) { return !all[k].taken || apart(middle(i), middle(k)) >= 2 * r.near_by || room(k); }) &&
            std::all_of(chosen.begin(), chosen.end(), [&](size_t k) { return way_around(all[k], all, at, r); }))
            chosen.push_back(i);
        else
            p.taken = false;
    }
    std::vector<Line> lines;
    for (size_t i : chosen)
        lines.push_back(all[i].good);
    return lines;
}

}  // namespace car_tracks
