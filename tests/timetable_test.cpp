// Tests of the timetable. They need no game.
//   timetable_test            on a small railway made here
//   timetable_test <folder>   on a real track.csv, junctions.csv and track-data.csv as well
#include "real_track.hpp"
#include <chrono>
#include <cstdio>
using namespace timetable;
static int good = 0, bad = 0;
static void ok(bool yes, const std::string &what) { yes ? ++good : ++bad; if (!yes) printf("FAIL %s\n", what.c_str()); }

static void text() {
    train_state::State s{"main 1", 0x834A0C10, {{0xB93E52D4DD9036FF, false, 1, 2, 3}, {5, true, 0, 0, 0}}, -4000.125f, 6000.5f, -3, .6f, -.8f, -12.5f}, r;
    ok(train_state::read(train_state::write(s), r), "read back");
    ok(r.id == "main_1" && r.kind == s.kind && r.cars.size() == 2 && r.cars[1].turned && r.cars[0].placed() && !r.cars[1].placed() && r.x == s.x && r.speed == s.speed, "the same train");
    for (const char *t : {"", "a", "a,1,2", ",1,2,3,4,5,6,7,0", "a,00000001,nan,0,0,0,0,0,0", "a,1,0,0,0,0,1,0,3,5,0,1,1,1", "a,1,0,0,0,0,1,0,99999999"}) {
        r.id = "keep";
        ok(!train_state::read(t, r) && r.id == "keep", std::string("not a train: ") + t);
    }
}
static P mid(const train_state::CarOf &c) { return {c.x, c.y, c.z}; }

static void lines(const Real &real, std::vector<Line> &all) {
    for (const Plan &p : plans()) {
        Line l = build(p, real.track, real.halts);
        ok(l.there(), l.id + ": " + l.why);
        if (!l.there()) continue;
        ok(l.stops.size() == p.there.size() + p.back.size(), l.id + " has all stops");
        // No jumps, never too fast, and each car keeps its distance.
        train_state::State was = l.state(l.spot(0));
        float most = 0, jump = 0, gap_least = 1e9f, gap_most = 0;
        for (float t = .5f; t <= l.round + 1; t += .5f) {
            const Spot sp = l.spot(t);
            const auto now = l.state(sp);
            jump = std::max(jump, flat({now.x, now.y}, {was.x, was.y})), most = std::max(most, sp.speed), was = now;
            for (size_t i = 1; i < now.cars.size(); ++i) {
                const float g = flat(mid(now.cars[i]), mid(now.cars[i - 1]));
                gap_least = std::min(gap_least, g), gap_most = std::max(gap_most, g);
            }
        }
        ok(jump <= l.kind.top * .5f + .3f, l.id + " jumps " + std::to_string(jump));
        ok(most <= l.kind.top + .01f, l.id + " speed");
        if (l.kind.cars > 1) ok(gap_least > l.kind.car * .85f && gap_most < l.kind.car * 1.05f, l.id + " cars " + std::to_string(gap_least) + " " + std::to_string(gap_most));
        for (const Stop &s : l.stops) {  // the middle of the train is at the platform
            const Spot sp = l.spot((s.comes + s.goes) / 2);
            const P m = l.place(sp.leg, sp.s - l.train() / 2).at;
            ok(sp.stands && sp.speed == 0 && flat(m, s.at) < 3, l.id + " stands at " + s.name + " " + std::to_string(flat(m, s.at)));
        }
        for (float t = 3; t < l.round; t += 17) {  // time_at() is spot() the other way round
            const Spot sp = l.spot(t);
            float s = -1;
            if (sp.stands || sp.speed < 1) continue;
            ok(std::fabs(l.time_at(sp.leg, sp.s) - t) < .3f, l.id + " time_at " + std::to_string(t));
            ok(l.find(sp.leg, l.place(sp.leg, sp.s).at, sp.s + 20, 60, s) && std::fabs(s - sp.s) < 1.5f, l.id + " find");
        }
        all.push_back(std::move(l));
    }
}
static float closest(const Fleet &f, std::string &who) {
    std::vector<std::pair<size_t, P>> cars;
    for (size_t i = 0; i < f.trains.size(); ++i)
        if (f.trains[i].mode != Mode::player) for (const auto &c : f.state(f.trains[i]).cars) cars.push_back({i, mid(c)});
    float least = 1e9f;
    for (size_t a = 0; a < cars.size(); ++a) for (size_t b = a + 1; b < cars.size(); ++b)
        if (cars[a].first != cars[b].first && std::fabs(cars[a].second.z - cars[b].second.z) < 4)
            if (const float d = flat(cars[a].second, cars[b].second); d < least) least = d, who = f.trains[cars[a].first].id + " and " + f.trains[cars[b].first].id;
    return least;
}
static void running(const std::vector<Line> &all) {
    Fleet f;
    f.start(all);
    ok(f.trains.size() == 18, "18 trains, not " + std::to_string(f.trains.size()));
    std::map<std::string, double> last, longest, still;
    const auto start = std::chrono::steady_clock::now();
    float least = 1e9f; std::string who; int steps = 0;
    for (double t = 0; t < 4 * 3600; t += 1, ++steps) {
        f.step(1, {});
        for (const Train &r : f.trains) {
            if (r.spot.stands) { const std::string at = f.lines[size_t(r.line)].id + "/" + std::to_string(r.spot.next);
                if (last.count(at) && t - last[at] > 40) longest[at] = std::max(longest[at], t - last[at]);
                last[at] = t; }
            still[r.id] = r.blocked ? still[r.id] + 1 : 0;
            if (still[r.id] == 900) ok(false, r.id + " is stuck behind " + r.by);
        }
        if (steps % 5 == 0) { std::string w; if (const float d = closest(f, w); d < least) least = d, who = w; }
    }
    printf("4 hours of %zu trains: %.1f ms a step with the checks, closest %.1f m, %s\n", f.trains.size(),
           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / steps, double(least), who.c_str());
    ok(least > 3.6f, "trains touch: " + who + " " + std::to_string(least));
    for (const Line &l : f.lines) for (size_t n = 0; n < l.stops.size(); ++n) {
        const double w = longest[l.id + "/" + std::to_string(n)];
        ok(w > 0 && w < l.every() * 1.5 + 60, l.id + " at " + l.stops[n].name + ": " + std::to_string(w / 60) + " min between trains, " + std::to_string(l.every() / 60) + " planned");
    }
    for (const Train &t : f.trains) ok(t.late < 180, t.id + " is " + std::to_string(t.late) + " s late");
}
static void near_and_far(const std::vector<Line> &all) {
    Fleet f;
    f.start(all);
    std::map<int, double> real_for;
    int made = 0, dropped = 0;
    const P player{-6500, 540, 10};  // at Capri
    std::vector<int> make, drop;
    for (int t = 0; t < 3600; ++t) {
        f.step(1, {});
        f.choose(player, make, drop);
        for (int i : drop) ok(f.away(f.trains[size_t(i)], player) > f.vanish, "goes far away"), f.trains[size_t(i)].real = false, ++dropped;
        for (int i : make) { const float d = f.away(f.trains[size_t(i)], player); ok(d > f.hidden && d < f.appear, "comes out of sight"); f.trains[size_t(i)].real = true, ++made; }
        size_t n = 0; for (const Train &r : f.trains) n += r.real;
        ok(n <= f.most_real, "no more than allowed");
    }
    ok(made > 5 && dropped > 5, "trains come and go: " + std::to_string(made) + " " + std::to_string(dropped));
    // A real one that is held for a minute is a minute late, and goes on from where it is.
    Fleet g; g.start(all);
    Train &t = g.trains[0]; t.real = true;
    while (g.trains[0].spot.speed < 20) g.step(1, {});
    float s = t.spot.s;
    for (int i = 0; i < 600; ++i) g.step(.1f, {}), g.follow(t, s);
    ok(t.spot.s - s < 15 && t.late > 50 && t.late < 70, "held: " + std::to_string(t.spot.s - s) + " m ahead, " + std::to_string(t.late) + " s late");
    float worst = 0;
    for (int i = 0; i < 3000; ++i) { g.step(.1f, {}); s += g.follow(t, s) * .1f; if (i > 300) worst = std::max(worst, std::fabs(t.spot.s - s)); }
    ok(worst < 13, "follows the timetable: " + std::to_string(worst));
    // Something stands on the track.
    Fleet h; h.patience = 1e9f; h.start(all);
    const P there = h.lines[0].place(0, 3000).at;
    for (int i = 0; i < 1500; ++i) h.step(1, {there});
    for (const Train &r : h.trains) if (r.line == 0) for (const auto &c : h.state(r).cars) ok(flat(mid(c), there) > 60, r.id + " runs into what stands there");
    ok(h.trains[0].blocked || h.trains[1].blocked || h.trains[2].blocked || h.trains[3].blocked, "one waits");
    // One that nobody sees does not wait for ever, but one that is real does.
    h.patience = 180;
    std::map<std::string, int> held, longest;
    for (int i = 0; i < 1200; ++i) {
        h.step(1, {there});
        for (const Train &r : h.trains) { int &w = held[r.id]; w = r.blocked ? w + 1 : 0; longest[r.id] = std::max(longest[r.id], w); }
    }
    for (const Train &r : h.trains) ok(longest[r.id] <= int(h.patience) + 1, r.id + " goes on: it waited " + std::to_string(longest[r.id]) + " s");
    for (Train &r : h.trains) r.real = true;
    bool waits = false; for (int i = 0; i < 3500; ++i)  /* they are close together now */ { h.step(1, {there}); for (const Train &r : h.trains) waits |= r.by == "others" && r.waited > 400; }
    ok(waits, "a real one waits");
}
static void depot(const std::vector<Line> &all, const Real &real) {
    // The dead end off the airport line of the main track stands in for a depot track here.
    const uint32_t fork = 0x010809b6, in = 0x00fb09b6, in2 = 0x00fd09b6;
    std::vector<P> best;
    for (uint32_t first : {in, in2}) {
        std::vector<uint32_t> ids{fork, first}, on;
        for (float gone = 0; gone < 400;) {
            on.clear(); real.track.ways(ids[ids.size() - 2], ids.back(), on);
            if (on.empty()) { best.clear(); for (uint32_t id : ids) { P p; real.track.at(id, p); best.push_back(p); } break; }
            P a, b; real.track.at(ids.back(), a), real.track.at(on[0], b); gone += flat(a, b), ids.push_back(on[0]);
        }
    }
    ok(best.size() > 3, "the dead end is there");
    if (best.size() < 4) return;
    best.erase(best.begin(), best.begin() + 3);  // clear of the switch
    std::vector<Depot> depots{{"Yard 1", best, false}};
    Fleet f; f.start(all);
    for (int i = 0; i < 100; ++i) f.step(1, {});
    int with = -1;
    for (size_t l = 0; l < f.lines.size(); ++l) {
        const Taken r = f.look(int(l), real.track, depots, nullptr, {-1550, -150, 3});
        printf("  %-14s %s %s %.1f min %s\n", f.lines[l].id.c_str(), r.good ? "yes" : "no", r.depot.c_str(), double(r.minutes), r.says.c_str());
        if (!r.depot.empty() && with < 0) with = int(l);
        if (f.lines[l].type != Type::main) ok(r.good && r.depot.empty() && !r.says.empty(), "no depot track there, so it is boarded at a station");
    }
    ok(with >= 0, "a line gets to the depot track");
    if (with < 0) return;
    const Taken r = f.take(with, real.track, depots, nullptr, {-1550, -150, 3});
    Train *t = nullptr;
    for (Train &x : f.trains) if (x.mode == Mode::to_depot) t = &x;
    ok(r.good && t, "one is on its way");
    if (!t) return;
    P was{f.state(*t).x, f.state(*t).y}; float jump = 0; int secs = 0;
    for (; secs < 4000 && t->mode == Mode::to_depot; ++secs) { f.step(1, {}); const auto s = f.state(*t); jump = std::max(jump, flat({s.x, s.y}, was)), was = {s.x, s.y}; }
    ok(t->mode == Mode::waits && jump < 28, "it gets there without a jump: " + std::to_string(secs) + " s, " + std::to_string(jump));
    for (const auto &c : f.state(*t).cars) ok(aside_of(mid(c), best) < 2, "every car is on the depot track");
    ok(!f.look(with, real.track, {{"Yard 1", best, true}}, nullptr, {-1550, -150, 3}).depot.size(), "a depot track that is taken is not used");
    const std::string id = t->id;
    f.board(*t);
    ok(f.find(id)->mode == Mode::player, "the player has it");
    for (int i = 0; i < 600; ++i) f.step(1, {});
    ok(f.give_back(*f.find(id), {9000, 9000}, {}) && f.find(id)->mode == Mode::clock, "and gives it back");
    Duty d; const Line &l = f.lines[0]; d.start(l);
    double now = 1000; d.leaves(0, now);
    bool done = false;
    for (size_t n = 1; n <= l.stops.size(); ++n) { const int s = int(n % l.stops.size()); now = 1000 + (n == l.stops.size() ? l.round : l.stops[n].comes) - l.stops[0].goes + (n == l.stops.size() ? l.stops[0].comes : 0) + (n == 2 ? 100 : 0); ok(!done, "not done yet"); done = d.reaches(s, now); }
    ok(done && std::fabs(d.share() - 6 / 7.f) < .01f, "one of seven was late: " + std::to_string(d.share()));
}
int main(int n, char **v) {
    text();
    if (n > 1) { const Real real(v[1]); std::vector<Line> all; lines(real, all); if (!bad) running(all), near_and_far(all), depot(all, real); }
    printf("timetable: %d ok, %d failed\n", good, bad);
    return bad != 0;
}
