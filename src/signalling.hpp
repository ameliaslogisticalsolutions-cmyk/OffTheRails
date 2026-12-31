// Signals that keep trains apart. Nothing in here knows the game: it is given the track, the switches as they are set, the places
// where trains stop, and the trains. It answers who may go how far.
//
// Every train holds the track it stands on and what it needs to brake, and asks for about a kilometre ahead, one stretch at a time.
// A stretch runs from one stop place to the next. Whoever has a stretch keeps it; the other one waits at the stop place before it.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace signalling {

constexpr uint32_t nowhere = 0xFFFFFFFF;
constexpr float horizon = 1000;       // metres each of the game's trains asks for
constexpr float reach_ahead = 500;     // and how far ahead of the player's train anything is looked at: trains, drawbridges, switches
constexpr float sight = 2000;         // how far ahead a train's way is looked at
constexpr float short_stretch = 100;  // two signals closer than this count as one
constexpr float room = 60;            // kept from another train where there is no stop place to wait at
constexpr float behind = 150;          // and from the player's last car by a train that comes after it
constexpr float before_gap = 25;       // where to stop before a drawbridge without a signal
constexpr float beside = 3.6f;        // tracks closer than this cannot be used side by side. The game lays double track 4.0 to 4.5 m apart
constexpr float before_join = 15;     // a stop place is this far from where the tracks come together
constexpr float brakes = .5f;         // of the game's trains when they are held, m/s2
constexpr float free_speed = 1e9f;

struct P {
    float x = 0, y = 0, z = 0;
};
inline float flat(P a, P b) { return std::hypot(a.x - b.x, a.y - b.y); }

struct Track {
    std::function<bool(uint32_t id, P &at)> at;                                              // false: not known
    std::function<uint32_t(uint32_t from, uint32_t here)> on;                                // the next point as the switches are set
    std::function<uint32_t(uint32_t from, uint32_t here)> on_other;                          // the same for the game's trains, if that differs
    std::function<void(uint32_t here, std::vector<uint32_t> &to)> links;                     // every point that is joined to it
};
// A switch: a train from `stem` can go on to either of two.
struct Fork {
    uint32_t at, stem, way[2];
};
struct Bridge {  // a signal bridge, from the foot of its post to the end of its arm
    P from, to;
};

struct Edge {
    uint32_t back = nowhere, front = nowhere;
    float in = 0;  // metres from `back`
};
struct Train {
    uint64_t id = 0;
    std::vector<Edge> cars;  // from the one in front, the way the train goes. The first is where its nose is
    float speed = 0;         // never below zero
    bool mine = false;       // the player's, driven or parked
    bool driven = false;     // the one the player drives now
};

enum class Aspect { none, clear, caution, stop };
enum class Why { nothing, ahead, facing, crossing, drawbridge };  // the other train goes our way, comes towards us, or comes from another track
struct Next {                                         // for the driver
    Aspect aspect = Aspect::none;                     // none: no signal within reach and nothing in the way
    float away = 0;                                   // metres from the nose to where to stop
    bool signal = false;                              // there is a stop place there. If not, it is only as far as the way is free
    bool joins = false;                               // it is where a loop or siding comes back to another track
    uint32_t fork = nowhere;                          // and the switch there
    Why why = Why::nothing;
    float other = -1;        // metres along our way to the other train or the track it has
    uint64_t by = 0;         // that train
    uint32_t point = nowhere;  // and where it is in our way
    bool in_loop = false;    // stopped before such a place: the track ahead is given up for others
    bool tail_out = false;   // but the last cars still block the other track
    float waiting = -1;      // one of the game's trains is held because of us, this far from the closest of our cars
    bool passed = false;     // we just went past a signal at stop
};
struct Order {  // for one of the game's trains
    uint64_t id = 0;
    float speed = free_speed;  // the most it may do
    float away = 0;            // to where it has to stop
    bool held = false;
};

class Signals {
  public:
    std::vector<Order> orders;
    Next next;
    struct Closed {
        float away = -1;     // from the player's nose to where the drawbridge opens, or -1
        bool sure = false;   // it is up. If not, it is too far away to tell
    } closed;

    // After a change of track, switches or signals that are known. Not for a switch that is only set the other way.
    void rebuild(const Track &track, const std::vector<Fork> &forks, const std::vector<Bridge> &bridges,
                 const std::vector<uint32_t> &points) {
        stops.clear(), fouls.clear(), is_fork.clear();
        for (const Fork &f : forks)
            is_fork.insert(f.at);
        for (const Fork &f : forks)
            add_fork(track, f);
        bridge_tracks.assign(bridges.size(), 0);
        if (bridges.empty())
            return;
        std::vector<uint32_t> to;
        for (uint32_t a : points) {
            P pa, pb;
            if (!track.at(a, pa))
                continue;
            bool close = false;
            for (const Bridge &b : bridges)
                close |= flat(pa, b.from) < 120;
            if (!close)
                continue;
            to.clear();
            track.links(a, to);
            for (uint32_t b : to)
                if (track.at(b, pb))
                    for (size_t i = 0; i < bridges.size(); ++i) {
                        float in;
                        if (crosses(pa, pb, bridges[i], in)) {
                            stops[{a, b}] = {in, false};  // the way back is a link of its own
                            bridge_tracks[i] += 1;
                        }
                    }
        }
    }
    std::vector<int> bridge_tracks;  // how many links of the track each bridge stands over

    void step(const Track &track, const std::vector<Train> &trains, float dt) {
        std::vector<Run> runs(trains.size());
        for (size_t i = 0; i < trains.size(); ++i)
            begin(track, trains[i], runs[i], dt);

        std::unordered_map<uint32_t, std::vector<int>> hard;  // occupied, or too close to brake for
        for (size_t i = 0; i < runs.size(); ++i)
            for (uint32_t p : runs[i].hard)
                hard[p].push_back(int(i));
        std::unordered_map<uint32_t, int> taken;     // given out in this step
        std::unordered_map<uint32_t, int> had;       // what trains had before and still want
        for (size_t i = 0; i < runs.size(); ++i)
            if (!runs[i].yields)
                if (const auto old = claims.find(trains[i].id); old != claims.end())
                    for (const Step &s : runs[i].path)
                        if (old->second.count(s.id))
                            had.emplace(s.id, int(i));

        std::vector<int> order(runs.size());
        for (size_t i = 0; i < order.size(); ++i)
            order[i] = int(i);
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
            const auto rank = [&](int i) { return runs[size_t(i)].yields ? 2 : trains[size_t(i)].driven ? 0 : 1; };
            return rank(a) < rank(b);
        });
        for (int me : order)
            give(trains, runs, me, hard, had, taken);

        std::unordered_map<uint64_t, std::unordered_set<uint32_t>> now;
        for (const auto &[p, i] : taken)
            now[trains[size_t(i)].id].insert(p);
        claims = std::move(now);
        answer(track, trains, runs);
    }

    // The whole of a train's track, for a picture of it.
    const std::unordered_set<uint32_t> *held_by(uint64_t id) const {
        const auto it = claims.find(id);
        return it == claims.end() ? nullptr : &it->second;
    }
    size_t stop_places() const { return stops.size(); }
    template <class F> void each_stop(const F &f) const {
        for (const auto &[e, s] : stops)
            f(e.a, e.b, s.in, s.join);
    }

  private:
    struct Key {
        uint32_t a, b;
        bool operator==(const Key &o) const { return a == o.a && b == o.b; }
    };
    struct Hash {
        size_t operator()(const Key &k) const { return std::hash<uint64_t>()(uint64_t(k.a) << 32 | k.b); }
    };
    struct Stop {
        float in;  // metres from the first point of the link
        bool join;
    };
    struct Step {
        uint32_t id;
        float away;  // from the nose
    };
    struct Place {
        float away;
        bool join;
        Key key;
    };
    struct Run {
        std::vector<Step> path;
        std::unordered_map<uint32_t, size_t> index;
        std::vector<Place> places;  // the stop places on it
        std::unordered_set<uint32_t> stands, hard;
        bool yields = false, tail_out = false, blocked = false;
        int by = -1;             // the train that has the track
        float away = 0, conflict = 0;  // where to stop, and where the other's track begins
        int place = -1;
        Why why = Why::nothing;
    };
    struct Memory {
        float still = 0;
        bool red = false;
        Key place{nowhere, nowhere};
        float away = 0;
        Key stop{nowhere, nowhere};  // where it was told to stop last
    };
    std::unordered_map<Key, Stop, Hash> stops;
    std::unordered_map<uint32_t, std::vector<uint32_t>> fouls;  // a point, and the switches a car on it would block
    std::unordered_set<uint32_t> is_fork;
    std::unordered_map<uint64_t, std::unordered_set<uint32_t>> claims;
    std::unordered_map<uint64_t, Memory> memory;
    std::unordered_set<uint64_t> held;

    static bool crosses(P a, P b, const Bridge &g, float &in) {
        const float rx = b.x - a.x, ry = b.y - a.y, sx = g.to.x - g.from.x, sy = g.to.y - g.from.y, d = rx * sy - ry * sx;
        if (std::fabs(d) < 1e-4f)
            return false;
        const float t = ((g.from.x - a.x) * sy - (g.from.y - a.y) * sx) / d, u = ((g.from.x - a.x) * ry - (g.from.y - a.y) * rx) / d;
        // Its foot can stand a little higher or lower than the rails, but not on another level.
        if (t < 0 || t >= 1 || u < 0 || u > 1 || std::fabs(a.z + (b.z - a.z) * t - g.from.z) > 5)
            return false;
        in = t * std::hypot(rx, ry);
        return true;
    }
    static float from_line(P p, const std::vector<std::pair<uint32_t, P>> &line) {
        float best = 1e9f;
        for (size_t i = 1; i < line.size(); ++i) {
            const P a = line[i - 1].second, b = line[i].second;
            const float dx = b.x - a.x, dy = b.y - a.y, l = std::max(dx * dx + dy * dy, 1e-4f);
            const float t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / l, 0.f, 1.f);
            best = std::min(best, std::hypot(a.x + dx * t - p.x, a.y + dy * t - p.y));
        }
        return best;
    }

    // Where the two tracks of a switch are too close for two trains, and the stop places before it.
    void add_fork(const Track &track, const Fork &f) {
        std::vector<std::pair<uint32_t, P>> leg[2];
        P at;
        if (!track.at(f.at, at))
            return;
        for (int k = 0; k < 2; ++k) {
            leg[k].push_back({f.at, at});
            uint32_t back = f.at, here = f.way[k];
            float gone = 0;
            P p, last = at;
            for (int i = 0; i < 200 && gone < 400 && here != nowhere && track.at(here, p); ++i) {
                gone += flat(p, last), last = p;
                leg[k].push_back({here, p});
                if (is_fork.count(here))
                    break;  // it goes on, but not as one track
                const uint32_t to = track.on(back, here);
                back = here, here = to;
            }
        }
        for (int k = 0; k < 2; ++k) {
            size_t clear = 1;
            while (clear < leg[k].size() && from_line(leg[k][clear].second, leg[1 - k]) < beside)
                fouls[leg[k][clear++].first].push_back(f.at);
            // The stop place, on the way to the switch, and enough track before it that a train can wait there.
            float back = 0, left = 0;
            size_t i = clear;
            if (i >= leg[k].size())
                continue;
            for (size_t n = i + 1; n < leg[k].size(); ++n)
                left += flat(leg[k][n - 1].second, leg[k][n].second);
            if (left < before_join + 65)
                continue;
            for (; i + 1 < leg[k].size(); ++i) {
                const float len = flat(leg[k][i].second, leg[k][i + 1].second);
                if (back + len >= before_join) {
                    stops[{leg[k][i + 1].first, leg[k][i].first}] = {std::max(0.f, len - (before_join - back)), true};
                    break;
                }
                back += len;
            }
        }
    }

    void add_hard(Run &r, uint32_t p) const {
        r.hard.insert(p);
        if (const auto f = fouls.find(p); f != fouls.end())
            r.hard.insert(f->second.begin(), f->second.end());
    }

    void begin(const Track &track, const Train &t, Run &r, float dt) {
        Memory &m = memory[t.id];
        m.still = t.speed < .5f ? m.still + dt : 0;
        if (t.cars.empty())
            return;
        // Under the train: the points of each car, and those between one car and the next.
        for (size_t i = 0; i < t.cars.size(); ++i) {
            r.stands.insert(t.cars[i].back), r.stands.insert(t.cars[i].front);
            if (i)
                between(track, t.cars[i - 1], t.cars[i], r.stands);
        }
        r.stands.erase(nowhere);
        for (uint32_t p : r.stands)
            add_hard(r, p);
        if (t.mine && !t.driven)
            return;  // parked: it only has the track it stands on
        // Ahead of it, as the switches are set.
        const float needs = std::min(t.speed * t.speed / (2 * (t.mine ? 1.f : brakes)), t.mine ? reach_ahead : free_speed);
        float braking = needs + (t.speed > .5f ? 20 : 0);
        uint32_t back = t.cars[0].back, here = t.cars[0].front;
        P last, p;
        if (!track.at(back, last))
            return;
        float gone = -t.cars[0].in;
        float place_was = -1e9f;
        while (here != nowhere && track.at(here, p) && !r.index.count(here)) {
            const float len = flat(last, p);
            if (const auto s = stops.find({back, here}); s != stops.end()) {
                const float away = gone + s->second.in;
                // It was told to stop here and still can, so it does not need what comes after.
                if (m.stop == s->first && needs <= std::max(0.f, away) + 3)
                    braking = std::min(braking, away);
                if (away > -2 && (away - place_was >= short_stretch || s->second.join)) {
                    if (away - place_was < short_stretch && !r.places.empty() && !r.places.back().join)
                        r.places.pop_back();  // the one before the switch is the one that counts
                    r.places.push_back({std::max(0.f, away), s->second.join, {back, here}});
                    place_was = away;
                }
            }
            gone += len;
            r.index.emplace(here, r.path.size());
            r.path.push_back({here, std::max(0.f, gone)});
            if (gone < braking)
                add_hard(r, here);
            if (gone > sight)
                break;
            const uint32_t to = !t.mine && track.on_other ? track.on_other(back, here) : track.on(back, here);
            back = here, here = to, last = p;
        }
        if (t.mine && m.still > 3 && !r.places.empty() && r.places[0].join) {
            r.yields = true;
            for (uint32_t s : r.stands)
                r.tail_out |= fouls.count(s) != 0 || is_fork.count(s) != 0;
        }
    }

    static void between(const Track &track, const Edge &front, const Edge &behind, std::unordered_set<uint32_t> &out) {
        struct Seen {
            uint32_t id;
            int from;
        };
        std::vector<Seen> seen{{front.back, -1}, {front.front, -1}};
        std::vector<uint32_t> to;
        for (size_t i = 0; i < seen.size() && seen.size() < 200; ++i) {
            if (seen[i].id == behind.back || seen[i].id == behind.front) {
                for (int k = int(i); k >= 0; k = seen[size_t(k)].from)
                    out.insert(seen[size_t(k)].id);
                return;
            }
            to.clear();
            track.links(seen[i].id, to);
            for (uint32_t n : to)
                if (std::none_of(seen.begin(), seen.end(), [&](const Seen &s) { return s.id == n; }))
                    seen.push_back({n, int(i)});
        }
    }

    // The game keeps its own trains apart by itself, unless one of them stands because of us.
    bool matters(const Train &a, const Train &b) const { return a.mine || b.mine || held.count(a.id) || held.count(b.id); }

    // Not to be reached with the player's usual brakes any more. It is only looked for from 500 m, so a signal can be right there by then.
    static bool too_close(const Train &t, float away) { return t.speed * t.speed / 8 > away + 15; }
    Key memory_stop(uint64_t id) const {
        const auto m = memory.find(id);
        return m == memory.end() ? Key{nowhere, nowhere} : m->second.stop;
    }

    static Why how(const Run &me, const Run &other, size_t at) {
        // Which way does the other one go over this track?
        const auto here = other.index.find(me.path[at].id);
        for (const size_t near : {at + 1, at - 1}) {
            if (near >= me.path.size())
                continue;
            const auto there = other.index.find(me.path[near].id);
            if (here != other.index.end() && there != other.index.end())
                return (there->second > here->second) != (near > at)            ? Why::facing
                       : me.index.count(other.path[0].id) || !here->second ? Why::ahead
                                                                                : Why::crossing;  // it comes in from the side
        }
        // It is about to come out of the track we want to go into, or stands on it: its nose tells.
        for (size_t i = at; i < me.path.size() && i < at + 80; ++i)
            if (!other.path.empty() && me.path[i].id == other.path[0].id)
                return i > at && i + 1 < me.path.size() && other.index.count(me.path[i + 1].id) ? Why::ahead : Why::facing;
        // We do not want what is ahead of it: it comes from another track, or its nose points at us.
        for (size_t i = 0; i < at; ++i)
            if (other.index.count(me.path[i].id))
                return Why::facing;
        return Why::crossing;
    }

    void give(const std::vector<Train> &trains, std::vector<Run> &runs, int me, const std::unordered_map<uint32_t, std::vector<int>> &hard,
              const std::unordered_map<uint32_t, int> &had, std::unordered_map<uint32_t, int> &taken) const {
        const Train &t = trains[size_t(me)];
        Run &r = runs[size_t(me)];
        const auto is_in_the_way = [&](size_t at) {
            const uint32_t p = r.path[at].id;
            if (const auto h = hard.find(p); h != hard.end())
                for (int o : h->second)
                    if (o != me && matters(t, trains[size_t(o)]))
                        return o;
            if (const auto k = taken.find(p); k != taken.end() && k->second != me && matters(t, trains[size_t(k->second)]))
                return k->second;
            if (const auto k = had.find(p); k != had.end() && k->second != me && matters(t, trains[size_t(k->second)])) {
                // Two trains towards each other would both wait for ever, so then the player goes first and can reach a loop.
                // One that is only on its way here counts for the player once it is close to where the switches bring it onto our track.
                if (!t.driven)
                    return k->second;
                const Run &other = runs[size_t(k->second)];
                const auto there = other.index.find(p);
                if (there != other.index.end() && other.path[there->second].away <= reach_ahead && how(r, other, at) != Why::facing)
                    return k->second;
            }
            return -1;
        };
        // Stopped in a loop, it lets a train of the game's go by that is on its way here, also one that has not asked yet.
        const auto comes_by = [&](size_t at) {
            for (size_t o = 0; o < runs.size(); ++o)
                if (!trains[o].mine && (trains[o].speed > .5f || held.count(trains[o].id)) && runs[o].index.count(r.path[at].id))
                    return int(o);
            return -1;
        };
        size_t first = 0;
        for (size_t part = 0; part <= r.places.size(); ++part) {
            const float ends = part < r.places.size() ? r.places[part].away : 1e9f;
            // Where no other stop place follows, a kilometre from the signal has to do.
            const float most = part < r.places.size() ? ends : (part ? r.places[part - 1].away : 0) + horizon;
            size_t last = first;
            while (last < r.path.size() && r.path[last].away <= (t.driven ? std::min(most, reach_ahead) : most))
                ++last;
            for (size_t i = first; i < last; ++i) {
                int o = is_in_the_way(i);
                if (o < 0 && part && r.yields)
                    o = comes_by(i);
                if (o < 0)
                    continue;
                r.blocked = true, r.by = o, r.conflict = r.path[i].away;
                r.why = how(r, runs[size_t(o)], i);
                // Not right up to the player's last car: at the last signal that leaves room, or where there is none, with that room.
                if (!t.mine && trains[size_t(o)].mine && r.why == Why::ahead && (part ? r.conflict - r.places[part - 1].away : 0) < behind) {
                    r.away = std::max(0.f, r.conflict - behind);
                    for (size_t k = 0; k < part; ++k)
                        if (r.places[k].away <= r.away && r.places[k].away > r.away - 300)
                            r.place = int(k);
                    if (r.place >= 0)
                        r.away = r.places[size_t(r.place)].away;
                } else if (part && !(t.driven && too_close(t, r.places[part - 1].away) && !(memory_stop(t.id) == r.places[part - 1].key))) {
                    r.place = int(part) - 1, r.away = r.places[part - 1].away;
                } else {  // past the last stop place already, or seen too late to stop there: as far as it goes
                    r.away = std::max(0.f, r.conflict - room);
                    for (size_t k = 0; k < i && r.path[k].away <= r.away; ++k)
                        taken.emplace(r.path[k].id, me);
                }
                return;
            }
            for (size_t i = first; i < last; ++i)
                taken.emplace(r.path[i].id, me);
            // Nothing past the horizon is asked for, once the stretch that lies across it is ours.
            if (ends > (t.driven ? reach_ahead : horizon))
                return;
            first = last;
        }
    }

    void answer(const Track &track, const std::vector<Train> &trains, const std::vector<Run> &runs) {
        orders.clear();
        next = {};
        std::unordered_set<uint64_t> held_now, there;
        for (size_t i = 0; i < trains.size(); ++i) {
            const Train &t = trains[i];
            const Run &r = runs[i];
            there.insert(t.id);
            memory[t.id].stop = r.blocked && r.place >= 0 ? r.places[size_t(r.place)].key : Key{nowhere, nowhere};
            if (t.mine)
                continue;
            Order o{t.id, free_speed, r.away, r.blocked};
            if (r.blocked) {
                o.speed = r.away < 3 ? 0 : std::sqrt(2 * brakes * (r.away - 2));
                held_now.insert(t.id);
            }
            orders.push_back(o);
        }
        held = std::move(held_now);
        for (auto it = memory.begin(); it != memory.end();)
            it = there.count(it->first) ? std::next(it) : memory.erase(it);
        for (size_t i = 0; i < trains.size(); ++i) {
            const Train &t = trains[i];
            const Run &r = runs[i];
            if (!t.driven)
                continue;
            Memory &m = memory[t.id];
            if (r.blocked && (r.place < 0 || r.place == 0)) {
                next.aspect = Aspect::stop, next.away = r.away, next.signal = r.place == 0;
            } else if (!r.places.empty()) {
                next.aspect = r.blocked && r.place == 1 ? Aspect::caution : Aspect::clear;
                next.away = r.places[0].away, next.signal = true;
            }
            // A drawbridge that is up, if there is nothing to stop for before it: at the last signal before it, or a little way off.
            bool at_bridge = false;
            if (closed.away >= 0) {
                float stop = std::max(0.f, closed.away - before_gap);
                for (const Place &p : r.places)
                    if (p.away < closed.away - 10 && p.away > closed.away - 600 && !(closed.sure && too_close(t, p.away)))
                        stop = p.away;
                if (at_bridge = !(next.aspect == Aspect::stop && next.away <= stop); at_bridge) {
                    next.aspect = closed.sure ? Aspect::stop : Aspect::caution;
                    next.away = stop, next.signal = true, next.why = Why::drawbridge, next.other = closed.away;
                }
            }
            next.joins = next.signal && !at_bridge && r.places[0].join;
            if (next.joins)
                for (const Step &s : r.path)
                    if (s.away >= r.places[0].away && is_fork.count(s.id)) {
                        next.fork = s.id;
                        break;
                    }
            if (r.blocked && !at_bridge) {
                next.why = r.why, next.other = r.conflict, next.by = trains[size_t(r.by)].id;
                for (const Step &s : r.path)
                    if (s.away >= r.conflict) {
                        next.point = s.id;
                        break;
                    }
            }
            next.in_loop = r.yields && !at_bridge, next.tail_out = r.yields && r.tail_out;
            // A signal at stop that was right before the nose and is not ahead any more.
            const bool red = next.aspect == Aspect::stop && next.signal && !at_bridge;
            if (m.red && t.speed > .3f && m.away < std::max(15.f, t.speed) &&
                std::none_of(r.places.begin(), r.places.end(), [&](const Place &p) { return p.key == m.place; }) &&
                r.path.size() > 1)
                next.passed = r.stands.count(m.place.a) || r.stands.count(m.place.b);
            m.red = red;
            if (red)
                m.place = r.places[0].key, m.away = r.away;
            const auto where = [&](const Edge &e, P &p) {
                P a, b;
                if (!track.at(e.back, a) || !track.at(e.front, b))
                    return false;
                const float s = e.in / std::max(flat(a, b), .1f);
                p = {a.x + (b.x - a.x) * s, a.y + (b.y - a.y) * s, a.z};
                return true;
            };
            P here, there_;
            for (size_t k = 0; k < trains.size(); ++k)
                if (!trains[k].mine && runs[k].blocked && runs[k].by == int(i) && trains[k].cars.size() && where(trains[k].cars[0], there_))
                    for (const Edge &e : t.cars)
                        if (where(e, here))  // the middle of that car
                            if (const float d = std::max(0.f, flat(here, there_) - 8.5f); next.waiting < 0 || d < next.waiting)
                                next.waiting = d;
        }
    }
};

inline std::string distance(float m, bool metric) {
    char text[32];
    if (metric)
        m < 1000 ? snprintf(text, sizeof text, "%d m", int(m / 10) * 10) : snprintf(text, sizeof text, "%.1f km", double(m) / 1000);
    else if (const float ft = m * 3.28084f; ft < 1000)
        snprintf(text, sizeof text, "%d ft", int(ft / 20) * 20);
    else
        snprintf(text, sizeof text, "%.1f mi", double(m) / 1609.344);
    return text;
}
// One line for the cab, and a second one when there is something to do about it. Both can be empty.
inline std::string signal_line(const Next &n, bool metric) {
    if (n.aspect == Aspect::none)
        return "";
    const std::string what = n.aspect == Aspect::stop ? "STOP" : n.aspect == Aspect::caution ? "CAUTION" : "CLEAR";
    return std::string(n.signal ? "Next signal " : "Track taken in ") + distance(n.away, metric) + (n.signal ? ": " + what : "");
}
inline std::string advice_line(const Next &n, bool metric) {
    if (n.passed)
        return "You passed a stop signal";
    if (n.why == Why::drawbridge)
        return n.aspect == Aspect::stop ? "Drawbridge is up" : "Drawbridge ahead, it may be up";
    if (n.tail_out)
        return "Your last cars still block the other track";
    if (n.in_loop && n.aspect == Aspect::stop)
        return "Wait here for the other train to pass";
    if (n.aspect == Aspect::stop && n.why == Why::facing)
        return "A train is coming towards you. Take a loop or back up";
    if (n.aspect == Aspect::stop || n.aspect == Aspect::caution)
        return n.why == Why::crossing ? "Another train has the track ahead" : "Train ahead";
    if (n.waiting >= 0)
        return "A train waits for you, " + distance(n.waiting, metric) + " away";
    return "";
}

}  // namespace signalling
