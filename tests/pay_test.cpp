// What a freight run pays at the first rank, and that it brings the same XP at every rank.
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdint>
#define private public
#include "freight.h"
#undef private
#include "career.hpp"
#include <cstdio>
static int bad = 0;
#define CHECK(c) do { const bool ok_ = (c); printf("  %s %s\n", ok_ ? "ok  " : "FAIL", #c); bad += !ok_; } while (0)
static void run(int rank, int64_t sum, const char *words) {
    int64_t dollars = 0;
    double xp = 0;
    std::string said;
    career::pay_by_rank(true);
    career::detail::driver.xp = double(career::ranks[rank].xp);
    freight::Host h;
    h.raise = career::raise;
    h.earn = [&](int64_t d) { dollars += d, xp += double(d) / career::raise() * career::per_dollar; };  // as in main.cpp
    h.say = [&](const std::string &t) { said = t; };
    h.mark = [](const freight::P *, const char *) {};
    h.log = [](const char *) {};
    h.exists = [](freight::Id) { return true; };
    freight::Job job(h);
    for (int i = 0; i < 3; ++i) job.earn(job.worth(job.pay.car));
    job.timing = true, job.clock = 0;
    job.finish("Done");
    printf("%s: $%lld, %.1f XP. %s\n", career::name_of(rank), static_cast<long long>(dollars), xp, said.c_str());
    CHECK(dollars == sum && std::fabs(xp - 850 * career::per_dollar) < .5 && said.find(words) != std::string::npos);
}
int main() {
    run(0, 595, "On time: $280. Freight pay: $595");
    run(2, 850, "On time: $400. Freight pay: $850");
    run(career::top_rank, 1700, "On time: $800. Freight pay: $1700");
    puts(bad ? "FAILED" : "all passed");
    return bad;
}
