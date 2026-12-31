// The trains and cars the player leaves behind: remembered, taken away, put together again. No game needed.
#include "kept_trains.hpp"

using namespace keep;
static int bad = 0;
#define CHECK(c) do { const bool ok_ = (c); printf("  %s %s\n", ok_ ? "ok  " : "FAIL", #c); bad += !ok_; } while (0)

constexpr uint64_t L = 0x9C1EF98E53D915CF, B = 0x9D6CE81487AAFE39, T = 0xDDED95FD84DEC483, H = 0x64784D26585B4C19, M = 0x0D9CA116D9C1B64A,
                   E = 0xB93E52D4DD9036FF, C = 0x2B33B0680B745963;
static std::vector<uint64_t> row(std::initializer_list<std::pair<uint64_t, int>> of) {
    std::vector<uint64_t> r;
    for (auto [m, n] : of) r.insert(r.end(), size_t(n), m);
    return r;
}
static const std::vector<Kind> kinds{  // some of the game's
    {0x968a1e97, row({{L, 1}, {B, 2}})}, {0x85bf7d02, row({{L, 1}, {B, 8}})}, {0xe9d84536, row({{L, 1}, {B, 3}, {T, 1}})},
    {0xc3aae09f, row({{L, 1}})}, {0xc10cdb63, row({{L, 1}, {T, 2}})}, {0xab23b52d, row({{L, 1}, {B, 3}})}, {0xa13533ed, {L, 0, 0}},
    {0x22119d73, row({{L, 1}, {H, 3}, {B, 1}, {H, 2}})}, {0xb95df787, row({{M, 4}})}, {0x834a0c10, row({{E, 1}, {C, 3}})}, {0x92b8aaed, row({{E, 1}, {C, 8}})}};

// A straight track along y at x = 0, and one at x = 9, both from y = -400 to 1400. The real cars are 18 m apart.
struct World {
    struct One { uint64_t model; P at; float way; float speed; };
    std::map<uint64_t, One> cars;
    std::vector<std::vector<uint64_t>> trains;
    std::vector<uint64_t> spawned, job, deleted;
    uint64_t next = 100;
    int makes = 0, refuse = 0, fail_join = 0, settled = 0;
    float end = 1400, start = -400;
    bool loaded = true, aboard = false, wrong_track = false;
    P player;
    std::string said, log;
    Keeper k;
    World() : k(host()) { k.know(kinds); }
    std::vector<uint64_t> *of(uint64_t id) {
        for (auto &t : trains) if (std::count(t.begin(), t.end(), id)) return &t;
        return nullptr;
    }
    void drop(uint64_t id) {
        cars.erase(id);
        if (auto *t = of(id)) {  // the game parts it there
            const size_t i = size_t(std::find(t->begin(), t->end(), id) - t->begin());
            std::vector<uint64_t> rest(t->begin() + long(i) + 1, t->end());
            t->resize(i);
            if (!rest.empty()) trains.push_back(rest);
            trains.erase(std::remove_if(trains.begin(), trains.end(), [](auto &o) { return o.empty(); }), trains.end());
        }
    }
    std::vector<Id> add(const std::vector<uint64_t> &models, P at, float way, bool mine = true) {
        std::vector<Id> ids; std::vector<uint64_t> t;
        for (size_t i = 0; i < models.size(); ++i) {
            cars[next] = {models[i], {at.x, at.y - way * 18 * float(i), 5}, way, 0};
            if (mine) spawned.push_back(next);
            t.push_back(next), ids.push_back({next++, 7});
        }
        trains.push_back(t);
        return ids;
    }
    Host host() {
        Host h;
        h.make = [this](uint32_t kind, const Spot &s, float length) -> std::vector<Id> {
            ++makes;
            const auto it = std::find_if(kinds.begin(), kinds.end(), [&](const Kind &o) { return o.name == kind; });
            const float n = float(it->cars.size());
            CHECK(length > 18 * (n - 1) && std::fabs(std::fabs(s.way_y) - 1) < .01f);
            for (auto &[id, c] : cars) {  // never into one that stands there
                if (std::fabs(c.at.x - s.at.x) > 2) continue;
                const float behind = (s.at.y - c.at.y) * s.way_y;
                if (behind > -18 && behind < 18 * n - .2f) { printf("  FAIL into a car, %.1f behind, %.0f cars\n", behind, n), ++bad; return {}; }
            }
            if (std::none_of(it->cars.begin(), it->cars.end(), [&, i = 0](uint64_t) mutable { return apart(player, {s.at.x, s.at.y - s.way_y * 18 * float(i++), 5}) < 60; })) {
                printf("  FAIL made out of sight\n"), ++bad; return {}; }
            if (refuse > 0) { --refuse; return {}; }
            return add(it->cars, {s.at.x + (wrong_track ? 9 : 0), s.at.y, 5}, s.way_y);
        };
        h.split = [this](Id i) {
            auto *t = of(i.a); const size_t at = size_t(std::find(t->begin(), t->end(), i.a) - t->begin()) + 1;
            std::vector<uint64_t> rest(t->begin() + long(at), t->end());
            if (rest.empty()) return false;
            t->resize(at); trains.push_back(rest); return true;
        };
        h.join = [this](Id last, Id first) {
            auto *a = of(last.a), *b = of(first.a);
            CHECK(a != b && a->back() == last.a && (b->front() == first.a || b->back() == first.a) && is_loco(a->front()));
            const float gap = apart(cars[last.a].at, cars[first.a].at) - 18;
            CHECK(gap >= -.01f && gap < 3.5f);
            if (fail_join > 0) { --fail_join; return false; }
            std::vector<uint64_t> more = *b;
            if (more.back() == first.a) std::reverse(more.begin(), more.end());
            for (uint64_t i : more) cars[i].at.y += gap * (cars[last.a].at.y > cars[first.a].at.y ? 1.f : -1.f);
            a->insert(a->end(), more.begin(), more.end());
            const uint64_t key = first.a, mine = last.a;
            trains.erase(std::remove_if(trains.begin(), trains.end(), [&](auto &t) { return std::count(t.begin(), t.end(), key) && !std::count(t.begin(), t.end(), mine); }), trains.end());
            return true;
        };
        h.remove = [this](const std::vector<Id> &ids) { if (aboard) return false; for (Id i : ids) drop(i.a); return true; };
        h.exists = [this](Id i) { return cars.count(i.a) > 0; };
        h.car = [this](Id i) { const One &c = cars.at(i.a); return Seen{c.model, c.at, 0, c.way, c.speed, is_loco(i.a)}; };
        h.chain = [this](Id i) { std::vector<Id> ids; if (auto *t = of(i.a)) for (uint64_t c : *t) ids.push_back({c, 7}); return ids; };
        h.ours = [this](Id i) { return std::count(spawned.begin(), spawned.end(), i.a) > 0; };
        h.taken = [this](Id i) { return std::count(job.begin(), job.end(), i.a) > 0; };
        h.deleted = [this](Id i) { return std::count(deleted.begin(), deleted.end(), i.a) > 0; };
        h.settle = [this](const std::vector<Id> &, bool) { ++settled; };
        h.along = [this](Spot &s, float m) { s.at.y = std::clamp(s.at.y + s.way_y * m, start, end); return true; };
        h.on_track = [this](P p) { return loaded && (std::fabs(p.x) < 1 || std::fabs(p.x - 9) < 1); };
        h.length = [](uint64_t) { return 18.4f; };  // ends overlap a little
        h.say = [this](const std::string &t) { said = t; printf("    said %s\n", t.c_str()); };
        h.log = [this](const std::string &t) { log += t + "\n"; printf("    %s\n", t.c_str()); };
        return h;
    }
    bool is_loco(uint64_t id) const { const uint64_t m = cars.at(id).model; return m == L || m == E || m == M; }
    void tick(int times = 1) {
        while (times--) {
            View v; v.dt = 1; v.player = player;
            for (auto &t : trains) {
                freight::Chain c;
                for (uint64_t i : t) if (apart(cars[i].at, player) < 60 || !c.empty()) c.push_back({{i, 7}, is_loco(i), cars[i].at, cars[i].speed});
                if (!c.empty()) { c.clear(); for (uint64_t i : t) c.push_back({{i, 7}, is_loco(i), cars[i].at, cars[i].speed}); v.trains.push_back(c); }
            }
            k.tick(v);
        }
    }
    std::vector<uint64_t> models(size_t t = 0) { std::vector<uint64_t> r; if (t < trains.size()) for (uint64_t i : trains[t]) r.push_back(cars[i].model); return r; }
    // Whether the same models stand at the same places again, whichever end is first.
    bool as(const std::vector<std::pair<uint64_t, float>> &was, float within = 4) {
        if (cars.size() != was.size()) return false;
        return std::all_of(was.begin(), was.end(), [&](auto &w) { return std::any_of(cars.begin(), cars.end(), [&](auto &c) { return c.second.model == w.first && std::fabs(c.second.at.y - w.second) < within; }); });
    }
    std::vector<std::pair<uint64_t, float>> now() { std::vector<std::pair<uint64_t, float>> r; for (auto &[i, c] : cars) r.push_back({c.model, c.at.y}); return r; }
    void away_and_back(P to, int wait = 60) { player = {0, 5000, 5}; tick(3); player = to; tick(wait); }
};
static void round_trip(const char *what, const std::vector<uint64_t> &models, float way, P stand, int most_makes, float end = 1400, float start = -400) {
    printf("%s\n", what);
    World w; w.end = end, w.start = start;
    w.add(models, {0, 300, 5}, way);
    w.player = {4, 300, 5}; w.tick(2);
    CHECK(w.k.standing() == 1);
    const auto was = w.now();
    w.player = {0, 5000, 5}; w.tick(2);
    CHECK(w.cars.empty() && w.k.all().size() == 1 && !w.k.standing());
    w.player = stand; w.tick(80);
    CHECK(w.as(was) && w.trains.size() == 1 && w.k.standing() == 1 && w.k.all().size() == 1);
    CHECK(w.makes <= most_makes && w.said.find("back") + 1 + w.said.find("left it") + 1 > 0);
}

int main() {
    puts("what a row is made of");
    const auto parts = [](std::vector<uint64_t> r, bool led) { Keeper k({}); k.know(kinds); std::vector<Kind> good; for (auto &o : kinds) if (!std::count(o.cars.begin(), o.cars.end(), 0)) good.push_back(o); return plan(r, led, good); };
    CHECK(parts(row({{B, 3}}), false).size() == 1 && parts(row({{B, 3}}), false)[0].before == 1);
    CHECK(parts(row({{L, 1}, {B, 3}}), true).size() == 1 && parts(row({{L, 1}, {B, 3}}), true)[0].before == 0);
    CHECK(parts(row({{T, 1}, {B, 1}, {H, 1}}), false).size() == 2);
    CHECK(parts(row({{M, 4}}), true).size() == 1 && parts(row({{L, 1}, {M, 4}}), true).size() == 2 && parts(row({{M, 3}}), true).empty() == false);
    CHECK(parts({0x1234}, false).empty() && parts(row({{B, 21}}), false).empty());

    for (float way : {1.f, -1.f}) {
        round_trip("three boxcars", row({{B, 3}}), way, {4, 290, 5}, 1);
        round_trip("one tank car", row({{T, 1}}), way, {4, 300, 5}, 1);
        round_trip("a locomotive", row({{L, 1}}), way, {4, 300, 5}, 1);
        round_trip("a train the game has", row({{L, 1}, {B, 8}}), way, {4, 300, 5}, 1);
        round_trip("a metro", row({{M, 4}}), way, {4, 300, 5}, 1);
        round_trip("a mixed row, shunted together", row({{T, 1}, {B, 2}, {H, 1}, {B, 1}}), way, {4, 300 - way * 36, 5}, 6);
        round_trip("a mixed train", row({{L, 1}, {T, 1}, {B, 2}, {T, 2}}), way, {4, 300 - way * 45, 5}, 5);
        round_trip("a locomotive with a metro", row({{L, 1}, {M, 4}}), way, {4, 300 - way * 40, 5}, 2);
        round_trip("a passenger train without some of its coaches", row({{E, 1}, {C, 5}}), way, {4, 300, 5}, 1);
    }
    round_trip("two cars at a buffer stop: the helper comes from the open side", row({{B, 2}}), 1, {4, 300, 5}, 1, 310);
    round_trip("the same at the other end", row({{B, 2}}), 1, {4, 290, 5}, 1, 1400, 272);

    puts("a long mixed train comes back as the player walks along it");
    {
        World w; w.add(row({{L, 1}, {T, 2}, {B, 1}, {T, 2}, {B, 2}, {T, 2}, {B, 2}}), {0, 300, 5}, 1);
        w.player = {4, 300, 5}; w.tick(); const auto was = w.now();
        w.player = {0, 5000, 5}; w.tick();
        w.player = {4, 100, 5}; w.tick(40); CHECK(w.k.standing() == 0 && !w.cars.empty() && w.said.find("walk along") != std::string::npos);
        CHECK(to_text(w.k.all()).size() > 500 && w.k.all()[0].cars.size() == 12);  // a save in between has all of it
        for (float y = 100; y < 310; y += 10) w.player = {4, y, 5}, w.tick(6);
        CHECK(w.as(was) && w.k.standing() == 1 && w.trains.size() == 1);
    }
    puts("cars close behind one another on one track");
    {
        World w; w.add(row({{B, 2}}), {0, 300, 5}, 1); w.add(row({{T, 2}}), {0, 300 + 18 * 2 + 6, 5}, 1); w.end = 460;
        w.player = {4, 310, 5}; w.tick(); const auto was = w.now(); CHECK(w.k.standing() == 2);
        w.away_and_back({4, 315, 5}); CHECK(w.as(was) && w.k.standing() == 2 && w.trains.size() == 2);
    }
    puts("while something stands in their place, or moves close by, nothing comes");
    {
        World w; w.add(row({{B, 3}}), {0, 300, 5}, 1); w.player = {4, 300, 5}; w.tick(); w.player = {0, 5000, 5}; w.tick();
        w.add(row({{L, 1}}), {0, 290, 5}, 1, false); w.player = {4, 290, 5}; w.tick(30); CHECK(!w.makes);
        w.cars.begin()->second.at = {0, 345, 5}, w.cars.begin()->second.speed = 9; w.tick(30); CHECK(!w.makes);
        w.cars.begin()->second.speed = 0; w.tick(3); CHECK(w.makes == 1 && w.k.standing() == 1);
        w.cars.clear(), w.trains.clear();
    }
    puts("refused: three tries, then only after the player has been away. Nothing is lost");
    {
        World w; w.add(row({{B, 3}}), {0, 300, 5}, 1); w.player = {4, 300, 5}; w.tick(); w.refuse = 3;
        w.away_and_back({4, 290, 5}); CHECK(w.makes == 3 && w.k.all().size() == 1 && w.said.find("still remembered") != std::string::npos);
        w.away_and_back({4, 290, 5}); CHECK(w.k.standing() == 1 && w.cars.size() == 3);
    }
    puts("a step fails halfway: nothing half is left, and it works the next time");
    {
        World w; w.add(row({{L, 1}, {T, 1}, {B, 2}}), {0, 300, 5}, 1); w.player = {4, 280, 5}; w.tick(); const auto was = w.now(); w.fail_join = 1;
        w.player = {0, 5000, 5}; w.tick(); w.player = {4, 280, 5};
        for (int i = 0; i < 40 && w.fail_join; ++i) w.tick();
        CHECK(w.cars.empty() && w.k.all()[0].cars.size() == 4 && w.k.all()[0].cars[0].model == L);
        w.tick(60); CHECK(w.as(was) && w.k.standing() == 1);
        w.wrong_track = true; w.away_and_back({4, 280, 5}); CHECK(w.cars.empty() && w.k.all().size() == 1);
    }
    puts("uncoupled and coupled: it follows");
    {
        World w; const auto ids = w.add(row({{L, 1}, {B, 3}}), {0, 300, 5}, 1); w.player = {4, 300, 5}; w.tick();
        Host h = w.host(); h.split(ids[1]); w.tick(); CHECK(w.k.all().size() == 2 && w.k.standing() == 2);
        h.join(ids[1], ids[2]); w.tick(); CHECK(w.k.all().size() == 1 && w.k.all()[0].cars.size() == 4 && w.k.all()[0].kind == 0xab23b52d);
    }
    puts("the game's own trains, and those of a job, are not kept; one that is given back is let go");
    {
        World w; const auto ids = w.add(row({{L, 1}, {B, 2}}), {0, 300, 5}, 1, false); w.player = {4, 300, 5}; w.tick(3); CHECK(w.k.all().empty());
        for (Id i : ids) w.spawned.push_back(i.a);
        w.tick(); CHECK(w.k.all().size() == 1);
        w.host().split(ids[0]); w.spawned.clear(); w.tick(); CHECK(w.k.all().size() == 1 && w.k.all()[0].cars.size() == 2);  // the cars stay
        w.job.push_back(ids[1].a); w.tick(); CHECK(w.k.all().empty());
    }
    puts("deleted close by or by the player: forgotten. Dropped by the game: remembered whole");
    {
        World w; auto ids = w.add(row({{B, 3}}), {0, 300, 5}, 1); w.player = {4, 300, 5}; w.tick();
        for (Id i : ids) w.drop(i.a);
        w.tick(); CHECK(w.k.all().empty());
        ids = w.add(row({{B, 3}}), {0, 300, 5}, 1); w.tick(); w.player = {0, 600, 5}; w.drop(ids[2].a); w.tick(); CHECK(w.k.all().size() == 1 && w.k.all()[0].cars.size() == 3 && w.cars.empty());
        w.player = {4, 300, 5}; w.tick(30); CHECK(w.cars.size() == 3);
        w.player = {0, 600, 5}; w.tick(); std::vector<uint64_t> all;
        for (auto &[i, c] : w.cars) all.push_back(i);
        for (uint64_t i : all) w.deleted.push_back(i), w.drop(i);
        w.tick(); CHECK(w.k.all().empty());
    }
    puts("off the track: not kept");
    {
        World w; w.add(row({{B, 2}}), {0, 300, 5}, 1); w.player = {4, 300, 5}; w.tick(); w.cars.begin()->second.at.x = 5;
        w.tick(5); CHECK(w.k.all().size() == 1); w.tick(20); CHECK(w.k.all().empty());
    }
    puts("saved, and loaded in another game");
    {
        World w; w.add(row({{L, 1}, {B, 3}}), {0, 300, 5}, -1); w.add(row({{T, 2}}), {9, 200, 5}, 1); w.player = {4, 300, 5}; w.tick(); w.player = {4, 200, 5}; w.tick();
        const std::string text = to_text(w.k.all()); const auto was = w.now();
        World n; n.k.start(from_text(text)); n.loaded = false; n.player = {4, 230, 5}; n.tick(30); CHECK(!n.makes && n.k.all().size() == 2 && to_text(n.k.all()) == text);
        n.loaded = true; n.tick(40); n.player = {4, 300, 5}; n.tick(40); CHECK(n.as(was) && n.k.standing() == 2);
        CHECK(about(n.k.all(), [&](uint64_t m) { return n.k.is_engine(m); }) == "1 train, 2 loose cars");
        puts("loading takes away what is there, but not with the player in it, or while it moves");
        n.aboard = true; CHECK(!n.k.load({}) && n.k.all().size() == 2 && n.cars.size() == 6); n.aboard = false;
        n.cars.begin()->second.speed = 3; CHECK(!n.k.load({})); n.cars.begin()->second.speed = 0;
        CHECK(n.k.load({}) && n.cars.empty() && n.k.all().empty());
        CHECK(from_text("nonsense\n#\n\n,,,\n").empty() && from_text(text.substr(0, text.size() / 2)).size() <= 2);
    }
    puts("a save of the game was loaded: all are gone, with the player right there, and still remembered");
    {
        World w; w.add(row({{B, 2}}), {0, 300, 5}, 1); w.player = {4, 300, 5}; w.tick(); w.cars.clear(), w.trains.clear();
        w.k.lost(); w.tick(20); CHECK(w.k.standing() == 1 && w.cars.size() == 2);
    }
    puts("own track goes out: only what stands on it goes");
    {
        World w; w.add(row({{B, 2}}), {0, 300, 5}, 1); w.add(row({{T, 2}}), {9, 300, 5}, 1); w.player = {4, 300, 5}; w.tick();
        w.k.put_away([](P p) { return p.x > 5; }); CHECK(w.cars.size() == 2 && w.k.all().size() == 2 && w.k.remembered().size() == 1 && w.k.remembered()[0].size() == 2);
        w.tick(20); CHECK(w.cars.size() == 4 && w.k.standing() == 2);
    }
    printf("%d failed\n", bad);
    return bad;
}
