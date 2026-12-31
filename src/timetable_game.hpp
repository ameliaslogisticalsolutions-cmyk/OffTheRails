// The timetable in the game. Included by depot.cpp inside its unnamed namespace, before draw_map(); timetable.hpp has to be
// included at the top of that file. Everything here runs on depot.cpp's fiber and never waits, because the player may be driving.
//
// A train that comes within reach of the player is asked for a little at a time: its models, the train itself, then its cars once
// the game has made them. From then on it gets its speed from the timetable. When it is far away again it is deleted.
namespace scheduled {

constexpr float room = 200;  // no other train that close before or behind the place where one is made
bool wanted = false;         // the row in the menu
bool begun = false;
timetable::Fleet fleet;
double run_time = 0;  // seconds, without those the game was paused
double since_build = 1e9, since_choose = 0, since_log = 0, tried_at = -1e9;
size_t built_of = 0;
int made = 0, failed = 0;

struct Real {
    int train = -1;
    std::vector<Entity> cars;  // from the first, as the game has them
    int sign = 0;              // 1 if a speed above zero goes the way the first car faces, -1 if not, 0 not known yet
    float s = 0;               // of its nose
    float was = 0;
    float asked = 0;
    double since = 0;
    bool going = false;        // to be deleted
    double going_since = 0;
    double to_own = 0;         // when it is to be put on track of our own. The game itself only makes trains on its own
    timetable::Mode mode = timetable::Mode::clock;
    bool turned = false;       // its first car is the last one on its way
    bool swapped = false;      // that is not as the line has it, because the player brought it back the other way round
    // The game has no train with those cars, so it is put together from one that it has. It stands still until that is done.
    enum Shaping { ready, cut, wants_engine, engine_comes, coupling } shaping = ready;
    double shaped_since = 0;   // the step before, or 0
    Entity engine;             // the freight locomotive that goes before the cars
    timetable::Place place;    // where it goes
    double engine_to_own = 0;  // as to_own, for that one
};
std::vector<Real> reals;

// One at a time.
struct Making {
    enum Step { nothing, models, waits } step = nothing;
    int train = -1;
    double since = 0;
    std::vector<uint64_t> need;
    std::vector<Car> before;
    Vec3 at;
    bool own = false;
    bool engine = false;       // only a freight locomotive, for a train of ours that is there already
    std::vector<Entity> engines_before;  // that stood around its place
    double look_in = 0;
} making;

PlaceLook look;  // for the locomotive of a train of ours
// True once for each look, with the freight locomotives that are there.
bool looked(std::vector<Entity> &engines);

// The timetable that the player drives, from the moment they take it.
struct Mine {
    std::string train;          // of the fleet, or empty
    int line = -1;
    bool boarded = false, told = false;
    std::vector<Entity> cars;
    double stood = 0;           // since when it stands at a station
    int at = -1;                // that station, once it counts
    timetable::Line route;      // a copy, since the fleet can start again
    timetable::Duty duty;
    Vec3 first, last;           // where the first and the last car were when they were last there
    int leg = 0, sign = 0;
} mine;
// A train that the player had and gives back. A driver takes it on as soon as the player is out of it.
struct Returned {
    std::string train;
    std::vector<Entity> cars;
    int like = 0;               // the leg of its line that they drove it on
    int sign = 0;
    Vec3 first, last;           // where these two cars were when they were last there
    double out = 0, since = 0;  // since when the player is out of it, and since when it is looked for a way
};
std::vector<Returned> returned;
void boarded(const timetable::Train &t, const std::vector<Entity> &cars);
void drop_mine();
void show_collect();
void forget_looks();
std::pair<int, bool> deal(const timetable::Train &t);

const timetable::Track &rails() {
    static const timetable::Track t{
        [](uint32_t id, timetable::P &at) {
            const auto p = track.find(id);
            if (p == track.end())
                return false;
            at = {p->second.at.x, p->second.at.y, p->second.at.z};
            return true;
        },
        // Only the game's own switches: the lines run on its track.
        [](uint32_t back, uint32_t here, std::vector<uint32_t> &on) {
            const auto p = track.find(here), b = track.find(back);
            if (p == track.end() || b == track.end())
                return;
            const Vec3 in = p->second.at - b->second.at;
            if (const auto j = junctions.find(here); j != junctions.end()) {
                for (const Way &w : j->second.ways)
                    if (w.from == back)
                        for (uint32_t to : w.to)
                            if (const auto n = track.find(to); n != track.end() && dot(in, n->second.at - p->second.at) > 0)
                                on.push_back(to);
                if (!on.empty())
                    return;
            }
            float best = 0;
            uint32_t next = none;
            for (uint32_t to : p->second.next)
                if (const auto n = track.find(to); to != back && n != track.end()) {
                    const Vec3 d = n->second.at - p->second.at;
                    if (const float straight = dot(in, d) / std::max(flat(in) * flat(d), .01f); straight > best)
                        best = straight, next = to;
                }
            if (next != none)
                on.push_back(next);
        }};
    return t;
}
// All track, that of the player's own lines too. For the way to a depot track.
const timetable::Track &all_rails() {
    static const timetable::Track t{rails().at, [](uint32_t back, uint32_t here, std::vector<uint32_t> &on) {
        depot::ways_on(back, here, on);
        for (const Join &j : joins)
            if (j.at == here)  // a switch that is not there, or that we cannot set, only leads along the main line
                if (const OwnLine *l = own_line(j.own); !l || !l->there || j.odd) {
                    on.erase(std::remove(on.begin(), on.end(), j.own), on.end());
                    if (back == j.own)
                        on.clear();
                }
    }, [](uint32_t from, uint32_t to) {
        return !is_own(from) && !is_own(to)                    ? speed_limits::Point::LINE
               : running_lines.count(yards::step(from, to)) ? speed_limits::Point::SIDE
                                                               : speed_limits::Point::YARD;
    }};
    return t;
}
bool barred_at(uint32_t id) {
    const auto p = track.find(id);
    return p != track.end() && depot::barred({p->second.at.x, p->second.at.y, p->second.at.z});
}
std::vector<timetable::Halt> halts() {
    std::vector<timetable::Halt> all;
    const uintptr_t list = peek<uintptr_t>(peek<uintptr_t>(place(track_data)) + 8), items = list ? peek<uintptr_t>(list) : 0;
    const uint16_t count = items ? peek<uint16_t>(list + 8) : 0;
    for (uint32_t i = 0; i < count && i < 500; ++i) {
        float f[6];
        if (!peek(items + i * 0x40, f, sizeof f) || std::hypot(f[4], f[5]) < .5f)
            continue;
        timetable::Halt h{{f[0], f[1], f[2]}, f[4], f[5]};
        timetable::on_track(h, [](const auto &piece) {
            for (const auto &[id, p] : track)
                if (!is_own(id))
                    for (uint32_t to : p.next)
                        piece(id, to);
        }, rails());
        all.push_back(h);
    }
    return all;
}
void build() {
    const auto start = std::chrono::steady_clock::now();
    const std::vector<timetable::Halt> at = halts();
    std::vector<timetable::Line> lines;
    size_t there = 0;
    for (const timetable::Plan &p : timetable::plans()) {
        lines.push_back(timetable::build(p, rails(), at));
        there += lines.back().there();
        const timetable::Line &l = lines.back();
        if (first_time("timetable " + l.id + l.why))
            logf("timetable: %s, %s, %d trains, one every %.1f min", l.id.c_str(), l.there() ? "ready" : l.why.c_str(), l.trains, double(l.every() / 60));
    }
    // Not under trains that are there, or the player's timetable: a new start gives all of them other numbers.
    if (there && reals.empty() && making.step == Making::nothing && mine.train.empty() && (!begun || there != size_t(std::count_if(fleet.lines.begin(), fleet.lines.end(), [](const auto &l) { return l.there(); })))) {
        fleet.deal = deal;
        fleet.start(std::move(lines));
        begun = true;
    }
    logf("timetable: %zu of %zu lines, %zu trains, worked out in %.1f ms", there, timetable::plans().size(), fleet.trains.size(),
         std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
}

bool is_ours(Entity e) {  // also asked by those who hide parked cars
    return std::any_of(reals.begin(), reals.end(), [&](const Real &r) { return among(r.cars, e) || r.engine == e; });
}
// Where every other rail car is that the mod knows of.
std::vector<timetable::P> others(Vec3 here) {
    std::vector<timetable::P> all;
    const auto add = [&](Entity e) {
        if (exists(e) && !is_ours(e)) {
            const Vec3 at = coords(e);
            all.push_back({at.x, at.y, at.z});
        }
    };
    for (const auto &[id, t] : rail_signals::trains)
        for (Entity e : t.cars)
            add(e);
    for (Entity e : used_cars)
        add(e);
#if __has_include("kept_trains.hpp")
    // Trains and cars that the player left, there or only remembered.
    static std::vector<train_state::State> left;
    static double asked = -1e9;
    if (seconds - asked > 1 || seconds < asked)
        asked = seconds, left.clear(), keep::occupied(left);
    for (const train_state::State &s : left)
        for (const train_state::CarOf &c : s.cars)
            if (c.placed())
                all.push_back({c.x, c.y, c.z});
#endif
    (void)here;
    return all;
}
bool region_there(uint32_t id) {
    if (is_own(id)) {
        const OwnLine *l = own_line(id);
        return l && l->there;
    }
    return peek<uintptr_t>(region_slot(id & 0xFFFF)) != 0;
}
Join *join_at(uint32_t id) {
    for (Join &j : joins)
        if (j.at == id)
            return &j;
    return nullptr;
}
// Whether one of our switches is right for a train that goes on from it that way. From the main line it always is.
bool right_for(const Join &j, uint32_t back, uint32_t to) { return back == j.own || to == j.own ? j.on : back == j.main || !j.on; }
// Lines of our own are made anew now and then, and their points have other numbers then. True if all are known.
bool same_points(timetable::Line &l) {
    bool all = true;
    for (timetable::Leg &g : l.legs)
        for (size_t i = 0; i < g.ids.size(); ++i) {
            const auto is_there = [&](const Point &p) { return length(p.at - Vec3{g.points[i].x, g.points[i].y, g.points[i].z}) < .6f; };
            if (const auto p = track.find(g.ids[i]); p != track.end() && is_there(p->second))
                continue;
            uint32_t now = none;
            for (const auto &[id, p] : track)
                if (is_there(p)) {
                    now = id;
                    break;
                }
            all &= now != none;
            if (now != none)
                g.ids[i] = now;
        }
    return all;
}

// The points before a nose, with the metres to each.
template <class F> void each_ahead(const timetable::Line &l, int leg, float s, float reach, const F &f) {
    uint32_t last = none, before = none;
    for (float d = 0; d < reach; d += 1) {  // the shortest piece of the game's track is 1.9 m
        if (!l.ring && s + d > l.legs[size_t(leg)].length())
            return;
        const timetable::Place p = l.place(leg, s + d);
        if (p.front != last) {
            if (last != none && !f(before, last, p.front, d))
                return;
            before = p.back, last = p.front;
        }
    }
}
// Which of our trains has a switch: the one that came first, until its last car is past. Two of them would else change it for each other.
struct Kept {
    int train;
    double at;
    bool own = false;  // set to our own track for it
};
std::unordered_map<uint32_t, Kept> kept;
bool keep(uint32_t junction, int train) {
    const auto [k, fresh] = kept.try_emplace(junction, Kept{train, seconds});
    if (!fresh && k->second.train != train && seconds - k->second.at < 2)
        return false;
    k->second.train = train, k->second.at = seconds;
    return true;
}
// One of our switches that is set to our track for a train of the timetable. tend_track() leaves it alone meanwhile.
bool holds_join(uint32_t at) {
    const auto k = kept.find(at);
    return k != kept.end() && k->second.own && seconds - k->second.at < 2;
}
bool set_join_for(Join &j, uint32_t back, uint32_t to, int train) {
    if (right_for(j, back, to) && !(back == j.own || to == j.own))
        return true;
    const bool own = back == j.own || to == j.own;
    j.want = own;
    if (!own)
        return false;  // back to the main line: tend_track() does that
    if (!set_join(j, true))
        return false;
    j.used = true;  // so that it goes back once the train is past
    kept[j.at] = {train, seconds, true};
    return true;
}

// Sets the switches before it for its line. Gives the metres to one that is not right for it, where it has to wait: the game crashes
// when a train comes to a switch without a way for it.
float set_switches(const timetable::Line &l, int leg, float s, float reach, int train) {
    float stop = 1e9f;
    each_ahead(l, leg, std::max(l.ring ? -1e9f : 0.f, s - l.train() - 15), l.train() + 15, [&](uint32_t, uint32_t under, uint32_t, float) {
        if (junctions.count(under) || join_at(under))
            keep(under, train);
        return true;
    });
    each_ahead(l, leg, s, reach, [&](uint32_t back, uint32_t here, uint32_t to, float d) {
        Join *const ours_ = join_at(here);
        const bool other = (ours_ || junctions.count(here)) && !keep(here, train);
        if (!other && (ours_ ? right_for(*ours_, back, to) : rail_signals::onward(back, here) == to))
            return true;
        const bool players = is_held(here) || up_next.junction == here || std::find(up_next.ids.begin(), up_next.ids.end(), here) != up_next.ids.end();
        bool right = false;
        if (!other && !players && d > 12) {
            const Vec3 at = track[here].at;
            const auto close = [&](timetable::P p) { return std::hypot(p.x - at.x, p.y - at.y) < 60; };
            const std::vector<timetable::P> near_ = others(at);
            if (std::none_of(near_.begin(), near_.end(), close)) {
                if (ours_) {
                    right = set_join_for(*ours_, back, to, train);
                } else if (const auto j = junctions.find(here); j != junctions.end()) {
                    for (const Way &w : j->second.ways)
                        if (w.from == back && (w.to[0] == to || w.to[1] == to))
                            right = set_switch(w, to);
                    right = right && rail_signals::onward(back, here) == to;
                }
            }
        }
        if (first_time("timetable switch " + std::to_string(here) + (right ? "r" : other ? "o" : "w")))
            logf("timetable: switch %08x, %.0f m ahead, %s", here, double(d), right ? "set for our train" : players ? "is the player's, waiting" : other ? "is another train's, waiting" : "is not right, waiting");
        if (right)
            return true;
        stop = d;
        return false;
    });
    return stop;
}

// ---- making one

#include "timetable_cars.hpp"

void give_up(const char *why) {
    if (making.engine)
        return making = {}, tried_at = seconds, engines_failed(why);
    if (making.train >= 0)
        logf("timetable: %s was not made: %s", fleet.trains[size_t(making.train)].id.c_str(), why);
    making = {}, tried_at = seconds, ++failed;
}
bool can_be_made(const timetable::Train &t, Vec3 here, std::string &why) {
    const timetable::Line &l = fleet.line_of(t);
    const float len = l.train(), more = extra(t);  // cars that the game makes and that are taken off again
    const bool parked_ = t.mode == timetable::Mode::waits, pushed = (t.spot.leg % 2 == 1) != l.backs;
    const float back = len + (pushed ? 0 : more), on = pushed ? more : 0;
    for (float d = -back - 30; d < 300 + on; d += d < 60 ? 1.5f : 10.f) {  // pieces of our own track can be that short
        if (!l.ring && (t.spot.s + d < 0 || t.spot.s + d > l.legs[size_t(t.spot.leg)].length()))
            continue;
        const timetable::Place p = l.place(t.spot.leg, t.spot.s + d);
        if (!region_there(p.back) || !region_there(p.front))
            return why = "the game has not loaded that track", false;
        if (!parked_ && d < 60 + on && (junctions.count(p.front) || join_at(p.front)))
            return why = "a switch is too close", false;
    }
    for (timetable::P o : others(here))
        // On a depot track others may stand right beside it.
        for (float d = -back - (parked_ ? 10 : room); d < on + (parked_ ? 12 : room); d += parked_ ? 3 : 15) {
            if (!l.ring && (t.spot.s + d < 0 || t.spot.s + d > l.legs[size_t(t.spot.leg)].length()))
                continue;
            const timetable::P p = l.place(t.spot.leg, t.spot.s + d).at;
            if (std::hypot(p.x - o.x, p.y - o.y) < (parked_ ? 2.6f : 9) && std::fabs(p.z - o.z) < 5)
                return why = "another train is there", false;
        }
    return true;
}
void begin_making(int i, Vec3 here) {
    timetable::Train &t = fleet.trains[size_t(i)];
    std::string why;
    if (t.mode != timetable::Mode::clock && !same_points(t.off))
        why = "its track is not there now";
    else if (!room_for_extra(t))
        logf("timetable: %s has no room for a longer train there, so it gets the usual cars", t.id.c_str()), usual_cars(t);
    if (!why.empty() || !can_be_made(t, here, why)) {
        if (first_time("timetable not " + t.id + why))
            logf("timetable: %s cannot be made yet: %s", t.id.c_str(), why.c_str());
        return;
    }
    const auto k = std::find_if(kinds.begin(), kinds.end(), [&, name = made_of(t)](const Kind &k_) { return k_.name == name; });
    if (k == kinds.end())
        return give_up("this game has no such train");
    making = {}, making.step = Making::models, making.train = i, making.since = seconds;
    for (uint64_t m : k->cars)
        if (m && std::find(making.need.begin(), making.need.end(), m) == making.need.end())
            making.need.push_back(m), call(REQUEST_MODEL, {m});
}
void ask_game(const train_state::State &st, const timetable::Place &first, bool turned);
void ask_for_it(Vec3 here) {
    if (making.engine)
        return ask_for_engine();
    timetable::Train &t = fleet.trains[size_t(making.train)];
    std::string why;
    // It went on while the models loaded.
    const float away = fleet.away(t, {here.x, here.y, here.z});
    if ((away < fleet.hidden && t.mode != timetable::Mode::waits && !fleet.hands_over(t)) || away > fleet.vanish)
        return give_up("it is not at the right distance any more");
    if (!can_be_made(t, here, why))
        return give_up(why.c_str());
    owner = find_owner();
    if (!owner.at)
        return give_up("none of the game's scripts can own a train");
    train_state::State st = fleet.state(t);
    st.kind = made_of(t);
    const timetable::Line &l = fleet.line_of(t);
    const bool turned = st.speed < 0 || (t.spot.leg % 2 == 1) != l.backs;
    const timetable::Place first = l.place(t.spot.leg, t.spot.s - (turned ? l.train() - l.kind.car / 2 : l.kind.car / 2));
    logf("timetable: making %s, kind %08x, %.0f m away at %.1f %.1f %.1f, %.1f m/s. Asking the game ...", t.id.c_str(), st.kind, double(away), double(st.x), double(st.y),
         double(st.z), double(st.speed));
    ask_game(st, first, turned);
}
void ask_game(const train_state::State &st, const timetable::Place &first, bool turned) {
    making.own = is_own(first.back) || is_own(first.front);
    if (making.own && !can_move)
        return give_up("a train cannot be put on your own track in this version of the game");
    static Request request;
    alignas(16) static uint64_t handle[4], callbacks[32];
    static int32_t status;
    request = {};
    request.kind = st.kind, request.x = st.x, request.y = st.y, request.z = st.z;
    request.heading = std::atan2(-st.way_x, st.way_y), request.script = owner.at;
    memset(handle, 0, sizeof handle), memset(callbacks, 0, sizeof callbacks);
    status = 0;
    making.before = rail_signals::first_cars(), making.at = {st.x, st.y, st.z};
    const uint64_t args[] = {reinterpret_cast<uint64_t>(handle), reinterpret_cast<uint64_t>(&request), reinterpret_cast<uint64_t>(callbacks), reinterpret_cast<uint64_t>(&status)};
    uint64_t result = 0;
    uint32_t signal = 0;
    turned ? lend_way(first.front, first.back) : lend_way(first.back, first.front);
    const bool done = pengvin::host->memory.call_win64(place(create_train), args, 4, &result, &signal);
    end_way();
    logf("timetable: came back %d, signal %u, status %d", done, signal, status);
    if (!done || signal) {
        usable = false, broken = true;
        return give_up("that step failed inside the game");
    }
    if (status != 3)
        return give_up("the game said no");
    making.step = Making::waits, making.since = seconds;
}
void look_for_it() {
    if (making.engine)
        return look_for_engine();
    timetable::Train &t = fleet.trains[size_t(making.train)];
    const timetable::Line &l = fleet.line_of(t);
    for (Car c : rail_signals::first_cars()) {
        if (std::find(making.before.begin(), making.before.end(), c) != making.before.end())
            continue;
        alignas(16) uint64_t id[2] = {};
        uint64_t nothing = 0;
        if (!game(handle_of, {c, reinterpret_cast<uint64_t>(id), 2}, nothing))
            return give_up("a step inside the game failed");
        const Entity e{id[0], id[1]};
        // The game puts one for our own track on the closest track that it knows itself.
        if (!exists(e) || length(coords(e) - making.at) > (making.own ? 600 : 60) || is_ours(e))
            continue;
        const Consist all = consist_of(e);
        if (int(all.cars.size()) < l.kind.cars + int(std::lround(extra(t) / l.kind.car)) && seconds - making.since < 8)
            return;  // the game is still putting its cars there
        const Cars gaps = cars_of(e);
        if (all.cars.size() > 1 && gaps.least < 5 && seconds - making.since < 5)
            return;  // all of them at one place still
        Real r;
        r.train = making.train, r.cars = all.cars, r.since = seconds, r.s = r.was = t.spot.s, r.mode = t.mode, r.turned = (t.spot.leg % 2 == 1) != l.backs;
        r.to_own = making.own ? seconds + .4 : 0;
        logf("timetable: %s is there after %.1f s, %zu cars, %.1f to %.1f m apart (planned %.1f), %.1f m from its place, driver %s", t.id.c_str(), seconds - making.since,
             all.cars.size(), double(gaps.least), double(gaps.most), double(l.kind.car), double(length(coords(e) - making.at)), has_driver(e) ? "yes" : "no");
        call(SET_TRAIN_STOPS_FOR_STATIONS, {e.a, e.b, 0});
        if (all.cars.size() > 1 && (gaps.least < 5 || gaps.most > 40))
            r.going = true, r.going_since = seconds, logf("timetable: its cars are not lined up, so it goes again");
        t.real = !r.going;
        if (!r.going && (int(all.cars.size()) != l.kind.cars || t.freight))
            r.shaping = Real::cut, r.shaped_since = 0;
        reals.push_back(std::move(r)), ++made;
        making = {}, tried_at = seconds;
        return;
    }
    if (seconds - making.since > 15)
        give_up("no train came");
}

#include "game_trains.hpp"

// ---- driving them

void send_away(Real &r, const char *why) {
    if (r.going)
        return;
    logf("timetable: %s goes, %s, after %.0f s", fleet.trains[size_t(r.train)].id.c_str(), why, seconds - r.since);
    if (r.engine)
        r.cars.push_back(std::exchange(r.engine, {}));
    r.going = true, r.going_since = seconds;
    fleet.trains[size_t(r.train)].real = false;
}
// Never with the player in it. True once nothing is left of it.
bool take_away(Real &r) {
    const Entity in = entity(GET_VEHICLE_PED_IS_USING, {player.a, player.b, 0});
    if (in && among(r.cars, in))
        return false;
    bool left = false;
    for (size_t i = r.cars.size(); i--;) {
        const Entity c = r.cars[i];
        if (!exists(c))
            continue;
        left = true;
        Cells out;
        const int seats = call(GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS, {c.a, c.b}, out) ? std::clamp(int32_t(out[0]), 0, 64) : 0;
        for (int seat = -1; seat < seats; ++seat)
            if (const Entity ped = entity(GET_PED_IN_VEHICLE_SEAT, {c.a, c.b, uint32_t(seat)}); ped && !(ped == player) && exists(ped)) {
                alignas(16) uint64_t reference[2] = {ped.a, ped.b};
                call(DELETE_PED, {reinterpret_cast<uint64_t>(reference)});
            }
        alignas(16) uint64_t reference[2] = {c.a, c.b};
        call(DELETE_VEHICLE, {reinterpret_cast<uint64_t>(reference)});
    }
    if (left && seconds - r.going_since > 10 && first_time("timetable stays " + std::to_string(r.cars[0].a)))
        logf("timetable: a train of ours does not go away");
    return !left || seconds - r.going_since > 60;
}
// It was made on the game's own track. The switches under it first, then the train.
bool put_on_own(Real &r, const timetable::Train &t, const timetable::Line &l, bool turned) {
    bool good = true;
    const float more = float(r.cars.size()) * l.kind.car - l.train();  // cars that are taken off yet
    each_ahead(l, t.spot.leg, std::max(0.f, t.spot.s - l.train() - (turned ? 0 : more) - 2), l.train() + more + 4, [&](uint32_t back, uint32_t here, uint32_t to, float) {
        if (Join *j = join_at(here))
            good &= set_join_for(*j, back, to, r.train);
        return true;
    });
    if (!good)
        return false;
    const timetable::Place p = l.place(t.spot.leg, t.spot.s - (turned ? l.train() - l.kind.car / 2 : l.kind.car / 2));
    Spot at;
    at.back = turned ? p.front : p.back, at.front = turned ? p.back : p.front;
    at.at = {p.at.x, p.at.y, p.at.z}, at.way = turned ? Vec3{-p.way_x, -p.way_y, 0} : Vec3{p.way_x, p.way_y, 0}, at.aside = 0;
    return to_own_track(r.cars[0], at);
}
void drive(Real &r, float dt, const std::vector<timetable::P> &around) {
    timetable::Train &t = fleet.trains[size_t(r.train)];
    const Entity in = entity(GET_VEHICLE_PED_IS_USING, {player.a, player.b, 0});
    if (in && among(r.cars, in)) {
        logf("timetable: the player boarded %s, so it is theirs now", t.id.c_str());
        if (r.shaping != Real::ready)  // what is taken off yet is not
            r.cars.resize(std::min(r.cars.size(), size_t(fleet.line_of(t).kind.cars)));
        if (r.engine)
            r.cars.push_back(std::exchange(r.engine, {}));
        add_to(used_cars, r.cars), add_to(spawned_cars, r.cars);
        if (t.mode == timetable::Mode::waits)  // it may just have been closing the last metre to its place
            stand(r.cars[0]);
        const bool chosen_one = t.id == mine.train;
        if (chosen_one)
            boarded(t, r.cars), mine.sign = r.sign;
        fleet.board(t);
        t.back = !chosen_one;  // another train has its place in the timetable later on
        r.train = -1;
        return;
    }
    if (!std::all_of(r.cars.begin(), r.cars.end(), [&](Entity e) { return exists(e) || r.shaping == Real::cut || (r.shaping != Real::ready && e == r.cars[0]); }))
        return game_took_one(), send_away(r, "the game took it or a part of it away");
    const timetable::Line &l = fleet.line_of(t);
    const bool usual = (t.spot.leg % 2 == 1) != l.backs;
    if (r.mode != t.mode)  // its way is another line now, and the train still stands as it did
        r.swapped = r.turned != usual;
    const bool turned = r.turned = usual != r.swapped;
    if (r.to_own) {
        if (seconds < r.to_own)
            return;
        r.to_own = 0;
        if (!put_on_own(r, t, l, turned)) {
            ++failed;
            return send_away(r, "it could not be put on your own track");
        }
        return;
    }
    if (r.shaping != Real::ready)
        return shape(r, t);
    const Vec3 at = coords(r.cars[0]);
    float s = 0;
    if (!l.find(t.spot.leg, {at.x, at.y, at.z}, t.spot.s - l.train() / 2, 400, s))
        return send_away(r, "it is not on its track");
    r.was = r.s, r.s = s + (turned ? l.train() - l.kind.car / 2 : l.kind.car / 2);
    if (r.mode != t.mode)  // it is on its way to a depot track now, and that is measured from elsewhere
        r.was = r.s, r.mode = t.mode;
    float v = fleet.follow(t, r.s);
    // It has to be able to stop before another train, a switch that is not right, and the end of its track.
    constexpr float brakes = 1;
    // It does not come up close behind the player, who may slow down at any time and cannot see it.
    constexpr float behind_player = 250;
    const bool player_drives = rail_signals::driven_train && exists(rail_signals::driven_train);
    const std::vector<Entity> theirs = player_drives ? consist_of(rail_signals::driven_train).cars : std::vector<Entity>{};
    const float reach = v * v / (2 * brakes) + (player_drives ? behind_player + 45 : 80);
    float stop = set_switches(l, t.spot.leg, r.s, reach, r.train) - 15;
    std::vector<std::pair<timetable::P, float>> before;  // and how far from each to stop
    for (timetable::P o : around)
        before.push_back({o, 35.f});
    for (Entity e : theirs)
        if (const Vec3 p = coords(e); flat(p - at) < reach + l.train() + 50)
            before.push_back({{p.x, p.y, p.z}, behind_player});
    for (const auto &[o, gap] : before)
        for (float d = 0; d < std::min(reach, stop + gap); d += 5) {
            if (!l.ring && r.s + d > l.legs[size_t(t.spot.leg)].length())
                break;
            const timetable::P p = l.place(t.spot.leg, r.s + d).at;
            if (std::hypot(p.x - o.x, p.y - o.y) < 3.4f && std::fabs(p.z - o.z) < 5) {
                stop = std::min(stop, d - gap);
                break;
            }
        }
    if (!l.ring)
        stop = std::min(stop, l.legs[size_t(t.spot.leg)].length() - r.s);
    v = std::min(v, std::sqrt(2 * brakes * std::max(0.f, stop)));
    for (float d = 0; d < 300 && (l.ring || r.s + d < l.legs[size_t(t.spot.leg)].length()); d += 10)  // also when it has to make up time
        v = std::min(v, std::sqrt(std::pow(l.limit(t.spot.leg, r.s + d), 2.f) + 1.6f * d));
    // A signal holds it as it holds the game's own trains.
    for (const auto &[id, o] : rail_signals::trains)
        if (o.asked >= 0 && !o.cars.empty() && among(r.cars, o.cars[0]))
            v = std::min(v, o.asked);
    v = std::clamp(v, std::max(0.f, r.asked - 1.5f * dt), r.asked + 1.2f * dt);
    if (seconds - r.since < 1)
        v = std::min(t.spot.speed, std::sqrt(2 * brakes * std::max(0.f, stop)));  // it was running already
    r.asked = v;
    // On some trains a speed above zero goes the way the last car faces. The first metres show it.
    if (float moved = r.s - r.was; !r.sign && std::fabs(moved) > .3f && std::fabs(moved) < 30 && seconds - r.since > .5 && seconds - r.shaped_since > .7) {
        r.sign = moved > 0 ? 1 : -1;
        logf("timetable: %s moves the %s way", t.id.c_str(), r.sign > 0 ? "right" : "other");
    }
    const float ask_ = v * (turned ? -1.f : 1.f) * (r.sign < 0 ? -1.f : 1.f);
    const Entity e = r.cars[0];
    call(SET_TRAIN_CRUISE_SPEED, {e.a, e.b, pengvin::cell(ask_)});
    call(SET_TRAIN_SPEED, {e.a, e.b, pengvin::cell(ask_)});
}

#include "timetable_duty.hpp"

// What is still in the world goes, for when the timetable or own track is turned off.
void stop(const char *why) {
    for (Real &r : reals)
        send_away(r, why);
    if (making.step == Making::models)
        making = {};
}
// The game loads: nothing of ours is left in it.
void forget() {
    for (timetable::Train &t : fleet.trains)
        t.real = false;
    for (const Returned &b : returned)
        if (timetable::Train *t = fleet.find(b.train))
            fleet.release(*t);
    reals.clear(), making = {}, kept.clear(), returned.clear();
    drop_mine();
}


// While the game is paused the mod goes on. A train that has a speed and stays right where it is shows that.
bool game_stands() {
    static Entity of;
    static Vec3 was;
    Entity one;
    if (mine.boarded && !mine.cars.empty() && exists(mine.cars[0]))
        one = mine.cars[0];
    for (const Real &r : reals)
        if (!one && !r.going && r.train >= 0 && r.asked > 2 && !r.cars.empty() && exists(r.cars[0]))
            one = r.cars[0];
    if (!one)
        return of = {}, false;
    const Vec3 at = coords(one);
    const bool same = one == of && length(at - was) < .005f && std::fabs(number(GET_ENTITY_SPEED, one)) > 2;
    of = one, was = at;
    return same;
}
// About five times a second.
void frame(Vec3 here, bool own_track_on) {
    static double last = seconds;
    const float dt = std::clamp(float(seconds - last), 0.f, 1.f);
    last = seconds;
    if (game_stands())
        return;
    run_time += dt;
    // Without the signals the mod does not know where the game's trains are.
    const bool run = wanted && own_track_on && rail_signals::on && usable && can_chain && !broken;
    mind_game_trains(run && begun);
    if (!run && !reals.empty())
        stop(wanted ? "own track or the signals are off" : "the timetable is off");
    if (run) {
        since_build += dt, since_choose += dt, since_log += dt;
        if (since_build > 30 && !junctions.empty() && track.size() != built_of)
            since_build = 0, built_of = track.size(), build();
    }
    if (!begun)
        return;
    const std::vector<timetable::P> around = run || !reals.empty() ? others(here) : std::vector<timetable::P>{};
    if (run) {
        fleet.step(dt, around);
        if (static double last_back = 0; seconds - last_back > 2) {
            last_back = seconds;
            for (timetable::Train &t : fleet.trains)
                if (t.back && t.mode == timetable::Mode::waits && leave_depot(t))
                    logf("timetable: %s goes back to its line, %.0f m", t.id.c_str(), double(t.off.legs[0].length()));
                else if (t.back && fleet.give_back(t, {here.x, here.y, here.z}, around))
                    logf("timetable: %s runs on its line again", t.id.c_str());
        }
        if (static double last_deal = 0; seconds - last_deal > 5 || seconds < last_deal) {
            last_deal = seconds;
            if (making.step == Making::nothing && fleet.deal_again({here.x, here.y, here.z}, 1500))
                forget_looks();
        }
        if (making.step == Making::models) {
            if (std::all_of(making.need.begin(), making.need.end(), [](uint64_t m) { return ask(HAS_MODEL_LOADED, {m}); }))
                ask_for_it(here);
            else if (seconds - making.since > 20)
                give_up("its models did not load");
        }
        for (Real &r : reals)
            if (!r.going)
                drive(r, dt, around);
        if (since_choose > 1 && making.step == Making::nothing) {
            since_choose = 0;
            std::vector<int> make, drop_;
            fleet.choose({here.x, here.y, here.z}, make, drop_);
            for (int i : drop_)
                for (Real &r : reals)
                    if (r.train == i)
                        send_away(r, "it is far away");
            if (!make.empty() && seconds - tried_at > 5 && failed < 20)
                begin_making(make[0], here);
        }
    }
    follow_mine(here, run);
    take_back(run);
    if (making.step == Making::waits)
        look_for_it();
    for (size_t i = reals.size(); i--;)
        if (reals[i].train < 0 || (reals[i].going && take_away(reals[i])))
            reals.erase(reals.begin() + long(i));
    if (since_log > 10) {
        since_log = 0;
        for (const Real &r : reals) {
            const timetable::Train &t = fleet.trains[size_t(r.train)];
            logf("timetable: %s, %.0f m away, %.1f m/s, asked %.1f, %.1f m behind the timetable, %.0f s late, next %s", t.id.c_str(), double(flat(coords(r.cars[0]) - here)),
                 double(std::fabs(number(GET_ENTITY_SPEED, r.cars[0]))), double(r.asked), double(t.spot.s - r.s), double(t.late),
                 t.spot.next >= 0 && !fleet.line_of(t).stops.empty() ? fleet.line_of(t).stops[size_t(t.spot.next)].name.c_str() : "none");
        }
    }
}
std::string row(bool own_track_on) {
    if (!wanted)
        return "Timetable trains: OFF";
    if (!own_track_on)
        return "Timetable trains: turn on Own track";
    if (!rail_signals::on)
        return "Timetable trains: turn on the signals";
    if (!begun)
        return "Timetable trains: ON, no known line";
    float least = 1e9f;
    const char *where = "";
    const Vec3 here = coords(player);
    for (const Real &r : reals)
        if (!r.going && !r.cars.empty() && exists(r.cars[0]))
            if (const Vec3 d = coords(r.cars[0]) - here; flat(d) < least)
                least = flat(d), where = compass(d);
    return "Timetable trains: ON, " + (least > 1e8f ? "none near" : std::to_string(int(least)) + " m " + where);
}

}  // namespace scheduled
