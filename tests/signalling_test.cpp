// The signals without the game: tracks made up here, and trains that drive on them.
#include "signalling.hpp"

#include <cstring>
#include <map>

using namespace signalling;
static int bad = 0;
#define CHECK(c) do { const bool ok_ = (c); printf("  %s %s\n", ok_ ? "ok  " : "FAIL", #c); bad += !ok_; } while (0)

struct World {
    std::map<uint32_t, P> points;
    std::map<uint32_t, std::vector<uint32_t>> joined;
    std::vector<Fork> forks;
    std::map<uint32_t, int> set;  // which way each switch is
    std::vector<Bridge> bridges;
    Track track;
    uint32_t count = 0;
    World() {
        track.at = [this](uint32_t id, P &at) { const auto i = points.find(id); return i != points.end() && (at = i->second, true); };
        track.links = [this](uint32_t id, std::vector<uint32_t> &to) { to.insert(to.end(), joined[id].begin(), joined[id].end()); };
        track.on = [this](uint32_t from, uint32_t here) {
            for (const Fork &f : forks)
                if (f.at == here) return from == f.stem ? f.way[set[here]] : f.stem;
            for (uint32_t to : joined[here]) if (to != from) return to;
            return nowhere;
        };
    }
    uint32_t point(float x, float y) { points[++count] = {x, y, 0}; return count; }
    void join(uint32_t a, uint32_t b) { joined[a].push_back(b), joined[b].push_back(a); }
    std::vector<uint32_t> line(float x0, float x1, float y) {
        std::vector<uint32_t> out;
        for (float x = x0; x <= x1; x += 10) { out.push_back(point(x, y)); if (out.size() > 1) join(out[out.size() - 2], out.back()); }
        return out;
    }
    void ready(Signals &s) {
        std::vector<uint32_t> all;
        for (const auto &p : points) all.push_back(p.first);
        s.rebuild(track, forks, bridges, all);
    }
    void bridge(float x, float y0 = -4, float y1 = 4) { bridges.push_back({{x, y0, 0}, {x, y1, 0}}); }
};
// A train as the game drives it: the cars follow the first one over the points it went.
struct Drive {
    uint64_t id; bool mine; int cars; float top, speed = 0, want;
    std::vector<uint32_t> way;  // the points behind the nose and the one before it, oldest first
    float in = 0;
    bool obeys = true;
    Drive(World &w, uint64_t id_, bool mine_, int cars_, float top_, uint32_t back, uint32_t front) : id(id_), mine(mine_), cars(cars_), top(top_), want(top_) {
        way = {front, back};  // turned round below
        uint32_t f = front, b = back;
        std::vector<uint32_t> behind{back};
        for (int i = 0; i < 60; ++i) { const uint32_t n = w.track.on(f, b); if (n == nowhere) break; behind.push_back(n), f = b, b = n; }
        way.assign(behind.rbegin(), behind.rend()), way.push_back(front);
        speed = top;
    }
    float gap(World &w, size_t i) const { return flat(w.points[way[i - 1]], w.points[way[i]]); }
    void move(World &w, float dt, float most) {
        const float goal = std::min(want, obeys ? most : free_speed);
        speed += std::clamp(goal - speed, -.9f * dt, .6f * dt);
        speed = std::max(0.f, speed), in += speed * dt;
        while (in > gap(w, way.size() - 1)) {
            const uint32_t n = w.track.on(way[way.size() - 2], way.back());
            if (n == nowhere) { speed = 0, in = gap(w, way.size() - 1); break; }
            in -= gap(w, way.size() - 1), way.push_back(n);
        }
    }
    Train train(World &w) const {
        Train t{id, {}, speed, mine, mine};
        size_t k = way.size() - 1;
        float at = in;
        for (int c = 0; c < cars; ++c) {
            t.cars.push_back({way[k - 1], way[k], at});
            at -= 17;
            while (at < 0 && k > 1) --k, at += gap(w, k);
        }
        return t;
    }
    P nose(World &w) const { const P a = w.points[way[way.size() - 2]], b = w.points[way.back()]; const float t = in / gap(w, way.size() - 1); return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, 0}; }
};
// The closest two cars of two trains are.
static float space(World &w, const Drive &a, const Drive &b) {
    const auto cars = [&](const Drive &d) { std::vector<P> out; for (const Edge &e : d.train(w).cars) { const P p = w.points[e.back], q = w.points[e.front]; const float t = e.in / flat(p, q); out.push_back({p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t, 0}); } return out; };
    float best = 1e9f;
    for (P p : cars(a)) for (P q : cars(b)) best = std::min(best, flat(p, q));
    return best;
}
struct Sim {
    World &w; Signals &s; std::vector<Drive *> all; float closest = 1e9f; double time = 0; int passed = 0;
    void run(double seconds, bool obey = false) {
        for (double t = 0; t < seconds; t += .1) {
            time += .1;
            if (int(time * 10 + .5) % 2 == 0) {
                std::vector<Train> trains;
                for (Drive *d : all) trains.push_back(d->train(w));
                s.step(w.track, trains, .2f), passed += s.next.passed;
            }
            for (Drive *d : all) {
                float most = free_speed;
                for (const Order &o : s.orders) if (o.id == d->id) most = o.speed;
                if (d->mine && obey && s.next.aspect == Aspect::stop) most = s.next.away < 3 ? 0 : std::sqrt(2 * .6f * (s.next.away - 2));
                d->obeys = !d->mine || obey;
                d->move(w, .1f, most);
            }
            for (size_t i = 0; i < all.size(); ++i) for (size_t k = i + 1; k < all.size(); ++k) closest = std::min(closest, space(w, *all[i], *all[k]));
        }
    }
    const Order *order(uint64_t id) { for (const Order &o : s.orders) if (o.id == id) return &o; return nullptr; }
};
// A main line along y = 0 with a loop above it from x = `from` to `to`.
struct LoopWorld : World {
    std::vector<uint32_t> main, loop;
    LoopWorld(float from, float to, float length = 8000, float aside = 5) {
        main = line(0, length, 0);
        loop.push_back(main[size_t(from / 10)]);
        const auto put = [&](float x, float y) { const uint32_t p = point(x, y); join(loop.back(), p), loop.push_back(p); };
        for (int i = 1; i <= 4; ++i) put(from + 10.f * float(i), aside * float(i) / 4);
        for (float x = from + 50; x <= to - 50; x += 10) put(x, aside);
        for (int i = 4; i >= 1; --i) put(to - 10.f * float(i), aside * float(i) / 4);
        const size_t a = size_t(from / 10), b = size_t(to / 10);
        join(loop.back(), main[b]);
        forks.push_back({main[a], main[a - 1], {main[a + 1], loop[1]}});
        forks.push_back({main[b], main[b + 1], {main[b - 1], loop.back()}});
        set[main[a]] = set[main[b]] = 0;
    }
    uint32_t entry() const { return forks[0].at; }
    uint32_t exit() const { return forks[1].at; }
};

static void following() {
    puts("a game train behind a slow player");
    World w; auto m = w.line(0, 9000, 0);
    for (float x : {1500.f, 3000.f, 4500.f, 6000.f}) w.bridge(x);
    Signals s; w.ready(s);
    CHECK(s.stop_places() == 8);  // both ways
    CHECK(s.bridge_tracks[0] == 2);
    Drive me(w, 1, true, 5, 4, m[200], m[201]), it(w, 2, false, 9, 16, m[60], m[61]);
    Sim sim{w, s, {&me, &it}};
    sim.run(20);
    CHECK(sim.order(2)->held);
    CHECK(s.next.waiting > 1000 && s.next.waiting < 1500);
    sim.run(180);
    CHECK(it.speed < .1f);
    CHECK(std::fabs(it.nose(w).x - 1500) < 6);  // under the bridge
    sim.run(150);  // the last car clears the bridge at 3000 after about 265 s
    CHECK(it.nose(w).x > 2500);
    sim.run(600);
    printf("  closest %.0f m\n", double(sim.closest));
    CHECK(sim.closest > 60);
}
static void no_signals() {
    puts("the same without any signal");
    World w; auto m = w.line(0, 6000, 0);
    Signals s; w.ready(s);
    Drive me(w, 1, true, 5, 0, m[300], m[301]), it(w, 2, false, 9, 16, m[60], m[61]);
    Sim sim{w, s, {&me, &it}};
    sim.run(400);
    CHECK(it.speed < .1f);
    printf("  closest %.0f m\n", double(sim.closest));
    CHECK(sim.closest > 130 && sim.closest < 170);
}
static void room_behind() {
    puts("the player stands with the last car just past a signal: the game train does not come up to it");
    for (const float before : {2700.f, 500.f}) {
        World w; auto m = w.line(0, 6000, 0);
        w.bridge(3000), w.bridge(before);
        Signals s; w.ready(s);
        Drive me(w, 1, true, 4, 0, m[307], m[308]), it(w, 2, false, 9, 16, m[60], m[61]);
        Sim sim{w, s, {&me, &it}};
        sim.run(500);
        printf("  its nose is at %.0f, closest %.0f m, \"%s\"\n", double(it.nose(w).x), double(sim.closest), advice_line(s.next, true).c_str());
        CHECK(it.speed < .1f && (before > 2000 ? std::fabs(it.nose(w).x - 2700) < 8 : it.nose(w).x > 2830 && it.nose(w).x < 2890));
        CHECK(std::fabs(s.next.waiting - (3070 - 51 - 8.5f - it.nose(w).x)) < 15);
    }
}
static void behind_it() {
    puts("the player behind a game train");
    World w; auto m = w.line(0, 9000, 0);
    for (float x : {1500.f, 2200.f, 2900.f, 3600.f}) w.bridge(x);
    Signals s; w.ready(s);
    Drive me(w, 1, true, 5, 15, m[130], m[131]), it(w, 2, false, 9, 0, m[250], m[251]);
    Sim sim{w, s, {&me, &it}};
    sim.run(.4, true);
    CHECK(s.next.aspect == Aspect::clear && s.next.signal && std::fabs(s.next.away - 190) < 12);  // it is a kilometre away
    while (s.next.aspect == Aspect::clear && sim.time < 100) sim.run(.2, true);
    CHECK(s.next.aspect == Aspect::stop && s.next.why == Why::ahead && s.next.by == 2 && s.next.other > 470 && s.next.other <= 500);
    CHECK(s.next.away > 300);  // enough to stop from any speed
    printf("  \"%s\" / \"%s\"\n", signal_line(s.next, true).c_str(), advice_line(s.next, true).c_str());
    sim.run(200, true);
    CHECK(s.next.aspect == Aspect::stop && me.speed < .1f && std::fabs(me.nose(w).x - 2200) < 6);
    CHECK(advice_line(s.next, true) == "Train ahead");
    it.want = 16;
    sim.run(75, true);  // until its last car is past 2900
    CHECK(me.nose(w).x > 2250);
    CHECK(sim.passed == 0);
    puts("and one that does not stop");
    Drive me2(w, 1, true, 5, 15, m[100], m[101]), it2(w, 2, false, 9, 0, m[250], m[251]);
    Signals s2; w.ready(s2);
    Sim sim2{w, s2, {&me2, &it2}};
    sim2.run(85);
    CHECK(sim2.passed > 0);
}
static void overtaking(int cars, bool fits) {
    printf("into the loop with %d cars, and the game train goes by\n", cars);
    LoopWorld w(3000, 3500);
    for (float x : {1000.f, 2000.f, 4500.f, 6000.f}) w.bridge(x);
    Signals s; w.ready(s);
    w.set[w.entry()] = 1;
    Drive me(w, 1, true, cars, 12, w.main[270], w.main[271]), it(w, 2, false, 9, 16, w.main[150], w.main[151]);
    it.speed = 0;
    Sim sim{w, s, {&me, &it}};
    // The driver stops at the end of the loop, as asked by the train behind, not by a signal.
    for (int i = 0; i < 2000 && (me.nose(w).x < 3300); ++i) sim.run(.1);
    CHECK(s.next.signal && s.next.joins);
    const float d = s.next.away;
    printf("  the end of the loop is %.0f m away, \"%s\"\n", double(d), signal_line(s.next, false).c_str());
    for (int i = 0; i < 2000 && me.speed > 0; ++i) { me.want = s.next.away < 8 ? 0 : std::min(12.f, std::sqrt(.8f * (s.next.away - 6))); sim.run(.1); }
    CHECK(me.speed == 0 && me.nose(w).x < 3470);
    sim.run(4);
    CHECK(s.next.in_loop && s.next.tail_out == !fits);
    if (std::all_of(w.set.begin(), w.set.end(), [](const auto &) { return true; })) w.set[w.entry()] = 0;  // the mod sets it back
    sim.run(20);
    if (fits) CHECK(s.next.aspect == Aspect::stop && advice_line(s.next, true) == "Wait here for the other train to pass");
    sim.run(180);
    if (!fits) {
        CHECK(it.nose(w).x < 3000 && it.speed < .1f);
        printf("  \"%s\"\n", advice_line(s.next, true).c_str());
        CHECK(sim.closest > 20);
        return;
    }
    CHECK(it.nose(w).x > 4000);
    printf("  beside each other %.1f m\n", double(sim.closest));
    CHECK(sim.closest > 4.5f);
    for (int i = 0; i < 300 && s.next.aspect == Aspect::stop; ++i) sim.run(1);
    CHECK(s.next.aspect != Aspect::stop);
    const float left = it.nose(w).x - me.nose(w).x;
    printf("  the way is free again with the other train %.0f m on\n", double(left));
    w.set[w.exit()] = 0, me.want = 12;
    sim.run(60, true);
    CHECK(me.nose(w).x > 3520);
    CHECK(sim.closest > 4.5f);
}
static void meeting(bool take_loop) {
    puts(take_loop ? "towards each other on one track, with a loop" : "towards each other, and nobody takes the loop");
    LoopWorld w(3000, 3500);
    for (float x : {1000.f, 2000.f, 4500.f, 5500.f, 6500.f}) w.bridge(x);
    Signals s; w.ready(s);
    w.set[w.entry()] = take_loop;
    Drive me(w, 1, true, 10, 12, w.main[215], w.main[216]), it(w, 2, false, 9, 16, w.main[620], w.main[619]);
    Sim sim{w, s, {&me, &it}};
    if (!take_loop) {
        sim.run(400, true);
        CHECK(me.speed < .1f && it.speed < .1f && s.next.aspect == Aspect::stop && s.next.why == Why::facing);
        printf("  \"%s\" / \"%s\", closest %.0f m\n", signal_line(s.next, true).c_str(), advice_line(s.next, true).c_str(), double(sim.closest));
        CHECK(sim.closest > 45);
        return;
    }
    for (int i = 0; i < 3000 && (me.speed > 0 || i < 10); ++i) {
        me.want = s.next.joins && s.next.away < 200 ? s.next.away < 8 ? 0 : std::min(12.f, std::sqrt(.8f * (s.next.away - 6))) : 12;
        sim.run(.1, true);
    }
    CHECK(me.nose(w).x > 3425 && me.nose(w).x < 3470);
    w.set[w.entry()] = 0;
    sim.run(250, true);
    printf("  the other train is at %.0f, closest %.1f m\n", double(it.nose(w).x), double(sim.closest));
    CHECK(it.nose(w).x < 2900 && sim.closest > 4.5f);
    CHECK(s.next.aspect != Aspect::stop);
}
static void merging() {
    puts("out of a siding onto a main line that is in use");
    LoopWorld w(3000, 3500);
    Signals s; w.ready(s);
    w.set[w.entry()] = 1;
    Drive me(w, 1, true, 5, 0, w.loop[20], w.loop[21]);
    w.set[w.entry()] = 0;
    Drive it(w, 2, false, 9, 16, w.main[310], w.main[311]);
    Sim sim{w, s, {&it}};
    sim.run(1);  // it was there first
    sim.all.push_back(&me);
    sim.run(1);
    CHECK(s.next.aspect == Aspect::stop && s.next.joins && s.next.why == Why::crossing);
    me.want = 8;
    sim.run(180, true);  // the other train has to be a kilometre on: there is no signal after the switch
    CHECK(sim.closest > 4.5f && it.nose(w).x > 4000 && me.nose(w).x > 3500);
}
static void left_alone() {
    puts("the game's trains among themselves, and parked cars");
    World w; auto m = w.line(0, 6000, 0); auto n = w.line(0, 6000, 5);
    w.bridge(1500);
    Signals s; w.ready(s);
    Drive a(w, 2, false, 4, 10, m[200], m[201]), b(w, 3, false, 4, 10, m[180], m[181]);
    Sim sim{w, s, {&a, &b}};
    sim.run(5);
    CHECK(!sim.order(2)->held && !sim.order(3)->held);
    // One stands because of us: the one behind has to wait as well.
    Drive me(w, 1, true, 5, 0, m[300], m[301]);
    sim.all.push_back(&me);
    sim.run(200);
    CHECK(a.speed < .1f && b.speed < .1f && sim.closest > 25);
    // On the next track nobody minds.
    Drive c(w, 4, false, 4, 16, n[200], n[201]);
    sim.all.push_back(&c);
    sim.run(60);
    CHECK(!sim.order(4)->held && c.nose(w).x > 2800);
    std::vector<Train> trains{a.train(w), me.train(w)};
    trains[1].driven = false;  // the player got out
    s.step(w.track, trains, .2f);
    CHECK(s.held_by(1) == nullptr || s.held_by(1)->empty());
    CHECK(s.orders[0].held && s.next.aspect == Aspect::none);
    trains.pop_back();
    s.step(w.track, trains, .2f);
    s.step(w.track, trains, .2f);
    CHECK(!s.orders[0].held);
}
static void bridges() {
    puts("signal bridges");
    World w; auto m = w.line(0, 3000, 0); w.line(0, 3000, 5); w.line(0, 3000, 40);
    w.bridge(1004, -4, 3), w.bridge(1500, -3, 9), w.bridge(1540, -4, 4), w.bridge(2000, 15, 24);
    w.bridges.push_back({{2500, -4, 12}, {2500, 4, 12}});  // on the road above
    Signals s; w.ready(s);
    CHECK(s.bridge_tracks[0] == 2 && s.bridge_tracks[1] == 4 && s.bridge_tracks[3] == 0 && s.bridge_tracks[4] == 0);
    Drive me(w, 1, true, 2, 10, m[60], m[61]);
    Sim sim{w, s, {&me}};
    sim.run(.4);
    CHECK(std::fabs(s.next.away - 400) < 12 && s.next.aspect == Aspect::clear);
    sim.run(47);
    CHECK(std::fabs(s.next.away - (1500 - me.nose(w).x)) < 6);  // the one 40 m on is the same place
    sim.run(48);
    CHECK(s.next.aspect == Aspect::none);  // past the last one
}

// Double track as the game lays it, 4.1 m apart, with a crossover from one to the other at 3000 to 3040.
struct DoubleWorld : World {
    std::vector<uint32_t> ours, other;
    uint32_t a, b;
    DoubleWorld() {
        ours = line(0, 6000, 0), other = line(0, 6000, 4.1f);
        a = ours[300], b = other[304];
        const uint32_t p = point(3013, 1.3f), q = point(3027, 2.8f);
        join(a, p), join(p, q), join(q, b);
        forks.push_back({a, ours[299], {ours[301], p}});
        forks.push_back({b, other[305], {other[303], q}});
        set[a] = set[b] = 0;
    }
};
static void opposite_track() {
    puts("trains on the opposite track, 4.1 m away, at a crossover that is set straight");
    struct { const char *what; int from, to; float speed; } cases[] = {{"towards us", 340, 339, 16}, {"standing on the crossover's end", 306, 305, 0}, {"the same way", 285, 286, 10}, {"standing beside us", 281, 282, 0}};
    for (const auto &c : cases) {
        DoubleWorld w;
        for (float x : {1000.f, 2000.f, 2900.f, 4000.f}) w.bridge(x, -4, 8);
        Signals s; w.ready(s);
        Drive me(w, 1, true, 5, 15, w.ours[270], w.ours[271]), it(w, 2, false, 9, c.speed, w.other[size_t(c.from)], w.other[size_t(c.to)]);
        Sim sim{w, s, {&me, &it}};
        int stops = 0, held = 0;
        for (int i = 0; i < 200; ++i) sim.run(.2), stops += s.next.aspect != Aspect::clear && s.next.aspect != Aspect::none, held += sim.order(2)->held;
        printf("  %s: %d times not clear, %d times held\n", c.what, stops, held);
        CHECK(!stops && !held);
    }
    puts("and with the crossover set for it, onto our track");
    DoubleWorld w;
    w.bridge(2700, -4, 8);
    Signals s; w.ready(s);
    w.set[w.b] = 1, w.set[w.a] = 1;
    Drive me(w, 1, true, 5, 15, w.ours[230], w.ours[231]), it(w, 2, false, 9, 16, w.other[345], w.other[344]);
    Sim sim{w, s, {&me, &it}};
    w.set[w.a] = 0;  // ours is straight, but its track leads onto ours, towards us
    sim.run(100, true);
    printf("  we are at %.0f, it is at %.0f, closest %.1f m\n", double(me.nose(w).x), double(it.nose(w).x), double(sim.closest));
    CHECK(sim.closest > 3.9f && (it.nose(w).x > 3040 || me.nose(w).x < 3000));
    CHECK(sim.order(2)->held || s.next.aspect == Aspect::stop);
}
static void too_near_a_signal() {
    puts("a train that comes into view with a signal right before us");
    World w; auto m = w.line(0, 6000, 0);
    w.bridge(1520);
    Signals s; w.ready(s);
    Drive me(w, 1, true, 5, 30, m[148], m[149]), it(w, 2, false, 4, 0, m[202], m[203]);
    Sim sim{w, s, {&me, &it}};
    sim.run(.4);
    printf("  \"%s\", %.0f m\n", signal_line(s.next, true).c_str(), double(s.next.away));
    CHECK(s.next.aspect == Aspect::stop && !s.next.signal && s.next.away > 350);
    CHECK(sim.passed == 0);
}
static void game_ways() {
    puts("a switch set to our own track: the game's trains go by the main line, and are not in our way there");
    LoopWorld w(3000, 3500);
    w.track.on_other = [&w](uint32_t from, uint32_t here) { return here == w.entry() && from == w.forks[0].stem ? w.main[301] : w.track.on(from, here); };
    Signals s; w.ready(s);
    w.set[w.entry()] = 1;
    std::vector<Train> trains{{1, {{w.loop[15], w.loop[16], 0}}, 0, true, true}, {2, {{w.main[280], w.main[281], 0}}, 10, false, false}};
    s.step(w.track, trains, .2f);
    CHECK(!s.orders[0].held || s.next.why != Why::ahead);
}

int main() {
    opposite_track(), too_near_a_signal(), game_ways();

    following(), no_signals(), room_behind(), behind_it(), overtaking(10, true), overtaking(30, false), meeting(true), meeting(false), merging(), left_alone(), bridges();
    printf("%d failed\n", bad);
    return bad != 0;
}
