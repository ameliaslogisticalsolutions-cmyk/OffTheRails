// Trains of our own that run on a timetable over the whole map. Nothing in here knows the game: it is given the track, the places
// where trains stop and where the player is, and it says where every train is and which of them should be real.
//
// A line is a way over the track that a train goes round and round, with the speed at every place worked out beforehand. So where
// a train is follows from the time alone, and one that is far away costs nothing. A train that is real can fall behind, because
// it has to wait for something. It keeps that delay when it is far away again, and makes it up little by little.
#pragma once

#include "speed_limits.hpp"
#include "train_state.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <queue>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace timetable {

constexpr uint32_t nowhere = 0xFFFFFFFF;

struct P {
    float x = 0, y = 0, z = 0;
};
inline float flat(P a, P b) { return std::hypot(a.x - b.x, a.y - b.y); }

struct Track {
    std::function<bool(uint32_t id, P &at)> at;                                          // false: not known
    std::function<void(uint32_t from, uint32_t here, std::vector<uint32_t> &on)> ways;   // where a train can go on to, switches either way
    std::function<speed_limits::Point::Kind(uint32_t from, uint32_t to)> kind = nullptr;  // of that piece, for the speed limits. The game's if not known
};
struct Halt {  // where the game's trains stop, and the way they go there
    P at;
    float way_x, way_y;
    uint32_t back = nowhere, front = nowhere;  // the piece of track it is on, that way
};

// Finds the piece of track a halt is on. `each` goes over all pieces, either way round.
template <class Each> void on_track(Halt &h, const Each &each, const Track &track) {
    float least = 3;
    each([&](uint32_t a, uint32_t b) {
        P p, q;
        if (!track.at(a, p) || std::fabs(p.x - h.at.x) > 60 || std::fabs(p.y - h.at.y) > 60 || std::fabs(p.z - h.at.z) > 4 || !track.at(b, q))
            return;
        const float dx = q.x - p.x, dy = q.y - p.y, size = std::max(dx * dx + dy * dy, .01f);
        const float t = std::clamp(((h.at.x - p.x) * dx + (h.at.y - p.y) * dy) / size, 0.f, 1.f), d = std::hypot(p.x + dx * t - h.at.x, p.y + dy * t - h.at.y);
        // A halt is right at a point, so two pieces are as close: the one that starts there.
        if (d > least - .01f && !(d < least + .01f && t < .5f))
            return;
        least = std::min(least, d);
        h.back = dx * h.way_x + dy * h.way_y > 0 ? a : b, h.front = h.back == a ? b : a;
    });
}

// ---- the lines

enum class Type { main, metro, mover };
struct Kind {
    uint32_t name;  // the game's type of train
    int cars;
    float car;      // metres from one car to the next
    float top;      // m/s
    float wait;     // seconds at a station
};
inline Kind kind_of(Type t) {
    switch (t) {
    case Type::main: return {0x834A0C10, 4, 25.4f, 27, 30};
    case Type::metro: return {0xB95DF787, 4, 23.65f, 17, 20};
    case Type::mover: break;
    }
    return {0x62CAA329, 2, 13.7f, 11, 15};
}
struct Call {
    const char *name;
    float x, y;  // about where, close enough to tell its two platforms apart
};
struct Plan {
    const char *id, *name;
    Type type;
    int trains;
    std::vector<Call> there, back;  // `back` is empty if the line is a ring. Otherwise the train changes ends past the last one of each
};
inline const std::vector<Plan> &plans() {
    static const std::vector<Plan> all{
        {"main-west", "Main line, west first", Type::main, 4,
         {{"Vice City Central", -1550, -178}, {"SND Data Center", -4367, -1898}, {"Capri", -6550, 545}, {"Port Gellhorn", -6590, 3599},
          {"Draper Island", -7300, 4863}, {"Grayson", -5484, 6768}, {"Ambrosia", -2278, 3735}}, {}},
        {"main-north", "Main line, north first", Type::main, 4,
         {{"Vice City Central", -1541, -169}, {"Waning Sands", 2, 3966}, {"Millport", -751, 6203}, {"Grayson", -5486, 6772},
          {"Draper Island", -7308, 4863}, {"Port Gellhorn", -6595, 3602}, {"Capri", -6545, 541}, {"SND Data Center", -4368, -1906}}, {}},
        {"metro-stadium", "Metro ring, stadium first", Type::metro, 2,
         {{"Airport Central", -1572, -173}, {"Manatees Stadium", -1525, 1185}, {"Vice Civic Center", -840, 69}}, {}},
        {"metro-civic", "Metro ring, Civic Center first", Type::metro, 2,
         {{"Airport Central", -1590, -173}, {"Vice Civic Center", -827, 66}, {"Manatees Stadium", -1527, 1190}}, {}},
        {"airport", "Airport line", Type::mover, 2,
         {{"Airport Terminal", -2143, -780}, {"Airport Central", -1564, -271}, {"Airport Village", -2216, 152}, {"Airport Central", -1577, -277},
          {"Airport Terminal", -2144, -765}}, {}},
        {"city", "City line", Type::mover, 3,
         {{"Peacock Bay", -1272, -1500}, {"Tequesta", -904, -1219}, {"Tequesta North", -828, -802}, {"Downtown", -857, -396},
          {"Vice Civic Center", -831, 95}, {"Arts Center", -560, 756}, {"Crosstown", -655, 1006}},
         {{"Crosstown", -654, 995}, {"Arts Center", -576, 751}, {"Courthouse", -636, 373}, {"Vice Civic Center", -835, 95}, {"Downtown", -873, -409},
          {"Tequesta North", -828, -811}, {"Tequesta", -916, -1220}, {"Peacock Bay", -1276, -1487}}},
        {"downtown", "Downtown loop", Type::mover, 1,
         {{"Downtown North", -533, -1}, {"Shoreline Park", -404, -236}, {"Downtown North", -522, 3}, {"Courthouse", -636, 373}}, {}},
    };
    return all;
}

struct Spot {  // of the nose
    int leg = 0;
    float s = 0;       // metres along that leg
    float speed = 0;
    int next = -1;     // the stop it stands at or goes to
    float until = 0;   // seconds until it gets there. 0 while it stands there
    float left = 0;    // seconds until it leaves that stop
    bool stands = false;
};
struct Place {
    P at;
    float way_x = 0, way_y = 1;
    uint32_t back = nowhere, front = nowhere;
};
// A stretch that a train goes without changing ends.
struct Leg {
    std::vector<uint32_t> ids;
    std::vector<P> points;
    std::vector<float> along;
    std::vector<speed_limits::Point::Kind> kinds;  // of the piece up to each point
    float length() const { return along.empty() ? 0 : along.back(); }
};
struct Stop {
    std::string name;
    int leg;
    float s;       // where the middle of the train stands
    float comes, goes;  // seconds of the round
    P at;
};

class Line {
  public:
    std::string id, name, why;  // `why` it is not there: then `legs` is empty
    Type type = Type::main;
    Kind kind{};
    bool ring = true;
    bool backs = false;  // the first car is at the back on the first leg
    int trains = 0;
    std::vector<Leg> legs;
    std::vector<Stop> stops;
    std::vector<std::pair<float, float>> against;  // on a way to a depot track: from where to where other lines come the other way
    float round = 0;  // seconds
    float train() const { return float(kind.cars) * kind.car; }
    float every() const { return trains ? round / float(trains) : 0; }
    bool there() const { return !legs.empty(); }

    // The same line for a train with another number of cars. It stops with its middle at the same places, and its round takes as
    // long, so that all trains of the line keep their distance: it stands a little shorter or longer at the stations.
    Line with_cars(int cars) const {
        Line l = *this;
        l.kind.cars = cars;
        for (int again = 0; again < 3 && !l.stops.empty(); ++again) {
            l.work_out(ring ? 0 : l.train() + 1, false);
            if (std::fabs(l.round - round) < .5f)
                break;
            l.kind.wait = std::max(10.f, l.kind.wait + (round - l.round) / float(l.stops.size()));
        }
        return l;
    }

    Place place(int leg, float s) const {
        const Leg &l = legs[size_t(leg)];
        const float len = l.length();
        if (ring)
            s = std::fmod(std::fmod(s, len) + len, len);
        const size_t i = size_t(std::clamp<std::ptrdiff_t>(std::upper_bound(l.along.begin(), l.along.end(), s) - l.along.begin(), 1, std::ptrdiff_t(l.along.size()) - 1));
        const P a = l.points[i - 1], b = l.points[i];
        const float d = std::max(l.along[i] - l.along[i - 1], .01f), t = std::clamp((s - l.along[i - 1]) / d, 0.f, 1.f), f = std::max(flat(a, b), .01f);
        return {{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t}, (b.x - a.x) / f, (b.y - a.y) / f, l.ids[i - 1], l.ids[i]};
    }
    // Where the nose is at that second of the round.
    Spot spot(float t) const {
        t = std::fmod(std::fmod(t, round) + round, round);
        const size_t i = size_t(std::clamp<std::ptrdiff_t>(
            std::upper_bound(knots.begin(), knots.end(), t, [](float v, const Knot &k) { return v < k.t; }) - knots.begin(), 1, std::ptrdiff_t(knots.size()) - 1));
        const Knot &a = knots[i - 1], &b = knots[i];
        Spot p;
        p.leg = a.leg;
        const float dt = b.t - a.t, by = t - a.t;
        if (b.leg != a.leg || b.s - a.s < .001f || dt < 1e-4f) {
            p.s = a.s;
        } else {  // the same change of speed all the way between the two
            const float push = (b.v - a.v) / dt;
            p.s = std::min(b.s, a.s + a.v * by + push * by * by / 2), p.speed = a.v + push * by;
        }
        for (size_t n = 0; n < stops.size(); ++n)
            if (t < stops[n].goes) {
                p.next = int(n);
                break;
            }
        if (stops.empty()) {  // a way to a depot track
            p.until = round - t;
            return p;
        }
        float whole = 0;
        if (p.next < 0)
            p.next = 0, whole = round;
        const Stop &n = stops[size_t(p.next)];
        p.stands = t >= n.comes + whole;
        p.until = std::max(0.f, n.comes + whole - t), p.left = n.goes + whole - t;
        return p;
    }
    // The second of the round at which the nose comes by there. While it stands, the one at which it gets there.
    float time_at(int leg, float s) const {
        for (size_t i = 1; i < knots.size(); ++i) {
            const Knot &a = knots[i - 1], &b = knots[i];
            if (a.leg != leg || b.leg != leg || s > b.s || b.s - a.s < .001f)
                continue;
            if (s <= a.s)
                return a.t;
            const float d = s - a.s, push = (b.v * b.v - a.v * a.v) / (2 * (b.s - a.s));
            const float v = std::sqrt(std::max(0.f, a.v * a.v + 2 * push * d));
            return a.t + std::min(b.t - a.t, 2 * d / std::max(a.v + v, .01f));
        }
        for (size_t i = knots.size(); i-- > 0;)
            if (knots[i].leg == leg)
                return knots[i].t;
        return 0;
    }
    // The speed limit for a train with its nose there. A higher one counts once the last car is past the place too.
    float limit(int leg, float s) const {
        if (size_t(leg) >= limits.size())
            return kind.top;
        const float len = legs[size_t(leg)].length();
        if (ring)
            s = std::fmod(std::fmod(s, len) + len, len) + (std::fmod(std::fmod(s, len) + len, len) < train() ? len : 0);
        float least = kind.top;
        for (const speed_limits::Zone &z : limits[size_t(leg)])
            if (z.to > s - train() && z.from <= s)
                least = std::min(least, z.limit);
        return least;
    }
    // The same for a place that find() gave. On a ring the timetable may count the metres from elsewhere.
    float second(int leg, float s) const {
        if (ring && !knots.empty())
            while (s < knots.front().s)
                s += legs[size_t(leg)].length();
        return time_at(leg, s);
    }
    // A train between these two, the middles of its first and last car, stands on this line: on which leg, and where its nose is.
    // `like` is the leg to choose where both directions use the same track.
    bool under(P a, P b, int like, int &leg, float &nose) const {
        bool any = false;
        for (int g = 0; g < int(legs.size()); ++g) {
            float at_a = 0, at_b = 0;
            if ((any && g != like) || !on(g, a, at_a) || !on(g, b, at_b))
                continue;
            float d = at_a - at_b;
            if (ring)
                d = std::remainder(d, legs[size_t(g)].length());
            if (std::fabs(std::fabs(d) - (train() - kind.car)) > 12)
                continue;
            any = true, leg = g, nose = (d > 0 ? at_a : at_b) + kind.car / 2;
            nose = ring ? std::fmod(nose, legs[size_t(g)].length()) : std::min(nose, legs[size_t(g)].length());
        }
        return any;
    }
    // The place on a leg right under a car. The track beside it does not count.
    bool on(int leg, P at, float &s) const {
        const Leg &l = legs[size_t(leg)];
        float best = 1.8f;
        bool any = false;
        for (size_t i = 1; i < l.points.size(); ++i) {
            const P a = l.points[i - 1], b = l.points[i];
            const float dx = b.x - a.x, dy = b.y - a.y, t = std::clamp(((at.x - a.x) * dx + (at.y - a.y) * dy) / std::max(dx * dx + dy * dy, .01f), 0.f, 1.f);
            if (const float d = std::hypot(a.x + dx * t - at.x, a.y + dy * t - at.y); d < best && std::fabs(a.z + (b.z - a.z) * t - at.z) < 6)
                best = d, any = true, s = l.along[i - 1] + (l.along[i] - l.along[i - 1]) * t;
        }
        return any;
    }
    // The closest place on a leg, not further from `near` than `reach` metres along it. False if that is more than 6 m to the side.
    bool find(int leg, P at, float near, float reach, float &s) const {
        const Leg &l = legs[size_t(leg)];
        float best = 6;
        bool any = false;
        for (size_t i = 1; i < l.points.size(); ++i) {
            const float len = l.length();
            float off = std::max(l.along[i - 1] - near, near - l.along[i]);
            if (ring)
                off = std::min(off, len - std::max(std::fabs(l.along[i] - near), std::fabs(l.along[i - 1] - near)));
            if (off > reach)
                continue;
            const P a = l.points[i - 1], b = l.points[i];
            const float dx = b.x - a.x, dy = b.y - a.y, t = std::clamp(((at.x - a.x) * dx + (at.y - a.y) * dy) / std::max(dx * dx + dy * dy, .01f), 0.f, 1.f);
            if (std::fabs(a.z + (b.z - a.z) * t - at.z) > 6)
                continue;
            if (const float d = std::hypot(a.x + dx * t - at.x, a.y + dy * t - at.y); d < best)
                best = d, any = true, s = l.along[i - 1] + (l.along[i] - l.along[i - 1]) * t;
        }
        return any;
    }
    // The whole train with its nose there. On a leg after a change of ends the first car is the one at the back.
    train_state::State state(const Spot &p) const {
        train_state::State st;
        st.kind = kind.name;
        const bool backs = (p.leg % 2 == 1) != this->backs;
        for (int i = 0; i < kind.cars; ++i) {
            const int from_nose = backs ? kind.cars - 1 - i : i;
            const Place c = place(p.leg, p.s - (float(from_nose) + .5f) * kind.car);
            train_state::CarOf car;
            car.x = c.at.x, car.y = c.at.y, car.z = c.at.z;
            st.cars.push_back(car);
            if (!i)
                st.x = c.at.x, st.y = c.at.y, st.z = c.at.z, st.way_x = backs ? -c.way_x : c.way_x, st.way_y = backs ? -c.way_y : c.way_y;
        }
        st.speed = backs ? -p.speed : p.speed;
        return st;
    }

  private:
    friend Line build(const Plan &, const Track &, const std::vector<Halt> &);
    friend Line single(const Line &, const Leg &, float, bool);
    struct Knot {
        int leg;
        float s, v, t;
    };
    std::vector<Knot> knots;
    std::vector<std::vector<speed_limits::Zone>> limits;  // of each leg. Of a ring, for two rounds

    // The speed at every place, and from that the time. Stops have their leg and place already.
    void work_out(float first_s, bool ends_still) {
        constexpr float gains = .6f, brakes = .6f, step = 10;
        const std::vector<std::vector<speed_limits::Zone>> known = std::exchange(limits, {});  // the same for any number of cars
        knots.clear();
        float t = 0;
        for (size_t n = 0; n < legs.size(); ++n) {
            const Leg &l = legs[n];
            const float len = l.length(), from = ring ? first_s : first_s, to = ring ? first_s + len : len;
            std::vector<speed_limits::Point> path;
            for (int again = 0; again < (ring ? 2 : 1) && known.empty(); ++again)  // a ring goes on where it starts
                for (size_t i = again ? 1 : 0; i < l.points.size(); ++i)
                    path.push_back({l.points[i].x, l.points[i].y, i < l.kinds.size() ? l.kinds[i] : speed_limits::Point::LINE});
            const std::vector<speed_limits::Zone> zones = known.empty() ? speed_limits::zones(path, speed_limits::rules(false)) : known[n];
            limits.push_back(zones);
            struct At {
                float s, v;
                int stop;
            };
            std::vector<At> all;
            for (float s = from; s < to; s += step)
                all.push_back({s, kind.top, -1});
            all.push_back({to, kind.top, -1});
            for (size_t k = 0; k < stops.size(); ++k)
                if (stops[k].leg == int(n)) {
                    float s = stops[k].s + train() / 2;
                    while (ring && s < from)
                        s += len;
                    while (ring && s >= to)
                        s -= len;
                    all.push_back({s, 0, int(k)});
                }
            std::stable_sort(all.begin(), all.end(), [](const At &a, const At &b) { return a.s < b.s; });
            for (At &a : all)
                for (const speed_limits::Zone &z : zones)
                    if (z.to > a.s - train() && z.from <= a.s)  // the whole train has to be out of the slow part
                        a.v = std::min(a.v, z.limit);
            if (!ring || ends_still)
                all.front().v = all.back().v = 0;
            else
                all.front().v = all.back().v = std::min(all.front().v, all.back().v);
            for (int again = 0; again < 2; ++again) {
                for (size_t i = 1; i < all.size(); ++i)
                    all[i].v = std::min(all[i].v, std::sqrt(all[i - 1].v * all[i - 1].v + 2 * gains * (all[i].s - all[i - 1].s)));
                for (size_t i = all.size() - 1; i-- > 0;)
                    all[i].v = std::min(all[i].v, std::sqrt(all[i + 1].v * all[i + 1].v + 2 * brakes * (all[i + 1].s - all[i].s)));
                if (ring && !ends_still)
                    all.front().v = all.back().v = std::min(all.front().v, all.back().v);
            }
            for (size_t i = 0; i < all.size(); ++i) {
                if (i) {
                    const float d = all[i].s - all[i - 1].s, v = all[i].v + all[i - 1].v;
                    // Between two places where it stands it speeds up and slows down again.
                    t += v > .02f ? 2 * d / v : 2 * std::sqrt(d / gains);
                }
                knots.push_back({int(n), all[i].s, all[i].v, t});
                if (all[i].stop >= 0) {
                    Stop &st = stops[size_t(all[i].stop)];
                    st.comes = t, t += kind.wait, st.goes = t;
                    knots.push_back({int(n), all[i].s, 0, t});
                }
            }
            if (!ring && !ends_still)
                t += 8, knots.push_back({int(n), all.back().s, 0, t});  // the driver walks to the other end
        }
        round = t;
        std::stable_sort(stops.begin(), stops.end(), [](const Stop &a, const Stop &b) { return a.comes < b.comes; });
    }
};

// ---- finding the way

// The shortest way from one piece of track to one that `ends` is true for, without the first and with the last. It never turns
// around on the way. Empty if there is none within `most` metres.
inline std::vector<uint32_t> way(const Track &track, uint32_t back, uint32_t front, const std::function<bool(uint32_t, uint32_t)> &ends, float most,
                                 const std::function<bool(uint32_t)> &barred = nullptr, const std::function<float(uint32_t, uint32_t)> &times = nullptr) {
    struct Step {
        uint32_t back, front;
        int from;
        float gone;
    };
    std::vector<Step> all{{back, front, -1, 0}};
    std::unordered_map<uint64_t, float> best;
    std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> todo;
    todo.push({0, 0});
    std::vector<uint32_t> on;
    while (!todo.empty()) {
        const auto [gone, i] = todo.top();
        todo.pop();
        const Step now = all[size_t(i)];
        if (i && ends(now.back, now.front)) {
            std::vector<uint32_t> ids;
            for (int k = i; k > 0; k = all[size_t(k)].from)
                ids.push_back(all[size_t(k)].front);
            std::reverse(ids.begin(), ids.end());
            return ids;
        }
        P a, b;
        if (gone > most || !track.at(now.front, a))
            continue;
        on.clear();
        track.ways(now.back, now.front, on);
        for (uint32_t to : on) {
            if (!track.at(to, b) || to == now.back || (barred && barred(to)))
                continue;
            const float far = gone + std::max(flat(a, b), .01f) * (times ? times(now.front, to) : 1);  // `times` makes a piece longer than it is
            const auto [it, fresh] = best.try_emplace(uint64_t(now.front) << 32 | to, far);
            if (!fresh && it->second <= far)
                continue;
            it->second = far;
            all.push_back({now.front, to, i, far});
            todo.push({far, int(all.size()) - 1});
        }
    }
    return {};
}

inline Leg leg_of(const Track &track, const std::vector<uint32_t> &ids) {
    Leg l;
    for (uint32_t id : ids) {
        P p;
        if (!track.at(id, p) || (!l.points.empty() && flat(p, l.points.back()) < .01f))
            continue;
        l.along.push_back(l.points.empty() ? 0 : l.along.back() + flat(p, l.points.back()));
        l.kinds.push_back(track.kind && !l.ids.empty() ? track.kind(l.ids.back(), id) : speed_limits::Point::LINE);
        l.ids.push_back(id), l.points.push_back(p);
    }
    return l;
}

inline Line build(const Plan &plan, const Track &track, const std::vector<Halt> &halts) {
    Line line;
    line.id = plan.id, line.name = plan.name, line.type = plan.type, line.kind = kind_of(plan.type), line.trains = plan.trains;
    line.ring = plan.back.empty();
    const auto fail = [&](const std::string &why) {
        line.legs.clear(), line.stops.clear();
        line.why = why;
        return line;
    };
    for (const std::vector<Call> *calls : {&plan.there, &plan.back}) {
        if (calls->empty())
            continue;
        std::vector<const Halt *> at;
        for (const Call &c : *calls) {
            const Halt *best = nullptr;
            float least = 5;
            for (const Halt &h : halts)
                if (const float d = std::hypot(h.at.x - c.x, h.at.y - c.y); d < least && h.front != nowhere)
                    least = d, best = &h;
            if (!best)
                return fail(std::string("the platform at ") + c.name + " is not known");
            at.push_back(best);
        }
        std::vector<uint32_t> ids;
        const auto go = [&](const Halt &to) {
            const std::vector<uint32_t> more = way(track, ids[ids.size() - 2], ids.back(), [&](uint32_t a, uint32_t b) { return a == to.back && b == to.front; }, 20000);
            ids.insert(ids.end(), more.begin(), more.end());
            return !more.empty();
        };
        // The dead end past a platform. `track` is only followed as it lies, so it is found from the platform outwards.
        const auto dead_end = [&](const Halt &from) {
            return way(track, from.back, from.front, [&](uint32_t a, uint32_t b) {
                std::vector<uint32_t> on;
                track.ways(a, b, on);
                return on.empty();
            }, 400);
        };
        if (line.ring) {
            ids = {at[0]->back, at[0]->front};
        } else {  // from the dead end that the other direction runs into
            const std::vector<Call> &other = calls == &plan.there ? plan.back : plan.there;
            const Halt *last = nullptr;
            for (const Halt &h : halts)
                if (std::hypot(h.at.x - other.back().x, h.at.y - other.back().y) < 5 && h.front != nowhere)
                    last = &h;
            const std::vector<uint32_t> out = last ? dead_end(*last) : std::vector<uint32_t>{};
            if (out.size() < 2)
                return fail(std::string("no place to change ends at ") + other.back().name);
            ids = {out.back(), out[out.size() - 2]};
            if (!go(*at[0]))
                return fail(std::string("no way back to ") + (*calls)[0].name);
        }
        for (size_t i = 1; i < at.size(); ++i)
            if (!go(*at[i]))
                return fail(std::string("no way from ") + (*calls)[i - 1].name + " to " + (*calls)[i].name);
        if (line.ring) {
            if (!go(*at[0]))
                return fail(std::string("no way back to ") + (*calls)[0].name);
            ids.pop_back();  // it ends where it starts
        } else {
            const std::vector<uint32_t> out = dead_end(*at.back());
            if (out.empty())
                return fail(std::string("no place to change ends at ") + calls->back().name);
            ids.insert(ids.end(), out.begin(), out.end());
        }
        Leg leg = leg_of(track, ids);
        if (leg.points.size() < 2)
            return fail("too short");
        line.legs.push_back(std::move(leg));
        float from = 0;
        for (size_t i = 0; i < at.size(); ++i) {
            const Leg &l = line.legs.back();
            for (size_t k = 1; k < l.ids.size(); ++k)
                if (l.ids[k - 1] == at[i]->back && l.ids[k] == at[i]->front && l.along[k] >= from) {
                    const float s = l.along[k - 1] + std::min(flat(l.points[k - 1], at[i]->at), l.along[k] - l.along[k - 1]);
                    line.stops.push_back({(*calls)[i].name, int(line.legs.size()) - 1, s, 0, 0, at[i]->at});
                    from = l.along[k];
                    break;
                }
        }
        if (line.stops.size() < (line.legs.size() == 1 ? plan.there.size() : plan.there.size() + plan.back.size()))
            return fail("a platform is not on the way");
    }
    // A leg starts with the train's tail at its first point, and ends with the nose at its last.
    line.work_out(line.ring ? 0 : line.train() + 1, false);
    return line;
}

// A way that is gone once, such as to a depot track. It starts with the tail at the first point and stands at the end.
inline Line single(const Line &of, const Leg &leg, float from, bool backs) {
    Line line;
    line.id = of.id, line.name = of.name, line.type = of.type, line.kind = of.kind, line.ring = false, line.trains = 1, line.backs = backs;
    line.legs = {leg};
    line.work_out(from, true);
    return line;
}

// ---- all the trains

struct Depot {  // a track that is marked as one
    std::string name;
    std::vector<P> points;
    bool taken = false;  // something stands on it
};
inline float aside_of(P p, const std::vector<P> &line) {
    float least = 1e9f;
    for (size_t i = 1; i < line.size(); ++i) {
        const P a = line[i - 1], b = line[i];
        const float dx = b.x - a.x, dy = b.y - a.y, t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / std::max(dx * dx + dy * dy, .01f), 0.f, 1.f);
        if (std::fabs(a.z + (b.z - a.z) * t - p.z) < 6)
            least = std::min(least, std::hypot(a.x + dx * t - p.x, a.y + dy * t - p.y));
    }
    return least;
}

enum class Mode {
    clock,      // runs on its line
    to_depot,   // leaves its line to the player, on its way to a depot track
    waits,      // stands there for the player
    to_line,    // a driver brings it back from wherever the player left it
    player      // the player has it, or its place in the timetable: it is not ours any more
};
struct Train {
    std::string id;
    int line = 0, number = 0;
    Mode mode = Mode::clock;
    float late = 0;       // seconds
    bool wanted = false;  // the player chose it. On a line without a depot track it runs on until the player boards it
    bool real = false;    // it is in the game's world. Set by whoever makes it
    bool blocked = false;
    std::string by;       // what blocks it
    float waited = 0;     // seconds behind something that is not a train of ours
    Line off;             // its way to the depot track
    float off_time = 0;
    std::string depot;
    int board_at = -1;    // the stop where the player is to get in, if not at a depot track
    float held = 0;       // seconds it has waited there for them
    int joins = 0;        // the leg of its line that the way back to it leads to
    int cars = 0;         // with the locomotive. 0: as many as its line usually has
    bool freight = false; // a freight locomotive pulls them
    double dealt = 0;     // when it got these, by the clock of the timetable
    bool back = false;    // it takes its place in the timetable again as soon as nobody can see that
    Spot spot;
};
struct Taken {  // of a place in the timetable
    bool good = false;
    std::string says, depot;
    float minutes = 0;  // until the train is at the depot track, or at that station
    std::string station;  // where to board it, if there is no depot track
    int cars = 0;         // of that train, as Train has it
    bool freight = false;
};

class Fleet {
  public:
    // Which cars a train gets, as {cars, a freight locomotive}. Asked when the timetable starts, and later for one that nobody sees.
    std::function<std::pair<int, bool>(const Train &)> deal;
    // Trains appear within `appear` metres of the player, but not closer than `hidden`, where they would pop up before their eyes.
    // They are gone from `vanish` on.
    float appear = 1100, hidden = 350, vanish = 1500, ahead = 120;
    size_t most_real = 3;
    // After so many seconds one that is not real goes on through what stands on its track, such as a train that the player left
    // there. Else a whole line would stand behind it for good.
    float patience = 180;
    float stay = 150;  // seconds more that a train waits at a station for the player who chose it
    std::vector<Line> lines;
    std::vector<Train> trains;

    void start(std::vector<Line> all) {
        lines = std::move(all), trains.clear(), claims.clear(), used.clear(), sized.clear();
        for (const Line &l : lines)
            for (const Leg &g : l.legs)
                for (size_t i = 1; i < g.ids.size(); ++i)
                    used.insert(piece(g.ids[i - 1], g.ids[i]));
        for (size_t l = 0; l < lines.size(); ++l)
            for (int n = 0; lines[l].there() && n < lines[l].trains; ++n) {
                Train t;
                t.id = lines[l].id + "-" + std::to_string(n + 1), t.line = int(l), t.number = n;
                trains.push_back(std::move(t));
            }
        for (Train &t : trains) {
            deal_to(t);
            place(t);
        }
    }
    // Its line, for as many cars as it has.
    const Line &base(const Train &t) const {
        const Line &l = lines[size_t(t.line)];
        if (!t.cars || t.cars == l.kind.cars || !l.there())
            return l;
        const std::pair<int, int> key{t.line, t.cars};
        const auto known = sized.find(key);
        return known != sized.end() ? known->second : sized.emplace(key, l.with_cars(t.cars)).first->second;
    }
    // Other cars for a train that is not real. On the way to a depot track, or there, its nose stays where it is.
    void give_cars(Train &t, int cars, bool freight) const {
        t.cars = cars, t.freight = freight, t.dealt = clock;
        if (off_line(t))
            t.off.kind.cars = base(t).kind.cars;
        place(t);
    }
    // Now and then a train that is far away gets other cars, so that not the same ones come round all day. True if one did.
    bool deal_again(P player, float after) {
        for (Train &t : trains) {
            if (!deal || t.real || t.wanted || t.back || t.mode != Mode::clock || clock - t.dealt < after || lines[size_t(t.line)].type != Type::main || away(t, player) < vanish)
                continue;
            Train then = t;
            deal_to(then), place(then);
            t.dealt = clock;
            if ((then.cars == t.cars && then.freight == t.freight) || !claim(then))
                continue;
            t = std::move(then);
            return true;
        }
        return false;
    }
    static bool off_line(const Train &t) { return t.mode == Mode::to_depot || t.mode == Mode::waits || t.mode == Mode::to_line; }
    const Line &line_of(const Train &t) const { return off_line(t) ? t.off : base(t); }
    double clock = 0;  // seconds since the timetable began. Set it before start() to go on where it was

    // `others` are the places where other cars stand or go: the player's own train, and what the player left somewhere.
    void step(float dt, const std::vector<P> &others) {
        clock += dt;
        for (Train &t : trains)
            if (t.mode != Mode::player)
                move(t, dt, others);
    }
    // How far along its leg a real train is. The timetable waits for one that is held up. Gives the speed to ask for, not below 0.
    float follow(Train &t, float s) {
        float off = t.spot.s - s;
        if (const Line &l = line_of(t); l.ring)
            off = std::remainder(off, l.legs[0].length());
        if (off > slack) {  // it is only as late as it has to be
            const float back = off - slack;
            (off_line(t) ? t.off_time : t.late) += (off_line(t) ? -1.f : 1.f) * back / std::max(t.spot.speed, 2.f);
            if (off_line(t))
                t.off_time = std::max(0.f, t.off_time);
            place(t);
        }
        return std::max(0.f, t.spot.speed + std::clamp(off, -slack, slack) * .3f);
    }
    float away(const Train &t, P player) const {
        const train_state::State s = state(t);
        float least = 1e9f;
        for (const train_state::CarOf &c : s.cars)
            least = std::min(least, flat({c.x, c.y, c.z}, player));
        return least;
    }
    train_state::State state(const Train &t) const {
        train_state::State s = line_of(t).state(t.spot);
        s.id = t.id;
        return s;
    }
    // It stands where the player is to take over. If it is not real by then, it has to be made even before their eyes.
    static bool hands_over(const Train &t) { return t.mode == Mode::clock && t.board_at >= 0 && t.spot.stands && t.spot.next == t.board_at; }
    // The trains that should be made now, the closest first, and those that should go.
    void choose(P player, std::vector<int> &make, std::vector<int> &drop) const {
        make.clear(), drop.clear();
        size_t real = 0;
        std::vector<std::pair<float, int>> close;
        for (size_t i = 0; i < trains.size(); ++i) {
            const Train &t = trains[i];
            if (t.mode == Mode::player)
                continue;
            const float d = away(t, player);
            if (t.real && d > vanish)
                drop.push_back(int(i));
            else if (t.real)
                ++real;
            else if (t.mode == Mode::waits && d < appear)
                close.push_back({d - 1e6f, int(i)});  // the player comes for this one, so it is there first, and however close they are
            else if (d < appear && (d > hidden || hands_over(t)))
                close.push_back({d - (t.wanted ? 1e6f : 0), int(i)});
        }
        std::sort(close.begin(), close.end());
        for (const auto &[d, i] : close)
            if (real < most_real || d < 0)
                make.push_back(i), ++real;
    }

    // ---- the player's timetable

    // How the player gets a train of a line. One of the main line comes to a depot track: the first that is there. All others run
    // on as always, and the driver hands over at the station closest to `meet`: the next train there, either way.
    Taken look(int line, const Track &track, const std::vector<Depot> &depots, const std::function<bool(uint32_t)> &barred, P meet, Train *out = nullptr) const {
        Taken best;
        const bool main = lines[size_t(line)].type == Type::main;
        best.says = !lines[size_t(line)].there() ? lines[size_t(line)].why : main ? "no train can come to a free track now" : "no train is free on this line";
        for (const Train &t : trains) {
            if (!main)
                break;
            if (t.line != line || t.mode != Mode::clock || t.wanted)
                continue;
            Train then = t;
            if (!to_depot(then, track, depots, barred))
                continue;
            const float m = then.off.round / 60;
            if (!best.good || m < best.minutes) {
                best = {true, "", then.depot, m, "", then.cars, then.freight};
                if (out)
                    *out = then;
            }
        }
        if (main || !lines[size_t(line)].there())
            return best;
        const Line &l = lines[size_t(line)];
        const Stop *stop = &l.stops[0];
        for (const Stop &o : l.stops)
            if (flat(o.at, meet) < flat(stop->at, meet))
                stop = &o;
        const std::string name = stop->name;
        for (const Train &t : trains) {
            if (t.line != line || t.mode != Mode::clock || t.wanted)
                continue;
            for (size_t s = 0; s < l.stops.size(); ++s) {
                if (l.stops[s].name != name)
                    continue;
                const float wait = until(t, int(s));
                if (best.good && wait / 60 >= best.minutes)
                    continue;
                best = {true, "take over at " + name, "", wait / 60, name, t.cars, t.freight};
                if (out)
                    *out = t, out->wanted = true, out->board_at = int(s), out->held = 0;
            }
        }
        return best;
    }
    Taken take(int line, const Track &track, const std::vector<Depot> &depots, const std::function<bool(uint32_t)> &barred, P meet) {
        Train then;
        const Taken r = look(line, track, depots, barred, meet, &then);
        if (r.good)
            for (Train &t : trains)
                if (t.id == then.id)
                    t = then;
        return r;
    }
    // Seconds until a train on its line is at that stop. 0 while it stands there.
    float until(const Train &t, int stop) const {
        const Line &l = base(t);
        const Stop &s = l.stops[size_t(stop)];
        const float now = second_of(t);
        return now >= s.comes && now < s.goes - 5 ? 0 : std::fmod(s.comes - now + 2 * l.round, l.round);
    }
    Train *find(const std::string &id) {
        for (Train &t : trains)
            if (t.id == id)
                return &t;
        return nullptr;
    }
    // The player boarded it: it is theirs now.
    void board(Train &t) { t.mode = Mode::player, t.real = false, t.wanted = false, t.board_at = -1, claims.erase(t.id); }
    // The player does not want it any more. One that has left its line goes back to it once nobody can see that.
    void release(Train &t) {
        t.wanted = false, t.board_at = -1;
        t.back = t.mode != Mode::clock;
    }
    // A driver takes over a train that stands somewhere: `a` and `b` are the middles of its first and last car.
    // On its line it goes on from there, as late as it is then. `like` is the leg to choose if both directions use that track.
    bool drive_on(Train &t, P a, P b, int like) {
        const Line &l = base(t);
        int leg = 0;
        float nose = 0;
        if (!l.there() || !l.under(a, b, like, leg, nose))
            return false;
        Train then = t;
        then.mode = Mode::clock, then.wanted = then.back = false, then.depot.clear(), then.off = {}, then.off_time = 0, then.board_at = -1, then.waited = 0;
        const double late = std::fmod(std::fmod(clock + double(t.number) * double(l.every()) - double(l.second(leg, nose)), double(l.round)) + double(l.round), double(l.round));
        then.late = float(late > double(l.round) - 300 ? late - double(l.round) : late);  // a little early, not a whole round late
        place(then);
        if (!claim(then))
            return false;
        t = std::move(then);
        return true;
    }
    // From anywhere else it has to find the way to its line first, without turning round. It goes to the end that is closer to it.
    struct End {
        uint32_t back = nowhere, front = nowhere;  // the piece of track under that car, the way out over this end
        uint32_t in_back = nowhere, in_front = nowhere;  // and the way in
        P at;
    };
    bool drive_back(Train &t, const Track &track, const End &first, const End &last, const std::function<bool(uint32_t)> &barred) {
        const Line &l = base(t);
        std::unordered_map<uint64_t, std::pair<int, size_t>> on;  // the pieces of its line
        for (size_t g = 0; g < l.legs.size(); ++g)
            for (size_t i = 1; i < l.legs[g].ids.size(); ++i)
                on.try_emplace(piece(l.legs[g].ids[i - 1], l.legs[g].ids[i]), int(g), i);
        Train best;
        bool found = false;
        for (const bool turned : {false, true}) {
            const End &nose = turned ? last : first, &tail = turned ? first : last;
            const std::vector<uint32_t> under_ = tail.in_back == nose.back && tail.in_front == nose.front ? std::vector<uint32_t>{}
                : way(track, tail.in_back, tail.in_front, [&](uint32_t a, uint32_t b) { return a == nose.back && b == nose.front; }, l.train() + 60);
            if (under_.empty() && !(tail.in_back == nose.back && tail.in_front == nose.front))
                continue;
            const std::vector<uint32_t> out = way(track, nose.back, nose.front, [&](uint32_t a, uint32_t b) { return on.count(piece(a, b)) != 0; }, 20000, barred,
                                                  [&](uint32_t a, uint32_t b) { return is_against(a, b) ? 30.f : 1.f; });
            if (out.empty())
                continue;
            std::vector<uint32_t> all{tail.in_back, tail.in_front};
            all.insert(all.end(), under_.begin(), under_.end()), all.insert(all.end(), out.begin(), out.end());
            // On along the line until all of it is there.
            const auto [g, i] = on.at(piece(all[all.size() - 2], all.back()));
            const Leg &leg = l.legs[size_t(g)];
            float more = 0;
            for (size_t k = i + 1; more < l.train() + 30 && (l.ring || k < leg.ids.size()); ++k) {
                const size_t n = k % leg.ids.size();
                if (leg.ids[n] == all.back())
                    continue;
                more += flat(leg.points[n], leg.points[(n + leg.ids.size() - 1) % leg.ids.size()]);
                all.push_back(leg.ids[n]);
            }
            if (more < l.train() + 30)
                continue;
            Line off;
            off.legs = {leg_of(track, all)}, off.kind = l.kind;
            float from = 0;
            if (off.legs[0].points.size() < 2 || !off.on(0, nose.at, from))
                continue;
            off = single(l, off.legs[0], from + l.kind.car / 2, turned);
            if (found && best.off.round <= off.round)
                continue;
            note_against(off);
            best = t, best.off = std::move(off), best.joins = g, found = true;
        }
        if (!found)
            return false;
        best.mode = Mode::to_line, best.off_time = 0, best.wanted = best.back = false, best.board_at = -1, best.waited = 0;
        place(best);
        if (!claim(best))
            return false;
        t = std::move(best);
        return true;
    }
    // A train takes the place in the timetable again. Where it is then has to be out of sight and free.
    bool give_back(Train &t, P player, const std::vector<P> &others) {
        if (t.real)
            return false;
        Train then = t;
        then.mode = Mode::clock, then.wanted = then.back = false, then.late = 0, then.depot.clear(), then.off = {}, then.board_at = -1;
        deal_to(then);
        place(then);
        if (away(then, player) < appear || in_the_way(then, others))
            return false;
        // Two trains on the same piece of track would wait for each other for good.
        const std::unordered_set<uint32_t> wants = under(then, ahead);
        for (const auto &[id, has] : claims)
            if (id != t.id && std::any_of(wants.begin(), wants.end(), [&](uint32_t p) { return has.count(p) != 0; }))
                return false;
        t = std::move(then);
        claims[t.id] = wants;
        return true;
    }

  private:
    std::unordered_set<uint64_t> used;  // every piece of track of the lines, the way they go
    static uint64_t piece(uint32_t from, uint32_t to) { return uint64_t(from) << 32 | to; }
    bool is_against(uint32_t from, uint32_t to) const { return used.count(piece(to, from)) && !used.count(piece(from, to)); }
    void deal_to(Train &t) const {
        t.dealt = clock;
        if (deal && lines[size_t(t.line)].type == Type::main && lines[size_t(t.line)].there())
            std::tie(t.cars, t.freight) = deal(t);
    }
    mutable std::map<std::pair<int, int>, Line> sized;  // the lines for other numbers of cars, once a train has them
    static constexpr float slack = 12;  // metres a real train may be behind before the timetable waits for it
    std::unordered_map<std::string, std::unordered_set<uint32_t>> claims;

    void place(Train &t) const {
        if (off_line(t)) {
            t.spot = t.off.spot(std::clamp(t.off_time, 0.f, t.off.round - .01f));
            return;
        }
        t.spot = base(t).spot(second_of(t));
    }
    float second_of(const Train &t) const {  // of the round of its line
        const Line &l = base(t);
        const double now = std::fmod(clock + double(t.number) * double(l.every()) - double(t.late), double(l.round));
        return float(now < 0 ? now + double(l.round) : now);
    }
    // The points of the track from its tail to `more` metres before its nose.
    std::unordered_set<uint32_t> under(const Train &t, float more) const {
        const Line &l = line_of(t);
        const Leg &g = l.legs[size_t(t.spot.leg)];
        std::unordered_set<uint32_t> ids;
        float to = l.ring ? t.spot.s + more : std::min(t.spot.s + more, g.length());
        // Where others come the other way it needs all of that stretch, or two trains would stand face to face for good.
        for (const auto &[a, b] : l.against)
            if (more > 0 && a <= to && b > t.spot.s)
                to = std::max(to, std::min(b, g.length()));
        for (float s = t.spot.s - l.train(); s < to + 4; s += 4) {
            const Place p = l.place(t.spot.leg, std::min(s, to));
            ids.insert(p.back), ids.insert(p.front);
        }
        return ids;
    }
    // Whether something stands on its track, right before it.
    bool in_the_way(const Train &t, const std::vector<P> &others) const {
        const Line &l = line_of(t);
        const Leg &g = l.legs[size_t(t.spot.leg)];
        const P nose = l.place(t.spot.leg, t.spot.s).at;
        for (P o : others) {
            if (flat(o, nose) > ahead + l.train() + 20)
                continue;
            for (float s = t.spot.s - l.train(); s < t.spot.s + ahead; s += 5) {
                if (!l.ring && s > g.length())
                    break;
                if (const P p = l.place(t.spot.leg, s).at; flat(p, o) < 4 && std::fabs(p.z - o.z) < 5)
                    return true;
            }
        }
        return false;
    }
    void move(Train &t, float dt, const std::vector<P> &others) {
        if (t.mode == Mode::waits)
            return;
        // At the station where the player is to board it, it waits a little longer than others.
        if (t.board_at >= 0 && t.mode == Mode::clock) {
            if (!t.spot.stands || t.spot.next != t.board_at)
                t.held = 0;
            else if (t.spot.left < 3 && t.held < stay)
                return void((t.held += dt, t.late += dt));
        }
        // First where it would be, and whether it may go there.
        const float late = t.late, off = t.off_time;
        const Spot was = t.spot;
        if (off_line(t))
            t.off_time += dt;
        else  // one that a driver took over early waits for its time as slowly
            t.late = t.late < 0 ? std::min(0.f, t.late + dt * .08f) : std::max(0.f, t.late - dt * .08f);
        place(t);
        const std::unordered_set<uint32_t> wants = under(t, ahead);
        const bool stands = in_the_way(t, others);
        t.waited = stands ? t.waited + dt : 0;
        t.blocked = stands && (t.real || t.waited < patience), t.by = t.blocked ? "others" : "";
        for (const auto &[id, has] : claims) {
            if (t.blocked || id == t.id)
                continue;
            for (uint32_t p : wants)
                if (has.count(p)) {
                    t.blocked = true, t.by = id;
                    break;
                }
        }
        if (!t.blocked) {
            claims[t.id] = wants;
            if (t.mode == Mode::to_depot && t.off_time >= t.off.round)
                t.mode = Mode::waits;
            if (t.mode == Mode::to_line && t.off_time >= t.off.round) {
                const float nose = t.spot.s - t.off.kind.car / 2;
                if (!drive_on(t, t.off.place(0, nose).at, t.off.place(0, nose - t.off.train() + t.off.kind.car).at, t.joins))
                    t.off_time = off, t.spot = was, t.spot.speed = 0;  // something is there: again the next time
            }
            return;
        }
        // It stays where it is, and keeps what it stands on.
        if (off_line(t)) {
            t.off_time = off;
        } else {
            t.late = late + dt;
        }
        t.spot = was, t.spot.speed = 0;
        if (!claims.count(t.id))
            claims[t.id] = under(t, 0);
    }
    // Where on its way others come the other way.
    void note_against(Line &off) const {
        const Leg &g = off.legs[0];
        for (size_t i = 1; i < g.ids.size(); ++i)
            if (is_against(g.ids[i - 1], g.ids[i])) {
                if (!off.against.empty() && g.along[i - 1] - off.against.back().second < off.train() + ahead)
                    off.against.back().second = g.along[i];
                else
                    off.against.push_back({g.along[i - 1], g.along[i]});
            }
    }
    // Takes that place, unless another train of ours is there. One that only waits for it holds on to no more than it stands on.
    bool claim(Train &t) {
        const std::unordered_set<uint32_t> wants = under(t, 0);
        const auto shared = [&](const std::unordered_set<uint32_t> &has) { return std::any_of(wants.begin(), wants.end(), [&](uint32_t p) { return has.count(p) != 0; }); };
        for (const Train &o : trains)
            if (const auto c = claims.find(o.id); o.id != t.id && c != claims.end() && shared(c->second)) {
                if (std::unordered_set<uint32_t> least = under(o, 0); shared(least))
                    return false;
                else
                    c->second = std::move(least);
            }
        claims[t.id] = wants;
        return true;
    }
    static bool on_depot(const Track &track, const Depot &d, uint32_t id) {
        P p;
        return track.at(id, p) && aside_of(p, d.points) < 1.8f;
    }
    // Leaves its line for the closest free depot track it fits on.
    bool to_depot(Train &t, const Track &track, const std::vector<Depot> &depots, const std::function<bool(uint32_t)> &barred) const {
        const Line &l = base(t);
        const Place nose = l.place(t.spot.leg, t.spot.s);
        std::vector<uint32_t> behind;
        for (float s = t.spot.s - l.train(); s < t.spot.s; s += 2) {
            const Place p = l.place(t.spot.leg, s);
            for (uint32_t id : {p.back, p.front})
                if (std::find(behind.begin(), behind.end(), id) == behind.end())
                    behind.push_back(id);
        }
        // It cannot stop at once, or take a switch that is right before it.
        const float room = t.spot.speed * t.spot.speed / 1.2f + 30;
        bool found = false;
        for (const Depot &d : depots) {
            if (d.taken)
                continue;
            const std::vector<uint32_t> ids = way(track, nose.back, nose.front, [&](uint32_t a, uint32_t b) { return on_depot(track, d, a) && on_depot(track, d, b); }, 60000, barred,
                                                  [&](uint32_t a, uint32_t b) { return is_against(a, b) ? 30.f : 1.f; });
            if (ids.empty())
                continue;
            std::vector<uint32_t> all = behind;
            for (uint32_t id : {nose.back, nose.front})
                if (std::find(all.begin(), all.end(), id) == all.end())
                    all.push_back(id);
            all.insert(all.end(), ids.begin(), ids.end());
            // In as far as the track goes, so that others still get past the switch behind it.
            float inside = 0;
            for (std::vector<uint32_t> on; inside < 2000;) {
                on.clear();
                track.ways(all[all.size() - 2], all.back(), on);
                const auto next = std::find_if(on.begin(), on.end(), [&](uint32_t id) { return on_depot(track, d, id); });
                if (next == on.end())
                    break;
                P a, b;
                track.at(all.back(), a), track.at(*next, b);
                inside += flat(a, b);
                all.push_back(*next);
            }
            Leg leg = leg_of(track, all);
            const Place here = l.place(t.spot.leg, t.spot.s - l.train());
            Line off;
            if (inside + 1 < l.train() || leg.points.size() < 2)
                continue;
            const float from = flat(leg.points[0], here.at) + l.train();
            // The track up to the switch has to be the one the train is on already.
            float same = 0;
            for (size_t i = 0; i < leg.ids.size(); ++i) {
                const Place p = l.place(t.spot.leg, t.spot.s - from + leg.along[i] + .05f);
                if (p.back != leg.ids[i] && p.front != leg.ids[i])
                    break;
                same = leg.along[i];
            }
            if (same < from + room && same + 1 < leg.length())
                continue;
            off = single(l, leg, from, (t.spot.leg % 2 == 1) != l.backs);
            if (found && t.off.round <= off.round)
                continue;
            note_against(off);
            found = true, t.off = std::move(off), t.depot = d.name;
        }
        if (found) {
            t.mode = Mode::to_depot, t.off_time = 0, t.wanted = true;
            place(t);
        }
        return found;
    }
};

// How well the player keeps to the timetable. It counts from the first station they leave.
class Duty {
  public:
    void start(const Line &l) { line = &l, calls = good = 0, first = -1, next = -1; }
    bool on() const { return line != nullptr; }
    void stop() { line = nullptr; }
    // Seconds until the train has to be at the station with that number. Below 0 when it is late.
    double due(double now) const { return first < 0 ? 0 : first + since(next) - now; }
    double due_at(int stop, double now) const { return first < 0 ? 0 : first + since(stop) - now; }
    void excuse(double seconds) { first += first < 0 ? 0 : seconds; }  // a wait that is not the player's fault
    int station() const { return next; }  // the next one, or -1 before the first is left
    // The player leaves or reaches a station of the line. True once the round is done.
    void leaves(int stop, double now) {
        if (first < 0)
            origin = stop, first = now, next = after(stop);
    }
    // Stations it went past without a stop count as late.
    bool reaches(int stop, double now) {
        if (first < 0 || stop < 0 || stop >= int(line->stops.size()))
            return false;
        const int many = int(line->stops.size()), missed = (stop - next + many) % many;
        if (missed >= (origin - next + many) % many + 1)
            return false;  // it would be past the end
        calls += missed + 1, good += now <= first + since(stop) + 60;
        const bool done = stop == origin;
        next = after(stop);
        return done;
    }
    float share() const { return calls ? float(good) / float(calls) : 0; }

  private:
    const Line *line = nullptr;
    int origin = 0, next = -1, calls = 0, good = 0;
    double first = -1;
    int after(int s) const { return (s + 1) % int(line->stops.size()); }
    double since(int s) const {
        const double d = double(line->stops[size_t(s)].comes - line->stops[size_t(origin)].goes);
        return d > 0 ? d : d + double(line->round);
    }
};

}  // namespace timetable
