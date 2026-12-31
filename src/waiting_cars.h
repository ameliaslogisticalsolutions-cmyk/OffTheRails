// Cars that wait on the tracks for cars, for the player to shunt: marked by hand or found, on the player's own track.
//
// A few come when the player is close to an end of such a track and no train moves there, since the game makes no train
// otherwise. They stay while the player is around and are taken away afterwards, wherever they are by then, unless a
// locomotive has them. Like the freight job, nothing in here calls the game.
#pragma once

#include "freight.h"

namespace freight {

// What is left of a track without the places where a road crosses it: every piece between two of them, less the width of the road.
inline std::vector<std::vector<P>> between_roads(const std::vector<P> &line, const std::vector<P> &roads) {
    constexpr float width = 16;
    if (roads.empty() || line.size() < 2)
        return {line};
    std::vector<std::vector<P>> pieces(1);
    for (size_t i = 1; i < line.size(); ++i) {
        const P a = line[i - 1], b = line[i];
        const int steps = std::max(1, int(apart(a, b)));
        for (int k = i == 1 ? 0 : 1; k <= steps; ++k) {
            const float t = float(k) / float(steps);
            const P p{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
            if (std::any_of(roads.begin(), roads.end(), [&](P r) { return apart(r, p) < width; })) {
                if (!pieces.back().empty())
                    pieces.emplace_back();
            } else {
                pieces.back().push_back(p);
            }
        }
    }
    if (pieces.back().empty())
        pieces.pop_back();
    return pieces;
}

// Moves a place for that many cars to where they do not stand across a road, as close to its end as they can. False if there is none.
inline bool off_roads(Cut &c, const std::vector<P> &roads, size_t cars) {
    const std::vector<std::vector<P>> pieces = between_roads(c.line, roads);
    for (size_t i = pieces.size(); i-- > 0;) {
        float metres = 0;
        for (size_t k = 1; k < pieces[i].size(); ++k)
            metres += apart(pieces[i][k], pieces[i][k - 1]);
        if (metres < 21.f * float(cars + 1) + 5)
            continue;
        c.line = pieces[i];
        face_end(c);
        return true;
    }
    return false;
}

class Waiting {
public:
    explicit Waiting(Host h) : host(std::move(h)) {}

    // The tracks there are now. What stands on them stays known.
    void know(const std::vector<Section> &sections) {
        std::vector<Siding> now;
        for (const Section &s : sections) {
            Siding one;
            one.number = s.number, one.cut = cut_on(s);
            if (!one.cut.count)
                continue;
            for (const Siding &old : tracks)
                if (old.number == one.number && apart(old.cut.line.front(), one.cut.line.front()) + apart(old.cut.line.back(), one.cut.line.back()) < 2)
                    one = old;
            now.push_back(std::move(one));
        }
        tracks = std::move(now);
    }

    size_t cuts() const { return waiting.size(); }
    // The tracks that are long enough for cars.
    std::vector<Section> sections() const {
        std::vector<Section> all;
        for (const Siding &s : tracks)
            all.push_back({s.number, s.cut.line});
        return all;
    }
    // Cars that a locomotive took from where they waited, each time once.
    struct Taken {
        std::vector<Id> cars;  // those in its train
        P at;                  // where they waited
        int number;            // of that track
        uint32_t kind;         // of the game's trains they came with
    };
    std::vector<Taken> taken() { return std::exchange(took, {}); }

    // Whether these cars are still as they came. Once a locomotive has them, or they were moved, they are the player's: they
    // are not taken away any more, for whoever keeps them from then on.
    bool claims(const Chain &t) {
        note(t);
        for (size_t i = 0; i < waiting.size(); ++i) {
            Left &w = waiting[i];
            bool any = false, moved = false;
            for (const Car &c : t) {
                const auto at = std::find(w.cars.begin(), w.cars.end(), c.id);
                moved |= c.engine;
                if (at == w.cars.end())
                    continue;
                any = true;
                P &came = w.came[size_t(at - w.cars.begin())];
                if (came.x == 0 && came.y == 0)
                    came = c.at;
                moved |= apart(came, c.at) > 3;
            }
            if (!any)
                continue;
            if (moved || t.size() < w.cars.size())
                waiting.erase(waiting.begin() + long(i));
            return !(moved || t.size() < w.cars.size());
        }
        return false;
    }
    // Before own track goes out.
    void take_all() {
        for (const Left &w : waiting)
            host.remove(w.cars);
        waiting.clear();
        for (Siding &s : tracks)
            s.done = false, s.tries = 0;
    }

    void tick(const View &v, bool wanted, bool job) {
        clock += v.dt;
        for (const Chain &t : v.trains)
            note(t);
        for (Left &w : waiting)
            for (const Chain &t : v.trains)
                for (const Car &c : t)
                    if (std::find(w.cars.begin(), w.cars.end(), c.id) != w.cars.end())
                        w.at = c.at;
        for (Siding &s : tracks)  // once the player has been away, cars can come again
            if (s.done && beside(v.player, s.cut.line) > far_away)
                s.done = false, s.tries = 0;
        if (job)  // it may be using them, and leaves them out of sight while the locomotive goes around
            return;
        for (size_t i = 0; i < waiting.size();) {
            const bool gone = std::none_of(waiting[i].cars.begin(), waiting[i].cars.end(), host.exists);
            if (!gone && apart(waiting[i].at, v.player) < far_away) {
                ++i;
                continue;
            }
            if (!gone)
                host.remove(waiting[i].cars);
            waiting.erase(waiting.begin() + long(i));
        }
        if (!wanted || waiting.size() >= most_cuts || clock < next)
            return;
        for (Siding &s : tracks)
            if (!s.done && bring(v, s))
                return;
    }

private:
    static constexpr float far_away = 400;
    static constexpr size_t most_cuts = 3;  // at one time
    struct Siding {
        int number = 0;
        Cut cut;
        bool done = false;
        int tries = 0;
        std::vector<P> roads;  // that cross it
        double look = 0;       // when those are looked for again, as the game loads them around the player
    };
    struct Left {
        std::vector<Id> cars;
        P at;
        std::vector<P> came;  // where each of them stood at first
        int number;
        uint32_t kind;
        bool told = false;  // taken() has them
    };
    Host host;
    std::vector<Siding> tracks;
    std::vector<Left> waiting;
    std::vector<Taken> took;
    double clock = 0, next = 0;

    void note(const Chain &t) {
        if (std::none_of(t.begin(), t.end(), [](const Car &c) { return c.engine; }))
            return;
        for (Left &w : waiting) {
            Taken now{{}, w.at, w.number, w.kind};
            for (const Car &c : t)
                if (!w.told && std::find(w.cars.begin(), w.cars.end(), c.id) != w.cars.end())
                    now.cars.push_back(c.id);
            if (now.cars.empty())
                continue;
            w.told = true;
            took.push_back(std::move(now));
        }
    }

    // True if it asked the game, whatever came of it.
    bool bring(const View &v, Siding &s) {
        std::vector<P> line = s.cut.line;
        if (apart(v.player, line.front()) < apart(v.player, line.back()))  // the cars go behind the end the player is at
            std::reverse(line.begin(), line.end());
        if (beside(v.player, line) > Job::bring_within)
            return false;
        for (const Chain &t : v.trains)
            for (const Car &k : t)
                if (beside(k.at, line) < 2.5f) {  // it is in use
                    s.done = true;
                    return false;
                }
        // As close to that end as they can come: a train that stands nearby needs some distance.
        const auto clear = [&](P at) {
            return std::all_of(v.trains.begin(), v.trains.end(), [&](const Chain &t) {
                return std::all_of(t.begin(), t.end(), [&](const Car &k) { return apart(k.at, at) > (std::fabs(k.speed) > .3f ? 150 : 36); });
            });
        };
        if (host.roads && clock >= s.look)
            s.roads = host.roads(line), s.look = clock + 3;
        // Never across a road: only on a piece between two of them that is long enough.
        Cut c;
        bool found = false;
        for (std::vector<P> &piece : between_roads(line, s.roads)) {
            for (; !found; piece.pop_back()) {
                c = cut_on({s.number, piece});
                if (!c.count)
                    break;
                found = apart(c.place.at, v.player) < Job::bring_within && clear(c.place.at);
            }
            if (found)
                break;
        }
        if (!found)
            return false;
        next = clock + 8;
        const uint32_t kind = c.kinds[host.pick(c.count)];
        const std::vector<Id> cars = host.spawn(c.place, kind);
        char text[96];
        snprintf(text, sizeof text, "waiting cars: %zu on track %d", cars.size(), s.number);
        host.log(text);
        if (cars.empty()) {
            s.done = ++s.tries >= 2;
            return true;
        }
        s.done = true;
        waiting.push_back({cars, c.place.at, std::vector<P>(cars.size()), s.number, kind});
        host.say(std::to_string(cars.size()) + " cars wait on the side track next to you");
        return true;
    }
};

}  // namespace freight
