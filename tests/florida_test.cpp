// Florida's time and weather, with a small stand-in for the game, the launcher and curl.
#include "florida.hpp"

#include <map>
#include <vector>

static int failed = 0, checks = 0;
#define CHECK(x) (++checks, (x) ? 0 : (++failed, printf("  FAIL %d: %s\n", __LINE__, #x)))

using namespace florida;
static std::map<uint64_t, int> calls;
static double clock_s = 12 * 3600;       // the game's, in seconds of the day
static uint32_t ms = 5000, persist = 0, coming = 0;
static bool cutscene = false, rate_works = true, reachable = true;
static int refuse = 0, asked = 0;
static std::string answer;
static std::vector<std::string> said, logs;
static int64_t today = 0;
static double passed = 0;
static uint8_t image[0x3E95DE0 + 64];
static uint8_t &mission = image[0x3E95DE0 + 32];
static const uint32_t cycle = hash_of("am_cycle");

static bool invoke(uint64_t n, const uint64_t *a, size_t, uint64_t *out, size_t) {
    ++calls[n];
    const int s = int(clock_s);
    switch (n) {
    case GET_CLOCK_HOURS: out[0] = s / 3600; break;
    case GET_CLOCK_MINUTES: out[0] = s / 60 % 60; break;
    case GET_CLOCK_SECONDS: out[0] = s % 60; break;
    case SET_CLOCK_TIME: CHECK(a[0] < 24 && a[1] < 60 && a[2] < 60 && a[3] == 0); clock_s = double(a[0] * 3600 + a[1] * 60 + a[2]); break;
    case GET_MS_PER_GAME_MINUTE: out[0] = ms; break;
    case SET_MS_PER_GAME_MINUTE: if (rate_works) ms = uint32_t(a[0]); break;
    case RESET_MS_PER_GAME_MINUTE: ms = 5000; break;
    case SET_WEATHER_TYPE:  // as Kerosene found it: kept, or a place in the cycle, which ends a kept one
        if (a[1] && a[2]) persist = coming = uint32_t(a[0]);
        else if (a[1] && uint32_t(a[0]) == cycle) persist = 0, coming = cycle;
        break;
    case GET_NEXT_WEATHER: out[0] = coming; break;
    case GET_FORCED_WEATHER: *reinterpret_cast<uint32_t *>(a[0]) = persist; break;
    case IS_CUTSCENE_PLAYING: out[0] = cutscene; break;
    }
    return true;
}
static int32_t run_program(uintptr_t, const pengvin_program_run_t *r, pengvin_program_started_t *s) {
    ++asked;
    CHECK(r->flags == PENGVIN_PROGRAM_NETWORK && r->input == -1 && !strcmp(r->argv[0], "curl") && !strcmp(r->argv[r->argc - 1], address));
    if (refuse) return refuse;
    int p[2], e[2];
    if (pipe(p) || pipe(e)) return EIO;
    if (reachable) CHECK(write(p[1], answer.data(), answer.size()) == ssize_t(answer.size()));
    close(p[1]), close(e[1]);
    s->output = p[0], s->errors = e[0];
    return 0;
}
static void play(Follow &f, bool on, double seconds, bool ready = true) {
    for (double t = 0; t < seconds; t += .1) {
        passed += .1;
        clock_s = std::fmod(clock_s + .1 * 60000 / ms, 86400);
        f.tick(on, .1, ready);
    }
}
static int64_t utc(int y, int m, int d, int h, int min) { return day_number(y, m, d) * 86400 + h * 3600 + min * 60; }
static int hm(int h, int m) { return h * 3600 + m * 60; }
static std::string sky_of(const char *weather) {
    const Sky s = read_report(std::string("METAR KMIA 251053Z ") + weather + " 14/10 A3018 RMK AO2 TSB05 OVC001", "KMIA");
    return s ? s.type : "";
}
static float off() {
    const float d = std::fabs(float(clock_s) - float(seconds_of_day(now())));
    return std::min(d, 86400 - d);
}

int main() {
    puts("time in Miami");
    CHECK(seconds_of_day(utc(2026, 12, 25, 11, 15)) == hm(6, 15));
    CHECK(seconds_of_day(utc(2027, 1, 1, 3, 0)) == hm(22, 0));
    CHECK(seconds_of_day(utc(2027, 3, 14, 6, 59)) == hm(1, 59) && seconds_of_day(utc(2027, 3, 14, 7, 0)) == hm(3, 0));
    CHECK(seconds_of_day(utc(2027, 11, 7, 5, 59)) == hm(1, 59) && seconds_of_day(utc(2027, 11, 7, 6, 0)) == hm(1, 0));
    setenv("TZ", "America/New_York", 1), tzset();
    int apart = 0;
    for (int64_t t = utc(2025, 1, 1, 0, 0); t < utc(2040, 1, 1, 0, 0); t += 1777) {
        const time_t c = time_t(t);
        tm l{};
        localtime_r(&c, &l);
        apart += seconds_of_day(t) != l.tm_hour * 3600 + l.tm_min * 60 + l.tm_sec;
    }
    printf("  %d apart from the system's own\n", apart);
    CHECK(apart == 0);

    puts("reports");
    const std::string real = "METAR KMIA 251053Z 34008G22KT 10SM FEW020 BKN030 OVC100 14/10 A3018 RMK AO2 RAE12 SLP220 P0000 T01390100 $\n";
    const Sky r = read_report(real, "KMIA");
    CHECK(r && !strcmp(r.type, "am_overcast") && r.day == 25 && r.minute == 653);
    CHECK(age(r, utc(2026, 12, 25, 11, 15)) == 22 && age(r, utc(2026, 12, 26, 1, 0)) == 847 && age(r, utc(2026, 12, 28, 1, 0)) > 9999);
    const Sky eve = read_report("KMIA 312353Z 00000KT 10SM CLR 20/10 A3000", "KMIA");
    CHECK(eve && age(eve, utc(2027, 1, 1, 0, 10)) == 17);
    const char *const cases[][2] = {
        {"32012G21KT 10SM BKN230", "am_clouds"}, {"00000KT 10SM CLR", "am_clear"}, {"VRB03KT 10SM FEW025", "am_sunny"},
        {"09010KT 10SM FEW025 SCT050", "am_scattered_clouds"}, {"09010KT 5SM -RA OVC020", "am_drizzle"}, {"09010KT 3SM RA BR OVC020", "am_rain"},
        {"09010KT 2SM +RA OVC020", "am_heavyrain"}, {"09010KT 6SM -SHRA BKN020", "am_shower"}, {"09010KT 1SM +SHRA BKN020", "am_heavyshowera"},
        {"09015G30KT 2SM +TSRA BKN020CB", "am_thunder_storm"}, {"09010KT 10SM TS SCT030CB", "am_thunder"}, {"09010KT 10SM VCTS SCT030CB", "am_thunder"},
        {"09010KT 10SM VCSH SCT030", "am_scattered_clouds"}, {"09010KT 10SM BKN030CB", "am_convection"}, {"00000KT 1/2SM FG VV002", "am_fog"},
        {"00000KT M1/4SM FG VV001", "am_veryfoggy"}, {"00000KT 5SM BR FEW010", "am_misty"}, {"00000KT 7SM BCFG CLR", "am_patchymist"},
        {"09010KT 5SM HZ FEW030", "am_haze"}, {"09045G60KT 1SM +RA OVC010", "am_tropical_storm"}, {"090100G130KT 1/4SM +RA OVC005", "am_hurricane"},
        {"AUTO 09010KT 10SM -DZ OVC010", "am_drizzle"}, {"09010KT 1 1/2SM R09/2600FT RA OVC010", "am_rain"}, {"09010KT 10SM", ""}};
    for (const auto &c : cases)
        if (sky_of(c[0]) != c[1])
            printf("  %s: %s, not %s\n", c[0], sky_of(c[0]).c_str(), c[1]), CHECK(false);
        else
            CHECK(true);
    for (const char *bad : {"", "KMIA", "<html>503 KMIA is down</html>", "KMIA 259953Z CLR", "METAR KMCI 251053Z 00000KT 10SM CLR", "KMIA 25105"})
        CHECK(!read_report(bad, "KMIA"));
    srand(1);
    for (int i = 0; i < 200000; ++i) {  // whatever comes, it is only read
        std::string s = real;
        for (int k = 0; k < 6; ++k) s[size_t(rand()) % s.size()] = char(rand());
        read_report(s.substr(0, size_t(rand()) % s.size()), "KMIA");
    }

    static pengvin_host_api_t host{};
    host.size = sizeof host;
    host.title_base = reinterpret_cast<uintptr_t>(image);
    host.natives.exists = [](uint64_t) { return true; };
    host.natives.invoke = [](uint64_t n, const uint64_t *a, size_t c, uint64_t *o, size_t k) { return invoke(n, a, c, o, k); };
    host.memory.read = [](uintptr_t a, uint8_t *o, size_t n) { memcpy(o, reinterpret_cast<void *>(a), n); return true; };
    host.toast = [](uintptr_t, pengvin_utf8_t m, uint32_t) { said.emplace_back(reinterpret_cast<const char *>(m.data), m.len); };
    host.log = [](uintptr_t, pengvin_log_level_t, pengvin_utf8_t m) { logs.emplace_back(reinterpret_cast<const char *>(m.data), m.len); };
    host.programs.run = run_program;
    pengvin::host = &host;
    const uint8_t setter[15] = {0x38, 0x0D, 26, 0, 0, 0, 0x74, 0x06, 0x88, 0x0D, 18, 0, 0, 0, 0xC3};
    memcpy(image + 0x3E95DE0, setter, sizeof setter);
    today = utc(2026, 12, 25, 11, 15);
    now = [] { return today + int64_t(passed); };
    coming = cycle;
    answer = real;

    puts("off: the game is left alone");
    Follow f;
    play(f, false, 30);
    CHECK(!asked && !calls[SET_CLOCK_TIME] && !calls[SET_WEATHER_TYPE] && !calls[RESET_MS_PER_GAME_MINUTE] && said.empty());

    puts("on: Miami's time and weather");
    play(f, true, 10);
    CHECK(off() < 5 && ms == 60000 && persist == hash_of("am_overcast") && said.size() == 1);
    for (auto &s : said) printf("  %s\n", s.c_str());
    int before = calls[SET_CLOCK_TIME];
    play(f, true, 1500);
    CHECK(off() < 90 && calls[SET_CLOCK_TIME] - before <= 1 && asked == 3 && calls[SET_WEATHER_TYPE] == 1);
    clock_s = hm(20, 0);  // slept
    play(f, true, 5);
    CHECK(off() < 90);

    puts("the weather changes, and another mod sets its own");
    answer = "METAR KMIA 251133Z 34008KT 2SM +TSRA BKN030CB 14/10 A3018 RMK AO2";
    play(f, true, 700);
    CHECK(persist == hash_of("am_thunder_storm"));
    persist = coming = 7;
    play(f, true, 5);
    CHECK(persist == hash_of("am_thunder_storm"));

    puts("a mission keeps its own");
    mission = 1;
    play(f, true, .2);
    CHECK(ms == 5000 && persist == 0);
    persist = coming = 9, clock_s = hm(2, 0);
    play(f, true, 60);
    CHECK(persist == 9 && std::fabs(clock_s - hm(2, 12)) < 60);
    mission = 0, persist = 0, coming = cycle;
    play(f, true, 10);
    CHECK(off() < 90 && ms == 60000 && persist == hash_of("am_thunder_storm"));
    persist = coming = 9, mission = 1;  // it set its weather before the mod saw it
    play(f, true, 10);
    CHECK(persist == 9);
    mission = 0, persist = 0, coming = cycle;
    cutscene = true;
    play(f, true, 10);
    CHECK(ms == 5000 && persist == 0);
    cutscene = false;
    play(f, true, 10);
    CHECK(ms == 60000 && persist);

    puts("off again: the game has its own back");
    play(f, false, 1);
    CHECK(ms == 5000 && persist == 0 && coming == cycle);
    before = calls[SET_CLOCK_TIME];
    play(f, false, 100);
    CHECK(calls[SET_CLOCK_TIME] == before);

    puts("no connection");
    reachable = false, said.clear(), asked = 0;
    play(f, true, 300);
    CHECK(off() < 90 && persist == 0 && said.size() == 1 && asked >= 3 && asked <= 4);
    for (auto &s : said) printf("  %s\n", s.c_str());
    reachable = true;
    answer = "METAR KMIA 251153Z 34008KT 10SM CLR 14/10 A3018";
    play(f, true, 500);
    CHECK(persist == hash_of("am_clear"));
    reachable = false;
    play(f, true, 4 * 3600);
    CHECK(persist == 0 && off() < 90);
    play(f, false, 1);
    refuse = EACCES, said.clear();
    play(f, true, 300);
    CHECK(said.size() == 1 && off() < 90 && persist == 0);
    play(f, false, 1);
    refuse = 0, reachable = true;

    puts("the clock's speed cannot be changed");
    rate_works = false;
    play(f, true, 60);
    CHECK(off() < 120);
    rate_works = true;
    play(f, false, 1);

    puts("a loading screen, and midnight");
    before = calls[SET_CLOCK_TIME];
    play(f, true, 10, false);
    CHECK(calls[SET_CLOCK_TIME] == before);
    today = utc(2027, 1, 1, 4, 58) - int64_t(passed);
    play(f, true, 300);
    CHECK(off() < 90 && clock_s < hm(0, 10));
    play(f, false, 1);

    puts("kept from the last time");
    ms = 60000;
    Follow g;
    play(g, false, 1);
    CHECK(ms == 5000);
    for (int i = 0; i < 3; ++i) CHECK(fcntl(3 + i, F_GETFD) == -1);  // nothing left open
    for (auto &l : logs) if (l.find("took") != std::string::npos || l.find("not take") != std::string::npos) CHECK(!"given back");
    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
