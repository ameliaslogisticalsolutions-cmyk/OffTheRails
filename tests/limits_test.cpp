// Checks speed_limits.hpp and yards.hpp. Needs no game: c++ -std=c++17 -I<source> limits_test.cpp
#include "speed_limits.hpp"
#include "yards.hpp"
#include <cstdio>
static int failed = 0, checks = 0;
#define CHECK(what) (++checks, (what) ? void() : (++failed, void(printf("line %d: %s\n", __LINE__, #what))))
using namespace speed_limits;
struct Pen {  // draws a path, with a point every 8 m or so
    std::vector<Point> path{{0, 0}};
    float x = 0, y = 0, way = 0;
    Point::Kind kind = Point::LINE;
    Pen &straight(float long_) { return curve(long_, 0); }
    Pen &on(Point::Kind k) { return kind = k, *this; }
    Pen &curve(float long_, float radius) {
        const int n = std::max(1, int(long_ / 8));
        for (int i = 0; i < n; ++i) {
            const float d = long_ / float(n), turn = radius ? d / radius : 0;
            x += std::cos(way + turn / 2) * d, y += std::sin(way + turn / 2) * d, way += turn;
            path.push_back({x, y, kind});
        }
        return *this;
    }
};
static std::vector<int> mph(const std::vector<Zone> &z) { std::vector<int> all; for (const Zone &o : z) all.push_back(int(std::lround(o.limit * 2.23694f))); return all; }
static std::vector<int> of(const Pen &p) { return mph(zones(p.path, rules(false))); }
using V = std::vector<int>;
int main() {
    CHECK(zones({}, rules(false)).empty() && zones({{0, 0}}, rules(false)).empty() && zones({{0, 0}, {0, 0}, {0, 0}}, rules(false)).empty());
    CHECK(of(Pen().straight(3000)) == V{80} && std::lround(zones(Pen().straight(3000).path, rules(true))[0].limit * 3.6f) == 130);
    CHECK(of(Pen().on(Point::SIDE).straight(3000)) == V{45} && of(Pen().on(Point::YARD).straight(3000)) == V{15});
    CHECK(std::lround(zones(Pen().on(Point::YARD).straight(300).path, rules(true))[0].limit * 3.6f) == 25);
    for (float radius : {100.f, -100.f}) CHECK(of(Pen().straight(4000).curve(200, radius).straight(4000)) == (V{80, 40, 80}));
    // as it was up to 0.6.18: 35, 80 and 35 again in under a minute
    CHECK(of(Pen().straight(9000).curve(200, 75).straight(1200).curve(200, 75).straight(9000)) == (V{80, 35, 80}));
    CHECK(of(Pen().straight(9000).curve(200, 75).straight(5000).curve(200, 75).straight(9000)) == (V{80, 35, 80, 35, 80}));
    // a yard is 15 all through, whatever its curves, and the line beside it keeps its own
    CHECK(of(Pen().straight(9000).on(Point::YARD).curve(200, 200).straight(500).on(Point::LINE).straight(9000)) == (V{80, 15, 80}));
    CHECK(of(Pen().straight(9000).on(Point::YARD).straight(500).on(Point::LINE).straight(1000).curve(200, 100).straight(9000)) == (V{80, 15, 40, 80}));
    CHECK(of(Pen().straight(9000).on(Point::YARD).straight(500).on(Point::LINE).straight(300).on(Point::YARD).straight(500).on(Point::LINE).straight(9000)) == (V{80, 15, 80}) ||
          of(Pen().straight(9000).on(Point::YARD).straight(500).on(Point::LINE).straight(300).on(Point::YARD).straight(500).on(Point::LINE).straight(9000)) == (V{80, 15, 15, 15, 80}));
    CHECK(of(Pen().straight(9000).on(Point::YARD).straight(500).on(Point::LINE).straight(1500).on(Point::YARD).straight(500).on(Point::LINE).straight(9000)) == (V{80, 15, 35, 15, 80}));
    // never higher than a curve allows, and in order without gaps, for many random lines
    unsigned seed = 1;
    const auto any = [&](int n) { return int((seed = seed * 1103515245 + 12345) >> 16 & 0x7FFF) % n; };
    for (int k = 0; k < 200; ++k) {
        Pen p;
        for (int i = 0; i < 25; ++i) p.on(any(6) ? Point::LINE : any(2) ? Point::SIDE : Point::YARD).curve(60 + float(any(900)), any(2) ? 0 : float(60 + any(900)) * (any(2) ? 1 : -1));
        for (bool metric : {false, true}) {
            Rules r = rules(metric), raw = r;
            const auto z = zones(p.path, r);
            float along = 0;
            bool fine = true;
            for (size_t i = 1; i < z.size(); ++i) fine = fine && std::fabs(z[i].from - z[i - 1].to) < .1f;
            size_t at = 0;
            for (size_t i = 1; i < p.path.size(); ++i) {
                along += std::hypot(p.path[i].x - p.path[i - 1].x, p.path[i].y - p.path[i - 1].y);
                while (at + 1 < z.size() && z[at].to < along - .5f) ++at;
                const float most = p.path[i].kind == Point::YARD ? r.yard : p.path[i].kind == Point::SIDE ? r.side : r.line;
                fine = fine && z[at].limit * r.unit <= most + .01f;
                if (i > 5 && i + 5 < p.path.size()) {  // the curve here
                    const Point a = p.path[i - 4], b = p.path[i], c = p.path[i + 4];
                    const float t = std::fabs(std::remainder(std::atan2(c.y - b.y, c.x - b.x) - std::atan2(b.y - a.y, b.x - a.x), 6.2831853f)), l = (std::hypot(b.x - a.x, b.y - a.y) + std::hypot(c.x - b.x, c.y - b.y)) / 2;
                    fine = fine && z[at].limit * z[at].limit * t / l / 9.81f < .42f;
                }
            }
            (void)raw;
            CHECK(fine);
        }
    }
    const std::vector<Zone> z{{0, 1000, 35}, {1000, 1200, 18}, {1200, 1700, 30}, {1700, 1800, 9}, {1800, 4000, 35}};
    CHECK(look({}, 0, 100, 30, 4).limit < 0 && look(z, 800, 999, 30, 4).limit == 35 && look(z, 801, 1001, 30, 4).limit == 18);
    CHECK(look(z, 1199, 1399, 18, 4).limit == 18 && look(z, 1201, 1401, 18, 4).limit == 30 && look(z, 500, 800, 34, 4).slow_down);
    // yards: a lone own line of 1 km is a running line; one of 500 m, and one with two tracks beside it, are not
    car_tracks::Track t;
    uint32_t id = 0;
    const auto lay = [&](float x, float y, float length) { const uint32_t first = id; for (float s = 0; s <= length; s += 10) { car_tracks::Node n; n.at = {x + s, y, 0}, n.own = true; if (id > first) n.next = {id - 1}; t[id++] = n; } return first; };
    const uint32_t lone = lay(0, 0, 1000), small = lay(0, 1000, 500), middle = lay(0, 2005, 1000);
    lay(0, 2000, 1000), lay(0, 2010, 1000);
    const auto lines = yards::running_lines(t);
    CHECK(lines.count(yards::step(lone + 5, lone + 6)) && !lines.count(yards::step(small + 5, small + 6)) && !lines.count(yards::step(middle + 5, middle + 6)));
    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
