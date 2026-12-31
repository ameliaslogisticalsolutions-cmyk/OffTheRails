// Random freight services: bring cars from one place to another, a different job each time.
//
// One is always drawn in advance, for the driver's office and the key to offer. Its cars come once the player is there: on a side
// track, or at the cargo dock. Now and then it is a stock move instead: new coaches, a new metro or a new locomotive from the dock to
// Balsero Railyard. Cars that wait on a side track anyway (waiting_cars.h) start a service of their own once a locomotive has them.
//
// Like the freight run, nothing in here calls the game.
#pragma once

#include "waiting_cars.h"

namespace freight {

class SideJob {
public:
    struct More {
        std::function<std::string(P)> near;     // the name of the closest known place
        std::function<std::string(float)> far;  // a distance, in the player's units
        // As Host::spawn, but the train stays whole, with its own engines, and waits there. And takes such a train away again.
        std::function<std::vector<Id>(const Place &, uint32_t kind)> whole;
        std::function<void(const std::vector<Id> &)> scrap;
    };
    struct Goal {
        std::string name;
        std::vector<P> line;
    };
    enum class Type { FREIGHT, URGENT, SPECIAL, STOCK, RUN };  // RUN is the freight run of freight.h, which has its own class
    struct Service {
        Type type = Type::RUN;
        std::string load, from;  // "3 cars with paper", "a side track near Millport"
        Cut origin;              // where its cars come, with one kind
        size_t cars = 0;
        bool whole = false;      // it can go by itself
        Goal to;
        float metres = 0;
        int64_t pay = 0, bonus = 0;
        double minutes = 0;
    };

    SideJob(Host h, More m) : host(std::move(h)), more(std::move(m)) {}
    SideJob(const SideJob &) = delete;  // bringer knows where its host is

    bool on() const { return phase != Phase::OFF; }
    const Cut &origin() const { return now.origin; }  // the cars to collect
    bool by_itself() const { return on() && now.whole; }  // the player needs no other locomotive
    // Whether this car is one of the job's, also after it was delivered.
    bool has(Id id) const {
        return holds(cut, id) || std::any_of(left.begin(), left.end(), [&](const Left &l) { return holds(l.cars, id); });
    }

    // ---- the service that is offered

    // Draws another one if there is none, or it has been there for a while. `tracks` are the side tracks there are, and `v` has every
    // train whose place is not free.
    void keep_offer(const View &v, const std::vector<Section> &tracks) {
        if (on() || ((offer_age += v.dt) < 600 && offered))
            return;
        offer_age = 0, offered = true;
        const int chance = host.pick(100);
        if (chance < stock_moves && draw_stock(v))
            return;
        if (chance < stock_moves + runs || !draw_freight(v, tracks))
            offer = {};
    }
    // Null until there is one.
    const Service *next() const { return offered ? &offer : nullptr; }
    static const char *name_of(Type t) {
        return t == Type::FREIGHT ? "Freight" : t == Type::URGENT ? "Urgent freight" : t == Type::SPECIAL ? "Special freight" : t == Type::STOCK ? "Stock move" : "Container run";
    }
    std::string pays(const Service &s) const {
        const double raise = host.raise ? host.raise() : 1;
        return "$" + std::to_string(round(double(s.pay) * raise)) + ", and $" + std::to_string(round(double(s.bonus) * raise)) + " more within " +
               std::to_string(int(s.minutes)) + " min";
    }
    // Starts the one that is offered. If that is the freight run, it is up to the caller to do so, and this says so with true.
    bool begin() {
        if (on() || !offered)
            return false;
        offered = false;
        if (offer.type == Type::RUN)
            return true;
        now = offer;
        cut.clear();
        bringer.reset();
        look = 0, was_near = false;
        phase = Phase::COLLECT;
        log("offered");
        host.mark(&now.origin.place.at, "Collect here");
        host.say(std::string(name_of(now.type)) + ": collect " + now.load + " at " + now.from + " and take " + (now.cars > 1 && !now.whole ? "them" : "it") +
                 " to " + now.to.name + ". Pays " + pays(now) +
                 (now.whole ? ". It comes once you are there" : ". Bring a locomotive without cars. They come once you have stopped there"));
        return false;
    }

    // For cars that a locomotive has just taken from where they waited. False if there is nowhere to bring them.
    bool start(const Waiting::Taken &t, const std::vector<Section> &tracks, const View &v) {
        if (on() || t.cars.empty())
            return false;
        Service s;
        if (!pick_goal(s, t.at, t.cars.size(), tracks, v)) {
            host.log("side job: nowhere to bring these cars");
            return false;
        }
        s.cars = t.cars.size(), s.origin.place.at = t.at;
        fill(s, t.at, t.kind);
        now = std::move(s), cut = t.cars;
        log(("track " + std::to_string(t.number)).c_str());
        host.say(std::string(name_of(now.type)) + ": take " + now.load + " to " + now.to.name + ", about " + more.far(now.metres) + ". Pays " + pays(now));
        haul();
        return true;
    }
    // Ends it early. Cars that a locomotive has taken are the player's then.
    void stop(const char *why) {
        if (!on())
            return;
        host.say(std::string("The freight job is over: ") + why);
        if (phase == Phase::COLLECT && !cut.empty())
            left.push_back({cut, now.origin.place.at, now.whole});
        end();
    }

    // ---- what to do now

    std::string goal() const {
        switch (phase) {
        case Phase::OFF: return "";
        case Phase::COLLECT:
            return cut.empty() ? bringer.way_to(here, now.origin, "") : !now.whole ? "Couple to " + now.load : "Drive " + now.load + " yourself" + (now.cars > 1 ? ", or couple to it" : "");
        case Phase::HAUL: return "Take " + now.load + " to " + now.to.name + (now.whole ? " and stop there" : " and uncouple");
        }
        return "";
    }
    std::string late() const {
        const double rest = now.minutes - clock / 60;
        return phase != Phase::HAUL ? "" : rest > 0 ? std::to_string(int(std::ceil(rest))) + " min left" : "late";
    }
    // Where to go now, and what to call it.
    std::string heading(std::vector<P> &places) const {
        places.clear();
        if (on())
            places = {phase == Phase::COLLECT ? now.origin.place.at : middle()};
        return !on() ? "" : phase == Phase::COLLECT ? "Cars to collect" : "Track to deliver to";
    }
    // Before the cars are there, short of their place. Then at the end of the track that the train comes to last, which is not
    // known while it is far away.
    bool stop_at(StopAt &s) const {
        if (phase == Phase::COLLECT && cut.empty() && !now.whole) {
            const Place &p = now.origin.place;
            s = {p.at, p.way_x, p.way_y, Job::stop_short, false};
            return true;
        }
        if (phase != Phase::HAUL || closest > 600)
            return false;
        const std::vector<P> &l = now.to.line;
        const size_t n = l.size();
        const P end = from_front ? l[n - 1] : l[0], in = from_front ? l[n - 2] : l[1];
        const float d = std::max(apart(end, in), .01f);
        s = {end, (in.x - end.x) / d, (in.y - end.y) / d, before_end, false};
        return true;
    }

    void tick(const View &v) {
        here = v.player;
        clear_left(v);
        if (!on())
            return;
        if (!cut.empty() && std::none_of(cut.begin(), cut.end(), host.exists))
            return stop("its cars are gone");
        if (phase == Phase::COLLECT)
            return collect(v);
        clock += v.dt;
        closest = beside(v.player, now.to.line);
        if (closest > 60)
            from_front = apart(v.player, now.to.line.front()) < apart(v.player, now.to.line.back());
        keep_road_clear(v);
        // A train that goes by itself has nothing to uncouple, so it has to stand there for a moment.
        stood = delivered(v) ? stood + v.dt : 0;
        if (stood <= 0 || (now.whole && stood < 3))
            return;
        const int64_t whole = std::count_if(cut.begin(), cut.end(), host.exists);
        const double raise = host.raise ? host.raise() : 1;
        const bool in_time = clock < now.minutes * 60;
        const int64_t sum = round(double(now.pay) * raise * double(whole) / double(cut.size())) + (in_time ? round(double(now.bonus) * raise) : 0);
        host.earn(sum);
        host.say("Delivered " + now.load + (whole < int64_t(cut.size()) ? ", " + std::to_string(cut.size() - size_t(whole)) + " lost" : "") + ": $" + std::to_string(sum) +
                 (in_time ? ", on time" : ", late") + ". It is in your wallet when your shift ends");
        left.push_back({cut, middle(), now.whole});
        end();
    }

private:
    static constexpr int stock_moves = 12, runs = 20;  // in a hundred; the rest is freight from one place to another
    static constexpr float nearby = 1500;     // no job goes to a track closer than this, if there is another
    static constexpr float not_far = 4000;    // its cars are no further from the player than this, if there are such
    static constexpr float detour = 1.35f;    // how much longer the track is than the straight line; yard to dock is 8.6 km for 6.3
    static constexpr double each_car = 60, each_km = 16;  // dollars; a freight run pays some 17 a car for each kilometre
    static constexpr float before_end = 12;   // metres that a train stops before the end of the track
    enum class Phase { OFF, COLLECT, HAUL };
    struct Left {
        std::vector<Id> cars;
        P at;
        bool whole;
    };
    Host host;
    More more;
    Bringer bringer{host};
    Service offer, now;
    bool offered = false;
    double offer_age = 0;
    Phase phase = Phase::OFF;
    std::vector<Id> cut;
    std::vector<Left> left;  // delivered or not taken, removed once the player is gone
    double clock = 0, stood = 0;
    double look = 0;          // seconds until roads across the track are looked for again
    P here, came;             // the player; where the first car stood at first
    float closest = 1e9f;     // from the player to the track
    bool was_near = false;    // to the place where the cars come
    bool from_front = false;  // the player comes to the end that is listed first

    static bool holds(const std::vector<Id> &all, Id id) { return std::find(all.begin(), all.end(), id) != all.end(); }
    static int64_t round(double d) { return int64_t(std::floor(d / 10 + .5)) * 10; }
    static float length(const std::vector<P> &line) {
        float metres = 0;
        for (size_t i = 1; i < line.size(); ++i)
            metres += apart(line[i], line[i - 1]);
        return metres;
    }
    // The locomotive may come in first, so it needs a place too.
    static float room(size_t cars) { return 21 * float(cars + 1) + before_end; }
    static bool taken(const std::vector<P> &line, const View &v) {
        return std::any_of(v.trains.begin(), v.trains.end(), [&](const Chain &t) {
            return std::any_of(t.begin(), t.end(), [&](const Car &c) { return beside(c.at, line) < 2.5f; });
        });
    }
    P middle() const { return now.to.line[now.to.line.size() / 2]; }
    static Goal receiving_track() { return {"the receiving track at Balsero Railyard", {std::begin(receiving), std::end(receiving)}}; }

    // ---- drawing one

    bool pick_goal(Service &s, P from, size_t cars, const std::vector<Section> &tracks, const View &v) {
        // One of the towns first, then one of the tracks there: some places have a lot of them.
        std::vector<std::pair<std::string, std::vector<Goal>>> towns;
        for (const float least : {nearby, 100.f}) {
            const auto add = [&](Goal g) {
                if (length(g.line) < room(cars) || beside(from, g.line) < least || taken(g.line, v))
                    return;
                auto at = std::find_if(towns.begin(), towns.end(), [&](const auto &town) { return town.first == g.name; });
                if (at == towns.end())
                    at = towns.insert(towns.end(), {g.name, {}});
                at->second.push_back(std::move(g));
            };
            for (const Section &t : tracks)
                if (t.line.size() > 1)
                    add({"a side track near " + more.near(t.line[t.line.size() / 2]), t.line});
            add(receiving_track());
            add({"the west track at the cargo dock", {{-818.1f, 7045.f, 5}, {-818.1f, 6971.7f, 5}, {-818.1f, 6922.5f, 5}}});
            if (!towns.empty())
                break;
        }
        if (towns.empty())
            return false;
        const auto &town = towns[size_t(host.pick(int(towns.size())))].second;
        s.to = town[size_t(host.pick(int(town.size())))];
        return true;
    }
    static void price(Service &s, P from, double per_car, double per_km, double bonus, double km_per_minute) {
        s.metres = beside(from, s.to.line) * detour;
        const double km = double(s.metres) / 1000;
        s.pay = round(double(s.cars) * (per_car + per_km * km));
        s.bonus = round(double(s.pay) * bonus);
        s.minutes = std::ceil(8 + km / km_per_minute);
    }
    // What is in the cars, how urgent it is, and the pay.
    void fill(Service &s, P from, uint32_t kind) {
        static constexpr const char *box[] = {"canned food", "furniture", "building material", "machine parts", "paper", "citrus fruit"},
                                    *tank[] = {"fuel", "orange juice", "cooking oil", "cleaning agents"};
        const std::string in = kind == boxcars_3 ? box[host.pick(int(std::size(box)))] : kind == tanks_2 ? tank[host.pick(int(std::size(tank)))] : "mixed goods";
        s.load = std::to_string(s.cars) + (s.cars == 1 ? " car" : " cars") + " with " + in;
        const int sort = host.pick(6);  // half of them are plain ones
        s.type = sort < 3 ? Type::FREIGHT : sort < 5 ? Type::URGENT : Type::SPECIAL;
        const double more_ = s.type == Type::URGENT ? 1.1 : s.type == Type::SPECIAL ? 1.4 : 1;
        price(s, from, each_car * more_, each_km * more_, s.type == Type::URGENT ? .6 : .25, s.type == Type::URGENT ? .75 : .5);
    }
    bool draw_freight(const View &v, const std::vector<Section> &tracks) {
        std::vector<Service> all;
        const auto add = [&](std::string from, Cut c) {
            if (c.count && !taken(c.line.empty() ? std::vector<P>{c.place.at, c.place.at} : c.line, v)) {
                c.where = from;
                Service s;
                s.from = std::move(from), s.origin = std::move(c);
                all.push_back(std::move(s));
            }
        };
        for (const Section &t : tracks)
            if (t.line.size() > 1)
                add("a side track near " + more.near(t.line[t.line.size() / 2]), cut_on(t));
        for (const Cut &c : sidings)
            add(c.where + " of Balsero Railyard", c);
        add("the east track at the cargo dock", dock_east);
        const auto close = [&](const Service &s) { return apart(s.origin.place.at, v.player) < not_far; };
        if (std::any_of(all.begin(), all.end(), close))
            all.erase(std::remove_if(all.begin(), all.end(), [&](const Service &s) { return !close(s); }), all.end());
        Service s = std::move(all[size_t(host.pick(int(all.size())))]);
        const uint32_t kind = s.origin.kinds[host.pick(s.origin.count)];
        s.origin.kinds[0] = kind, s.origin.count = 1;
        s.cars = kind == boxcars_3 ? 3 : kind == boxcars_3_tank ? 4 : 2;
        if (!pick_goal(s, s.origin.place.at, s.cars, tracks, v))
            return false;
        fill(s, s.origin.place.at, kind);
        offer = std::move(s);
        return true;
    }
    // New stock comes by ship. A road crosses the dock track at y 7052, and the longest of these ends before it.
    bool draw_stock(const View &v) {
        struct Stock {
            const char *load;
            uint32_t kind;
            size_t cars;
            bool whole;
            float y, z;
            double worth;  // in cars
        };
        static constexpr Stock all[] = {
            {"3 new AMLOCO cars", 0x834A0C10, 3, false, 6962, 5.f, 1.6},  // the locomotive they come with goes away again
            {"a new metro train", 0xB95DF787, 4, true, 6962, 5.f, 1.4},
            {"a new freight locomotive", 0x98E510B0, 1, true, 6976, 4.8f, 4},
            {"a new AMLOCO train", 0x834A0C10, 4, true, 6962, 5.f, 1.4},
        };
        const Stock &k = all[host.pick(int(std::size(all)))];
        Service s;
        s.type = Type::STOCK;
        s.load = k.load, s.from = "the east track at the cargo dock";
        s.origin = {s.from, {{-812.55f, k.y, k.z}, -.005f, -1.f}, {k.kind}, 1, {}};
        s.cars = k.cars, s.whole = k.whole;
        s.to = receiving_track();
        if (taken(s.to.line, v))
            return false;
        price(s, s.origin.place.at, 100 * k.worth, 20 * k.worth, .25, .5);
        offer = std::move(s);
        return true;
    }

    // ---- doing it

    void log(const char *what) const {
        char line[200];
        snprintf(line, sizeof line, "side job: %s, %s, %zu cars, to %.0f %.0f, about %.0f m, $%lld and $%lld within %.0f min", what, name_of(now.type), now.cars,
                 double(middle().x), double(middle().y), double(now.metres), static_cast<long long>(now.pay), static_cast<long long>(now.bonus), now.minutes);
        host.log(line);
    }
    void collect(const View &v) {
        bringer.pass(v.dt);
        look -= v.dt;
        if (cut.empty()) {
            Cut &c = now.origin;
            // A side track can be listed from either end. The one the player comes to is where the cars have to be met.
            if (c.line.size() > 1 && apart(v.player, c.line.front()) + 10 < apart(v.player, c.line.back())) {
                std::reverse(c.line.begin(), c.line.end());
                face_end(c);
                host.mark(&c.place.at, "Collect here");
            }
            // The game has the roads there loaded only once the player is near, so they are looked for once more before the cars come.
            const bool near = apart(v.player, c.place.at) < Bringer::within;
            if (near && !was_near)
                look = 0;
            was_near = near;
            if (host.roads && !now.whole && c.line.size() > 1 && look <= 0 && apart(v.player, c.place.at) < 150) {
                look = 3;
                const std::vector<P> roads = host.roads(c.line);
                const P was = c.place.at;
                if (!roads.empty() && !off_roads(c, roads, now.cars))
                    return stop("a road crosses that track, and there is no room for the cars beside it");
                if (apart(was, c.place.at) > 1)
                    host.mark(&c.place.at, "Collect here");
            }
            came = {};
            if (!bringer.bring(v, c, cut, [&] { return now.whole ? more.whole(c.place, c.kinds[0]) : host.spawn(c.place, c.kinds[0]); }) && bringer.spent())
                stop("the game would not bring its cars. The log says more");
            return;
        }
        for (const Chain &t : v.trains)
            for (const Car &c : t) {
                if (!(c.id == cut.front()))
                    continue;
                if (came.x == 0 && came.y == 0)
                    came = c.at;
                if (std::any_of(t.begin(), t.end(), [&](const Car &k) { return k.engine && !holds(cut, k.id); }) || (now.whole && apart(c.at, came) > 5)) {
                    host.say("Take " + now.load + " to " + now.to.name + ". The time runs from now on: " + std::to_string(int(now.minutes)) + " minutes for the bonus");
                    return haul();
                }
            }
    }
    void haul() {
        phase = Phase::HAUL;
        clock = 0, stood = 0, look = 0, closest = 1e9f, from_front = false;
        const P at = middle();
        host.mark(&at, "Deliver here");
    }
    // Leaves the piece of the track where the cars do not stand across a road. All of it, if no piece has room for them.
    void keep_road_clear(const View &v) {
        look -= v.dt;
        if (!host.roads || look > 0 || closest > 150)
            return;
        look = 3;
        const std::vector<P> roads = host.roads(now.to.line);
        if (roads.empty())
            return;
        std::vector<std::vector<P>> pieces = between_roads(now.to.line, roads);
        const auto best = std::max_element(pieces.begin(), pieces.end(), [](const auto &a, const auto &b) { return length(a) < length(b); });
        if (best == pieces.end() || length(*best) < room(cut.size()))
            return;
        now.to.line = std::move(*best);
        const P at = middle();
        host.mark(&at, "Deliver here");
        host.say("A road crosses that track. Keep " + std::string(now.whole ? "the train" : "the cars") + " off it: go on to the marker");
    }
    // All that still exist stand there, without another locomotive.
    bool delivered(const View &v) const {
        size_t seen = 0;
        for (const Chain &t : v.trains) {
            const size_t ours = size_t(std::count_if(t.begin(), t.end(), [&](const Car &c) { return holds(cut, c.id); }));
            if (!ours)
                continue;
            for (const Car &c : t)
                if ((c.engine && !holds(cut, c.id)) || std::fabs(c.speed) >= .3f || (holds(cut, c.id) && beside(c.at, now.to.line) > 3))
                    return false;
            seen += ours;
        }
        return seen && seen == size_t(std::count_if(cut.begin(), cut.end(), host.exists));
    }
    void clear_left(const View &v) {
        for (size_t i = 0; i < left.size();) {
            for (const Chain &t : v.trains)
                for (const Car &c : t)
                    if (holds(left[i].cars, c.id))
                        left[i].at = c.at;
            if (apart(left[i].at, v.player) < 400) {
                ++i;
                continue;
            }
            left[i].whole ? more.scrap(left[i].cars) : host.remove(left[i].cars);
            left.erase(left.begin() + long(i));
        }
    }
    void end() {
        cut.clear();
        phase = Phase::OFF;
        host.mark(nullptr, "");
    }
};

}  // namespace freight
