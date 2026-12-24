// The signals in the game. Included by depot.cpp inside its unnamed namespace, before tend_track(); signalling.hpp has to be included
// at the top of that file. Everything here runs on depot.cpp's fiber, but for what is marked.
//
// It finds trains however far away through the game's own records of their cars, remembers the signal bridges it has seen, and
// holds the game's trains at them by asking for a lower cruise speed. The player's train is never touched.
namespace rail_signals {

constexpr float reach = 3000;  // metres from the player; what is further away does not matter to anybody
constexpr uint64_t bridge_models[] = {0x85A2C8454C738443, 0xFA9F950BFE15E8EA};  // prop_am_rail_signals_01a and 02a
constexpr float foot = 1.5f, arm = -10.3f;  // along the model, from its own point: 1.5 m further than what it is at both ends

struct Known {
    uint64_t model;
    Vec3 at;
    float heading;
};
std::vector<Known> known;
bool loaded = false, on = true;
std::atomic<bool> wanted{true};  // the setting, from another thread
int bridges_new = 0;

struct Other {
    std::vector<Entity> cars;
    std::vector<Car> own;
    Vec3 was;
    int way = 1;          // 1: the first car goes first
    float speed = 0;
    float usual = 0;      // the most it did by itself
    float asked = -1;     // the cruise speed we asked for, or -1
    double ignored = 0;   // seconds it has been faster than that
    bool pushed = false;  // the cruise speed did not do, so its speed is set as well
    double seen = 0;
};
std::unordered_map<uint64_t, Other> trains;  // by the first car, as the game has it
signalling::Signals core;
double since_find = 1e9, since_build = 1e9, since_log = 0, last = 0, passed_at = -1e9;
size_t built_points = 0, built_joins = 0, built_bridges = 0, built_junctions = 0;
int built_changes = -1;
Entity driven_train;  // see driving()
float farthest = 0;

std::mutex lock;  // for these
signalling::Next shown;
std::vector<Entity> objects;  // seen by VISE's tick, not looked at yet
Vec3 here_now;                // where the player is
bool here_new = false;        // since the last look for bridges

// ---- signal bridges

void load() {
    loaded = true;
    FILE *f = fopen(file("signals.csv").c_str(), "r");
    if (!f)
        return;
    char text[200];
    while (fgets(text, sizeof text, f)) {
        unsigned long long model;
        Known k{};
        if (sscanf(text, "%llx,%f,%f,%f,%f", &model, &k.at.x, &k.at.y, &k.at.z, &k.heading) == 5)
            k.model = model, known.push_back(k);
    }
    fclose(f);
    logf("rail signals: %zu signal bridges known from earlier", known.size());
}
void look_at_objects() {
    std::vector<Entity> some;
    {
        std::lock_guard<std::mutex> hold(lock);
        const size_t n = std::min<size_t>(objects.size(), 60);
        some.assign(objects.end() - long(n), objects.end());
        objects.resize(objects.size() - n);
    }
    for (Entity e : some) {
        Cells model;
        if (!exists(e) || !call(GET_ENTITY_MODEL, {e.a, e.b}, model) ||
            std::find(std::begin(bridge_models), std::end(bridge_models), model[0]) == std::end(bridge_models))
            continue;
        const Known k{model[0], coords(e), number(GET_ENTITY_HEADING, e)};
        if (std::any_of(known.begin(), known.end(), [&](const Known &o) { return length(o.at - k.at) < 2; }))
            continue;
        known.push_back(k), ++bridges_new;
        char line_[160];
        snprintf(line_, sizeof line_, "%016llx,%.2f,%.2f,%.2f,%.4f\n", static_cast<unsigned long long>(k.model), double(k.at.x), double(k.at.y),
                 double(k.at.z), double(k.heading));
        append("signals.csv", line_);
        logf("rail signals: a signal bridge at %.1f %.1f %.1f, heading %.2f", double(k.at.x), double(k.at.y), double(k.at.z), double(k.heading));
    }
}

// ---- the track, as the signals want it

uint32_t onward(uint32_t from, uint32_t here) {
    const auto p = track.find(here);
    if (p == track.end())
        return none;
    for (const Join &j : joins)
        if (j.at == here)
            return from != j.keep ? j.keep : j.on || j.through ? j.own : j.main;
    if (const auto j = junctions.find(here); j != junctions.end())
        for (const Way &w : j->second.ways)
            if (w.from == from) {
                const uint32_t to = set_to(w);
                return to != none ? to : to == w.to[0] ? w.to[1] : w.to[0];
            }
    const auto back = track.find(from);
    const Vec3 in = back == track.end() ? Vec3{0, 0, 0} : p->second.at - back->second.at;
    uint32_t next = none;
    float best = -2;
    for (uint32_t to : p->second.next) {
        const auto n = track.find(to);
        if (to == from || n == track.end())
            continue;
        const Vec3 d = n->second.at - p->second.at;
        if (const float straight = dot(in, d) / std::max(flat(in) * flat(d), .01f); straight > best)
            best = straight, next = to;
    }
    return next;
}
const signalling::Track &rails() {
    static const signalling::Track t{
        [](uint32_t id, signalling::P &at) {
            const auto p = track.find(id);
            if (p == track.end())
                return false;
            at = {p->second.at.x, p->second.at.y, p->second.at.z};
            return true;
        },
        onward,
        [](uint32_t here, std::vector<uint32_t> &to) {
            if (const auto p = track.find(here); p != track.end())
                to.insert(to.end(), p->second.next.begin(), p->second.next.end());
            for (const Join &j : joins) {  // the game's own points do not know ours
                if (j.at == here)
                    to.push_back(j.own), to.push_back(j.main), to.push_back(j.keep);
                else if (j.own == here || j.main == here)
                    to.push_back(j.at);
            }
        }};
    return t;
}
void build() {
    std::vector<signalling::Fork> forks;
    for (const Join &j : joins)
        if (!j.through && j.own != none && j.main != none)
            forks.push_back({j.at, j.keep, {j.main, j.own}});
    for (const auto &[id, j] : junctions)
        for (const Way &w : j.ways)
            if (w.parts && w.to[0] != none && w.to[1] != none && w.to[0] != w.to[1])
                forks.push_back({id, w.from, {w.to[0], w.to[1]}});
    std::vector<signalling::Bridge> bridges;
    for (const Known &k : known) {
        const float x = std::cos(k.heading), y = std::sin(k.heading);
        bridges.push_back({{k.at.x + x * foot, k.at.y + y * foot, k.at.z}, {k.at.x + x * arm, k.at.y + y * arm, k.at.z}});
    }
    std::vector<uint32_t> points;
    points.reserve(track.size());
    for (const auto &p : track)
        points.push_back(p.first);
    core.rebuild(rails(), forks, bridges, points);
    size_t none_under = 0;
    for (size_t i = 0; i < bridges.size(); ++i)
        if (!core.bridge_tracks[i]) {
            ++none_under;
            if (first_time("signal bridge " + std::to_string(i)))
                logf("rail signals: no known track under the bridge at %.0f %.0f", double(known[i].at.x), double(known[i].at.y));
        }
    logf("rail signals: %zu switches, %zu bridges, %zu of them without track, %zu stop places", forks.size(), bridges.size(), none_under,
         core.stop_places());
}

// ---- trains

// The first car of every train in the game's records. A car is only believed if its neighbour says the same.
std::vector<Car> first_cars() {
    std::vector<Car> found;
    const uintptr_t tables = peek<uintptr_t>(place(record_tables)), first = tables ? peek<uintptr_t>(tables + 0x20) : 0;
    const uint64_t stride = tables ? peek<uint64_t>(tables + 0x28) : 0;
    if (!can_chain || broken || !first || stride < 0x30 || stride > 0x4000)
        return found;
    const auto is_car = [](Car c) {
        if (!c || c % 16)
            return false;
        const uint8_t type = peek<uint8_t>(c + 0xFA);
        return type >= 12 && type <= 14 && (peek<uint32_t>(c + 0x9C) & 0x3E0000) == 0x40000;
    };
    for (uint64_t slot = 0; slot < 1024; ++slot) {
        Car beside[2] = {};  // the car before and the one after
        if (!peek(first + slot * stride + 0x20, beside, sizeof beside))
            break;
        if (beside[0] || !is_car(beside[1]))
            continue;  // not the first one, or a car by itself
        const Car me = beside_car(beside[1], false);
        if (is_car(me) && !beside_car(me, false) && beside_car(me, true) == beside[1] && std::find(found.begin(), found.end(), me) == found.end())
            found.push_back(me);
    }
    return found;
}
void ask_for(Other &t, const signalling::Order &o, float dt) {
    const Entity e = t.cars[0];
    if (!o.held) {
        if (t.asked < 0)
            return;
        call(SET_TRAIN_CRUISE_SPEED, {e.a, e.b, pengvin::cell(std::max(t.usual, 10.f))});
        logf("rail signals: a train may go on, after %s", t.pushed ? "its speed was set" : "it did as asked");
        t.asked = -1, t.ignored = 0, t.pushed = false;
        return;
    }
    if (t.asked < 0 && o.speed >= std::max(t.speed, .5f))
        return;  // not yet: it is slow enough for how far it still is
    if (t.asked < 0)
        logf("rail signals: holding a train %.0f m away from us, %.0f m before its signal, it does %.1f m/s", double(flat(coords(e) - coords(player))),
             double(o.away), double(t.speed));
    t.asked = std::min(o.speed, std::max(t.usual, 10.f));
    call(SET_TRAIN_CRUISE_SPEED, {e.a, e.b, pengvin::cell(t.asked)});
    t.ignored = t.speed > t.asked + 2 ? t.ignored + dt : 0;
    if (t.ignored > 4 && !t.pushed)
        t.pushed = true, logf("rail signals: it still does %.1f m/s where %.1f was asked, setting its speed", double(t.speed), double(t.asked));
    if (t.pushed)  // no harder than a train brakes. Its sign is that of the way it goes
        call(SET_TRAIN_SPEED, {e.a, e.b, pengvin::cell(float(t.way) * std::max(t.asked, t.speed - 1.5f * dt))});
}
void find_trains(Vec3 here) {
    std::vector<Consist> all;
    for (Car c : first_cars()) {
        alignas(16) uint64_t handle[2] = {};
        uint64_t nothing = 0;
        if (!game(handle_of, {c, reinterpret_cast<uint64_t>(handle), 2}, nothing))
            return;
        if (const Entity e{handle[0], handle[1]}; exists(e))
            all.push_back(consist_of(e));
    }
    for (Entity e : trains_near())  // one with a single car
        all.push_back(consist_of(e));
    if (driven_train && exists(driven_train))
        all.push_back(consist_of(driven_train));
    for (const Consist &c : all) {
        if (c.own.empty())
            continue;
        const float away = flat(coords(c.cars[0]) - here);
        if (away > reach)
            continue;
        const bool is_new = !trains.count(c.own[0]);
        Other &t = trains[c.own[0]];
        if (is_new) {
            t.was = coords(c.cars[0]);
            logf("rail signals: a train with %zu cars, %.0f m away, %.1f m/s", c.cars.size(), double(away), double(number(GET_ENTITY_SPEED, c.cars[0])));
        }
        if (away > farthest + 100)
            farthest = away, logf("rail signals: the farthest train so far is %.0f m away", double(away));
        t.cars = c.cars, t.own = c.own, t.seen = seconds;
    }
    for (auto it = trains.begin(); it != trains.end();) {
        if (seconds - it->second.seen <= 5) {
            ++it;
            continue;
        }
        if (it->second.asked >= 0 && exists(it->second.cars[0]))  // out of reach: it may go
            ask_for(it->second, {}, 0);
        it = trains.erase(it);
    }
}
// Which rails a car is on, the way the train goes.
bool edge_of(Entity e, Car car, Vec3 way, signalling::Edge &out) {
    const Vec3 at = coords(e);
    uint64_t on_ = 0;
    if (!game(rails_of, {car}, on_))
        return false;
    uint32_t a = on_ ? peek<uint32_t>(on_ + 0x10, none) : none, b = on_ ? peek<uint32_t>(on_ + 0x14, none) : none;
    auto pa = track.find(a), pb = track.find(b);
    if (pa == track.end() || pb == track.end() || flat(pa->second.at - at) > 80 || flat(pb->second.at - at) > 80) {
        const Spot s = closest(at, way);
        if (s.aside > 6)
            return false;
        a = s.back, b = s.front, pa = track.find(a), pb = track.find(b);
    }
    Vec3 d = pb->second.at - pa->second.at;
    if (dot(d, way) < 0)
        std::swap(a, b), std::swap(pa, pb), d = pb->second.at - pa->second.at;
    const float len = std::max(flat(d), .01f);
    out = {a, b, std::clamp(dot(at - pa->second.at, d) / len, 0.f, len)};
    return true;
}

void let_all_go() {
    for (auto &[id, t] : trains)
        if (t.asked >= 0 && exists(t.cars[0]))
            ask_for(t, {id, signalling::free_speed, 0, false}, 0);
    trains.clear();
    passed_at = -1e9;
    core = {};
    built_changes = -1, since_find = since_build = 1e9;
    std::lock_guard<std::mutex> hold(lock);
    shown = {};
}

// While it is off no train is held and there is no next signal.
void turn() {
    on = !on;
    if (!on)
        let_all_go();
}

// Every time run() looks at the track, about five times a second.
void frame(Vec3 here) {
    if (!usable || !can_chain || broken)
        return;
    if (!loaded)
        load();
    {
        std::lock_guard<std::mutex> hold(lock);
        here_now = here, here_new = true;
    }
    look_at_objects();
    const float dt = std::clamp(float(seconds - last), 0.f, 1.f);
    last = seconds;
    if (on != wanted)
        turn();
    if (!on)
        return;
    since_find += dt, since_build += dt, since_log += dt;
    const bool other_track = changes != built_changes || joins.size() != built_joins || junctions.size() != built_junctions;
    if ((other_track && since_build > 1) || (since_build > 10 && (track.size() != built_points || known.size() != built_bridges))) {
        since_build = 0, built_changes = changes, built_joins = joins.size(), built_junctions = junctions.size();
        built_points = track.size(), built_bridges = known.size();
        build();
    }
    if (since_find > 2)
        since_find = 0, find_trains(here);

    std::vector<signalling::Train> all;
    for (auto &[id, t] : trains) {
        if (t.cars.empty() || !std::all_of(t.cars.begin(), t.cars.end(), exists))
            continue;
        const Vec3 at = coords(t.cars[0]), nose = facing(t.cars[0]);
        // From where it was, because on some trains the first car faces backwards.
        const Vec3 moved = at - t.was;
        const Vec3 along_ = t.cars.size() > 1 ? at - coords(t.cars[1]) : nose;
        if (const float by = flat(moved); by > .1f && by < 60)
            t.way = dot(moved, along_) > 0 ? 1 : -1;
        t.was = at;
        t.speed = std::fabs(number(GET_ENTITY_SPEED, t.cars[0]));
        signalling::Train one;
        one.id = id, one.speed = t.speed;
        one.driven = driven_train && among(t.cars, driven_train);
        one.mine = one.driven || (among(used_cars, t.cars[0]) && t.speed < .5f);
        if (t.asked < 0 && !one.mine)
            t.usual = std::max(t.usual * .9999f, std::min(t.speed, 40.f));
        const int n = int(t.cars.size());
        for (int i = 0; i < n; ++i) {
            const int k = t.way > 0 ? i : n - 1 - i;
            const Vec3 one_ = coords(t.cars[size_t(k)]);
            // The way this car goes: from the one behind it, or to the one before it.
            Vec3 way = n == 1 ? (t.way > 0 ? nose : Vec3{-nose.x, -nose.y, 0})
                       : i + 1 < n ? one_ - coords(t.cars[size_t(t.way > 0 ? k + 1 : k - 1)])
                                   : coords(t.cars[size_t(t.way > 0 ? k - 1 : k + 1)]) - one_;
            signalling::Edge e;
            if (edge_of(t.cars[size_t(k)], t.own[size_t(k)], way, e))
                one.cars.push_back(e);
            else if (!i)
                break;  // its front is not on known track
        }
        if (broken)
            return;
        if (one.cars.empty())
            continue;
        // The nose is about half a car before the middle of the first one.
        one.cars[0].in += 8.5f;
        for (int hop = 0; hop < 4; ++hop) {
            signalling::Edge &e = one.cars[0];
            const float len = flat(track[e.back].at - track[e.front].at);
            const uint32_t to = e.in > len ? onward(e.back, e.front) : none;
            if (to == none || !track.count(to))
                break;
            // Both stay under the train: the car itself is on the one it had.
            if (!hop)
                one.cars.insert(one.cars.begin(), one.cars[0]);
            one.cars[0] = {one.cars[0].front, to, one.cars[0].in - len};
        }
        all.push_back(std::move(one));
    }
    core.step(rails(), all, dt);
    for (const signalling::Order &o : core.orders)
        if (const auto t = trains.find(o.id); t != trains.end())
            ask_for(t->second, o, dt);
    if (core.next.passed)
        passed_at = seconds, logf("rail signals: the player passed a signal at stop");
    {
        std::lock_guard<std::mutex> hold(lock);
        shown = core.next, shown.passed = seconds - passed_at < 5;  // long enough to read
    }
    if (since_log > 10 && driven_train) {
        since_log = 0;
        const signalling::Next &n = core.next;
        logf("rail signals: %zu trains, next %d in %.0f m (%s%s), why %d, the other at %.0f, waiting %.0f%s%s", all.size(), int(n.aspect), double(n.away),
             n.signal ? "signal" : "free way", n.joins ? ", a loop's end" : "", int(n.why), double(n.other), double(n.waiting),
             n.in_loop ? ", in a loop" : "", n.tail_out ? ", tail out" : "");
    }
}

// The game's trains that move, however far they are.
void add_moving(std::vector<Entity> &list) {
    for (const auto &[id, t] : trains)
        if (t.speed > .3f && !t.cars.empty() && !among(list, t.cars[0]) && exists(t.cars[0]))
            list.push_back(t.cars[0]);
}
// The switch at the end of a loop where our train has to wait: it is on the main line, for the train that goes by. But a train must
// never come to a switch that has no way for it, because the game crashes there. So one that can't stop before it any more, `far` metres
// away, gets it opened after all.
bool keep_shut(uint32_t at, float far, float fast) {
    return on && driven_train && core.next.aspect == signalling::Aspect::stop && core.next.fork == at && far > fast * fast / 2 + fast + 15;
}

}  // namespace rail_signals
