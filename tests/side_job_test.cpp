// Random jobs for the cars that wait on side tracks, without the game.
// Usage: g++ -std=c++17 -Wall -Wextra -I.. side_job_test.cpp -o /tmp/side-job-test && /tmp/side-job-test
#include "../side_job.h"

#include <map>
#include <set>

using namespace freight;
static int bad = 0;
#define CHECK(c) do { const bool ok_ = (c); printf("  %s %s\n", ok_ ? "ok  " : "FAIL", #c); bad += !ok_; } while (0)

static std::vector<P> line(float x, float y, float metres) {  // to the north
    std::vector<P> l;
    for (float d = 0; d <= metres; d += 10)
        l.push_back({x, y + d, 3});
    return l;
}

struct World {
    std::map<uint64_t, Car> cars;
    std::vector<std::vector<uint64_t>> trains{{1}};
    uint64_t next = 100;
    int64_t earned = 0;
    std::string said, marked;
    int removed = 0, scrapped = 0, picks = 0;
    std::vector<P> roads;  // where roads cross, found once the player is within 100 m
    std::vector<int> pick_list;  // these first
    double raise = 1;
    P player;
    std::vector<Section> tracks{{1, line(0, 0, 130)}, {2, line(50, 5000, 130)}, {3, line(90, 5000, 60)}, {4, line(200, 300, 200)}};
    Waiting waiting;
    SideJob job;

    World() : waiting(host()), job(host(), {[](P) { return std::string("Millport"); }, [](float m) { return std::to_string(int(m + .5f)) + " m"; },
                                        [this](const Place &p, uint32_t kind) { return whole(p, kind); }, [this](const std::vector<Id> &ids) { for (Id i : ids) cars.erase(i.a), ++scrapped; prune(); }}) {
        cars[1] = {{1, 1}, true, {}, 0};
        waiting.know(tracks);
    }
    Host host() {
        Host h;
        h.spawn = [this](const Place &p, uint32_t kind) {
            std::vector<Id> made;
            std::vector<uint64_t> train;
            for (int i = 1; i <= (kind == boxcars_3 ? 3 : kind == boxcars_3_tank ? 4 : kind == 0x834A0C10 ? 3 : 2); ++i, ++next) {
                cars[next] = {{next, next}, false, {p.at.x - p.way_x * 18 * i, p.at.y - p.way_y * 18 * i, 3}, 0};
                made.push_back({next, next}), train.push_back(next);
            }
            trains.push_back(train);
            return made;
        };
        h.remove = [this](const std::vector<Id> &ids) { for (Id i : ids) cars.erase(i.a), ++removed; prune(); };
        h.exists = [this](Id i) { return cars.count(i.a) > 0; };
        h.earn = [this](int64_t n) { earned += n; };
        h.raise = [this] { return raise; };
        h.say = [this](const std::string &s) { said = s; };
        h.mark = [this](const P *p, const char *name) { marked = p ? name : ""; };
        h.log = [](const char *) {};
        h.roads = [this](const std::vector<P> &line) {
            std::vector<P> on;
            for (P p : roads)
                if (beside(p, line) < 1 && apart(p, player) < 100) on.push_back(p);
            return on;
        };
        h.pick = [this](int below) {
            if (pick_list.empty()) return picks % below;
            const int p = pick_list.front();
            pick_list.erase(pick_list.begin());
            return p % below;
        };
        return h;
    }
    std::vector<Id> whole(const Place &p, uint32_t kind) {
        std::vector<Id> made;
        std::vector<uint64_t> train;
        for (int i = 0; i < (kind == 0x98E510B0 ? 1 : 4); ++i, ++next) {
            cars[next] = {{next, next}, i == 0 || kind == 0xB95DF787, {p.at.x, p.at.y - p.way_y * 24 * float(i), 5}, 0};
            made.push_back({next, next}), train.push_back(next);
        }
        trains.push_back(train);
        return made;
    }
    void prune() {
        for (auto &t : trains)
            t.erase(std::remove_if(t.begin(), t.end(), [&](uint64_t i) { return !cars.count(i); }), t.end());
        trains.erase(std::remove_if(trains.begin(), trains.end(), [](auto &t) { return t.empty(); }), trains.end());
    }
    View view(double dt) {
        View v;
        v.dt = dt, v.player = player;
        for (auto &t : trains) {
            Chain c;
            for (uint64_t i : t) c.push_back(cars[i]);
            if (std::any_of(c.begin(), c.end(), [&](const Car &k) { return apart(k.at, player) < 150; })) v.trains.push_back(c);
        }
        return v;
    }
    // As the mod's script does it.
    void tick(double dt = 1, int times = 1, bool other_job = false) {
        while (times--) {
            const View v = view(dt);
            job.tick(v);
            waiting.tick(v, true, other_job || job.on());
            for (const Waiting::Taken &t : waiting.taken())
                if (!other_job && !job.on())
                    job.start(t, waiting.sections(), v);
        }
    }
    void engine(P at) { cars[1].at = at, player = at; }
    std::vector<uint64_t> &mine() { for (auto &t : trains) if (t[0] == 1) return t; return trains[0]; }
    void couple(size_t many = 99) {
        for (size_t i = 0; i < trains.size(); ++i)
            if (trains[i][0] != 1 && apart(cars[trains[i][0]].at, player) < 150) {
                auto c = trains[i];
                const size_t n = std::min(many, c.size());
                mine().insert(mine().end(), c.begin(), c.begin() + long(n));
                c.erase(c.begin(), c.begin() + long(n));
                trains[i] = c;
                prune();
                return;
            }
    }
    void uncouple() { std::vector<uint64_t> c(mine().begin() + 1, mine().end()); mine() = {1}; trains.push_back(c); }
    void lay(P first, float dy) { int k = 0; for (uint64_t i : mine()) cars[i].at = {first.x, first.y + dy * 20 * float(k++), 3}; player = first; }
    void to_cars() { engine({0, -38, 3}), tick(10, 2); }     // some come to track 1
    void begin() { to_cars(), couple(), tick(); }
};

int main() {
    puts("coupling to waiting cars starts a job for them");
    {
        World w;
        w.to_cars();
        CHECK(w.waiting.cuts() == 1 && !w.job.on());
        w.couple(), w.tick();
        CHECK(w.job.on() && w.job.has({100, 100}) && !w.job.has({1, 1}));
        CHECK(w.said.find("Millport") != std::string::npos && w.said.find("$") != std::string::npos);
        CHECK(w.job.goal().find("Millport") != std::string::npos && !w.marked.empty() && !w.job.late().empty());
        std::vector<P> to;
        CHECK(!w.job.heading(to).empty() && to.size() == 1 && to[0].x == 50 && to[0].y > 5000 && to[0].y < 5130);  // 3 is too short, 4 is next door
    }
    puts("delivering them pays once");
    {
        World w;
        w.begin();
        w.lay({50, 5120, 3}, -1), w.tick(1, 3);
        CHECK(w.job.on() && w.earned == 0);  // still coupled
        w.uncouple(), w.cars[100].speed = 2, w.tick();
        CHECK(w.job.on());                   // still rolling
        w.cars[100].speed = 0, w.tick();
        const int64_t got = w.earned;
        CHECK(!w.job.on() && got > 0 && w.marked.empty() && w.job.goal().empty());
        w.couple(), w.tick(1, 3);
        CHECK(!w.job.on() && w.earned == got);  // the same cars are no new job
        w.uncouple(), w.tick();
        CHECK(w.removed == 0);
        w.engine({0, 9000}), w.tick();
        CHECK(w.cars.size() == 1);
        // Late, the bonus is not paid. A higher rank gets more for the same.
        World l;
        l.begin(), l.tick(60, 200);
        CHECK(l.job.late() == "late");
        l.lay({50, 5120, 3}, -1), l.uncouple(), l.tick();
        CHECK(!l.job.on() && l.earned > 0 && l.earned < got);
        World r;
        r.raise = 2;
        r.begin(), r.lay({50, 5120, 3}, -1), r.uncouple(), r.tick();
        CHECK(std::abs(r.earned - 2 * got) <= 20);  // both are rounded
    }
    puts("cars somewhere else are not delivered");
    {
        World w;
        w.begin(), w.lay({54.5f, 5120, 3}, -1), w.uncouple(), w.tick();
        CHECK(w.job.on());
        World o;  // one of them stands out at the switch
        o.begin(), o.lay({50, 5050, 3}, -1), o.uncouple(), o.tick();
        CHECK(o.job.on());
    }
    puts("only cars that waited, and only without another job");
    {
        World w;
        w.cars[50] = {{50, 50}, false, {0, -60, 3}, 0}, w.trains.push_back({50}), w.engine({0, -80, 3});
        w.waiting.know({}), w.couple(), w.tick(1, 3);
        CHECK(!w.job.on());
        World o;
        o.to_cars(), o.couple(), o.tick(1, 2, true), o.tick(1, 3);
        CHECK(!o.job.on());
        World m;  // moved by hand before, with a train that keeps watch
        m.to_cars();
        for (uint64_t i : {100, 101}) m.cars[i].at.y += 0;
        m.waiting.claims(m.view(1).trains[1]);
        for (auto &[i, c] : m.cars) if (i != 1) c.at.y += 8;
        m.waiting.claims(m.view(1).trains[1]), m.couple(), m.tick(1, 2);
        CHECK(!m.job.on());
        World l;  // without that watch, such cars are still taken away once they are left behind
        l.to_cars(), l.couple(), l.tick(), l.job.stop("you ended it"), l.uncouple(), l.engine({0, 9000}), l.tick(1, 2);
        CHECK(l.cars.size() == 1);
        World k;  // the check for kept trains sees them first
        k.to_cars(), k.couple(), k.waiting.claims(k.view(1).trains[0]), k.tick();
        CHECK(k.job.on());
    }
    puts("some of the cars");
    {
        World w;
        w.to_cars(), w.couple(2), w.tick();
        CHECK(w.job.on() && w.job.has({101, 101}) && !w.job.has({102, 102}));
    }
    puts("ending it early, and cars that are gone");
    {
        World w;
        w.begin(), w.waiting.claims(w.view(1).trains[0]), w.job.stop("you ended it");
        CHECK(!w.job.on() && w.earned == 0 && w.said.find("you ended it") != std::string::npos && w.marked.empty() && !w.job.has({100, 100}));
        w.engine({0, 9000}), w.tick(1, 3);
        CHECK(w.removed == 0);  // they are the player's
        World n;
        n.begin();
        for (uint64_t i = 100; i < 104; ++i) n.cars.erase(i);
        n.prune(), n.tick();
        CHECK(!n.job.on() && n.earned == 0);
    }
    puts("where to");
    {
        World w;
        w.tracks[1].line = line(50, 5000, 60);  // nowhere left but the two fixed places
        w.waiting.know(w.tracks), w.begin();
        CHECK(w.job.on() && (w.said.find("Balsero Railyard") != std::string::npos || w.said.find("cargo dock") != std::string::npos));
        World f;  // a train that is kept there takes the place
        f.to_cars(), f.couple();
        View v = f.view(1);
        v.trains.push_back({{{70, 70}, false, {50, 5060, 3}, 0}});
        f.waiting.tick(v, true, false);
        std::set<float> x;
        for (const Waiting::Taken &t : f.waiting.taken()) {
            f.job.start(t, f.waiting.sections(), v);
            std::vector<P> to;
            f.job.heading(to), x.insert(to.at(0).x);
        }
        CHECK(x.size() == 1 && !x.count(50));
        std::set<std::string> goals;  // it is random
        for (int i = 0; i < 30; ++i) { World r; r.to_cars(), r.couple(), r.picks = i, r.tick(), goals.insert(r.said); }
        CHECK(goals.size() > 5);
    }
    puts("where to stop");
    {
        World w;
        StopAt s;
        w.begin();
        CHECK(!w.job.stop_at(s));  // far away
        w.lay({50, 4800, 3}, -1), w.tick();
        CHECK(w.job.stop_at(s) && s.at.y == 5130 && s.way_y < -.9f && s.ahead > 0);
        w.lay({50, 5100, 3}, -1), w.tick();
        CHECK(w.job.stop_at(s) && s.at.y == 5130);
        World n;
        n.begin(), n.lay({50, 5300, 3}, 1), n.tick();
        CHECK(n.job.stop_at(s) && s.at.y == 5000 && s.way_y > .9f);
        n.lay({50, 5010, 3}, 1), n.uncouple(), n.tick();
        CHECK(!n.job.on());  // all of them have room where the marker is
    }
    puts("a service that is drawn in advance");
    {
        World w;
        CHECK(!w.job.next());
        w.engine({0, -900, 3}), w.pick_list = {50, 1, 0, 0, 0, 0, 0};  // freight, from the track at x 200
        w.job.keep_offer(w.view(1), w.tracks);
        const SideJob::Service *n = w.job.next();
        CHECK(n && n->type == SideJob::Type::FREIGHT && n->from.find("Millport") != std::string::npos && n->cars == 4 && n->pay > 0 && n->minutes > 8);
        const std::string load = n->load, to = n->to.name;
        w.picks = 3, w.job.keep_offer(w.view(300), w.tracks);
        CHECK(w.job.next()->load == load && w.job.next()->to.name == to);  // stays for a while
        CHECK(!w.job.begin() && w.job.on() && !w.job.next() && w.said.find(load) != std::string::npos && w.job.late().empty());
        std::vector<P> at;
        CHECK(!w.job.heading(at).empty() && at.at(0).x == 200 && w.marked == "Collect here");
        w.tick(1, 3);
        CHECK(w.cars.size() == 1 && w.job.goal().find("Go to") == 0);
        w.engine({200, 262, 3}), w.tick(1, 2);
        StopAt s;
        CHECK(w.cars.size() == 5 && w.job.has({100, 100}) && w.job.goal() == "Couple to " + load && w.cars[100].at.y > 300);
        w.tick(60, 5);
        CHECK(w.job.late().empty());  // the time does not run yet
        w.couple(), w.tick();
        CHECK(!w.job.late().empty() && w.marked == "Deliver here" && w.job.goal().find(to) != std::string::npos);
        w.job.heading(at);
        const float y = at.at(0).y > 6900 ? 7030 : 5120;
        w.lay({at[0].x, y, 3}, -1), w.uncouple(), w.tick();
        CHECK(!w.job.on() && w.earned > 0);
    }
    puts("the game brings no cars for it, or they are left alone");
    {
        World w;
        w.engine({0, -900, 3}), w.pick_list = {50, 1, 0, 0, 0, 0, 0}, w.job.keep_offer(w.view(1), w.tracks), w.job.begin();
        w.engine({200, 262, 3}), w.tick();
        CHECK(w.job.on() && w.cars.size() == 5);
        w.job.stop("you ended it"), w.engine({200, -600, 3}), w.tick();
        CHECK(w.cars.size() == 1);  // nobody took them
    }
    puts("roads across the track");
    {
        const auto collect = [](World &w) {
            w.roads = {{200, 330, 3}};
            w.engine({0, -900, 3}), w.pick_list = {50, 1, 0, 0, 0, 0, 0}, w.job.keep_offer(w.view(1), w.tracks), w.job.begin();
            w.engine({200, 180, 3}), w.tick(1, 5);  // too far away for the roads to be there
            w.engine({200, 262, 3}), w.tick(1, 9);
            w.engine({200, 310, 3}), w.tick(1, 9);
            for (auto &[i, c] : w.cars) if (i >= 100 && std::fabs(c.at.y - 330) < 24) return false;
            return w.cars.size() == 5 && w.job.on();
        };
        World w;
        CHECK(collect(w));
        w.job.stop("you ended it"), w.engine({200, -900, 3}), w.tick(1, 9);
        CHECK(w.cars.size() == 1 && collect(w));  // the second one too
        // Where they go
        World d;
        d.tracks[1].line = line(50, 5000, 200), d.waiting.know(d.tracks), d.begin();
        d.roads = {{50, 5050, 3}};
        d.lay({50, 5080, 3}, -1), d.tick(1, 9), d.uncouple(), d.tick(1, 3);
        CHECK(d.job.on() && d.earned == 0 && d.said.find("road") != std::string::npos);
        d.couple(), d.lay({50, 5170, 3}, -1), d.tick(), d.uncouple(), d.tick(1, 3);
        CHECK(!d.job.on() && d.earned > 0);
        World n;  // no room beside the road: anywhere will do
        n.begin(), n.roads = {{50, 5060, 3}}, n.lay({50, 5120, 3}, -1), n.tick(1, 9), n.uncouple(), n.tick();
        CHECK(!n.job.on() && n.earned > 0);
    }
    puts("stock moves");
    for (int kind = 0; kind < 4; ++kind) {
        World w;
        w.engine({-812.5f, 6500, 5}), w.pick_list = {5, kind}, w.job.keep_offer(w.view(1), w.tracks);
        const SideJob::Service n = *w.job.next();
        printf("  %s: %s, %s to %s, %s\n", SideJob::name_of(n.type), n.load.c_str(), n.from.c_str(), n.to.name.c_str(), w.job.pays(n).c_str());
        CHECK(n.type == SideJob::Type::STOCK && n.load.find("new") != std::string::npos && n.to.name.find("Balsero") != std::string::npos);
        CHECK(!w.job.begin() && w.job.on());
        w.engine({-812.5f, 6922, 5}), w.tick(1, 2);
        CHECK(w.cars.size() == (kind == 0 ? 4 : kind == 2 ? 2 : 5) && w.job.late().empty());
        float back = 0;
        for (auto &[i, c] : w.cars) back = std::max(back, c.at.y);
        CHECK(back < 7040);  // clear of the road
        if (n.whole) {  // driven by itself; the player's own locomotive stays at the dock
            w.player = w.cars[100].at;
            for (auto &[i, c] : w.cars) if (i >= 100) c.at.y -= 10, c.speed = 3;
            w.tick();
            CHECK(!w.job.late().empty());
            const P r[] = {{-2162.4f, 856.1f, 3}, {-2161.7f, 839.4f, 3}, {-2160.8f, 829.2f, 3}, {-2158.2f, 813.8f, 3}};
            for (auto &[i, c] : w.cars) if (i >= 100) c.at = r[i - 100];
            w.player = r[0], w.tick();
            CHECK(w.job.on());  // passing by is not enough
            for (auto &[i, c] : w.cars) c.speed = 0;
            w.tick(1, 2);
            CHECK(w.job.on());
            w.tick(1, 2);
        } else {
            w.couple(), w.tick();
            CHECK(!w.job.late().empty());
            const P r[] = {{-2161.7f, 839.4f, 3}, {-2160.8f, 829.2f, 3}, {-2158.2f, 813.8f, 3}};
            for (auto &[i, c] : w.cars) if (i >= 100) c.at = r[i - 100];
            w.engine({-2162.4f, 856.1f, 3}), w.tick(1, 5);
            CHECK(w.job.on());
            w.uncouple(), w.tick();
        }
        CHECK(!w.job.on() && w.earned == n.pay + n.bonus);
        w.player = {0, -3000, 0}, w.tick();
        CHECK(w.cars.size() == 1 && (w.scrapped > 0) == n.whole);
    }
    puts("what is drawn");
    {
        std::map<std::string, int> types;
        World w;
        srand(1);
        for (int i = 0; i < 2000; ++i) {
            w.pick_list.clear();
            for (int k = 0; k < 12; ++k) w.pick_list.push_back(rand());
            w.job.keep_offer(w.view(700), w.tracks);
            ++types[SideJob::name_of(w.job.next()->type)];
        }
        for (auto &[t, n] : types) printf("  %4d %s\n", n, t.c_str());
        CHECK(types.size() == 5 && types["Stock move"] > 150 && types["Stock move"] < 330);
        w.pick_list = {20}, w.job.keep_offer(w.view(700), w.tracks);
        CHECK(w.job.begin() && !w.job.on());  // the freight run is the caller's
    }
    printf("%d failed\n", bad);
    return bad != 0;
}
