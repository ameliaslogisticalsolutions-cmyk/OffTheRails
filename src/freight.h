// The freight job of Leonida: Off The Rails: a run from the big yard to the cargo dock and back.
//
// 1. A cut of cars waits in the yard, on a track that was marked for cars, or on one of two sidings if none is. Couple the
//    locomotive to it.
// 2. Bring it to the passing loop before the dock and stop there.
// 3. Run the locomotive around the cars. The dock tracks end at a buffer stop and have no way around at the far end, so a
//    locomotive that pulled its cars in would be shut in behind them.
// 4. Push the cars onto the west dock track and uncouple.
// 5. Couple up to the cars that wait on the east dock track.
// 6. Take them to the receiving track in the yard and uncouple.
//
// The game makes no train where one is moving or stands too close, so cars are asked for once the player's locomotive stands
// still, and the player is told to stop short of the place.
//
// Nothing in here calls the game. The mod shows the job what is around (View), and does what the job asks for (Host).
// All of it runs on the script fiber; Host::spawn and Host::remove may wait there.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace freight {

struct P {
    float x = 0, y = 0, z = 0;
};
inline float apart(P a, P b) { return std::hypot(a.x - b.x, a.y - b.y); }

struct Id {  // the game's handle of a car
    uint64_t a = 0, b = 0;
    explicit operator bool() const { return a || b; }
    bool operator==(const Id &o) const { return a == o.a && b == o.b; }
};
struct Car {
    Id id;
    bool engine = false;
    P at;
    float speed = 0;
};
using Chain = std::vector<Car>;  // one train, in the order of its cars

struct View {
    double dt = 0;
    P player;
    std::vector<Chain> trains;  // those close enough to be listed
};

// Where a train is to be made: its locomotive at this point, facing that way, and its cars behind it.
struct Place {
    P at;
    float way_x, way_y;
};
struct Cut {
    std::string where;
    Place place;
    uint32_t kinds[3];  // hashes of the game's kinds of train, which all start with one freight locomotive
    int count;
    std::vector<P> line;  // the marked track, if it is one
};
// A stretch of track that was marked as a place for cars: points along it at the height of the rails, in order.
struct Section {
    int number;
    std::vector<P> line;
};

struct Host {
    // Makes a train of that kind, takes its locomotive away, and gives the cars that are left standing there. Empty if any
    // of that did not work; whatever was made is gone again then.
    std::function<std::vector<Id>(const Place &, uint32_t kind)> spawn;
    std::function<void(const std::vector<Id> &)> remove;
    std::function<bool(Id)> exists;
    std::function<void(int64_t)> earn;                // dollars, onto the shift
    std::function<double()> raise;                    // what pay is multiplied with, by rank; none is 1
    std::function<void(const std::string &)> say;     // a message
    std::function<void(const P *, const char *)> mark;  // one place on the map; nullptr takes it off
    std::function<void(const char *)> log;
    std::function<int(int)> pick;                     // a number from 0 up to but not including this one
    std::function<std::vector<P>(const std::vector<P> &)> roads;  // where a road crosses this track; may be empty
    std::function<bool()> hold;                       // no cars yet: the player has no locomotive. May be empty
};

// Where the end of the train that comes first is to stop. From `at` the track goes on towards the train that way, and the
// place is `ahead` metres along it.
struct StopAt {
    P at;
    float way_x, way_y, ahead;
    bool couple;  // the end of cars to couple to
    bool rear = false;  // the marker is where the end that comes last is then, for a train that is pushed
};

struct Pay {
    int car = 150;         // for each car delivered
    int gentle = 50;       // for each coupling after a slow approach
    int on_time = 400;     // for the whole run
    double minutes = 40;   // from the first coupling
};

// ---- places, on the lines that come with the mod: my-track-4 (yard), 47 and 54 (loop), 49 to 53 (dock).

constexpr uint32_t boxcars_3 = 0xAB23B52D, boxcars_3_tank = 0xE9D84536, tanks_2 = 0xC10CDB63;
// The track between these two (piece 5) is too short for a cut that stands clear of its switch.
inline const std::vector<Cut> sidings{
    {"the first siding", {{-2186.4f, 504.3f, 3.2f}, -.926f, -.377f}, {boxcars_3_tank, boxcars_3, tanks_2}, 3, {}},   // piece 4
    {"the second siding", {{-2212.9f, 506.1f, 3.2f}, -.985f, -.171f}, {boxcars_3, tanks_2, 0}, 2, {}},                // piece 6
};
// A road crosses both dock tracks. The game's own cars stood on them up to y 7041 and 7052, and none on the road beyond. All cars
// of the job stay south of that, beside the shelter: with four they end at about 7051 here.
inline const Cut dock_east{"the east dock track", {{-812.5f, 6976.f, 4.8f}, -.005f, -1.f}, {boxcars_3_tank, boxcars_3, tanks_2}, 3, {}};

constexpr P west_track[] = {{-818.1f, 7134.2f}, {-818.1f, 7019.7f}, {-818.1f, 6971.7f}, {-818.1f, 6922.5f}};
constexpr P loop_west[] = {
    {-916.7f, 6724.3f}, {-930.7f, 6691.3f}, {-936.0f, 6655.7f}, {-933.7f, 6619.8f}, {-922.2f, 6585.8f},
    {-905.8f, 6553.7f}, {-888.5f, 6522.2f}, {-871.2f, 6490.6f}, {-853.8f, 6459.0f}, {-836.5f, 6427.5f}, {-819.2f, 6395.9f},
    {-801.8f, 6364.4f}, {-784.0f, 6333.1f}, {-764.6f, 6302.8f}, {-741.8f, 6274.9f}, {-716.9f, 6248.9f}, {-691.1f, 6223.9f},
    {-664.9f, 6199.2f}, {-638.6f, 6174.6f}, {-612.4f, 6149.9f}, {-586.3f, 6125.1f}, {-561.0f, 6099.5f}, {-538.0f, 6071.8f},
    {-518.8f, 6041.4f}, {-504.3f, 6008.5f}};
constexpr P loop_east[] = {
    {-505.3f, 6025.1f}, {-521.2f, 6057.4f}, {-542.2f, 6086.6f}, {-566.5f, 6113.2f}, {-592.2f, 6138.4f}, {-618.3f, 6163.1f},
    {-644.6f, 6187.7f}, {-670.8f, 6212.4f}, {-697.0f, 6237.1f}, {-722.5f, 6262.5f}, {-746.8f, 6289.0f}, {-768.3f, 6317.9f},
    {-786.7f, 6348.9f}, {-804.3f, 6380.3f}, {-821.6f, 6411.8f}, {-838.9f, 6443.4f}, {-856.3f, 6474.9f}, {-873.6f, 6506.5f},
    {-890.9f, 6538.1f}, {-908.1f, 6569.7f}, {-923.0f, 6602.4f}, {-930.4f, 6637.6f}, {-928.7f, 6673.5f}, {-918.9f, 6708.0f}};
constexpr P receiving[] = {  // piece 21 of the yard, between its switches
    {-2120.0f, 991.3f}, {-2129.0f, 978.9f}, {-2136.8f, 965.4f}, {-2142.7f, 950.7f}, {-2147.4f, 935.9f}, {-2151.5f, 920.9f},
    {-2155.0f, 905.9f}, {-2158.6f, 889.5f}, {-2161.2f, 872.8f}, {-2162.4f, 856.1f}, {-2161.7f, 839.4f}, {-2160.8f, 829.2f}, {-2158.2f, 813.8f}, {-2155.6f, 798.4f}};
constexpr P loop_middle{-836.5f, 6427.5f, 6}, west_middle{-818.1f, 7000.f, 5}, receiving_middle{-2161.4f, 870.f, 3};

template <class Line> float beside(P p, const Line &line) {
    float least = 1e9f;
    for (size_t i = 1; i < std::size(line); ++i) {
        const P a = line[i - 1], d{line[i].x - a.x, line[i].y - a.y, 0};
        const float t = std::clamp(((p.x - a.x) * d.x + (p.y - a.y) * d.y) / (d.x * d.x + d.y * d.y), 0.f, 1.f);
        least = std::min(least, apart(p, {a.x + d.x * t, a.y + d.y * t, 0}));
    }
    return least;
}

// The sections for cars in marked-tracks.csv, which Depot Test's button writes: section,mode,x,y,z for each point.
inline std::vector<Section> read_sections(const std::string &text) {
    std::vector<Section> found;
    for (size_t from = 0; from < text.size();) {
        const size_t to = std::min(text.find('\n', from), text.size());
        int number;
        char mode[8];
        P p;
        if (sscanf(text.substr(from, to - from).c_str(), " %d , %7[a-z] , %f , %f , %f", &number, mode, &p.x, &p.y, &p.z) == 5 &&
            std::string(mode) == "cars" && std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z)) {
            if (found.empty() || found.back().number != number)
                found.push_back({number, {}});
            found.back().line.push_back(p);
        }
        from = to + 1;
    }
    return found;
}

// Puts the place at the last point of the marked track, facing out of it.
inline void face_end(Cut &c) {
    P before = c.line.front();  // the last point that is not right at the end
    for (P p : c.line)
        if (apart(p, c.line.back()) > 2)
            before = p;
    c.place.at = c.line.back();
    const float d = std::max(apart(before, c.place.at), .01f);
    c.place.way_x = (c.place.at.x - before.x) / d, c.place.way_y = (c.place.at.y - before.y) / d;
}

// What fits on a section. The locomotive that comes with the cars needs room too, until it is taken away.
inline Cut cut_on(const Section &s) {
    Cut c{"marked track " + std::to_string(s.number), {{}, 0, 0}, {}, 0, s.line};
    float metres = 0;
    for (size_t i = 1; i < s.line.size(); ++i)
        metres += apart(s.line[i], s.line[i - 1]);
    for (const auto &[kind, cars] : {std::pair{boxcars_3_tank, 4}, {boxcars_3, 3}, {tanks_2, 2}})
        if (s.line.size() > 1 && metres >= 21.f * float(cars + 1) + 5)
            c.kinds[c.count++] = kind;
    if (c.count)
        face_end(c);
    return c;
}

// The marked tracks in the yard that are long enough, as places for a cut.
inline std::vector<Cut> cuts_on(const std::vector<Section> &sections) {
    std::vector<Cut> cuts;
    for (const Section &s : sections) {
        const auto in_yard = [](P p) { return p.x > -2320 && p.x < -1840 && p.y > 390 && p.y < 1030; };
        const auto brought_back = [](P p) { return beside(p, receiving) < 3; };  // that track has to stay free
        if (s.line.size() < 2 || !std::all_of(s.line.begin(), s.line.end(), in_yard) || std::any_of(s.line.begin(), s.line.end(), brought_back))
            continue;
        if (Cut c = cut_on(s); c.count)
            cuts.push_back(std::move(c));
    }
    return cuts;
}

// ---- the job

inline const Car *engine_of(const Chain &t) {
    for (const Car &c : t)
        if (c.engine)
            return &c;
    return nullptr;
}
inline bool still(const Chain &t) {
    return std::all_of(t.begin(), t.end(), [](const Car &c) { return std::fabs(c.speed) < .3f; });
}

// Makes cars appear at a place that the player comes to with a locomotive, for any job.
class Bringer {
public:
    static constexpr float within = 55;  // how close the player has to be before cars are asked for; the game lists vehicles within some 60 m
    explicit Bringer(const Host &h) : host(&h) {}

    void reset() { tries = 0, wait = 0, crowded = false; }
    void next_place() { tries = 0, crowded = false; }
    void pass(double dt) { wait -= dt; }
    bool spent() const { return tries >= most_tries; }

    // How to get cars to appear: close to the place, but not too close.
    std::string way_to(P here, const Cut &c, const char *rest) const {
        const float far = apart(here, c.place.at);
        const std::string now_at = ": " + std::to_string(int(far + .5f)) + " m now";
        if (crowded)
            return on_place ? "Take your locomotive off the track at " + c.where + ". The cars need that room"
                            : "Move your locomotive about 40 m away from " + c.where + now_at;
        return far < 200 ? "Stop about 40 m before " + c.where + now_at : "Go to " + c.where + rest;
    }
    // Asks for a cut of cars once the player is close and no train moves there, a few times if need be. True once they stand there.
    template <class Make> bool bring(const View &v, const Cut &c, std::vector<Id> &cut, Make make) {
        if (spent() || wait > 0 || apart(v.player, c.place.at) > within || (host->hold && host->hold()))
            return false;
        for (const Chain &t : v.trains)
            if (engine_of(t) && !still(t) && std::any_of(t.begin(), t.end(), [&](const Car &k) { return apart(k.at, c.place.at) < 150; }))
                return false;
        const Car *loco = lone(v);
        if (crowded && loco && apart(loco->at, stood) < 15)
            return false;
        crowded = false;
        cut = make();
        wait = 5;
        if (cut.empty() && loco) {
            const float far = apart(loco->at, c.place.at);
            on_place = (loco->at.x - c.place.at.x) * c.place.way_x + (loco->at.y - c.place.at.y) * c.place.way_y < 0;
            if (far < (on_place ? clear_behind : clear_ahead)) {
                crowded = true, stood = loco->at;
                host->log("freight: no cars, and the locomotive stands close by. Waiting for it to move");
                host->say(on_place ? "There is no room for the cars. Take your locomotive off the track at " + c.where
                                  : "There is no room for the cars. Move your locomotive about 40 m away from " + c.where);
                return false;
            }
        }
        ++tries;
        char line[96];
        snprintf(line, sizeof line, "freight: try %d on %s, %zu cars", tries, c.where.c_str(), cut.size());
        host->log(line);
        return !cut.empty();
    }

private:
    static constexpr float clear_ahead = 35;   // from the place to a locomotive in front of it; the mod wants 30
    static constexpr float clear_behind = 120;  // the cars stand there
    static constexpr int most_tries = 4;
    const Host *host;  // of the job this belongs to
    int tries = 0;
    double wait = 0;
    bool crowded = false;   // refused, with the locomotive so close that it may be the reason
    bool on_place = false;  // it stands on the side where the cars go
    P stood;                // where it stood then

    // The locomotive without cars that is closest to the player.
    static const Car *lone(const View &v) {
        const Car *found = nullptr;
        for (const Chain &t : v.trains)
            if (t.size() == 1 && t[0].engine && (!found || apart(t[0].at, v.player) < apart(found->at, v.player)))
                found = &t[0];
        return found;
    }
};

enum class Step { OFF, COLLECT, HAUL, AROUND, PUSH, FETCH, RETURN };

class Job {
public:
    explicit Job(Host h, Pay p = {}) : host(std::move(h)), pay(p) {}
    Job(const Job &) = delete;  // bringer knows where its host is

    Step step() const { return now; }
    bool on() const { return now != Step::OFF; }
    const Cut &origin() const { return yard[siding]; }  // the first cars to collect
    // Whether this car is one of the job's, also after it was delivered.
    bool has(Id id) const {
        return holds(out, id) || holds(back, id) || std::any_of(left.begin(), left.end(), [&](const Left &l) { return holds(l.cars, id); });
    }
    double minutes_left() const { return pay.minutes - clock / 60; }

    // With the tracks marked for cars, if there are any.
    void start(const std::vector<Section> &marked = {}) {
        if (on())
            return;
        clock = 0, fastest = 0, earned = 0;
        bringer.reset();
        timing = false, no_return = false, closing = false;
        out.clear(), back.clear();
        yard = cuts_on(marked);
        if (yard.empty())
            yard = sidings;
        siding = size_t(host.pick(int(yard.size()))), tried = 1;
        go(Step::COLLECT);
        host.say("Freight run: cars for the cargo dock wait on " + yard[siding].where + " of Balsero Railyard. Bring a locomotive without cars, and stop at the arch over the track, about 40 m before them");
    }

    // Ends it early. What was earned so far stays earned.
    void stop(const char *why) {
        if (!on())
            return;
        host.say(std::string("The freight run is over: ") + why);
        end();
    }

    std::string late() const {
        return !timing ? "" : minutes_left() > 0 ? std::to_string(int(std::ceil(minutes_left()))) + " min left" : "late";
    }
    // What to do now, in one line.
    std::string goal() const {
        switch (now) {
        case Step::OFF: return "";
        case Step::COLLECT: return out.empty() ? bringer.way_to(here, yard[siding], " at Balsero Railyard") : "Couple to the " + cars(out) + " on " + yard[siding].where;
        case Step::HAUL: return "Take the cars to the loop before the dock and stop";
        case Step::AROUND: return "Uncouple, run around the cars and couple at the south end";
        case Step::PUSH: return "Push the cars onto the west dock track and uncouple";
        case Step::FETCH: return back.empty() ? bringer.way_to(here, dock_east, " for the cars to take back") : "Couple to the " + cars(back) + " on the east dock track";
        case Step::RETURN: return "Take the cars to the receiving track at Balsero Railyard and uncouple";
        }
        return "";
    }

    // Where to go now, and what to call it. More than one place if any of them will do, none if it is right here.
    std::string heading(std::vector<P> &places) const {
        places.clear();
        switch (now) {
        case Step::OFF: return "";
        case Step::COLLECT: places = {yard[siding].place.at}; return "Cars at Balsero Railyard";
        case Step::HAUL: places = {loop_middle, {-821.6f, 6411.8f, 6}}; return "Loop before the dock";
        case Step::AROUND: return "South end of the cars";
        case Step::PUSH: places = {west_middle}; return "West dock track";
        case Step::FETCH: places = {dock_east.place.at}; return "East dock track";
        case Step::RETURN: places = {receiving_middle}; return "Receiving track";
        }
        return "";
    }

    // Where to stop now. False while there is no such place, or it is not known yet which one it is.
    bool stop_at(const View &v, StopAt &s) const {
        const auto short_of = [&](const Cut &c) {
            s = {c.place.at, c.place.way_x, c.place.way_y, stop_short, false};
            return true;
        };
        const auto nearest = [&](P p) { return -apart(p, v.player); };
        switch (now) {
        case Step::OFF: return false;
        case Step::COLLECT: return out.empty() ? short_of(yard[siding]) : end_of(v, out, nearest, s);
        case Step::FETCH: return back.empty() ? short_of(dock_east) : end_of(v, back, nearest, s);
        case Step::AROUND: return end_of(v, out, [](P p) { return -p.y; }, s);
        case Step::HAUL: {
            const float west = beside(v.player, loop_west), east = beside(v.player, loop_east);
            if (std::min(west, east) > 3)
                return false;
            s = {west < east ? P{-936.0f, 6655.7f, 6} : P{-930.4f, 6637.6f, 6}, 0, -1, 0, false};
            return true;
        }
        // Before the road, see dock_east. Four cars and the locomotive reach back to y 6951, and the switch is at 6870.
        case Step::PUSH: s = {{-818.1f, 7040.f, 5}, 0, -1, 0, false, true}; return true;
        case Step::RETURN: {
            const P far = to_north ? receiving[0] : receiving[std::size(receiving) - 1], in = to_north ? receiving[2] : receiving[std::size(receiving) - 3];
            const float d = apart(far, in);
            s = {{far.x, far.y, 3}, (in.x - far.x) / d, (in.y - far.y) / d, 15, false};
            return true;
        }
        }
        return false;
    }

    void tick(const View &v) {
        here = v.player;
        if (apart(here, receiving_middle) > 150)  // the far end of the receiving track, from where the player comes
            to_north = here.y < receiving_middle.y;
        clear_left(v);
        if (!on())
            return;
        if (timing)
            clock += v.dt;
        bringer.pass(v.dt);
        // Cars that are gone for good, such as after a derailment. The game also drops what is far away from the player, so
        // a cut is only missed while the player should see it.
        std::vector<Id> &cut = now == Step::FETCH || now == Step::RETURN ? back : out;
        if (!cut.empty() && std::none_of(cut.begin(), cut.end(), host.exists))
            return stop("its cars are gone");

        switch (now) {
        case Step::COLLECT: {
            Cut &c = yard[siding];
            if (out.empty()) {
                // A marked track can be listed from either end. The one the player comes to is where the cars have to be met.
                if (c.line.size() > 1 && apart(v.player, c.line.front()) + 10 < apart(v.player, c.line.back())) {
                    std::reverse(c.line.begin(), c.line.end());
                    face_end(c);
                    mark();
                }
                const int stands = standing(v, c);
                if (stands == 1)
                    return host.say("The " + cars(out) + " on " + c.where + " are yours to take");
                if (stands == 2 || (!bring(v, c, out) && bringer.spent())) {
                    if (tried++ >= yard.size())
                        return stop("the game would not bring any cars. The log says more");
                    siding = (siding + 1) % yard.size(), bringer.next_place();
                    mark();
                    host.say("The cars are on " + yard[siding].where + " instead");
                }
                return;
            }
            if (coupled(v, out)) {
                timing = true;
                go(Step::HAUL);
                host.say("Take the cars to the loop before the dock. Keep right where the track splits after Balsero Railyard: the left one crosses the broken bridge");
            }
            return;
        }
        case Step::HAUL:
            if (const Chain *t = coupled(v, out); t && still(*t) && in_loop(*t)) {
                // Someone who pushed them all the way has nothing to run around.
                const bool ready = behind(*t);
                go(ready ? Step::PUSH : Step::AROUND);
                host.say(ready ? "The locomotive is at the right end. Push the cars onto the west dock track, the left one, and uncouple"
                               : "Uncouple here, take the locomotive around on the other track, and couple at the south end");
            }
            return;
        case Step::AROUND:
            if (const Chain *t = coupled(v, out); t && behind(*t)) {
                go(Step::PUSH);
                host.say("Now push the cars onto the west dock track, the left one. Stop with the rear of the locomotive at the arch, before the road, and uncouple");
            }
            return;
        case Step::PUSH: {
            // The cars to take back come while the player is busy on the track beside them.
            if (back.empty() && !no_return && !bring(v, dock_east, back) && bringer.spent())
                no_return = true;
            if (!alone(v, out, [](P p) { return beside(p, west_track) < 2.5f; }))
                return;
            delivered(out);
            leave(out);
            if (no_return)
                return finish("There are no cars to take back today");
            go(Step::FETCH, false);
            host.say("Delivered. Now fetch the cars on the east dock track and take them back to Balsero Railyard");
            return;
        }
        case Step::FETCH:
            if (back.empty()) {
                if (!bring(v, dock_east, back) && bringer.spent())
                    finish("The game would not bring cars to take back");
                return;
            }
            if (coupled(v, back)) {
                go(Step::RETURN);
                host.say("Take the cars to the receiving track at Balsero Railyard, and uncouple there. Before the yard, stay on the main line over the river: the track to the right crosses the broken bridge");
            }
            return;
        case Step::RETURN:
            if (alone(v, back, [](P p) { return beside(p, receiving) < (p.y > 822 ? 6 : 3); })) {
                delivered(back);
                leave(back);
                finish("The run is complete");
            }
            return;
        case Step::OFF: return;
        }
    }

    static constexpr float bring_within = Bringer::within;
    static constexpr float stop_short = 36;    // the marker for the locomotive's front: close enough to bring cars, and clear of them

private:
    static constexpr size_t most_cars = 8;  // what the dock track has room for, with some to spare
    static constexpr float gentle_speed = 1.6f;  // m/s, some 6 km/h or 4 mph
    static constexpr float car_length = 20;      // about, between the middles of two coupled cars

    Host host;
    Pay pay;
    Step now = Step::OFF;
    double clock = 0;
    bool timing = false, no_return = false, closing = false, praised = false;  // praised: one gentle coupling is paid a step
    std::vector<Cut> yard = sidings;
    size_t siding = 0, tried = 0;
    Bringer bringer{host};
    float fastest = 0;  // while closing in on the cut
    int64_t earned = 0;
    std::vector<Id> out, back;
    struct Left {
        std::vector<Id> cars;
        P at;  // where they were last seen
    };
    std::vector<Left> left;  // delivered or given up, taken away once the player is gone
    P here;                  // the player
    bool to_north = false;   // the far end of the receiving track is its north end

    // The outer end of waiting cars of the cut: the one that `rank` puts highest. Not of cars that have a locomotive.
    template <class Rank> static bool end_of(const View &v, const std::vector<Id> &cut, Rank rank, StopAt &s) {
        float best = -1e9f;
        for (const Chain &t : v.trains) {
            if (engine_of(t) || std::none_of(t.begin(), t.end(), [&](const Car &c) { return holds(cut, c.id); }))
                continue;
            for (const bool first : {true, false}) {
                const P end = first ? t.front().at : t.back().at;
                P d{0, -1, 0};
                if (t.size() > 1) {
                    const P in = first ? t[1].at : t[t.size() - 2].at;
                    const float far = std::max(apart(end, in), .01f);
                    d = {(end.x - in.x) / far, (end.y - in.y) / far, 0};
                }
                const P at{end.x + d.x * car_length / 2, end.y + d.y * car_length / 2, end.z};
                if (rank(at) > best)
                    best = rank(at), s = {at, d.x, d.y, 0, true};
            }
        }
        return best > -1e9f;
    }

    static std::string cars(const std::vector<Id> &cut) { return std::to_string(cut.size()) + (cut.size() == 1 ? " car" : " cars"); }
    static bool holds(const std::vector<Id> &cut, Id id) { return std::find(cut.begin(), cut.end(), id) != cut.end(); }
    static bool has(const Chain &t, Id id) {
        return std::any_of(t.begin(), t.end(), [&](const Car &c) { return c.id == id; });
    }
    // The loop runs north to the dock, so the locomotive has to be the southernmost.
    static bool behind(const Chain &t) {
        const Car *e = engine_of(t);
        return e && std::all_of(t.begin(), t.end(), [&](const Car &c) { return c.engine || c.at.y > e->at.y; });
    }
    static bool in_loop(const Chain &t) {
        const auto all = [&](const auto &line) {
            return std::all_of(t.begin(), t.end(), [&](const Car &c) { return beside(c.at, line) < 2.5f; });
        };
        return all(loop_west) || all(loop_east);
    }
    // A train with a locomotive and every car of the cut that still exists. Watches how fast the locomotive came up to it.
    const Chain *coupled(const View &v, const std::vector<Id> &cut) {
        const Chain *found = nullptr;
        float gap = 1e9f, speed = 0;
        for (const Chain &t : v.trains) {
            const Car *e = engine_of(t);
            if (e && std::all_of(cut.begin(), cut.end(), [&](Id id) { return !host.exists(id) || has(t, id); }))
                found = &t;
            else if (e && t.size() == 1)
                for (const Chain &other : v.trains)
                    for (const Car &c : other)
                        if (holds(cut, c.id) && apart(c.at, e->at) < gap)
                            gap = apart(c.at, e->at), speed = std::fabs(e->speed);
        }
        if (!found) {
            if (gap < car_length + 5)
                fastest = closing ? std::max(fastest, speed) : speed, closing = true;
            else
                closing = false;
        } else if (closing) {
            closing = false;
            if (!praised && now != Step::HAUL && fastest <= gentle_speed) {
                praised = true;
                const int64_t gentle = worth(pay.gentle);  // before it is earned: that can bring a higher rank
                earn(gentle);
                host.say("Gently coupled: $" + std::to_string(gentle));
            }
        }
        return found;
    }
    // The cut stands there without a locomotive, all of it that still exists.
    template <class Where> bool alone(const View &v, const std::vector<Id> &cut, Where where) {
        size_t seen = 0;
        for (const Chain &t : v.trains) {
            if (std::none_of(t.begin(), t.end(), [&](const Car &c) { return holds(cut, c.id); }))
                continue;
            if (engine_of(t) || !still(t))
                return false;
            for (const Car &c : t) {
                if (!where(c.at))
                    return false;
                seen += holds(cut, c.id);
            }
        }
        return seen && seen == size_t(std::count_if(cut.begin(), cut.end(), host.exists));
    }

    // Whether a marked track has cars on it already: 0 no, 1 yes, and the job takes them, 2 something it cannot use.
    int standing(const View &v, const Cut &c) {
        if (c.line.empty() || apart(v.player, c.place.at) > bring_within)
            return 0;
        int found = 0;
        for (const Chain &t : v.trains) {
            const size_t on = size_t(std::count_if(t.begin(), t.end(), [&](const Car &k) { return beside(k.at, c.line) < 2.5f; }));
            if (!on || (t.size() == 1 && t[0].engine))  // the player's own locomotive
                continue;
            if (found || on != t.size() || engine_of(t) || !still(t) || t.size() > most_cars) {
                out.clear();
                return 2;
            }
            for (const Car &k : t)
                out.push_back(k.id);
            found = 1;
        }
        return found;
    }

    bool bring(const View &v, const Cut &c, std::vector<Id> &cut) {
        return bringer.bring(v, c, cut, [&] { return host.spawn(c.place, c.kinds[host.pick(c.count)]); });
    }
    void delivered(const std::vector<Id> &cut) {
        const int64_t whole = std::count_if(cut.begin(), cut.end(), host.exists), sum = whole * worth(pay.car);
        earn(sum);
        host.say(std::to_string(whole) + (whole == 1 ? " car" : " cars") + " delivered: $" + std::to_string(sum));
    }
    // An amount from Pay, as the driver gets it.
    int64_t worth(int dollars) const { return int64_t(std::floor(dollars * (host.raise ? host.raise() : 1) + .5)); }
    void earn(int64_t sum) {
        earned += sum;
        host.earn(sum);
    }
    void leave(std::vector<Id> &cut) {
        left.push_back({std::move(cut), here});
        cut.clear();
    }
    // Delivered cars stay until nobody is there to see them go.
    void clear_left(const View &v) {
        for (size_t i = 0; i < left.size();) {
            // The game lists only what is close by, so the place is remembered. Cars may also be hauled on after the run.
            for (const Chain &t : v.trains)
                for (const Car &c : t)
                    if (holds(left[i].cars, c.id))
                        left[i].at = c.at;
            if (apart(left[i].at, v.player) < 400) {
                ++i;
                continue;
            }
            host.remove(left[i].cars);
            left.erase(left.begin() + long(i));
        }
    }
    void finish(const char *how) {
        const bool in_time = timing && minutes_left() > 0;
        const int64_t extra = worth(pay.on_time);
        if (in_time)
            earn(extra);
        host.say(std::string(how) + (in_time ? ". On time: $" + std::to_string(extra) : "") + ". Freight pay: $" + std::to_string(earned) +
                 ", in your wallet when your shift ends");
        end();
    }
    void end() {
        for (std::vector<Id> *cut : {&out, &back})
            if (!cut->empty())
                leave(*cut);
        now = Step::OFF;
        host.mark(nullptr, "");
    }
    void go(Step next, bool fresh = true) {
        now = next;
        if (fresh)
            bringer.reset();
        fastest = 0, closing = praised = false;
        mark();
        char line[64];
        snprintf(line, sizeof line, "freight: step %d after %.1f min", int(next), clock / 60);
        host.log(line);
    }
    void mark() {
        switch (now) {
        case Step::COLLECT: return host.mark(&yard[siding].place.at, "Cars to collect");
        case Step::HAUL: case Step::AROUND: return host.mark(&loop_middle, "Passing loop");
        case Step::PUSH: return host.mark(&west_middle, "West dock track");
        case Step::FETCH: return host.mark(&dock_east.place.at, "Cars to take back");
        case Step::RETURN: return host.mark(&receiving_middle, "Receiving track");
        case Step::OFF: return host.mark(nullptr, "");
        }
    }
};

}  // namespace freight
