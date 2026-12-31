// The locomotive that comes with a freight job.
//
// A job is for a locomotive without cars. A player who has none when it starts gets one: it waits on a track that was marked for
// locomotives, or at Balsero Railyard or the cargo dock if none is marked. The game makes no train far away, so it appears once
// the player is close. After the job it stays until the player is gone. If it is lost during the job, another one comes.
//
// Nothing in here calls the game.
#pragma once

#include "side_job.h"

#include <iterator>
#include <utility>

namespace freight {

class JobLoco {
public:
    struct More {
        std::function<std::string(P)> near;     // the name of the closest known place
        std::function<std::string(float)> far;  // a distance, in the player's units
        std::function<std::vector<Id>(const Place &)> make;  // one locomotive that waits there; empty if that did not work
        std::function<void(const std::vector<Id> &)> scrap;
        std::function<bool(Id)> mine;           // whether the player spawned or drove it
    };
    struct Tracks {
        std::vector<Section> stands, cars;  // marked for locomotives; and those where cars may wait
    };

    JobLoco(Host h, More m) : host(std::move(h)), more(std::move(m)) {}

    bool on() const { return phase != Phase::OFF; }
    // The player has to get it first. The job has to wait with its cars until then.
    bool fetching() const { return phase == Phase::CHOOSE || phase == Phase::COME || phase == Phase::BOARD; }
    // Whether this is one that came for a job, also after that job.
    bool has(Id id) const {
        return std::any_of(given.begin(), given.end(), [&](const Given &g) { return g.id == id; });
    }

    // For a job that has just started, with the cars it is to collect.
    void start(const Cut &cars) {
        origin = cars;
        engine = {};
        choose_again();
    }
    void stop() {
        if (phase == Phase::OUT && has(engine) && host.exists(engine))
            host.say("Leave the locomotive where you like, or keep it for the next job. It is taken away once you are far from it");
        done();
        phase = Phase::OFF;
        engine = {};
    }
    // Their track is about to go. The one that the player drives stays.
    void take_all(Id driven) {
        for (size_t i = given.size(); i-- > 0;)
            if (!(given[i].id == driven))
                take_away(i);
    }

    // What the job marks on the map goes through here: the locomotive comes first, and the job's place once the player has it.
    void mark(const P *at, const char *name) {
        job_marks = at != nullptr, job_name = name;
        if (at)
            job_at = *at;
        if (!marking)
            host.mark(at, name);
    }
    std::string goal() const {
        return phase == Phase::CHOOSE || phase == Phase::COME ? "Go to " + spot.name + " for your locomotive" : phase == Phase::BOARD ? "Get in the locomotive at " + spot.name : "";
    }
    std::string heading(std::vector<P> &places) const {
        places.clear();
        if (!marking)
            return "";
        places = {spot.place.at};
        return "Locomotive";
    }

    // `driven` is what the player drives, if anything. `v` has every train whose place is not free.
    void tick(const View &v, Id driven, const Tracks &tracks) {
        wait -= v.dt;
        clear_given(v);
        if (!on())
            return;
        const Id theirs = own(v, driven);
        if (phase == Phase::OUT) {
            if (theirs)
                engine = theirs;
            if (!engine || host.exists(engine))
                return;
            host.log("job locomotive: it is gone, so another one comes");
            engine = {};
            origin = {"", {v.player, 0, 1}, {}, 0, {}};  // the player goes on from here
            choose_again();
        }
        // The one that has come has to be boarded, or else the cars would come while it stands in the way.
        if (theirs && (phase != Phase::BOARD || theirs == driven)) {
            engine = theirs;
            return done();
        }
        if (phase == Phase::BOARD) {
            if (host.exists(engine))
                return;
            engine = {};
            choose_again();
        }
        if (phase == Phase::CHOOSE)
            choose(v, tracks);
        if (phase == Phase::COME)
            come(v, tracks);
    }

private:
    static constexpr float room = 25;         // metres of track that it needs
    static constexpr float gone = 400;        // from the player to one that is not needed any more
    static constexpr int most_tries = 3;      // at each place
    enum class Phase { OFF, CHOOSE, COME, BOARD, OUT };  // OUT: the player has one, this or their own
    struct Spot {
        std::string name;
        Place place;
        std::vector<P> line;  // the marked track, if it is one
        const Cut *siding = nullptr;  // where it is, if cars can come there too
    };
    struct Given {
        Id id;
        P at;  // where it was last seen
    };
    Host host;
    More more;
    Phase phase = Phase::OFF;
    Cut origin;
    Spot spot;
    std::vector<P> passed;  // places that did not work, for this job
    Id engine;
    std::vector<Given> given;
    int tries = 0;
    double wait = 0;
    bool marking = false;  // its place is on the map instead of the job's
    bool job_marks = false;
    P job_at;
    std::string job_name;

    static bool on_line(P p, const std::vector<P> &line) { return line.size() > 1 && beside(p, line) < 2.5f; }
    static float length(const std::vector<P> &line) {
        float metres = 0;
        for (size_t i = 1; i < line.size(); ++i)
            metres += apart(line[i], line[i - 1]);
        return metres;
    }
    // In the middle of the track, facing the cars.
    Place middle_of(const std::vector<P> &line) const {
        float rest = length(line) / 2;
        for (size_t i = 1; i < line.size(); ++i) {
            const P a = line[i - 1], b = line[i];
            const float d = apart(a, b);
            if (d <= 0 || (rest > d && i + 1 < line.size())) {
                rest -= d;
                continue;
            }
            const float t = std::min(rest / d, 1.f), east = (b.x - a.x) / d, north = (b.y - a.y) / d;
            const P at{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
            const float ahead = (origin.place.at.x - at.x) * east + (origin.place.at.y - at.y) * north < 0 ? -1.f : 1.f;
            return {at, east * ahead, north * ahead};
        }
        return {line.front(), 0, 1};
    }
    void choose_again() { phase = Phase::CHOOSE, tries = 0, wait = 0, passed.clear(); }
    void done() {
        phase = Phase::OUT;
        if (std::exchange(marking, false))
            host.mark(job_marks ? &job_at : nullptr, job_marks ? job_name.c_str() : "");
    }

    // The locomotive that the player has: the one they drive, with cars or not, or one of theirs that waits beside them.
    Id own(const View &v, Id driven) const {
        for (const Chain &t : v.trains) {
            const Car *e = engine_of(t);
            if (e && driven && std::any_of(t.begin(), t.end(), [&](const Car &c) { return c.id == driven; }))
                return driven;
            if (e && t.size() == 1 && still(t) && apart(e->at, v.player) < 60 && host.exists(e->id) && (has(e->id) || more.mine(e->id)))
                return e->id;
        }
        return {};
    }

    static bool taken(const Spot &s, const View &v) {
        return std::any_of(v.trains.begin(), v.trains.end(), [&](const Chain &t) {
            return std::any_of(t.begin(), t.end(), [&](const Car &c) { return on_line(c.at, s.line) || apart(c.at, s.place.at) < (s.line.empty() ? 30 : 5); });
        });
    }
    void choose(const View &v, const Tracks &tracks) {
        // Deep in each siding, so that cars have room at the mouth of the other. On the dock, beside the place for the cars and
        // short of the road.
        static const Spot fixed[] = {
            {"Balsero Railyard", {{-2158.9f, 531.7f, 3.2f}, -.416f, -.909f}, {}, &sidings[0]},
            {"Balsero Railyard", {{-2180.5f, 535.3f, 3.2f}, -.156f, -.988f}, {}, &sidings[1]},
            {"the cargo dock", {{-818.1f, 7030.f, 5.f}, 0, -1}, {}, nullptr},
        };
        std::vector<Spot> all;
        for (const Section &s : tracks.stands)
            if (length(s.line) >= room) {
                const Place p = middle_of(s.line);
                all.push_back({"the locomotive track near " + more.near(p.at), p, s.line, nullptr});
            }
        all.insert(all.end(), std::begin(fixed), std::end(fixed));
        const Spot *best = nullptr;
        float least = 1e9f;
        for (const Spot &s : all) {
            if (taken(s, v) || std::any_of(passed.begin(), passed.end(), [&](P p) { return apart(p, s.place.at) < 1; }))
                continue;
            // The least way for the player, with the locomotive's own counting more: it is slower than a car.
            float far = apart(v.player, s.place.at) + 2 * apart(s.place.at, origin.place.at);
            if (s.line.empty())
                far += 1e5f;  // only if no marked track will do
            // Only if nothing else will: it would stand where cars come.
            if (on_line(s.place.at, origin.line) || (s.siding && apart(origin.place.at, s.siding->place.at) < 5) ||
                std::any_of(tracks.cars.begin(), tracks.cars.end(), [&](const Section &c) { return on_line(s.place.at, c.line); }))
                far += 1e6f;
            if (far < least)
                least = far, best = &s;
        }
        if (!best) {
            host.log("job locomotive: no place is left for one");
            host.say("There is no room for a locomotive anywhere. Bring one yourself");
            return done();
        }
        spot = *best, tries = 0, phase = Phase::COME;
        show();
        char line[96];
        snprintf(line, sizeof line, "job locomotive: to come at %.0f %.0f", double(spot.place.at.x), double(spot.place.at.y));
        host.log(line);
        host.say("Your locomotive waits at " + spot.name + ", " + more.far(apart(v.player, spot.place.at)) + " from you");
    }
    void show() {
        marking = true;
        host.mark(&spot.place.at, "Your locomotive");
    }
    void pass_over(const View &v, const Tracks &tracks) {
        passed.push_back(spot.place.at);
        choose(v, tracks);
    }
    void come(const View &v, const Tracks &tracks) {
        if (apart(v.player, spot.place.at) > Bringer::within)
            return;
        // The marked track may be short of a road, or across one. Those are known only from close by.
        if (host.roads && !spot.line.empty()) {
            const std::vector<P> roads = host.roads(spot.line);
            if (std::any_of(roads.begin(), roads.end(), [&](P r) { return apart(r, spot.place.at) < 27; })) {
                const std::vector<std::vector<P>> pieces = between_roads(spot.line, roads);
                const auto best = std::max_element(pieces.begin(), pieces.end(), [](const auto &a, const auto &b) { return length(a) < length(b); });
                if (best == pieces.end() || length(*best) < room)
                    return pass_over(v, tracks);
                spot.line = *best, spot.place = middle_of(spot.line);
                return show();  // that may be further away
            }
        }
        for (const Chain &t : v.trains)
            if (!still(t) && std::any_of(t.begin(), t.end(), [&](const Car &c) { return apart(c.at, spot.place.at) < 150; }))
                return;
        if (taken(spot, v))
            return pass_over(v, tracks);
        if (wait > 0)
            return;
        const std::vector<Id> made = more.make(spot.place);
        wait = 5;
        host.log(made.empty() ? "job locomotive: none came" : "job locomotive: it is there");
        if (!made.empty()) {
            engine = made[0], phase = Phase::BOARD;
            given.push_back({engine, spot.place.at});
        } else if (++tries >= most_tries) {
            pass_over(v, tracks);
        }
    }

    void take_away(size_t i) {
        const Id id = given[i].id;
        given.erase(given.begin() + long(i));
        if (host.exists(id))
            more.scrap({id});
    }
    void clear_given(const View &v) {
        for (size_t i = given.size(); i-- > 0;) {
            for (const Chain &t : v.trains)
                for (const Car &c : t)
                    if (c.id == given[i].id)
                        given[i].at = c.at;
            if (!(on() && given[i].id == engine) && apart(given[i].at, v.player) > gone)
                take_away(i);
        }
    }
};

}  // namespace freight
