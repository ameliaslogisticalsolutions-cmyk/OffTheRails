// The locomotive that comes with a freight job, without the game.
// Usage: g++ -std=c++17 -Wall -Wextra -I.. job_loco_test.cpp -o /tmp/job-loco-test && /tmp/job-loco-test
#include "../job_loco.h"

#include <map>

using namespace freight;
static int bad = 0;
#define CHECK(c) do { const bool ok_ = (c); printf("  %s %s\n", ok_ ? "ok  " : "FAIL", #c); bad += !ok_; } while (0)

static Section track(int number, float x, float y, float metres) {  // to the north
    Section s{number, {}};
    for (float d = 0; d <= metres; d += 10)
        s.line.push_back({x, y + d, 3});
    return s;
}

struct World {
    std::map<uint64_t, Car> cars;
    std::vector<std::vector<uint64_t>> trains;
    std::vector<uint64_t> mine;  // the player's own, from before
    uint64_t next = 100;
    Id driven;
    P player, marked;
    std::string said, label;
    std::vector<P> roads;
    std::vector<Place> made;
    int fail = 0, asked = 0, scrapped = 0;
    JobLoco::Tracks tracks;
    Cut origin{"a side track", {{1000, 200, 3}, 0, 1}, {}, 0, track(9, 1000, 0, 200).line};
    JobLoco loco;

    World() : loco(host(), {[](P) { return std::string("Millport"); }, [](float m) { return std::to_string(int(m + .5f)) + " m"; },
                            [this](const Place &p) {
                                ++asked;
                                if (fail > 0 && fail--)
                                    return std::vector<Id>{};
                                made.push_back(p);
                                return std::vector<Id>{add(p.at)};
                            },
                            [this](const std::vector<Id> &ids) { for (Id i : ids) erase(i), ++scrapped; },
                            [this](Id i) { return std::find(mine.begin(), mine.end(), i.a) != mine.end(); }}) {}
    Host host() {
        Host h;
        h.exists = [this](Id i) { return cars.count(i.a) > 0; };
        h.say = [this](const std::string &s) { said = s; };
        h.mark = [this](const P *p, const char *name) { label = p ? name : ""; if (p) marked = *p; };
        h.log = [](const char *) {};
        h.roads = [this](const std::vector<P> &) { return roads; };
        return h;
    }
    Id add(P at, bool engine = true, float speed = 0) {
        cars[next] = {{next, next}, engine, at, speed};
        trains.push_back({next});
        return cars[next++].id;
    }
    void erase(Id i) {
        cars.erase(i.a);
        for (auto &t : trains)
            t.erase(std::remove(t.begin(), t.end(), i.a), t.end());
        trains.erase(std::remove_if(trains.begin(), trains.end(), [](auto &t) { return t.empty(); }), trains.end());
    }
    void tick(double dt = 1, int times = 1) {
        while (times--) {
            View v;
            v.dt = dt, v.player = player;
            for (auto &t : trains) {
                Chain c;
                for (uint64_t i : t) c.push_back(cars[i]);
                if (std::any_of(c.begin(), c.end(), [&](const Car &k) { return apart(k.at, player) < 60; })) v.trains.push_back(c);
            }
            loco.tick(v, driven, tracks);
        }
    }
    void go(P at) { player = at; if (driven) cars[driven.a].at = at; tick(6, 2); }
    // As the script does it: the job marks its own place first.
    void begin() { const P p = origin.place.at; loco.mark(&p, "Collect here"); loco.start(origin); tick(); }
    Id board() { if (!loco.has({next - 1, next - 1})) go(marked); go(made.back().at); driven = {next - 1, next - 1}; tick(); return driven; }
};
static bool has(const std::string &s, const char *what) { return s.find(what) != std::string::npos; }

int main() {
    puts("a locomotive comes on a marked track, once the player is there");
    {
        World w;
        w.tracks.stands = {track(1, 0, 300, 100), track(2, 900, 5000, 100)};
        w.begin();
        CHECK(w.loco.on() && w.loco.fetching() && w.label == "Your locomotive");
        CHECK(w.marked.x == 0 && w.marked.y > 345 && w.marked.y < 355);  // the middle of it
        CHECK(has(w.said, "Millport") && has(w.said, "350 m") && has(w.loco.goal(), "Millport"));
        std::vector<P> to;
        CHECK(!w.loco.heading(to).empty() && to.size() == 1 && to[0].x == 0);
        CHECK(w.asked == 0);
        w.go({0, 310, 3});
        CHECK(w.asked == 1 && w.made.size() == 1 && std::fabs(w.made[0].way_x) < .01f && std::fabs(std::fabs(w.made[0].way_y) - 1) < .01f);
        CHECK(w.loco.fetching() && has(w.loco.goal(), "Get in") && w.loco.has({100, 100}));
        const P p{1000, 200, 3};
        w.loco.mark(&p, "Collect here");  // the job may change its mind meanwhile
        CHECK(w.label == "Your locomotive");
        w.board();
        CHECK(!w.loco.fetching() && w.loco.on() && w.label == "Collect here" && w.marked.x == 1000 && w.loco.goal().empty());
        w.go({5000, 5000, 3});
        CHECK(w.asked == 1 && w.scrapped == 0);
    }
    puts("it faces the cars it is for");
    {
        World w;
        w.tracks.stands = {track(1, 1000, 500, 100)};
        w.begin(), w.go({1000, 540, 3});
        CHECK(w.made.size() == 1 && w.made[0].way_y < 0);
        World n;
        n.tracks.stands = {track(1, 1000, -500, 100)};
        n.begin(), n.go({1000, -450, 3});
        CHECK(n.made.size() == 1 && n.made[0].way_y > 0);
    }
    puts("without marked tracks it comes at Balsero Railyard or the dock, off the track of the cars");
    for (int i = 0; i < 2; ++i) {
        World w;
        w.player = {-2300, 700, 3};
        w.origin = sidings[size_t(i)];
        w.begin();
        CHECK(has(w.said, "Balsero Railyard") && apart(w.marked, sidings[size_t(i)].place.at) > 30);
        CHECK(i == 0 ? w.marked.x < -2170 : w.marked.x > -2170);
    }
    {
        World w;
        w.player = {-900, 7000, 3};
        w.origin = dock_east;
        w.begin();
        CHECK(has(w.said, "cargo dock") && w.marked.x < -815);
    }
    puts("too short, taken or refused tracks are passed over");
    {
        World w;
        w.tracks.stands = {track(1, 0, 100, 20), track(2, 0, 300, 100), track(3, 0, 900, 100)};
        w.begin();
        CHECK(w.marked.y > 345 && w.marked.y < 355);
        w.add({0, 380, 3}, false);
        w.go({0, 340, 3});
        CHECK(w.asked == 0 && w.marked.y > 945 && w.loco.fetching());
        w.fail = 99;
        w.go({0, 950, 3}), w.tick(6, 5);
        CHECK(w.asked == 3 && has(w.said, "Balsero Railyard"));
    }
    puts("when no place works, the player is told and the job goes on");
    {
        World w;
        w.fail = 99, w.player = {-2170, 520, 3};
        w.begin(), w.tick(6, 20), w.go({-818, 7030, 3}), w.tick(6, 20);
        CHECK(!w.loco.fetching() && w.loco.on() && has(w.said, "yourself") && w.label == "Collect here");
        const int asked = w.asked;
        w.tick(6, 20);
        CHECK(w.asked == asked);
    }
    puts("not where a road crosses");
    {
        World w;
        w.tracks.stands = {track(1, 0, 300, 200)};
        w.roads = {{0, 400, 3}};
        w.begin(), w.go({0, 380, 3});
        w.go(w.marked);
        CHECK(w.made.size() == 1 && std::fabs(w.made[0].at.y - 400) > 25);
    }
    puts("it waits for a train that moves there");
    {
        World w;
        w.tracks.stands = {track(1, 0, 300, 100)};
        w.begin();
        const Id t = w.add({6, 350, 3}, true, 9);
        w.go({0, 340, 3});
        CHECK(w.asked == 0 && w.loco.fetching());
        w.erase(t), w.tick();
        CHECK(w.made.size() == 1);
    }
    puts("a player with a locomotive gets none");
    {
        World w;
        w.tracks.stands = {track(1, 0, 30, 100)};
        const Id own = w.add({0, 0, 3});
        w.driven = own;
        w.begin();
        CHECK(w.loco.on() && !w.loco.fetching() && !w.loco.has(own) && w.label == "Collect here" && w.asked == 0);
        w.driven = {}, w.erase(own), w.tick(6, 2);  // but another one if that is lost
        CHECK(w.loco.fetching() && has(w.said, "Millport"));
        World s;
        s.mine = {s.add({0, 20, 3}).a};  // beside it
        s.begin();
        CHECK(!s.loco.fetching());
        World o;
        o.add({0, 20, 3});  // somebody else's
        o.begin();
        CHECK(o.loco.fetching());
        World m;
        m.driven = m.add({0, 0, 3}, false);  // a metro
        m.begin();
        CHECK(m.loco.fetching());
    }
    puts("after the job it goes once the player is far away, and not before");
    {
        World w;
        w.tracks.stands = {track(1, 0, 300, 100)};
        w.begin(), w.board(), w.go({2000, 0, 3});
        w.loco.stop();
        CHECK(!w.loco.on() && has(w.said, "locomotive") && w.loco.has({100, 100}));
        w.go({9000, 0, 3});
        CHECK(w.scrapped == 0);  // still in it
        w.driven = {};
        w.go({9390, 0, 3});
        CHECK(w.scrapped == 0);
        w.go({9410, 0, 3});
        CHECK(w.scrapped == 1 && !w.loco.has({100, 100}));
    }
    puts("the next job takes the same one, if it is still there");
    {
        World w;
        w.tracks.stands = {track(1, 0, 300, 100)};
        w.begin(), w.board(), w.loco.stop();
        w.driven = {}, w.tick();
        w.begin();
        CHECK(!w.loco.fetching() && w.asked == 1 && w.loco.has({100, 100}));
        w.go({3000, 0, 3});
        CHECK(w.scrapped == 0);  // it belongs to the job again
    }
    puts("a job that ends early");
    {
        World w;
        w.tracks.stands = {track(1, 0, 300, 100)};
        w.begin(), w.loco.stop();
        w.go({0, 350, 3});
        CHECK(!w.loco.on() && !w.loco.fetching() && w.asked == 0);
        w.begin(), w.tick(6), w.loco.stop();
        CHECK(w.asked == 1 && w.loco.has({100, 100}));
        w.go({0, 900, 3});
        CHECK(w.scrapped == 1);
    }
    puts("a job that ends before the locomotive is there leaves nothing on the map");
    {
        World w;
        w.begin();
        w.loco.mark(nullptr, "");  // the job takes its own off first
        w.loco.stop();
        CHECK(w.label.empty());
    }
    puts("another one comes close to where the first was lost, not to where the cars were");
    {
        World w;
        w.tracks.stands = {track(1, 0, 300, 100), track(2, 0, 9000, 100)};
        w.begin(), w.board(), w.go({0, 8000, 3});
        const Id lost = w.driven;
        w.driven = {}, w.erase(lost), w.tick();
        CHECK(w.loco.fetching() && w.marked.y > 9000);
    }
    puts("own track goes: all are taken away, but not under the player");
    {
        World w;
        w.tracks.stands = {track(1, 0, 300, 100)};
        w.begin(), w.board(), w.loco.stop();
        w.loco.take_all(w.driven);
        CHECK(w.scrapped == 0);
        w.loco.take_all({});
        CHECK(w.scrapped == 1 && !w.loco.has({100, 100}));
    }
    puts("cars do not come before the player has the locomotive");
    {
        World w;
        bool held = true;
        Host h = w.host();
        h.hold = [&] { return held; };
        int spawned = 0;
        Bringer b(h);
        std::vector<Id> cut;
        View v;
        v.player = {1000, 190, 3};
        const auto make = [&] { ++spawned; return std::vector<Id>{{5, 5}}; };
        CHECK(!b.bring(v, w.origin, cut, make) && spawned == 0 && !b.spent());
        held = false;
        CHECK(b.bring(v, w.origin, cut, make) && spawned == 1);
    }
    printf("%d failed\n", bad);
    return bad != 0;
}
