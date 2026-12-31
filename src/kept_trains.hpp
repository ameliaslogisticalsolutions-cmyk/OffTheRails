// The trains and cars the player left somewhere: they stay there, for as long as Own track is used, and can be saved.
//
// The game drops what is far away, and cars far away cost it something, so a train the player leaves is taken away once they
// are gone and only its place is kept. When they come back, it is made again. The game only makes the trains on its own list,
// each a locomotive with certain cars, so any other row is put together the way the player would do it: from the last cars
// on, a helper brings a few cars, they are coupled to those that stand there, and the helper goes away.
//
// Nothing in here calls the game. The mod shows what is around and does what is asked for (Host). It all runs on one fiber,
// where the calls that change something may wait.
#pragma once

#include "freight.h"
#include "train_state.hpp"

#include <map>
#include <set>

namespace keep {

using freight::apart;
using freight::Id;
using freight::P;
using freight::View;
using train_state::CarOf;
using train_state::State;

struct Seen {  // a car that is there
    uint64_t model = 0;
    P at;
    float way_x = 0, way_y = 1;  // where its front points
    float speed = 0;
    bool engine = false;
};
struct Kind {  // a train the game can make
    uint32_t name = 0;
    std::vector<uint64_t> cars;
};
struct Spot {  // on the track, and a way along it
    P at;
    float way_x = 0, way_y = 1;
};

struct Host {
    // A whole train of that kind with its first car there, `length` metres from there to its rear end. Standing. Empty if it
    // did not work; nothing is left of it then. Cars may stand right behind it.
    std::function<std::vector<Id>(uint32_t kind, const Spot &, float length)> make;
    std::function<bool(Id)> split;                         // uncouples behind this car
    std::function<bool(Id last, Id first)> join;           // couples the car behind the last one of a train
    std::function<bool(const std::vector<Id> &)> remove;   // also engines. Never with the player in them: false then
    std::function<bool(Id)> exists;
    std::function<Seen(Id)> car;
    std::function<std::vector<Id>(Id)> chain;              // every car of its train, in order
    std::function<bool(Id)> ours;                          // the player spawned it, drives it, or uncoupled it
    std::function<bool(Id)> taken;                         // it belongs to a freight run, a timetable, or waits to be found
    std::function<bool(Id)> deleted;                       // the player deleted it
    std::function<void(const std::vector<Id> &, bool led)> settle;  // they are to stand still from now on
    std::function<bool(Spot &, float ahead)> along;        // false if there is no track. Stops at its end
    std::function<bool(P)> on_track;                       // on track that is there now
    std::function<float(uint64_t model)> length;           // of a car, in metres
    std::function<void(const std::string &)> say, log;
};

inline P place(const CarOf &c) { return {c.x, c.y, c.z}; }
inline std::string cars_text(size_t n) { return std::to_string(n) + (n == 1 ? " car" : " cars"); }

// ---- how to put a row of cars together

struct Part {
    uint32_t kind = 0;
    size_t from = 0, count = 0;  // the cars of the row it brings
    size_t before = 0;           // cars in front of those that go away again, the helper's locomotive with them
    size_t behind = 0;           // and behind them
};
constexpr size_t longest = 20;  // cars in one train; the game refuses more

// From the last cars of the row to its first. Empty if it cannot be done.
inline std::vector<Part> plan(const std::vector<uint64_t> &row, bool led, const std::vector<Kind> &kinds) {
    constexpr float never = 1e9f, one_part = 6;
    const size_t n = row.size();
    if (!n || n > longest)
        return {};
    struct Best {
        float cost = never;
        Part part;
    };
    std::vector<Best> best(n + 1);  // for the row from there on
    best[n].cost = 0;
    const auto fits = [&](const Kind &k, size_t skip, size_t from, size_t count) {
        return skip + count <= k.cars.size() && std::equal(k.cars.begin() + long(skip), k.cars.begin() + long(skip + count), row.begin() + long(from));
    };
    for (size_t from = n; from--;)
        for (const Kind &k : kinds) {
            const size_t all = k.cars.size();
            for (size_t skip = 0; skip < all; ++skip)
                for (size_t count = 1; from + count <= n && skip + count <= all && fits(k, skip, from, count); ++count) {
                    const size_t behind = all - skip - count;
                    const bool last = from + count == n;
                    // Only the last cars have room behind them. A row with an engine starts with the kind's first car. Any other
                    // part needs a helper to couple it, unless it is a whole train, such as a metro, and stands last.
                    if ((behind && !last) || (led && !from ? skip != 0 : skip == 0 && !(last && !behind)))
                        continue;
                    const float cost = one_part + float(skip) + 1.5f * float(behind) + best[from + count].cost;
                    if (cost < best[from].cost)
                        best[from] = {cost, {k.name, from, count, skip, behind}};
                }
        }
    if (best[0].cost >= never)
        return {};
    std::vector<Part> parts;
    for (size_t from = 0; from < n; from += best[from].part.count)
        parts.push_back(best[from].part);
    for (const Part &p : parts)  // the helper counts while it couples
        if (p.before + (n - p.from) > longest)
            return {};
    std::reverse(parts.begin(), parts.end());
    return parts;
}

// ---- the file

inline std::string to_text(const std::vector<State> &all) {
    std::string text = "# Off The Rails: trains and cars, 1\n";
    for (const State &s : all)
        text += train_state::write(s) + "\n";
    return text;
}
// Lines that make no sense are left out.
inline std::vector<State> from_text(const std::string &text) {
    std::vector<State> all;
    for (size_t from = 0; from < text.size() && all.size() < 200;) {
        const size_t to = std::min(text.find('\n', from), text.size());
        std::string line = text.substr(from, to - from);
        from = to + 1;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        State s;
        if (line.empty() || line[0] == '#' || !train_state::read(line, s) || s.cars.empty() || s.cars.size() > longest)
            continue;
        // Without the place of every car it cannot be put back.
        if (std::all_of(s.cars.begin(), s.cars.end(), [](const CarOf &c) {
                return c.model && std::isfinite(c.x) && std::isfinite(c.y) && std::isfinite(c.z) && (c.x != 0 || c.y != 0);
            }))
            all.push_back(std::move(s));
    }
    return all;
}

inline std::string about(const std::vector<State> &all, const std::function<bool(uint64_t)> &engine) {
    size_t trains = 0, loose = 0;
    for (const State &s : all)
        engine(s.cars.front().model) ? ++trains : loose += s.cars.size();
    if (all.empty())
        return "empty";
    return (trains ? std::to_string(trains) + (trains == 1 ? " train" : " trains") : "") + (trains && loose ? ", " : "") +
           (loose ? std::to_string(loose) + (loose == 1 ? " loose car" : " loose cars") : "");
}

// ---- what is kept

class Keeper {
public:
    static constexpr float in_reach = 50;    // of the player: the game lists vehicles within some 60 m
    static constexpr float far_away = 400;   // from here on it is only remembered
    static constexpr float out_of_sight = 100;  // cars that are gone from there on were dropped by the game
    static constexpr size_t most = 60;

    explicit Keeper(Host h) : host(std::move(h)) {}

    void know(std::vector<Kind> k) {
        kinds.clear();
        engines.clear();
        for (Kind &one : k)
            if (!one.cars.empty() && std::find(one.cars.begin(), one.cars.end(), 0) == one.cars.end())
                engines.insert(one.cars[0]), kinds.push_back(std::move(one));
    }
    bool knows() const { return !kinds.empty(); }
    bool is_engine(uint64_t model) const { return engines.count(model) > 0; }

    // Every train and row of cars, those that stand there and those that are only remembered.
    std::vector<State> all() const {
        std::vector<State> found;
        for (const Kept &k : kept)
            found.push_back(k.s);
        return found;
    }
    size_t standing() const {
        return size_t(std::count_if(kept.begin(), kept.end(), [](const Kept &k) { return k.whole(); }));
    }
    bool has(Id id) const {
        return std::any_of(kept.begin(), kept.end(), [&](const Kept &k) { return holds(k.ids, id); });
    }
    // Those that are not there now, as trains nobody can use: for whoever looks for a free piece of track.
    std::vector<freight::Chain> remembered() const {
        std::vector<freight::Chain> chains;
        for (const Kept &k : kept) {
            if (k.whole())
                continue;
            freight::Chain t;
            for (const CarOf &c : k.s.cars)
                t.push_back({{}, false, place(c), 0});
            chains.push_back(std::move(t));
        }
        return chains;
    }

    // From a file: nothing stands there yet.
    void start(const std::vector<State> &states) {
        for (const State &s : states)
            if (kept.size() < most)
                learn(s), kept.push_back(remember(s));
    }
    // Takes everything away and puts this in its place. False, with nothing changed for good, if the player is on board or
    // something would not go.
    bool load(const std::vector<State> &states) {
        for (const Kept &k : kept)
            if (std::any_of(k.ids.begin(), k.ids.end(), [&](Id i) { return host.exists(i) && std::fabs(host.car(i).speed) > .3f; }))
                return host.say("A train of yours is moving. Stop it first"), false;
        for (Kept &k : kept)
            if (!forget_cars(k))
                return host.say("Get out of your train first"), false;
        kept.clear();
        start(states);
        return true;
    }
    // Before own track goes out from under them. Those on the game's own track stay where they are. `on_own` says which is which.
    void put_away(const std::function<bool(P)> &on_own) {
        look();
        for (Kept &k : kept)
            if (!k.ids.empty() && std::any_of(k.s.cars.begin(), k.s.cars.end(), [&](const CarOf &c) { return on_own(place(c)); }))
                forget_cars(k);
        next = clock + 5;  // the track goes any moment now
    }

    // It is not the player's any more, and runs on. One that is only remembered goes by its place.
    void let_go(Id id, P at) {
        const auto is_it = [&](const Kept &k) {
            return k.ids.empty() ? std::any_of(k.s.cars.begin(), k.s.cars.end(), [&](const CarOf &c) { return apart(place(c), at) < 4; }) : holds(k.ids, id);
        };
        if (const auto gone = std::remove_if(kept.begin(), kept.end(), is_it); gone != kept.end()) {
            kept.erase(gone, kept.end());
            host.log("kept: a driver has taken one, so it is not kept any more");
        }
    }

    // The world is another one, such as after a save of the game was loaded. What is gone now was not taken by anyone.
    void lost() {
        for (Kept &k : kept)
            if (!k.ids.empty() && std::any_of(k.ids.begin(), k.ids.end(), [&](Id i) { return !host.exists(i); }))
                forget_cars(k);
    }

    // About once a second while own track is on.
    void tick(const View &v) {
        clock += v.dt;
        look(v.player);
        adopt(v);
        for (Kept &k : kept)
            if (!k.ids.empty() && nearest(k, v.player) > far_away && std::none_of(k.ids.begin(), k.ids.end(), [&](Id i) { return host.exists(i) && std::fabs(host.car(i).speed) > .3f; }))
                if (forget_cars(k))
                    host.log("kept: " + cars_text(k.s.cars.size()) + " far away, only remembered now");
        if (clock < next || kinds.empty())
            return;
        for (Kept &k : kept) {
            if (nearest(k, v.player) > far_away)
                k.tries = 0, k.told = false;
            if (!k.whole() && bring(v, k))
                return;
        }
    }

private:
    struct Kept {
        State s;
        std::vector<Id> ids;       // of the cars from `s.cars.size() - ids.size()` on. All of them, once it is whole
        std::vector<Part> parts;   // those still to come, while it is being put together
        bool turned = false;       // it is put together from its other end; `s` is turned round for that time
        int tries = 0;
        bool told = false;
        double off = 0;            // since when it has not been on the track
        bool whole() const { return !ids.empty() && ids.size() == s.cars.size(); }
    };
    Host host;
    std::vector<Kind> kinds;
    std::set<uint64_t> engines;
    std::vector<Kept> kept;
    std::map<std::pair<uint64_t, uint64_t>, float> spacing;  // from the middle of one car to that of the next, as the game had them
    double clock = 0, next = 0;

    static bool holds(const std::vector<Id> &list, Id id) { return std::find(list.begin(), list.end(), id) != list.end(); }
    static Kept remember(const State &s) {
        Kept k;
        k.s = s;
        k.s.speed = 0;
        return k;
    }
    static float nearest(const Kept &k, P to) {
        float least = 1e9f;
        for (const CarOf &c : k.s.cars)
            least = std::min(least, apart(place(c), to));
        return least;
    }
    float between(uint64_t a, uint64_t b) const {
        const auto known = spacing.find({std::min(a, b), std::max(a, b)});
        return known != spacing.end() ? known->second : (host.length(a) + host.length(b)) / 2;
    }
    void learn(const State &s) {
        for (size_t i = 1; i < s.cars.size(); ++i) {
            const CarOf &a = s.cars[i - 1], &b = s.cars[i];
            if (const float d = apart(place(a), place(b)); d > 5 && d < 40) {
                float &known = spacing[{std::min(a.model, b.model), std::max(a.model, b.model)}];
                known = std::max(known, d);  // less than that is a curve
            }
        }
    }
    bool forget_cars(Kept &k) {
        std::vector<Id> there;
        for (Id i : k.ids)
            if (host.exists(i))
                there.push_back(i);
        if (!there.empty() && !host.remove(there))
            return false;
        k.ids.clear(), k.parts.clear();
        k.off = 0, k.told = false;
        turn_back(k);
        return true;
    }
    // The other way round: its last car is the first.
    static void turn(State &s) {
        const bool other = s.cars.back().turned;  // it faces against the way of the row
        std::reverse(s.cars.begin(), s.cars.end());
        if (other)
            s.way_x = -s.way_x, s.way_y = -s.way_y;
        for (CarOf &c : s.cars)
            c.turned = c.turned != other;
        s.x = s.cars[0].x, s.y = s.cars[0].y, s.z = s.cars[0].z;
    }
    static void turn_back(Kept &k) {
        if (k.turned)
            turn(k.s), k.turned = false;
    }

    State state_of(const std::vector<Id> &ids) const {
        State s;
        for (size_t i = 0; i < ids.size(); ++i) {
            const Seen c = host.car(ids[i]);
            if (!i)
                s.x = c.at.x, s.y = c.at.y, s.z = c.at.z, s.way_x = c.way_x, s.way_y = c.way_y, s.speed = c.speed;
            CarOf one{};
            one.model = c.model, one.x = c.at.x, one.y = c.at.y, one.z = c.at.z;
            s.cars.push_back(one);
        }
        // Along the train the way changes from car to car, so each is compared with the one before it.
        for (size_t i = 1; i < ids.size(); ++i) {
            const Seen a = host.car(ids[i - 1]), b = host.car(ids[i]);
            s.cars[i].turned = s.cars[i - 1].turned != (a.way_x * b.way_x + a.way_y * b.way_y < 0);
        }
        std::vector<uint64_t> row;
        for (const CarOf &c : s.cars)
            row.push_back(c.model);
        for (const Kind &k : kinds)
            if (k.cars == row)
                s.kind = k.name;
        return s;
    }

    // How everything stands now that may have been driven, coupled, uncoupled, deleted or dropped.
    void look(P player = {1e9f, 1e9f, 0}) {
        std::vector<Kept> now;
        std::vector<Id> done;
        for (Kept &k : kept) {
            if (k.ids.empty()) {
                now.push_back(std::move(k));
                continue;
            }
            std::vector<Id> there;
            size_t deleted = 0;
            for (Id i : k.ids)
                host.exists(i) ? there.push_back(i) : void(deleted += host.deleted(i));
            const size_t gone = k.ids.size() - there.size();
            if (gone && !deleted && nearest(k, player) > out_of_sight && player.x < 1e8f) {
                // The game drops cars one after the other. What it was before counts.
                if (forget_cars(k))
                    host.log("kept: the game dropped cars, " + cars_text(k.s.cars.size()) + " are only remembered now");
                now.push_back(std::move(k));
                continue;
            }
            if (!gone && !k.whole() && std::none_of(k.ids.begin(), k.ids.end(), [&](Id i) { return holds(done, i); }) && host.chain(k.ids[0]).size() == k.ids.size()) {
                now.push_back(std::move(k));  // still being put together
                done.insert(done.end(), now.back().ids.begin(), now.back().ids.end());
                continue;
            }
            for (Id i : there) {
                if (holds(done, i))
                    continue;
                const std::vector<Id> chain = host.chain(i);
                if (chain.empty())
                    continue;
                done.insert(done.end(), chain.begin(), chain.end());
                // One of the game's own that the player only borrowed drives on without them.
                const bool led = std::any_of(chain.begin(), chain.end(), [&](Id c) { return host.car(c).engine; });
                if ((led && std::none_of(chain.begin(), chain.end(), host.ours)) || std::any_of(chain.begin(), chain.end(), host.taken))
                    continue;
                Kept one;
                one.ids = chain;
                one.s = state_of(chain);
                one.s.id = k.s.id;
                one.off = k.off;
                bool on = true;
                for (size_t c = 0; c < chain.size() && on; ++c)
                    on = known_place(k, chain[c], place(one.s.cars[c])) || host.on_track(place(one.s.cars[c]));
                if (on) {
                    one.off = 0;
                } else {  // derailed. It is not put back like that
                    if (!one.off)
                        one.off = clock;
                    if (clock - one.off > 15 && std::fabs(one.s.speed) < .3f) {
                        host.log("kept: " + cars_text(chain.size()) + " are off the track, not kept any more");
                        continue;
                    }
                }
                now.push_back(std::move(one));
            }
        }
        kept = std::move(now);
    }
    static bool known_place(const Kept &k, Id id, P at) {  // it stands where it stood on the track
        const auto was = std::find(k.ids.begin(), k.ids.end(), id);
        return !k.off && k.whole() && was != k.ids.end() && apart(place(k.s.cars[size_t(was - k.ids.begin())]), at) < .2f;
    }

    void adopt(const View &v) {
        for (const freight::Chain &t : v.trains) {
            if (kept.size() >= most)
                return;
            std::vector<Id> ids;
            for (const freight::Car &c : t)
                ids.push_back(c.id);
            if (ids.empty() || std::any_of(ids.begin(), ids.end(), [&](Id i) { return has(i) || !host.exists(i); }) ||
                std::none_of(ids.begin(), ids.end(), host.ours) || std::any_of(ids.begin(), ids.end(), host.taken))
                continue;
            Kept k;
            k.ids = ids;
            k.s = state_of(ids);
            if (!std::all_of(k.s.cars.begin(), k.s.cars.end(), [&](const CarOf &c) { return host.on_track(place(c)); }))
                continue;
            host.log("kept: " + cars_text(ids.size()) + " from now on");
            learn(k.s);
            kept.push_back(std::move(k));
        }
    }

    // ---- putting one back

    static Spot spot_at(const State &s, size_t i) {  // the car's place, and the way to the front of the row
        const auto &c = s.cars;
        const P at = place(c[i]);
        P d{s.way_x, s.way_y, 0};
        if (c.size() > 1) {
            const P a = place(c[i ? i - 1 : 0]), b = place(c[i ? i : 1]);
            d = {a.x - b.x, a.y - b.y, 0};
        }
        const float far = std::max(std::hypot(d.x, d.y), .01f);
        return {at, d.x / far, d.y / far};
    }
    // Where the first car of that part's train goes, and how far it reaches back from there.
    bool place_of(const Kept &k, const Part &p, Spot &to, float &length) const {
        const auto kind = std::find_if(kinds.begin(), kinds.end(), [&](const Kind &o) { return o.name == p.kind; });
        if (kind == kinds.end())
            return false;
        const std::vector<uint64_t> &cars = kind->cars;
        const size_t end = p.from + p.count;
        float ahead = 0;
        if (k.ids.empty()) {  // the last cars: the first of them where it stood
            to = spot_at(k.s, p.from);
            for (size_t i = p.before; i > 0; --i)
                ahead += between(cars[i], cars[i - 1]);
        } else {  // just in front of the cars that stand there
            const Seen front = host.car(k.ids[0]);
            to = spot_at(k.s, end);
            to.at = front.at;
            ahead = .5f + between(front.model, cars.back());
            for (size_t i = cars.size() - 1; i > 0; --i)
                ahead += between(cars[i], cars[i - 1]);
        }
        length = host.length(cars.back()) / 2;
        for (size_t i = 1; i < cars.size(); ++i)
            length += between(cars[i], cars[i - 1]);
        if (ahead < .1f)
            return true;
        const P from = to.at;
        return host.along(to, ahead) && apart(from, to.at) > ahead * .8f;
    }
    enum class Now { NO, LATER, FAR, YES };  // FAR: once the player is nearer to the cars that come first
    Now can_start(const View &v, const Kept &k, const std::vector<Part> &parts, std::string &why) const {
        if (parts.empty())
            return why = "the game has no such cars", Now::NO;
        Spot to;
        float length = 0;
        if (!place_of(k, parts[0], to, length))
            return why = "no track in front of them", Now::NO;
        return in_the_way(v, k, to) ? Now::LATER : near_enough(v, k, parts[0], to) ? Now::YES : Now::FAR;
    }
    // The new train is found among what the game lists around the player.
    static bool near_enough(const View &v, const Kept &k, const Part &p, const Spot &to) {
        float least = apart(v.player, to.at);
        for (size_t i = p.from; i < p.from + p.count; ++i)
            least = std::min(least, apart(v.player, place(k.s.cars[i])));
        return least < in_reach;
    }
    bool in_the_way(const View &v, const Kept &k, const Spot &to) const {
        for (const freight::Chain &t : v.trains)
            for (const freight::Car &c : t) {
                if (holds(k.ids, c.id))
                    continue;
                if (std::fabs(c.speed) > .3f && apart(c.at, to.at) < 150)  // the game makes no train then
                    return true;
                if (apart(c.at, to.at) < 14 && std::fabs(across(to, c.at)) < 2.5f)
                    return true;
                for (const CarOf &mine : k.s.cars)
                    if (apart(c.at, place(mine)) < 12 && std::fabs(across(spot_at(k.s, size_t(&mine - k.s.cars.data())), c.at)) < 2.5f)
                        return true;
            }
        return false;
    }
    static float across(const Spot &s, P p) { return (p.x - s.at.x) * s.way_y - (p.y - s.at.y) * s.way_x; }

    // One step, if there is one to do now. True if it asked the game, whatever came of it.
    bool bring(const View &v, Kept &k) {
        if (k.tries >= 3 || nearest(k, v.player) > in_reach + 40)
            return false;
        if (k.parts.empty()) {
            if (!std::all_of(k.s.cars.begin(), k.s.cars.end(), [&](const CarOf &c) { return host.on_track(place(c)); }))
                return false;  // that part of the track is not loaded yet
            const bool led = is_engine(k.s.cars[0].model);
            std::string why;
            Now can = Now::NO;
            // A row without an engine can be put together from either end. The one that needs less, if there is room.
            std::vector<std::pair<bool, std::vector<Part>>> ways;
            for (const bool turned : {false, true}) {
                if (turned && led)
                    break;
                std::vector<uint64_t> row;
                for (const CarOf &c : k.s.cars)
                    row.push_back(c.model);
                if (turned)
                    std::reverse(row.begin(), row.end());
                ways.push_back({turned, plan(row, led, kinds)});
            }
            const auto cost = [](const std::vector<Part> &parts) {
                size_t all = parts.empty() ? 1000 : 0;
                for (const Part &p : parts)
                    all += 6 + p.before + p.behind;
                return all;
            };
            std::stable_sort(ways.begin(), ways.end(), [&](const auto &a, const auto &b) { return cost(a.second) < cost(b.second); });
            for (auto &[turned, parts] : ways) {
                Kept one = k;
                if (turned && k.s.cars.size() > 1)
                    turn(one.s), one.turned = true;
                else if (turned)  // a single car: only the helper comes from the other side
                    one.s.way_x = -one.s.way_x, one.s.way_y = -one.s.way_y;
                const Now this_way = can_start(v, one, parts, why);
                if (this_way == Now::YES) {
                    one.parts = parts;
                    k = std::move(one);
                    can = Now::YES;
                    break;
                }
                can = std::max(can, this_way);
            }
            if (can == Now::FAR && nearest(k, v.player) < in_reach && !std::exchange(k.told, true)) {
                const int m = int(apart(v.player, place(k.s.cars.back())));
                host.say("Your " + std::string(led ? "train of " : "") + cars_text(k.s.cars.size()) + (led ? " is" : " are") + " remembered here. Go to the last car's place, " + std::to_string(m) + " m away, to have " + (led ? "it" : "them") + " back");
            }
            if (can == Now::LATER || can == Now::FAR)
                return false;
            if (can == Now::NO)
                return failed(k, why), false;
        }
        const Part p = k.parts.front();
        Spot to;
        float length = 0;
        if (!place_of(k, p, to, length))
            return failed(k, "no track in front of them"), true;
        if (in_the_way(v, k, to))
            return false;
        if (!near_enough(v, k, p, to)) {
            if (!std::exchange(k.told, true))
                host.say("The rest of your " + cars_text(k.s.cars.size()) + " comes as you walk along them");
            return false;
        }
        k.told = false;
        next = clock + 2;
        std::vector<Id> made = host.make(p.kind, to, length);
        if (made.size() != p.before + p.count + p.behind)
            return give_up(k, made, "the game did not make the cars"), true;
        learn(state_of(made));
        std::vector<Id> helper(made.begin(), made.begin() + long(p.before)), extra(made.end() - long(p.behind), made.end()),
            wanted(made.begin() + long(p.before), made.end() - long(p.behind));
        if (!extra.empty() && (!host.split(wanted.back()) || !host.remove(extra)))
            return give_up(k, made, "the cars behind them would not go"), true;
        if (!k.ids.empty() && !host.join(wanted.back(), k.ids[0]))
            return give_up(k, made, "they could not be coupled"), true;
        if (!helper.empty() && (!host.split(helper.back()) || !host.remove(helper)))
            return give_up(k, made, "the helper would not go"), true;
        k.ids.insert(k.ids.begin(), wanted.begin(), wanted.end());
        k.parts.erase(k.parts.begin());
        const std::vector<Id> chain = host.chain(k.ids[0]);
        if (chain.size() != k.ids.size() || !std::all_of(chain.begin(), chain.end(), [&](Id i) { return holds(k.ids, i); }))
            return give_up(k, {}, "the game has them in another order"), true;
        // On the track they were on, not the one beside it.
        for (size_t i = 0; i < k.ids.size(); ++i)
            if (apart(host.car(k.ids[i]).at, place(k.s.cars[k.s.cars.size() - k.ids.size() + i])) > 8)
                return give_up(k, {}, "they came to stand somewhere else"), true;
        const bool led = host.car(k.ids[0]).engine;
        host.settle(k.ids, led);
        if (!k.parts.empty())
            return true;
        const size_t n = k.ids.size();
        turn_back_whole(k);
        host.log("kept: " + cars_text(n) + " are back");
        host.say(led ? n == 1 ? "Your locomotive stands where you left it" : "Your train of " + cars_text(n) + " stands where you left it"
                     : "The " + cars_text(n) + " you left here " + (n == 1 ? "is" : "are") + " back");
        return true;
    }
    void turn_back_whole(Kept &k) {
        k.turned = false;  // from now on it is as the game has it
        const std::string id = k.s.id;
        k.s = state_of(k.ids);
        k.s.id = id;
    }
    void give_up(Kept &k, const std::vector<Id> &made, const std::string &why) {
        std::vector<Id> all;
        for (Id i : made)
            if (host.exists(i))
                all.push_back(i);
        for (Id i : k.ids)
            if (host.exists(i) && !holds(all, i))
                all.push_back(i);
        if (!all.empty() && !host.remove(all))
            host.log("kept: NOT all of them would go");
        k.ids.clear(), k.parts.clear();
        turn_back(k);
        failed(k, why);
    }
    void failed(Kept &k, const std::string &why) {
        ++k.tries;
        next = clock + 5;
        host.log("kept: " + cars_text(k.s.cars.size()) + " did not come back, try " + std::to_string(k.tries) + ": " + why);
        if (k.tries >= 3 && !std::exchange(k.told, true))
            host.say("The " + cars_text(k.s.cars.size()) + " you left here could not come back now. They are still remembered: go away and come back to try again");
    }
};

// For whoever else puts trains on the track: every train and row of cars the player left, there or only remembered, with the
// place of each car. In main.cpp.
void occupied(std::vector<State> &all);

}  // namespace keep
