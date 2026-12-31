// The signals in the game. Included by depot.cpp inside its unnamed namespace, before tend_track(); signalling.hpp has to be included
// at the top of that file. Everything here runs on depot.cpp's fiber, but for what is marked.
//
// It finds trains however far away through the game's own records of their cars, remembers the signal bridges it has seen, and
// holds the game's trains at them by asking for a lower cruise speed. The player's train is never touched.
namespace rail_signals {

constexpr float reach = 3000;  // metres from the player; what is further away does not matter to anybody
constexpr uint64_t bridge_models[] = {0x85A2C8454C738443, 0xFA9F950BFE15E8EA};  // prop_am_rail_signals_01a and 02a
constexpr uint64_t post_models[] = {0x566B8A9E87D6EF4A, 0x878B7E255930DC7E};    // 03a and 04a: a post beside the track it is for
constexpr float foot = 1.5f, arm = -10.3f;  // along the model, from its own point: 1.5 m further than what it is at both ends

struct Known {
    uint64_t model;
    Vec3 at;
    float heading;
};
bool is_post(uint64_t model) { return std::find(std::begin(post_models), std::end(post_models), model) != std::end(post_models); }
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
    float limit = 1e9f;   // for where it is
    double ignored = 0;   // seconds it has been faster than that
    bool pushed = false;  // the cruise speed did not do, so its speed is set as well
    double seen = 0;
};
std::unordered_map<uint64_t, Other> trains;  // by the first car, as the game has it
signalling::Signals core;
double since_limits = 0, since_find = 1e9, since_build = 1e9, since_log = 0, last = 0, passed_at = -1e9;
size_t built_points = 0, built_joins = 0, built_bridges = 0, built_junctions = 0;
int built_changes = -1;
Entity driven_train;  // see driving()
std::vector<Vec3> ours_at;  // the cars of that one
uint64_t told_by = 0;       // the train that the player was last told to stop for
float farthest = 0;

std::mutex lock;  // for these
signalling::Next shown;
std::vector<Entity> objects;  // seen by VISE's tick, not looked at yet
std::vector<std::pair<Vec3, float>> to_look;  // places by the track to look for bridges at, and how far around. The last one is the next

uint32_t onward(uint32_t from, uint32_t here);
#include "drawbridges.hpp"

// ---- signal bridges

void load() {
    loaded = true;
    load_drawbridges();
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
// Where to look for them: along the track around the player, 12 m at a time. All of those that matter stand within 13 m of it. A place is looked
// at when the player comes near, and once more later, as the game may still have been loading. A post that was seen before is looked for
// where it stands, because its lamp is set through its object.
void choose_places(Vec3 here) {
    constexpr float cell_ = 12, wide = 20, near = 100;
    struct Seen {
        int looks = 0;
        double next = 0;
    };
    static std::unordered_map<uint64_t, Seen> cells;
    static std::unordered_map<uint64_t, double> posts_at;
    std::vector<std::pair<float, std::pair<Vec3, float>>> all;
    const auto key = [](Vec3 p, float size) { return uint64_t(uint32_t(int(std::floor(p.x / size)))) << 32 | uint32_t(int(std::floor(p.y / size))); };
    if (wanted) {
        std::unordered_set<uint64_t> now;
        for (const auto &[id, p] : track) {
            if (is_own(id) || std::fabs(p.at.x - here.x) > near + 30 || std::fabs(p.at.y - here.y) > near + 30)
                continue;
            for (uint32_t to : p.next) {
                const auto n = track.find(to);
                if (n == track.end() || (to < id && std::find(n->second.next.begin(), n->second.next.end(), id) != n->second.next.end()))
                    continue;  // from its other end
                const Vec3 d = n->second.at - p.at;
                const int steps = std::clamp(int(length(d) / 5) + 1, 1, 12);
                for (int i = 0; i <= steps; ++i) {
                    const float t = float(i) / float(steps);
                    const Vec3 at{p.at.x + d.x * t, p.at.y + d.y * t, p.at.z + d.z * t};
                    if (const float far = length(at - here); far < near) {
                        const uint64_t k = key(at, cell_);
                        if (const Seen &q = cells[k]; q.looks < 2 && seconds >= q.next && now.insert(k).second)
                            all.push_back({far, {at, wide}});
                    }
                }
            }
        }
        for (const Known &k : known)
            if (const float far = length(k.at - here); far < near && is_post(k.model)) {
                const auto there = posts.find(uint64_t(uint32_t(int(std::lround(k.at.x)))) << 32 | uint32_t(int(std::lround(k.at.y))));
                if ((there == posts.end() || !exists(there->second)) && seconds >= posts_at[key(k.at, 1)])
                    all.push_back({far, {k.at, 2.f}});
            }
    }
    std::sort(all.begin(), all.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    if (all.size() > 5)  // as many as are looked at until the next time
        all.resize(5);
    std::lock_guard<std::mutex> hold(lock);
    for (const auto &[at, reach_] : to_look)  // not looked at after all
        if (reach_ == wide) {
            Seen &q = cells[key(at, cell_)];
            q.looks = std::max(0, q.looks - 1), q.next = 0;
        } else {
            posts_at[key(at, 1)] = 0;
        }
    to_look.clear();
    for (auto one = all.rbegin(); one != all.rend(); ++one) {
        to_look.push_back(one->second);
        if (one->second.second == wide) {
            Seen &q = cells[key(one->second.first, cell_)];
            ++q.looks, q.next = seconds + 10;
        } else {
            posts_at[key(one->second.first, 1)] = seconds + 20;
        }
    }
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
            (!is_post(model[0]) && std::find(std::begin(bridge_models), std::end(bridge_models), model[0]) == std::end(bridge_models)))
            continue;
        const Known k{model[0], coords(e), number(GET_ENTITY_HEADING, e)};
        if (is_post(k.model))
            posts[uint64_t(uint32_t(int(std::lround(k.at.x)))) << 32 | uint32_t(int(std::lround(k.at.y)))] = e;
        if (std::any_of(known.begin(), known.end(), [&](const Known &o) { return length(o.at - k.at) < 2; }))
            continue;
        known.push_back(k), ++bridges_new;
        char line_[160];
        snprintf(line_, sizeof line_, "%016llx,%.2f,%.2f,%.2f,%.4f\n", static_cast<unsigned long long>(k.model), double(k.at.x), double(k.at.y),
                 double(k.at.z), double(k.heading));
        append("signals.csv", line_);
        logf("rail signals: a signal %s at %.1f %.1f %.1f, heading %.2f", is_post(k.model) ? "post" : "bridge", double(k.at.x), double(k.at.y), double(k.at.z), double(k.heading));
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
// The game's trains get the main line at a switch to our own track as they come up to it (yield_track), so that is where they go, whatever
// it is set to now. Not with our train right there, or a train of the timetable that needs it: then it stays as it is.
uint32_t onward_other(uint32_t from, uint32_t here) {
    for (const Join &j : joins)
        if (j.at == here && from == j.keep && j.on && !j.through && !is_own(j.at) && j.main != none && !is_held(j.at) && !scheduled::holds_join(j.at) &&
            std::none_of(ours_at.begin(), ours_at.end(), [&](Vec3 c) { return flat(c - track[j.at].at) < 300; }))
            return j.main;
    return onward(from, here);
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
        onward, onward_other,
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
        if (is_post(k.model)) {  // it is for the track next to it, whichever way it looks
            Vec3 on{};
            float least = 7;
            for (const auto &[id, p] : track) {
                if (is_own(id) || flat(p.at - k.at) > 60 || std::fabs(p.at.z - k.at.z) > 5)
                    continue;
                for (uint32_t to : p.next)
                    if (const auto n = track.find(to); n != track.end()) {
                        const Vec3 d = n->second.at - p.at, o = k.at - p.at;
                        const float t = std::clamp((o.x * d.x + o.y * d.y) / std::max(d.x * d.x + d.y * d.y, .01f), 0.f, 1.f);
                        const Vec3 c{p.at.x + d.x * t, p.at.y + d.y * t, p.at.z + d.z * t};
                        if (const float far = flat(c - k.at); far < least)
                            least = far, on = c;
                    }
            }
            if (least > .3f && least < 7) {
                const float more = 1 + 1.5f / least;
                bridges.push_back({{k.at.x, k.at.y, k.at.z}, {k.at.x + (on.x - k.at.x) * more, k.at.y + (on.y - k.at.y) * more, k.at.z}});
            } else {
                bridges.push_back({{k.at.x, k.at.y, k.at.z}, {k.at.x, k.at.y, k.at.z}});  // for nothing we know
            }
            continue;
        }
        const float x = std::cos(k.heading), y = std::sin(k.heading);
        // The one 01a that was seen by track we know had its arm the other way, so that model counts to both sides.
        const float foot_ = k.model == bridge_models[0] ? 13.f : foot;
        bridges.push_back({{k.at.x + x * foot_, k.at.y + y * foot_, k.at.z}, {k.at.x + x * arm, k.at.y + y * arm, k.at.z}});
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
// The game's trains know nothing of the limits that the player has to keep to. The most one may do now, to keep to them too.
float limit_for(const signalling::Train &t) {
    std::vector<speed_limits::Point> path;
    const signalling::Edge &tail = t.cars.back(), &nose = t.cars[0];
    uint32_t back = tail.back, here = tail.front;
    float gone = 0, nose_at = -1;
    std::unordered_set<uint32_t> been;
    const auto add = [&](uint32_t id, uint32_t from) {
        const Vec3 at = track.find(id)->second.at;
        if (!path.empty())
            gone += std::hypot(at.x - path.back().x, at.y - path.back().y);
        path.push_back({at.x, at.y, !is_own(id) && !is_own(from) ? speed_limits::Point::LINE
                                    : running_lines.count(yards::step(from, id)) ? speed_limits::Point::SIDE : speed_limits::Point::YARD});
    };
    if (!track.count(back) || !track.count(here))
        return signalling::free_speed;
    add(back, back);
    while (here != none && track.count(here) && been.insert(here).second && gone < 3000) {
        const float was = gone;
        add(here, back);
        if (nose_at < 0 && back == nose.back && here == nose.front)
            nose_at = was + nose.in;
        if (nose_at >= 0 && gone > nose_at + 800)
            break;
        const uint32_t to = onward(back, here);
        back = here, here = to;
    }
    if (nose_at < 0)
        return signalling::free_speed;
    float most = signalling::free_speed;
    for (const speed_limits::Zone &z : speed_limits::zones(path, speed_limits::rules(false)))
        if (z.to > tail.in && z.from <= nose_at)
            most = std::min(most, z.limit);
        else if (z.from > nose_at)  // in time for a lower one
            most = std::min(most, std::sqrt(z.limit * z.limit + 2 * signalling::brakes * (z.from - nose_at)));
    return most;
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
        logf("rail signals: holding a train %.0f m away from us, %.0f m before its signal, it does %.1f m/s, limit %.1f", double(flat(coords(e) - coords(player))),
             double(o.away), double(t.speed), double(std::min(t.limit, 999.f)));
    const float was = std::exchange(t.asked, std::min(o.speed, std::max(t.usual, 10.f)));
    // One that is only held by the limit still stops at stations by itself, so it is not told the same again and again.
    const bool by_limit = o.speed == t.limit;
    if (!by_limit || std::fabs(t.asked - was) > .3f)
        call(SET_TRAIN_CRUISE_SPEED, {e.a, e.b, pengvin::cell(t.asked)});
    t.ignored = t.speed > t.asked + 2 ? t.ignored + dt : 0;
    if (t.ignored > 4 && !t.pushed)
        t.pushed = true, logf("rail signals: it still does %.1f m/s where %.1f was asked, setting its speed", double(t.speed), double(t.asked));
    if (t.pushed && (!by_limit || t.speed > t.asked))  // no harder than a train brakes. Its sign is that of the way it goes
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
// The next track is only 4 m away, so a car that is not right on a known one is left out, or it would count on the wrong track.
bool edge_of(Entity e, Car car, Vec3 way, bool ours, signalling::Edge &out) {
    const Vec3 at = coords(e);
    uint64_t on_ = 0;
    if (!game(rails_of, {car}, on_))
        return false;
    uint32_t a = on_ ? peek<uint32_t>(on_ + 0x10, none) : none, b = on_ ? peek<uint32_t>(on_ + 0x14, none) : none;
    auto pa = track.find(a), pb = track.find(b);
    if (pa == track.end() || pb == track.end() || flat(pa->second.at - at) > 80 || flat(pb->second.at - at) > 80) {
        const Spot s = closest(at, way);
        if (s.aside > (ours ? 6 : 1.8f))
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
        static double chosen_at = -1e9;
        if (seconds - chosen_at > 1)
            chosen_at = seconds, choose_places(here);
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
    ours_at.clear();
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
        if (one.driven)
            for (Entity c : t.cars)
                ours_at.push_back(coords(c));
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
            if (edge_of(t.cars[size_t(k)], t.own[size_t(k)], way, one.driven, e))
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
    core.closed = {};
    for (const signalling::Train &t : all)
        if (t.driven)
            look_at_drawbridges(t);
    set_lamps();
    core.step(rails(), all, dt);
    if (since_limits += dt; since_limits > 1) {
        since_limits = 0;
        for (const signalling::Train &t : all)
            if (Other &o = trains[t.id]; !t.mine)
                o.limit = scheduled::is_ours(o.cars[0]) ? signalling::free_speed : limit_for(t);  // ours keep to them by themselves
    }
    for (signalling::Order o : core.orders)
        if (const auto t = trains.find(o.id); t != trains.end()) {
            // Held by the limit as long as it would go faster by itself, or it would speed up and brake all the time.
            if (const float limit = t->second.limit; limit < o.speed && std::max(t->second.usual, t->second.speed) > limit + .5f)
                o.held = true, o.speed = limit;
            ask_for(t->second, o, dt);
        }
    if (core.next.passed)
        passed_at = seconds, logf("rail signals: the player passed a signal at stop");
    {
        std::lock_guard<std::mutex> hold(lock);
        shown = core.next, shown.passed = seconds - passed_at < 5;  // long enough to read
    }
    // Which train it is, and where, once for each: to see from the log if it was right.
    const uint64_t by = core.next.aspect == signalling::Aspect::stop || core.next.aspect == signalling::Aspect::caution ? core.next.by : 0;
    if (by && by != told_by) {
        const auto t = trains.find(by);
        const auto p = track.find(core.next.point);
        const auto one = std::find_if(all.begin(), all.end(), [&](const signalling::Train &o) { return o.id == by; });
        if (t != trains.end() && p != track.end() && one != all.end()) {
            const Vec3 a = coords(t->second.cars[0]), b = coords(t->second.cars.back());
            logf("rail signals: aspect %d for a train at %.0f %.0f to %.0f %.0f, %.1f m/s, on %08x to %08x, why %d, in our way at %08x, %.0f %.0f, %.0f m on",
                 int(core.next.aspect), double(a.x), double(a.y), double(b.x), double(b.y), double(t->second.speed), one->cars[0].back, one->cars[0].front,
                 int(core.next.why), core.next.point, double(p->second.at.x), double(p->second.at.y), double(core.next.other));
        }
    }
    told_by = by;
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
