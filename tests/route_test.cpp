// A siding that can only be reached by backing into it, on a line that is also a long loop.
#include "../src/route.hpp"
#include <cstdio>
static int bad = 0;
#define CHECK(x) (printf("  %s %s\n", (x) ? "ok  " : "FAIL", #x), bad += !(x))
int main() {
    // 0..19 along x, 100 m apart, then a loop of 200 points back to 0. The siding, 300..304, leaves 10 for a train that runs down x.
    route::Net net;
    const int ring = 220;
    const auto at = [&](uint32_t i) {
        if (i >= 300) return route::Place{1000 - float(i - 299) * 50, -5, 0};
        if (i < 20) return route::Place{float(i) * 100, 0, 0};
        const float t = float(i - 19) / float(ring - 19) * 3.14159f * 2;
        return route::Place{950 + 4000 * std::cos(t - .24f), 4000 * std::sin(t) + 10, 0};
    };
    for (uint32_t i = 0; i < ring; ++i) net.add(i, at(i), {(i + 1) % ring});
    for (uint32_t i = 300; i < 305; ++i) net.add(i, at(i), i < 304 ? std::vector<uint32_t>{i + 1} : std::vector<uint32_t>{});
    net.add(10, at(10), {300});
    net.link([&](uint32_t back, uint32_t here, std::vector<uint32_t> &on) {
        if (here >= 300) {
            if (back < here || back == 10) { if (here < 304) on.push_back(here + 1); }
            else on.push_back(here == 300 ? 10 : here - 1);
            return;
        }
        const bool up = (back + 1) % ring == here;
        if (back == 300) { on.push_back(11); return; }
        on.push_back(up ? (here + 1) % ring : (here + ring - 1) % ring);
        if (here == 10 && !up) on.push_back(300);
    }, [](route::Place) { return false; });
    CHECK(net.aim({at(302)}));
    const float loop = net.far(4, 5, at(5)), turned = net.far_turning(4, 5, at(5));
    printf("  up the line %.0f m, or %.0f m with backing in\n", double(loop), double(turned));
    CHECK(loop >= route::unreachable || loop > 5000);
    CHECK(turned > 500 + 100 + 100 + 150 && turned < 1200);
    const auto way = net.way_turning(4, 5);
    CHECK(way.size() > 6 && way.size() < 16 && std::fabs(way.back().x - at(302).x) < 60);
    CHECK(std::any_of(way.begin(), way.end(), [&](route::Place p) { return p.x > 1050; }));
    puts("the other way it goes straight in, with nothing added");
    CHECK(std::fabs(net.far(16, 15, at(15)) - net.far_turning(16, 15, at(15))) < 1 && net.far(16, 15, at(15)) < 800);
    puts("a goal that nothing leads to stays out of reach");
    CHECK(!net.aim({{0, 90000, 0}}) && net.far_turning(4, 5, at(5)) >= route::unreachable);
    printf("%d failed\n", bad);
    return bad;
}
