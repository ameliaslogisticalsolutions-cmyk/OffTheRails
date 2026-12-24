// Cars that wait on the tracks for cars, for the player to shunt: marked by hand or found, on the player's own track.
//
// A few come when the player is close to an end of such a track and no train moves there, since the game makes no train
// otherwise. They stay while the player is around and are taken away afterwards, wherever they are by then, unless a
// locomotive has them. Like the freight job, nothing in here calls the game.
#pragma once

#include "freight.h"

namespace freight {

class Waiting {
public:
    explicit Waiting(Host h) : host(std::move(h)) {}

    // The tracks there are now. What stands on them stays known.
    void know(const std::vector<Section> &sections) {
        std::vector<Siding> now;
        for (const Section &s : sections) {
            Siding one{s.number, cut_on(s)};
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

    void tick(const View &v, bool wanted, bool job) {
        clock += v.dt;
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
        int number;
        Cut cut;
        bool done = false;
        int tries = 0;
    };
    struct Left {
        std::vector<Id> cars;
        P at;
    };
    Host host;
    std::vector<Siding> tracks;
    std::vector<Left> waiting;
    double clock = 0, next = 0;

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
        Cut c;
        for (;; line.pop_back()) {
            c = cut_on({s.number, line});
            if (!c.count)
                return false;
            if (apart(c.place.at, v.player) < Job::bring_within && clear(c.place.at))
                break;
        }
        next = clock + 8;
        const std::vector<Id> cars = host.spawn(c.place, c.kinds[host.pick(c.count)]);
        char text[96];
        snprintf(text, sizeof text, "waiting cars: %zu on track %d", cars.size(), s.number);
        host.log(text);
        if (cars.empty()) {
            s.done = ++s.tries >= 2;
            return true;
        }
        s.done = true;
        waiting.push_back({cars, c.place.at});
        host.say(std::to_string(cars.size()) + " cars wait on the side track next to you");
        return true;
    }
};

}  // namespace freight
