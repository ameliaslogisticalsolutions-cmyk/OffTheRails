// Cars that wait on side tracks, and where the freight job wants the train to stop. No game needed.
#include "waiting_cars.h"
using namespace freight;
static int bad = 0;
#define CHECK(c) do { const bool ok_ = (c); printf("  %s %s\n", ok_ ? "ok  " : "FAIL", #c); bad += !ok_; } while (0)
int main() {
    std::vector<Id> alive; std::vector<Place> asked; int removed = 0; bool refuse = false; uint64_t next = 100;
    std::vector<uint32_t> kinds;
    Host h;
    h.spawn = [&](const Place &p, uint32_t k) { asked.push_back(p), kinds.push_back(k); std::vector<Id> c; if (!refuse) for (int i = 0; i < 2; ++i) c.push_back({++next, 7}), alive.push_back(c.back()); return c; };
    h.remove = [&](const std::vector<Id> &c) { ++removed; for (Id i : c) alive.erase(std::remove(alive.begin(), alive.end(), i), alive.end()); };
    h.exists = [&](Id i) { return std::find(alive.begin(), alive.end(), i) != alive.end(); };
    h.earn = [](int64_t) {}; h.say = [](const std::string &t) { printf("    said %s\n", t.c_str()); }; h.mark = [](const P *, const char *) {};
    h.log = [](const char *t) { printf("    %s\n", t); }; h.pick = [](int) { return 0; };
    const auto line = [](float x, float y0, float y1) { std::vector<P> l; for (float y = y0; y <= y1; y += 6) l.push_back({x, y, 5}); return l; };
    Waiting w(h);
    const std::vector<Section> all{{1, line(0, 0, 150)}, {2, line(0, 1000, 1050)}, {1001, line(0, 2000, 2120)}, {4, line(9, 0, 150)}, {5, line(18, 0, 150)}, {6, line(27, 0, 150)}};
    w.know(all);
    const auto at = [](float x, float y, std::vector<Chain> t = {}) { View v; v.dt = 1; v.player = {x, y, 5}; v.trains = std::move(t); return v; };
    const auto wait = [&](const View &v, int s = 20, bool on = true, bool job = false) { for (int i = 0; i < s; ++i) w.tick(v, on, job); };
    puts("off, or far away, or during the job: nothing");
    wait(at(0, -40), 20, false), wait(at(0, -300)), wait(at(0, -40), 20, true, true); CHECK(asked.empty());
    puts("too short a track: nothing"); wait(at(0, 1010)); CHECK(asked.empty());
    puts("a train comes past: not while it moves, and not too close once it stands");
    const auto loco = [](float x, float y, float v) { return Chain{{{1, 7}, true, {x, y, 5}, v}}; };
    wait(at(-5, 1990, {loco(-5, 1990, 8)})); CHECK(asked.empty());
    wait(at(-5, 2000, {loco(-5, 2000, 0)}), 1);
    CHECK(asked.size() == 1 && asked[0].at.y > 2035 && asked[0].at.y < 2055 && asked[0].way_y < -.9f && w.cuts() == 1);
    wait(at(-5, 2000, {loco(-5, 2000, 0)})); CHECK(asked.size() == 1);  // once
    puts("they stay while the player has them, and go once he is far away");
    const std::vector<Id> cars = alive;
    const Chain taken{{{1, 7}, true, {0, 3000, 5}, 5}, {cars[0], false, {0, 2980, 5}, 5}, {cars[1], false, {0, 2960, 5}, 5}};
    wait(at(0, 3000, {taken})); CHECK(!removed && w.cuts() == 1);
    wait(at(0, 3500), 5, true, true); CHECK(!removed);  // not during a job
    wait(at(0, 3500)); CHECK(removed == 1 && alive.empty() && !w.cuts());
    puts("and they come again after that");
    wait(at(-5, 2000), 1); CHECK(asked.size() == 2);
    puts("a track with something on it is left alone");
    wait(at(0, -40, {{{{50, 7}, false, {0, 60, 5}, 0}}}), 60);
    CHECK(std::none_of(asked.begin() + 2, asked.end(), [](const Place &p) { return std::fabs(p.at.x) < 1; }) && w.cuts() == 3);
    puts("no more than three at once, and a refusal is not repeated for ever");
    wait(at(9, 200), 60); CHECK(w.cuts() <= 3);
    Waiting x(h); x.know({{1, line(0, 0, 150)}}); refuse = true; asked.clear();
    for (int i = 0; i < 100; ++i) x.tick(at(0, -40), true, false);
    CHECK(asked.size() == 2);
    puts("reading the sections again keeps what is known"); refuse = false, asked.clear();
    Waiting y(h); y.know(all); y.tick(at(0, -40), true, false); y.know(all);
    for (int i = 0; i < 5; ++i) y.tick(at(0, -40), true, false);
    CHECK(asked.size() == 1);

    puts("a road crosses the track: the cars stand on one side of it, and not at all where no side is long enough");
    asked.clear(), alive.clear();
    std::vector<P> roads{{0, 60, 5}};
    h.roads = [&](const std::vector<P> &) { return roads; };
    for (float player : {-40.f, 260.f}) {
        Waiting z(h); z.know({{1, line(0, 0, 216)}}); asked.clear();
        for (int i = 0; i < 60; ++i) z.tick(at(0, player), true, false);
        // The whole train that is made, with its locomotive, reaches some 90 m back from where it is asked for.
        const bool good = asked.size() == 1 && std::min(asked[0].at.y, asked[0].at.y + (asked[0].way_y > 0 ? -89.f : 89.f)) > 75;
        printf("  player at %.0f: %zu, at %.0f\n", player, asked.size(), asked.empty() ? 0. : asked[0].at.y); CHECK(player < 0 ? asked.empty() || good : good);
    }
    { roads = {{0, 40, 5}, {0, 110, 5}}; Waiting z(h); z.know({{1, line(0, 0, 150)}}); asked.clear(); for (int i = 0; i < 60; ++i) z.tick(at(0, -40), true, false); CHECK(asked.empty()); }
    h.roads = nullptr;

    puts("where the job wants the train to stop");
    refuse = false; asked.clear(), alive.clear();
    Job job(h); StopAt s;
    CHECK(!job.stop_at(at(0, 0), s));
    job.start();
    CHECK(job.stop_at(at(-2000, 500), s) && !s.couple && s.ahead == 36 && s.at.x == sidings[0].place.at.x);
    const Place p = sidings[0].place;
    const P near{p.at.x + p.way_x * 45, p.at.y + p.way_y * 45, 3};
    View v; v.player = near; v.dt = .25; v.trains = {{{{1, 7}, true, near, 0}}};
    job.tick(v); CHECK(asked.size() == 1);
    const auto cut = alive;
    const auto cars_at = [&](float y0, float step, float x = -930.4f) { return Chain{{cut[0], false, {x, y0, 6}, 0}, {cut[1], false, {x, y0 - step, 6}, 0}}; };
    v.trains.push_back({{cut[0], false, {p.at.x - p.way_x * 20, p.at.y - p.way_y * 20, 3}, 0}, {cut[1], false, {p.at.x - p.way_x * 40, p.at.y - p.way_y * 40, 3}, 0}});
    CHECK(job.stop_at(v, s) && s.couple && std::fabs(apart(s.at, p.at) - 10) < .5f && s.way_x * p.way_x + s.way_y * p.way_y > .99f);
    v.trains = {{{{1, 7}, true, near, 0}, v.trains[1][0], v.trains[1][1]}}; job.tick(v);
    CHECK(job.step() == Step::HAUL && !job.stop_at(v, s));  // not before the loop
    v.player = {-890.9f, 6538.1f, 6}; CHECK(job.stop_at(v, s) && std::fabs(s.at.y - 6637.6f) < 1 && s.way_y == -1);
    v.trains = {{{{1, 7}, true, {-930.4f, 6637.6f, 6}, 0}, {cut[0], false, {-925.5f, 6614, 6}, 0}, {cut[1], false, {-917, 6590, 6}, 0}}}; v.player = {-930.4f, 6637.6f, 6};
    job.tick(v); CHECK(job.step() == Step::AROUND && !job.stop_at(v, s));
    v.trains = {{{{1, 7}, true, {-930.4f, 6660, 6}, 0}}, cars_at(6614, 20)};
    CHECK(job.stop_at(v, s) && s.couple && std::fabs(s.at.y - 6584) < .1f && s.way_y < -.99f);  // the south end
    v.trains = {{{{1, 7}, true, {-930.4f, 6574, 6}, 0}, cars_at(6614, 20)[1], cars_at(6614, 20)[0]}};
    job.tick(v); CHECK(job.step() == Step::PUSH && job.stop_at(v, s) && s.at.y == 7040 && s.rear && beside(s.at, west_track) < .1f);
    printf("%d failed\n", bad);
    return bad;
}
