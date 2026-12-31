// The timetable that the player drives: what the driver's office offers, the train that goes to a depot track for them, and how
// well they keep to it. Included by timetable_game.hpp, inside namespace scheduled. Never waits either.

std::string in_minutes(float minutes) {
    const int m = int(std::lround(minutes));
    return m < 1 ? "in less than a minute" : "in " + std::to_string(m) + " min";
}
std::string how_far(const std::vector<timetable::P> &points) {
    const Vec3 here = coords(player);
    float least = 1e9f;
    Vec3 to;
    for (timetable::P p : points)
        if (const Vec3 d = Vec3{p.x, p.y, p.z} - here; flat(d) < least)
            least = flat(d), to = d;
    return std::to_string(int(least)) + " m " + compass(to);
}
constexpr const char *yard_name = "Balsero Railyard";
// Where the driver of a metro train hands over to the player. The metro stops right beside the airport's own station.
constexpr timetable::P swap_at{-1575, -220, 3};
// The receiving track of the yard: the place in freight.h, 8 m clear of its switches. Main line trains come there when no depot track is marked.
const std::vector<Vec3> receiving_track{
    {-2125.9f, 983.6f, 3.5f}, {-2129.8f, 977.8f, 3.5f}, {-2136.6f, 965.5f, 3}, {-2142.0f, 952.6f, 3}, {-2146.3f, 939.3f, 3}, {-2150.2f, 925.9f, 3},
    {-2153.5f, 912.3f, 3}, {-2156.6f, 898.6f, 3},  {-2159.4f, 884.9f, 3},  {-2161.5f, 871.1f, 3}, {-2162.5f, 857.1f, 3}, {-2162.0f, 843.1f, 3},
    {-2160.6f, 829.2f, 3}, {-2158.5f, 815.4f, 3},  {-2157.4f, 808.5f, 3}};
// Whether a freight job runs: it uses the receiving track too.
bool freight_runs() {
#if __has_include("duty_freight.hpp")
    return ::duty::freight_on;
#else
    return false;
#endif
}
constexpr const char *freight_first = "finish or end your freight job first";
// The tracks that the player marked as depot tracks, or the receiving track. One is taken while anything stands on it, or a train is
// on its way there.
std::vector<timetable::Depot> depots(bool marked_ones = true) {
    std::vector<timetable::Depot> all;
    std::vector<timetable::P> cars;
    std::vector<Section> places;
    if (marked_ones) {
        std::copy_if(sections.begin(), sections.end(), std::back_inserter(places), [](const Section &q) { return q.mode == DEPOT && q.points.size() > 1; });
    } else {
        places.emplace_back();
        places.back().points = receiving_track;
    }
    for (const Section &q : places) {
            if (all.empty()) {
                cars = others(coords(player));
                for (const Real &r : reals)
                    for (Entity e : r.cars)
                        if (exists(e)) {
                            const Vec3 at = coords(e);
                            cars.push_back({at.x, at.y, at.z});
                        }
            }
            timetable::Depot d;
            const Vec3 middle = q.points[q.points.size() / 2];
            const bool yard = middle.x > -2320 && middle.x < -1840 && middle.y > 390 && middle.y < 1030;
            d.name = (marked_ones ? "depot track " + std::to_string(q.number) : std::string("the receiving track")) + (yard ? std::string(" at ") + yard_name : "");
            for (Vec3 p : q.points)
                d.points.push_back({p.x, p.y, p.z});
            d.taken = (!marked_ones && freight_runs()) || std::any_of(cars.begin(), cars.end(), [&](timetable::P c) { return timetable::aside_of(c, d.points) < 2.2f; }) ||
                      std::any_of(fleet.trains.begin(), fleet.trains.end(), [&](const timetable::Train &t) {
                          return t.depot == d.name && (t.mode == timetable::Mode::to_depot || t.mode == timetable::Mode::waits ||
                                                       (t.mode == timetable::Mode::to_line && t.off_time < 60));
                      });
            all.push_back(std::move(d));
        }
    return all;
}
std::vector<timetable::P> depot_points(const std::string &name) {
    for (bool marked_ones : {true, false})
        for (timetable::Depot &d : depots(marked_ones))
            if (d.name == name)
                return std::move(d.points);
    return {};
}
std::string to_depot_track(const std::string &name) {
    const std::vector<timetable::P> at = depot_points(name);
    return at.empty() ? name : name + ", " + how_far(at);
}
// Marked tracks come first. The receiving track is for when there is none, or all are taken.
timetable::Taken find_train(size_t line, bool really) {
    timetable::Taken t;
    for (bool marked_ones : {true, false}) {
        const std::vector<timetable::Depot> all = depots(marked_ones);
        t = really ? fleet.take(int(line), all_rails(), all, barred_at, swap_at) : fleet.look(int(line), all_rails(), all, barred_at, swap_at);
        if (t.good || fleet.lines[line].type != timetable::Type::main)
            return t;
    }
    if (fleet.lines[line].there())
        t.says = depots(false)[0].taken ? "something stands on the receiving track at " + std::string(yard_name) + ". Move it, or mark another track there as depot track"
                                        : "no train can get to " + std::string(yard_name) + " now. Its track has to be on, and a train on its way. Try again in a few minutes";
    return t;
}

// ---- the office

struct Look {
    timetable::Taken t;
    double at = -1e9;
};
std::vector<Look> looks;  // one for each line. Finding the way to a depot track takes a while, so only one is made anew at a time
void forget_looks() {
    for (Look &l : looks)
        l.at = std::min(l.at, seconds - 9);
}
[[maybe_unused]] void look_again() {
    looks.resize(fleet.lines.size());
    const auto oldest = std::min_element(looks.begin(), looks.end(), [](const Look &a, const Look &b) { return a.at < b.at; });
    if (oldest != looks.end() && seconds - oldest->at > 8)
        *oldest = {find_train(size_t(oldest - looks.begin()), false), seconds};
}
[[maybe_unused]] std::string why_none(bool own_track_on) {
    return !own_track_on         ? "turn on Own track first, then there are trains for the timetables"
           : !rail_signals::on   ? "turn on the signals first, then there are trains for the timetables"
           : !wanted             ? "turn on Timetable trains first, on the page Trains"
           : !usable || broken   ? "trains of our own are off after a failed step. Restart the game"
           : !begun              ? "the trains are still being set out on their lines. Try again in half a minute"
                                 : "";
}
[[maybe_unused]] bool take(const std::string &id, bool own_track_on, std::string &why) {
    if (why = why_none(own_track_on); !why.empty())
        return false;
    if (!mine.train.empty())
        return why = "give back your timetable " + mine.route.name + " first", false;
    size_t line = 0;
    while (line < fleet.lines.size() && fleet.lines[line].id != id)
        ++line;
    if (line == fleet.lines.size())
        return why = "there is no such timetable", false;
    if (freight_runs())
        return why = freight_first, false;
    const timetable::Taken t = find_train(line, true);
    looks.clear();
    if (!t.good)
        return why = t.says, false;
    mine = {};
    for (const timetable::Train &o : fleet.trains)
        if (o.wanted && o.line == int(line))
            mine.train = o.id, mine.route = fleet.base(o);
    mine.line = int(line);
    logf("timetable: the player takes %s, train %s, to %s, %.1f min", id.c_str(), mine.train.c_str(), t.depot.empty() ? t.station.c_str() : t.depot.c_str(), double(t.minutes));
    return true;
}
// Where the train is that the player took, for the office's "Your train is on ..."
[[maybe_unused]] std::string where_mine() {
    const timetable::Train *t = mine.train.empty() || mine.boarded ? nullptr : fleet.find(mine.train);
    if (!t)
        return {};
    if (t->mode == timetable::Mode::waits)
        return to_depot_track(t->depot);
    if (t->mode == timetable::Mode::to_depot)
        return "its way to " + to_depot_track(t->depot) + ", and is there " + in_minutes((t->off.round - t->off_time) / 60);
    if (t->board_at < 0)
        return {};
    const timetable::Stop &s = fleet.line_of(*t).stops[size_t(t->board_at)];
    return "its line. Take over from the driver at " + s.name + ", " + how_far({s.at}) + ", " + in_minutes(fleet.until(*t, t->board_at) / 60);
}
void drop_mine() {
    mine = {};
    show_collect();
}
// Where the train is that the player is to collect, for the small map. False if there is none.
bool to_collect(Vec3 &at) {
    timetable::Train *t = mine.train.empty() || mine.boarded ? nullptr : fleet.find(mine.train);
    if (!t)
        return false;
    for (const Real &r : reals)
        if (!r.going && r.train >= 0 && fleet.trains[size_t(r.train)].id == mine.train && !r.cars.empty() && exists(r.cars[0]))
            return at = coords(r.cars[0]), true;
    const train_state::State s = fleet.state(*t);
    return at = {s.x, s.y, s.z}, true;
}
// The same on the game's map, and the place where the player gets it. The script off_the_rails_stations draws both.
void show_collect() {
    static bool shown = false;
    Vec3 at;
    if (!to_collect(at)) {
        if (std::exchange(shown, false))
            tell_map("{\"name\":\"off_the_rails:collect\",\"payload\":{\"show\":false}}");
        return;
    }
    shown = true;
    const timetable::Train &t = *fleet.find(mine.train);
    std::string name = "Collect your train here";
    timetable::P place;
    if (t.mode == timetable::Mode::clock) {
        place = fleet.line_of(t).stops[size_t(std::max(t.board_at, 0))].at;
    } else {
        const timetable::Leg &g = t.off.legs[0];
        place = t.off.place(0, g.length() - t.off.train() / 2).at;
    }
    char text[300];
    snprintf(text, sizeof text, "{\"name\":\"off_the_rails:collect\",\"payload\":{\"show\":true,\"x\":%.1f,\"y\":%.1f,\"place_x\":%.1f,\"place_y\":%.1f,\"name\":\"%s\"}}",
             double(at.x), double(at.y), double(place.x), double(place.y), name.c_str());
    tell_map(text);
}
void give_mine_back() {
    if (timetable::Train *t = mine.train.empty() ? nullptr : fleet.find(mine.train)) {
        logf("timetable: %s is given back", mine.train.c_str());
        if (mine.boarded && !mine.cars.empty())
            returned.push_back({mine.train, mine.cars, mine.leg, mine.sign, mine.first, mine.last});
        else
            fleet.release(*t);
    }
    looks.clear(), drop_mine();
}

// ---- a driver takes it back

// The track under a car, the way to another place.
timetable::Fleet::End end_at(Vec3 at, Vec3 out, Vec3 in) {
    const auto on = [&](Vec3 way) {
        const Spot s = closest(at, way);
        return s.aside < 3 ? s : Spot{};
    };
    const Spot a = on(out), b = on(in);
    return {a.back, a.front, b.back, b.front, {at.x, at.y, at.z}};
}
// `second` and `before_last` are the cars next to those two, for the way it stands in a curve.
bool send_back(timetable::Train &t, Vec3 first, Vec3 second, Vec3 before_last, Vec3 last, int like) {
    if (fleet.drive_on(t, {first.x, first.y, first.z}, {last.x, last.y, last.z}, like))
        return true;
    const auto first_ = end_at(first, first - second, second - first), last_ = end_at(last, last - before_last, before_last - last);
    return fleet.drive_back(t, all_rails(), first_, last_, barred_at);
}
// One that waited on a depot track for a player who does not want it any more.
bool leave_depot(timetable::Train &t) {
    const timetable::Line &l = fleet.line_of(t);
    const auto car = [&](int i) {
        const timetable::P p = l.place(t.spot.leg, t.spot.s - (float(l.backs ? l.kind.cars - 1 - i : i) + .5f) * l.kind.car).at;
        return Vec3{p.x, p.y, p.z};
    };
    return send_back(t, car(0), car(1), car(l.kind.cars - 2), car(l.kind.cars - 1), 0);
}
// What the player brought: the same cars, on track that leads to the line. If not, they stay where they are, and another train
// takes its place in the timetable later on.
void take_back(bool run) {
    static double last = 0;
    if (seconds - last < 1 && seconds >= last)
        return;
    last = seconds;
    for (size_t i = returned.size(); i--;) {
        Returned &b = returned[i];
        timetable::Train *const t = fleet.find(b.train);
        const auto done = [&](const char *why) {
            if (why) {
                logf("timetable: no driver takes %s back: %s", b.train.c_str(), why);
                if (t)
                    fleet.release(*t);
            }
            returned.erase(returned.begin() + long(i));
        };
        if (!t || !run) {
            done("the timetable is off");
            continue;
        }
        const bool all = std::all_of(b.cars.begin(), b.cars.end(), exists);
        const bool none_left = std::none_of(b.cars.begin(), b.cars.end(), exists);
        if (!all && !none_left) {
            done("a part of it is gone");
            continue;
        }
        if (all) {
            const Entity in = entity(GET_VEHICLE_PED_IS_USING, {player.a, player.b, 0});
            b.first = coords(b.cars.front()), b.last = coords(b.cars.back());
            if ((in && among(b.cars, in)) || (rail_signals::driven_train && among(b.cars, rail_signals::driven_train)) || std::fabs(number(GET_ENTITY_SPEED, b.cars[0])) > .3f) {
                b.out = b.since = 0;
                continue;
            }
            if (!b.out)
                b.out = seconds;
            if (seconds - b.out < 4)
                continue;
            if (const std::vector<Entity> now = consist_of(b.cars[0]).cars; now.size() != b.cars.size() || !std::all_of(now.begin(), now.end(), [&](Entity e) { return among(b.cars, e); })) {
                done("other cars are coupled to it now");
                say("your timetable is given back. The train has other cars now, so it stays yours", 9000);
                continue;
            }
        }
        if (!b.since)
            b.since = seconds;
        const size_t n = b.cars.size();
        const Vec3 second = all ? coords(b.cars[1]) : b.last, before = all ? coords(b.cars[n - 2]) : b.first;
        if (n != size_t(fleet.base(*t).kind.cars) || !send_back(*t, b.first, second, before, b.last, b.like)) {
            if (seconds - b.since > 240) {  // another train may be right there for a while
                done("there is no free way from there to its line");
                say("no driver can take your train back from there, so it stays yours. Another one runs on its line", 9000);
            }
            continue;
        }
        logf("timetable: a driver takes %s back at %.0f %.0f, %s, %.0f s late", t->id.c_str(), double(b.first.x), double(b.first.y),
             t->mode == timetable::Mode::clock ? "on its line" : ("over " + std::to_string(int(t->off.legs[0].length())) + " m to its line").c_str(), double(t->late));
        const auto ours = [&](Entity e) { return among(b.cars, e); };
        used_cars.erase(std::remove_if(used_cars.begin(), used_cars.end(), ours), used_cars.end());
        spawned_cars.erase(std::remove_if(spawned_cars.begin(), spawned_cars.end(), ours), spawned_cars.end());
        depot::hand_over({b.cars[0].a, b.cars[0].b}, b.first.x, b.first.y, b.first.z);
        if (all) {
            Real r;
            const timetable::Line &l = fleet.line_of(*t);
            r.train = int(t - fleet.trains.data()), r.cars = b.cars, r.since = seconds - 2, r.s = r.was = t->spot.s, r.mode = t->mode, r.sign = b.sign;
            // Which end goes first now?
            float a = 0, z = 0;
            l.on(t->spot.leg, {b.first.x, b.first.y, b.first.z}, a), l.on(t->spot.leg, {b.last.x, b.last.y, b.last.z}, z);
            const float d = l.ring ? std::remainder(a - z, l.legs[0].length()) : a - z;
            r.turned = d < 0, r.swapped = r.turned != ((t->spot.leg % 2 == 1) != l.backs);
            t->real = true;
            call(SET_TRAIN_STOPS_FOR_STATIONS, {b.cars[0].a, b.cars[0].b, 0});
            reals.push_back(std::move(r));
        }
        say("a driver has taken your train back and drives it on", 7000);
        done(nullptr);
    }
}

#if __has_include("duty.hpp")
int rank_for(const timetable::Line &l) {
    for (const Kind &k : kinds)
        if (k.name == l.kind.name && !k.cars.empty())
            return career::rank_to_get(k.name, k.cars[0], k.cars.size());
    return 0;
}
// What the office's list says of a timetable besides its name. `t` is the train that would come, or that the player has.
void describe(::duty::Offer &o, const timetable::Plan &p, const timetable::Line *l, int cars, bool freight) {
    const bool main = p.type == timetable::Type::main;
    o.service = main ? "Passenger, main line" : p.type == timetable::Type::metro ? "Passenger, metro" : "Passenger, Metro Mover";
    size_t stations = 0;
    for (const std::vector<timetable::Call> *calls : {&p.there, &p.back})
        for (const timetable::Call &c : *calls)
            o.route += (o.route.empty() ? "" : calls == &p.back && &c == &calls->front() ? ", and back: " : ", ") + std::string(c.name), ++stations;
    if (p.back.empty())
        o.route += ", " + std::string(p.there[0].name);
    const timetable::Call *closest_ = &p.there[0];
    for (const timetable::Call &c : p.there)
        if (std::hypot(c.x - swap_at.x, c.y - swap_at.y) < std::hypot(closest_->x - swap_at.x, closest_->y - swap_at.y))
            closest_ = &c;
    o.collect = main ? yard_name : closest_->name;
    o.takes = std::to_string(stations) + " stops";
    if (l && l->there())
        o.takes = "about " + std::to_string(int(std::lround(l->round / 60))) + " min, " + o.takes, o.train = cars_text(*l, cars, freight);
    o.pays = "up to " + std::to_string(int(career::per_timetable)) + " XP for being on time, and pay for each stop";
}
void offer_duties() {
    const auto own_on = [] { return all_on || !chosen_on.empty(); };
    ::duty::offers = [own_on] {
        std::vector<::duty::Offer> all;
        const std::string none_ = why_none(own_on());
        if (!none_.empty()) {
            for (const timetable::Plan &p : timetable::plans()) {
                all.push_back({p.id, p.name, "", "", p.type == timetable::Type::main ? career::rank_to_drive(career::amloco) : 0, false, none_});
                describe(all.back(), p, nullptr, 0, false);
            }
            return all;
        }
        static bool freight_ran = false;  // what was found meanwhile had no receiving track
        if (std::exchange(freight_ran, freight_runs()) && !freight_ran)
            forget_looks();
        if (mine.train.empty())
            look_again();
        looks.resize(fleet.lines.size());
        for (size_t i = 0; i < fleet.lines.size(); ++i) {
            const timetable::Line &l = fleet.lines[i];
            const timetable::Taken &t = looks[i].t;
            ::duty::Offer o{l.id, l.name, "", "", rank_for(l), l.there(), l.there() ? "" : "this line cannot run: " + l.why};
            const timetable::Train *const has = int(i) == mine.line ? fleet.find(mine.train) : nullptr;
            describe(o, timetable::plans()[i], &l, has ? has->cars : t.cars, has ? has->freight : t.freight);
            if (int(i) == mine.line)
                o.depot = where_mine();
            else if (l.there() && freight_runs())
                o.free = false, o.why_not = freight_first;
            else if (t.good && mine.train.empty())
                o.leaves = in_minutes(t.minutes - float(seconds - looks[i].at) / 60), o.depot = t.depot.empty() ? "its line. Take over from the driver at " + t.station + " " + o.leaves : "its way to " + t.depot + ", and is there " + o.leaves;
            else if (l.there() && looks[i].at > 0 && mine.train.empty())
                o.free = false, o.why_not = t.says;
            all.push_back(std::move(o));
        }
        return all;
    };
    ::duty::take = [own_on](const std::string &id, std::string &why) { return take(id, own_on(), why); };
    ::duty::give_back = give_mine_back;
    ::duty::current = [] { return mine.line < 0 ? std::string() : mine.route.id; };
}
void finished(float share) { career::finished(career::TIMETABLE, double(share)); }
#else
void offer_duties() {}
void finished(float) {}
#endif

// ---- driving it

void boarded(const timetable::Train &t, const std::vector<Entity> &cars) {
    mine.route = fleet.base(t);
    mine.boarded = true, mine.cars = cars, mine.duty.start(mine.route);
    const bool depot_ = t.mode == timetable::Mode::waits || t.mode == timetable::Mode::to_depot;
    say("this is your train for " + mine.route.name + ". " + (depot_ ? "Drive to any station of the line. The timetable" : "The timetable") + " starts when you leave your first station", 12000);
}
std::string how_late(double due) {  // `due` seconds are left
    const int late = int(std::lround(-due));
    return late <= 60 ? "on time" : std::to_string(late / 60) + " min " + std::to_string(late % 60) + " s late";
}
// A raised drawbridge is not the driver's fault. What the train loses before one, against the speed that the timetable has
// there, does not count. It may be seen to be up only from close by, so what was lost before that is made good then.
struct {
    double lost = 0, passed = 0, still = 0;
    int bridge = -1;   // the one it comes to, or just crossed
    bool counts = false, done = false, told = false;
} held_up;
void mind_drawbridges(float dt) {
    constexpr float from = 800;
    float least = 1e9f;
    int next = -1;
    for (size_t i = 0; i < rail_signals::drawbridges.size(); ++i) {
        const auto &d = rail_signals::drawbridges[i];
        if (!d.proven && d.state != rail_signals::Drawbridge::up)
            continue;
        for (Entity e : mine.cars)
            if (const Vec3 to = coords(e) - d.at; flat(to) < least && std::fabs(to.z) < 25)
                least = flat(to), next = int(i);
    }
    if (next < 0 || least > from)
        return void(held_up = {});
    if (next != held_up.bridge)
        held_up = {}, held_up.bridge = next;
    if (held_up.done)
        return;
    const auto &d = rail_signals::drawbridges[size_t(next)];
    const float fast = std::fabs(number(GET_ENTITY_SPEED, mine.cars[0]));
    int leg = 0;
    float s = 0;
    const Vec3 a = coords(mine.cars.front()), b = coords(mine.cars.back());
    if (mine.route.under({a.x, a.y, a.z}, {b.x, b.y, b.z}, mine.leg, leg, s))
        mine.leg = leg;
    else
        return;
    const float usual = mine.route.spot(mine.route.second(leg, s)).speed;
    if (least < d.half + 5 && !held_up.passed)
        held_up.passed = run_time;
    const bool up = d.state == rail_signals::Drawbridge::up, down = d.state == rail_signals::Drawbridge::down;
    held_up.still = down && fast < .5f ? held_up.still + dt : 0;
    held_up.counts |= up || (!down && !held_up.passed && fast < .5f && usual > 5 && least < 400 && mine.at < 0);
    // Over it and up to speed again, or it could go on and does not.
    if (held_up.passed && (!held_up.counts || fast > usual * .8f || run_time - held_up.passed > 60))
        return void(held_up.done = true);
    if (mine.at < 0 && usual > 1 && held_up.still < 20)
        held_up.lost += dt * (1 - std::min(1.f, fast / usual));
    if (!held_up.counts)
        return;
    mine.duty.excuse(std::exchange(held_up.lost, 0));
    if (up && fast < .5f && !std::exchange(held_up.told, true))
        say("the drawbridge is up. The time you wait for it does not count", 9000), logf("timetable: the player waits for the drawbridge at %.0f %.0f", double(d.at.x), double(d.at.y));
}
// The station that the player's train stands at: the next one, or one of the two after it. The first can be any.
int station_here() {
    const std::vector<timetable::Stop> &stops = mine.route.stops;
    const auto away = [&](const timetable::Stop &s) {
        float least = 1e9f;
        for (Entity e : mine.cars)
            if (exists(e))
                if (const Vec3 d = coords(e) - Vec3{s.at.x, s.at.y, s.at.z}; std::fabs(d.z) < 7)
                    least = std::min(least, flat(d));
        return least;
    };
    constexpr float reach = 16;  // half a car, and a little. The platform next to it counts too
    const int many = int(stops.size()), next = mine.duty.station();
    if (next >= 0) {
        for (int i = 0; i < std::min(3, many); ++i)
            if (away(stops[size_t((next + i) % many)]) < reach)
                return (next + i) % many;
        return -1;
    }
    int best = -1;
    float least = reach;
    for (int i = 0; i < many; ++i)
        if (const float d = away(stops[size_t(i)]); d < least)
            least = d, best = i;
    return best;
}
void follow_mine(Vec3 here, bool run) {
    if (static double last = 0; seconds - last > 2 || seconds < last)
        last = seconds, show_collect();
    if (mine.train.empty())
        return;
    if (!mine.boarded) {
        timetable::Train *t = fleet.find(mine.train);
        if (!t || !run) {
            give_mine_back();
            return say("the timetable trains are off, so your timetable is given back", 9000);
        }
        const bool there = t->mode == timetable::Mode::waits || (t->board_at >= 0 && t->spot.stands && t->spot.next == t->board_at);
        if (there && !mine.told)
            say(t->mode == timetable::Mode::waits ? "your train waits for you on " + to_depot_track(t->depot)
                                                  : "your train is at " + fleet.line_of(*t).stops[size_t(t->board_at)].name + " now. Take over from the driver", 12000);
        if (!there && mine.told)
            say("your train has left without you. It comes round again " + in_minutes(fleet.until(*t, t->board_at) / 60), 9000);
        mine.told = there;
        return;
    }
    const auto lead = std::find_if(mine.cars.begin(), mine.cars.end(), exists);
    static double there = 0;
    if (lead == mine.cars.end()) {
        // The game drops it when the player goes away, and the mod puts it back when they come. Those are other cars to the game.
        for (Entity e : spawned_cars)
            if (exists(e) && length(coords(e) - mine.first) < 4)
                if (std::vector<Entity> now = consist_of(e).cars; now.size() == mine.cars.size())
                    return void(mine.cars = std::move(now));
        if (length(coords(player) - mine.first) > 200)
            there = seconds;
        if (seconds - there < 20 && seconds >= there)
            return;
    } else {
        there = seconds;
    }
    if (lead == mine.cars.end()) {
        give_mine_back();
        return say("your train is gone, so its timetable is given back", 9000);
    }
    (void)here;
    if (std::all_of(mine.cars.begin(), mine.cars.end(), exists)) {
        mine.first = coords(mine.cars.front()), mine.last = coords(mine.cars.back());
        static double was = 0;
        const float dt = std::clamp(float(run_time - was), 0.f, 1.f);
        was = run_time;
        if (mine.duty.station() >= 0)
            mind_drawbridges(dt);
    }
    const float fast = std::fabs(number(GET_ENTITY_SPEED, *lead));
    timetable::Duty &d = mine.duty;
    const auto name = [&](int stop) { return mine.route.stops[size_t(stop)].name; };
    if (fast > 1.5f) {
        if (mine.at >= 0 && d.station() < 0) {
            d.leaves(mine.at, run_time), mine.leg = mine.route.stops[size_t(mine.at)].leg;
            say("the timetable has started. Next is " + name(d.station()) + ", " + in_minutes(float(d.due(run_time)) / 60), 9000);
        }
        mine.at = -1, mine.stood = 0;
        return;
    }
    if (fast > .3f || mine.at >= 0)
        return;
    if (!mine.stood)
        mine.stood = run_time;
    if (run_time - mine.stood < 2)
        return;  // it stands
    const int at = station_here();
    if (at < 0)
        return;
    mine.at = at, mine.leg = mine.route.stops[size_t(at)].leg;
    if (d.station() < 0)
        return say(name(at) + ": the timetable starts when you leave", 9000);
    // Measured by the station it is at, which may be one after the next.
    const std::string late = how_late(d.due_at(at, mine.stood));
    const bool done = d.reaches(at, mine.stood);
    logf("timetable: the player is at %s, %s, %.0f%% on time so far", name(at).c_str(), late.c_str(), double(d.share() * 100));
    if (!done)
        return say(name(at) + ": " + late + ". Next is " + name(d.station()) + ", " + in_minutes(float(d.due(run_time)) / 60), 9000);
    const float share = d.share();
    say("you drove the whole timetable " + mine.route.name + ". " + std::to_string(int(std::lround(share * 100))) + "% of the stations were on time. Get out, and a driver takes the train on", 14000);
    finished(share);
    give_mine_back();
}
// The next station of the timetable, for the driving display and the marks on the map. False when there is none.
bool next_station(Vec3 &at, std::string &name) {
    if (!mine.boarded || mine.duty.station() < 0)
        return false;
    const timetable::Stop &s = mine.route.stops[size_t(mine.duty.station())];
    at = {s.at.x, s.at.y, s.at.z}, name = s.name;
    return true;
}
