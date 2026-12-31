// The freight job without the game. Usage: g++ -std=c++17 -Wall -Wextra -I.. test.cpp -o /tmp/freight-test && /tmp/freight-test
#include "../freight.h"

#include <map>

using namespace freight;
static int bad = 0;
#define CHECK(c) do { const bool ok_ = (c); printf("  %s %s\n", ok_ ? "ok  " : "FAIL", #c); bad += !ok_; } while (0)

struct World {
    std::map<uint64_t, Car> cars;
    std::vector<std::vector<uint64_t>> trains;
    uint64_t next = 100;
    int64_t earned = 0;
    std::string said, everything;
    int refuse = 0, asked = 0, removed = 0;
    bool marked = false;
    P player;
    float needs = 0;  // refuse, as the mod does, while the locomotive moves or stands closer to the place than this
    Job job;

    World() : job(host()) {
        cars[1] = {{1, 1}, true, {-2230, 505}, 0};
        trains = {{1}};
        player = {-2230, 505};
    }
    Host host() {
        Host h;
        h.spawn = [this](const Place &p, uint32_t kind) -> std::vector<Id> {
            ++asked;
            if (refuse > 0) { --refuse; return {}; }
            if (cars[1].speed > 1 || apart(cars[1].at, p.at) < needs) return {};
            const int n = kind == boxcars_3 ? 3 : kind == boxcars_3_tank ? 4 : 2;
            std::vector<Id> made;
            std::vector<uint64_t> train;
            for (int i = 1; i <= n; ++i) {
                const uint64_t id = next++;
                cars[id] = {{id, id}, false, {p.at.x - p.way_x * 18 * i, p.at.y - p.way_y * 18 * i}, 0};
                made.push_back({id, id}), train.push_back(id);
            }
            trains.push_back(train);
            return made;
        };
        h.remove = [this](const std::vector<Id> &ids) { for (Id i : ids) { cars.erase(i.a); ++removed; } prune(); };
        h.exists = [this](Id i) { return cars.count(i.a) > 0; };
        h.earn = [this](int64_t n) { earned += n; };
        h.say = [this](const std::string &s) { said = s; everything += s + "\n"; };
        h.mark = [this](const P *p, const char *) { marked = p; };
        h.log = [](const char *) {};
        h.pick = [](int) { return 0; };
        return h;
    }
    void prune() {
        for (auto &t : trains)
            t.erase(std::remove_if(t.begin(), t.end(), [&](uint64_t i) { return !cars.count(i); }), t.end());
        trains.erase(std::remove_if(trains.begin(), trains.end(), [](auto &t) { return t.empty(); }), trains.end());
    }
    void tick(double dt = .25, int times = 1) {
        while (times--) {
            View v;
            v.dt = dt, v.player = player;
            for (auto &t : trains) {
                Chain c;
                for (uint64_t i : t) c.push_back(cars[i]);
                if (std::any_of(c.begin(), c.end(), [&](const Car &k) { return apart(k.at, player) < 150; })) v.trains.push_back(c);
            }
            job.tick(v);
        }
    }
    void engine(P at, float speed = 0) { cars[1].at = at, cars[1].speed = speed, player = at; }
    std::vector<uint64_t> &cut() { for (auto &t : trains) if (t[0] != 1) return t; static std::vector<uint64_t> none; return none; }
    void couple() { auto c = cut(); trains.erase(std::find(trains.begin(), trains.end(), c)); for (auto &t : trains) if (t[0] == 1) t.insert(t.end(), c.begin(), c.end()); }
    void uncouple() { for (size_t i = 0; i < trains.size(); ++i) if (trains[i][0] == 1 && trains[i].size() > 1) { std::vector<uint64_t> c(trains[i].begin() + 1, trains[i].end()); trains[i] = {1}; trains.push_back(c); return; } }
    // Puts the locomotive at `from` and its cars after it, that way.
    void lay(P from, float dx, float dy) { engine(from); int k = 0; for (auto &t : trains) if (t[0] == 1) for (uint64_t i : t) cars[i].at = {from.x + dx * 18 * k, from.y + dy * 18 * k, 0}, ++k; }
    void approach(float speed) { const P end = cars[cut().front()].at; engine({end.x, end.y - 22, 0}, speed); tick(); engine({end.x, end.y - 18, 0}, 0); tick(); }
    void to_haul(float speed = 1) { job.start(); tick(); approach(speed); couple(); tick(); }
    void to_loop() { lay({-836.5f, 6427.5f}, .48f, -.877f); tick(); }
    void run_around() { uncouple(); tick(); const auto c = cut(); P south = cars[c[0]].at; for (uint64_t i : c) if (cars[i].at.y < south.y) south = cars[i].at; engine({south.x + 8, south.y - 16, 0}); tick(); couple(); tick(); }
    void to_dock() { lay({-818.1f, 6950}, 0, 1); tick(); uncouple(); tick(); }
};

int main() {
    puts("the whole run");
    {
        World w;
        w.job.start();
        CHECK(w.job.step() == Step::COLLECT && w.marked && w.asked == 0);
        w.tick();
        CHECK(w.asked == 1 && w.cars.size() == 5);
        w.approach(1), w.couple(), w.tick();
        CHECK(w.job.step() == Step::HAUL && w.earned == 50);
        w.uncouple(), w.tick(), w.approach(1), w.couple(), w.tick();
        CHECK(w.earned == 50);  // no pay for doing it again
        w.lay({-600, 5000}, 0, -1), w.tick(.25, 8);
        CHECK(w.job.step() == Step::HAUL);
        w.to_loop();
        CHECK(w.job.step() == Step::AROUND);
        w.uncouple(), w.tick(), w.couple(), w.tick();
        CHECK(w.job.step() == Step::AROUND);  // again at the north end
        w.run_around();
        CHECK(w.job.step() == Step::PUSH);
        w.lay({-818.1f, 6950}, 0, 1), w.tick();
        CHECK(w.job.step() == Step::PUSH && w.asked == 2);  // still coupled
        w.uncouple(), w.tick();
        const int64_t before = w.earned;
        CHECK(w.job.step() == Step::FETCH && before >= 650);
        w.trains.erase(std::find_if(w.trains.begin(), w.trains.end(), [&](auto &t) { return t[0] == 100; }));  // out of the way for approach()
        w.approach(4), w.couple(), w.tick();
        CHECK(w.job.step() == Step::RETURN && w.earned == before);  // too fast for the bonus
        w.lay({-2158.f, 813.f}, 0, 1);
        int k = 0;
        for (auto &t : w.trains) if (t[0] == 1) for (uint64_t i : t) w.cars[i].at = {-2160.f + .076f * 18 * k, 835.f + 18 * k, 0}, ++k;
        w.tick();
        CHECK(w.job.step() == Step::RETURN);
        w.uncouple(), w.tick();
        CHECK(!w.job.on() && !w.marked && w.earned == before + 600 + 400);
        CHECK(w.removed == 4);  // those at the dock, now that the player is far away
        w.engine({0, 0}), w.tick();
        CHECK(w.removed == 8);
        CHECK(w.job.goal().empty());
    }
    puts("the receiving track follows its curve");
    {
        const auto left_at = [](float east) {  // the middle of the curve, that far beside it
            World w;
            w.to_haul(), w.to_loop(), w.run_around(), w.to_dock(), w.tick(6);
            w.trains.erase(std::find_if(w.trains.begin(), w.trains.end(), [&](auto &t) { return t[0] == 100; }));
            w.approach(1), w.couple(), w.tick();
            const P on[] = {{-2155.0f, 905.9f, 0}, {-2158.6f, 889.5f, 0}, {-2161.2f, 872.8f, 0}, {-2162.4f, 856.1f, 0}, {-2161.7f, 839.4f, 0}};
            size_t k = 0;
            for (auto &t : w.trains) if (t[0] == 1) for (uint64_t i : t) w.cars[i].at = {on[k].x + east, on[k].y, 0}, ++k;
            w.player = on[0], w.tick(), w.uncouple(), w.tick();
            return w.everything.find("The run is complete") != std::string::npos;
        };
        CHECK(left_at(0));
        CHECK(left_at(5) && left_at(-5));  // the nodes may still be moved a little
        CHECK(!left_at(9) && !left_at(-9));
        World n;  // the track beside it splits off at the south end
        n.to_haul(), n.to_loop(), n.run_around(), n.to_dock(), n.tick(6);
        n.trains.erase(std::find_if(n.trains.begin(), n.trains.end(), [&](auto &t) { return t[0] == 100; }));
        n.approach(1), n.couple(), n.tick();
        for (auto &t : n.trains) if (t[0] == 1) for (uint64_t i : t) n.cars[i].at = {-2152.7f, 813.7f, 0};
        n.player = {-2152.7f, 813.7f, 0}, n.tick(), n.uncouple(), n.tick();
        CHECK(n.job.step() == Step::RETURN);
    }
    puts("late");
    {
        World w;
        w.to_haul();
        w.tick(60, 41);
        CHECK(w.job.late() == "late" && w.job.on());
    }
    puts("the game brings no cars");
    {
        World w;
        w.refuse = 4;
        w.engine({-2224, 543}), w.job.start(), w.tick(6, 5);
        CHECK(w.job.step() == Step::COLLECT && w.job.goal().find("second siding") != std::string::npos);
        w.tick(6);
        CHECK(w.job.goal().find("Couple") == 0);
        World n;
        n.refuse = 1000;
        n.engine({-2224, 543}), n.job.start(), n.tick(6, 40);
        CHECK(!n.job.on() && n.asked == 8 && n.earned == 0);
    }
    puts("no cars to take back");
    {
        World w;
        w.to_haul(), w.to_loop(), w.run_around();
        w.refuse = 1000;
        w.lay({-818.1f, 6950}, 0, 1), w.tick(6, 6), w.uncouple(), w.tick();
        CHECK(!w.job.on() && w.earned >= 600 + 400);
        CHECK(w.said.find("no cars to take back") != std::string::npos);
    }
    puts("cars lost");
    {
        World w;
        w.to_haul();
        w.cars.erase(101), w.prune(), w.to_loop(), w.run_around(), w.to_dock();
        CHECK(w.job.step() == Step::FETCH && w.everything.find("3 cars delivered: $450") != std::string::npos);
        World n;
        n.to_haul();
        for (uint64_t i = 100; i < 104; ++i) n.cars.erase(i);
        n.prune(), n.tick();
        CHECK(!n.job.on());
    }
    puts("not enough, and stopping early");
    {
        World w;
        w.to_haul(), w.to_loop(), w.run_around();
        w.lay({-812.6f, 6950}, 0, 1), w.tick(), w.uncouple(), w.tick();
        CHECK(w.job.step() == Step::PUSH);  // the east track is for the other cars
        w.job.stop("you ended it");
        const int gone = w.removed;
        w.tick();
        CHECK(!w.job.on() && w.removed == gone);
        World m;
        m.to_haul(), m.job.stop("you ended it");
        for (int i = 1; i < 20; ++i) m.lay({-2200.f + 300 * i, 500}, -1, 0), m.tick();
        CHECK(m.removed == 0);  // the player still hauls them
        m.uncouple(), m.engine({9000, 0}), m.tick();
        CHECK(m.removed == 4);
    }
    puts("pushed all the way");
    {
        World w;
        w.to_haul(), w.lay({-784.0f, 6333.1f}, -.48f, .877f), w.tick();
        CHECK(w.job.step() == Step::PUSH);
        w.job.start();
        CHECK(w.job.step() == Step::PUSH);
    }
    puts("marked tracks");
    {
        const auto line = [](float x, float y, float metres) { std::vector<P> l; for (float d = 0; d <= metres; d += 10) l.push_back({x, y + d, 3}); return l; };
        const std::vector<Section> all{{1, line(-2200, 600, 60)}, {2, line(-2200, 600, 90)}, {3, line(-2220, 600, 120)}, {4, line(-2900, 3100, 200)},
                                       {5, line(-2160, 830, 100)}, {6, {}}};
        const auto cuts = cuts_on(all);
        CHECK(cuts.size() == 2 && cuts[0].where == "marked track 2" && cuts[0].count == 2 && cuts[1].count == 3);
        CHECK(cuts[0].place.at.y == 690 && cuts[0].place.way_y > .99f);
        World w;
        w.player = {-2200, 690};
        w.job.start(all), w.tick();
        CHECK(w.asked == 1 && w.cars.size() == 4 && w.job.goal() == "Couple to the 3 cars on marked track 2");
        World t;  // the same track from its other end: the cars go so that the locomotive meets them, not onto its place
        t.needs = 30;
        t.job.start({all[1]});
        t.engine({-2200, 560}, 0), t.tick();
        CHECK(t.asked == 1 && t.cars.size() == 4 && t.cars[100].at.y > 610 && t.cars[102].at.y > t.cars[100].at.y);
        World n;  // cars left there earlier
        for (uint64_t i = 50; i < 52; ++i) n.cars[i] = {{i, i}, false, {-2200, 600.f + 18 * float(i - 50)}, 0};
        n.trains.push_back({50, 51}), n.player = {-2200, 690};
        n.job.start(all), n.tick();
        CHECK(n.asked == 0 && n.job.goal() == "Couple to the 2 cars on marked track 2");
        World o;  // a train with an engine is in the way
        o.cars[60] = {{60, 60}, true, {-2200, 640}, 0}, o.cars[61] = {{61, 61}, false, {-2200, 620}, 0};
        o.trains.push_back({60, 61}), o.player = {-2200, 690};
        o.job.start(all), o.tick();
        CHECK(o.job.goal().find("before marked track 3") != std::string::npos);
        const auto read = read_sections("section,mode,x,y,z\r\n1,clear,1,2,3\r\n2,cars,-10.5,20,3\r\n2,cars,-10.5,30,3\r\n3,cars,5,6,7\nbroken\n4,keep,1,1,1");
        CHECK(read.size() == 2 && read[0].number == 2 && read[0].line.size() == 2 && read[0].line[1].y == 30 && read[1].line[0].z == 7);
        World f;
        f.job.start({all[0]}), f.tick();
        CHECK(f.job.goal().find("first siding") != std::string::npos);
    }
    puts("driving up to the cars");
    {
        World w;  // the first siding is at -2186.4, 504.3
        w.needs = 30;
        w.job.start();
        w.engine({-2246, 504}, 8), w.tick(6, 10);
        CHECK(w.asked == 0 && w.job.goal() == "Stop about 40 m before the first siding: 60 m now");
        w.engine({-2226, 504}, 0), w.tick(6);
        CHECK(w.asked == 1 && w.job.goal() == "Couple to the 4 cars on the first siding");
        World g;  // the game lists only what is within some 60 m, so a train made from further away could be lost
        g.job.start(), g.engine({-2245, 504}, 0), g.tick(6, 3);
        CHECK(g.asked == 0 && g.job.goal() == "Stop about 40 m before the first siding: 59 m now");
        World n;  // too close: it waits for the locomotive to move, and does not give the siding up
        n.needs = 30;
        n.job.start();
        n.engine({-2206, 504}, 0), n.tick(6, 20);
        CHECK(n.asked == 1 && n.job.step() == Step::COLLECT && n.said.find("40 m away") != std::string::npos);
        CHECK(n.job.goal() == "Move your locomotive about 40 m away from the first siding: 20 m now");
        n.engine({-2216, 504}, 3), n.tick(6, 3);
        CHECK(n.asked == 1);
        n.engine({-2226, 504}, 0), n.tick(6);
        CHECK(n.asked == 2 && n.job.goal() == "Couple to the 4 cars on the first siding");
        World b;  // on the track the cars need
        b.needs = 100;
        b.job.start(), b.engine({-2140, 523}, 0), b.tick(6, 20);
        CHECK(b.asked == 1 && b.job.goal() == "Take your locomotive off the track at the first siding. The cars need that room");
        World f;  // far enough away and still refused: that is not the locomotive's fault
        f.refuse = 1000;
        f.job.start(), f.engine({-2226, 504}, 0), f.tick(6, 5);
        CHECK(f.job.goal().find("second siding") != std::string::npos);
        World d;  // the cars to take back
        d.to_haul(), d.to_loop(), d.run_around();
        d.lay({-818.1f, 6950}, 0, 1), d.cars[1].speed = 2, d.tick(6, 10);
        CHECK(d.asked == 1);
        d.cars[1].speed = 0, d.tick(6);
        CHECK(d.asked == 2);
    }
    printf("%d failed\n", bad);
    return bad != 0;
}
