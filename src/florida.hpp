// The game's clock and weather as they are in Florida right now: the time from the computer's own clock, the weather from the
// newest report of Miami's airport. The mod is cut off from the network like the game, so the launcher starts curl for it, which
// needs network = true in mod.toml. Only that one public address is asked, and nothing about the player is sent.
//
// How the game takes these calls was worked out for 1.0.2.1 by VISE (docs/re-deep/weather-time-water) and Kerosene (weather.cpp).
#pragma once

#include <pengvin_mod.hpp>

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <initializer_list>
#include <sstream>
#include <string>

namespace florida {

// ---- the time -----------------------------------------------------------------------------------

// Days since 1970 of a date, and the year of a moment. The time zones of the system may be missing next to the game.
inline int64_t day_number(int64_t y, int m, int d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const int64_t yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}
// The nth Sunday of a month.
inline int64_t sunday(int64_t year, int month, int nth) {
    const int64_t first = day_number(year, month, 1);
    return first + (3 - first % 7 + 7) % 7 + 7 * (nth - 1);  // 1970 began on a Thursday
}
// Seconds since midnight in Miami. Daylight saving runs from the second Sunday of March to the first of November, at 2 AM.
inline int seconds_of_day(int64_t utc) {
    int64_t year = 1970 + utc / 31556952;
    while (day_number(year + 1, 1, 1) * 86400 <= utc)
        ++year;
    while (day_number(year, 1, 1) * 86400 > utc)
        --year;
    const bool summer = utc >= sunday(year, 3, 2) * 86400 + 7 * 3600 && utc < sunday(year, 11, 1) * 86400 + 6 * 3600;
    return int(((utc - (summer ? 4 : 5) * 3600) % 86400 + 86400) % 86400);
}

// ---- the weather --------------------------------------------------------------------------------

struct Sky {
    const char *type = nullptr;   // the game's name for it
    const char *words = nullptr;  // for the player
    int day = 0, minute = 0;      // of the report: day of the month, and minute of that day, in UTC
    explicit operator bool() const { return type; }
};

inline bool number_at(const std::string &s, size_t from, size_t len, int &out) {
    if (s.size() < from + len)
        return false;
    out = 0;
    for (size_t i = from; i < from + len; ++i) {
        if (s[i] < '0' || s[i] > '9')
            return false;
        out = out * 10 + (s[i] - '0');
    }
    return true;
}

// Reads an airport's report (METAR), such as "METAR KMIA 251053Z 34008G22KT 10SM FEW020 BKN030 OVC100 14/10 A3018 RMK AO2".
// Empty when it is not one, or says nothing about the sky.
inline Sky read_report(const std::string &text, const std::string &station) {
    std::istringstream words(text);
    std::string w;
    Sky sky;
    while (words >> w && w != station) {
    }
    if (!(words >> w) || w.size() != 7 || w[6] != 'Z')
        return {};
    int hour, minute;
    if (!number_at(w, 0, 2, sky.day) || !number_at(w, 2, 2, hour) || !number_at(w, 4, 2, minute) || sky.day < 1 || sky.day > 31 ||
        hour > 23 || minute > 59)
        return {};
    sky.minute = hour * 60 + minute;

    int cover = -1, wind = 0;  // eighths, roughly; knots
    bool rain = false, drizzle = false, shower = false, light = false, heavy = false, thunder = false, tower = false, hail = false;
    bool fog = false, dense = false, patches = false, mist = false, haze = false;
    const auto has = [](const std::string &s, const char *part) { return s.find(part) != std::string::npos; };
    while (words >> w && w != "RMK" && w != "TEMPO" && w != "BECMG") {
        if (!w.empty() && w.back() == '=')
            w.pop_back();
        if (w.size() >= 7 && w.compare(w.size() - 2, 2, "KT") == 0) {
            number_at(w, 3, w.size() > 7 && w[5] >= '0' && w[5] <= '9' ? 3 : 2, wind);
            continue;
        }
        if (w == "M1/4SM" || w == "1/8SM" || w == "0SM") {
            dense = true;
            continue;
        }
        if (w == "CLR" || w == "SKC" || w == "NSC" || w == "NCD" || w == "CAVOK") {
            cover = std::max(cover, 0);
            continue;
        }
        const std::string start = w.substr(0, 3);
        int height;
        if ((start == "FEW" || start == "SCT" || start == "BKN" || start == "OVC") && number_at(w, 3, 3, height)) {
            cover = std::max(cover, start == "FEW" ? 1 : start == "SCT" ? 2 : start == "BKN" ? 3 : 4);
            tower |= has(w, "CB");
            continue;
        }
        if (w.compare(0, 2, "VV") == 0 && w.size() == 5) {  // the sky cannot be seen
            cover = 4;
            continue;
        }
        // What falls or hangs in the air: an optional sign or VC (nearby), then pairs of letters.
        const bool plus = w[0] == '+', minus = w[0] == '-', near = w.compare(0, 2, "VC") == 0;
        const std::string what = w.substr(plus || minus ? 1 : near ? 2 : 0);
        static const char *const known[] = {"MI", "PR", "BC", "DR", "BL", "SH", "TS", "FZ", "DZ", "RA", "SN", "SG", "IC", "PL", "GR", "GS", "UP",
                                            "BR", "FG", "FU", "VA", "DU", "SA", "HZ", "PY", "PO", "SQ", "FC", "SS", "DS"};
        bool all = !what.empty() && what.size() % 2 == 0 && what.size() <= 8;
        for (size_t i = 0; all && i < what.size(); i += 2)
            all = std::any_of(std::begin(known), std::end(known), [&](const char *k) { return what.compare(i, 2, k) == 0; });
        if (!all)
            continue;
        const auto pair = [&](const char *k) {
            for (size_t i = 0; i < what.size(); i += 2)
                if (what.compare(i, 2, k) == 0)
                    return true;
            return false;
        };
        thunder |= pair("TS");
        if (near)
            continue;  // rain or fog near the airport is not the weather there
        const bool wet = pair("RA") || pair("UP"), drops = pair("DZ"), ice = pair("GR") || pair("GS");
        if (wet || drops || ice) {
            rain |= wet, drizzle |= drops, hail |= ice;
            shower |= pair("SH");
            light |= minus, heavy |= plus;
        }
        if (pair("FG"))
            (pair("BC") || pair("MI") || pair("PR") ? patches : fog) = true;
        mist |= pair("BR");
        haze |= pair("HZ") || pair("FU") || pair("DU") || pair("SA");
    }

    const auto is = [&](const char *type, const char *said) {
        sky.type = type;
        sky.words = said;
        return sky;
    };
    if (wind >= 64)
        return is("am_hurricane", "hurricane");
    if (wind >= 34 && (rain || thunder))
        return is("am_tropical_storm", "tropical storm");
    if (thunder)
        return rain || hail ? is("am_thunder_storm", "thunderstorm") : is("am_thunder", "thunder");
    if (rain) {
        if (heavy)
            return shower ? is("am_heavyshowera", "heavy showers") : is("am_heavyrain", "heavy rain");
        if (shower)
            return is("am_shower", "showers");
        return light ? is("am_drizzle", "light rain") : is("am_rain", "rain");
    }
    if (drizzle)
        return is("am_drizzle", "drizzle");
    if (fog)
        return dense ? is("am_veryfoggy", "thick fog") : is("am_fog", "fog");
    if (patches)
        return is("am_patchymist", "patches of fog");
    if (mist)
        return is("am_misty", "mist");
    if (haze)
        return is("am_haze", "haze");
    if (tower && cover >= 2)
        return is("am_convection", "storm clouds");
    switch (cover) {
    case 0: return is("am_clear", "clear sky");
    case 1: return is("am_sunny", "a few clouds");
    case 2: return is("am_scattered_clouds", "scattered clouds");
    case 3: return is("am_clouds", "mostly cloudy");
    case 4: return is("am_overcast", "overcast");
    }
    return {};
}
// How many minutes old it is. A report gives only the day of the month, so one from before midnight, or before the month
// changed, is the day before.
inline int age(const Sky &sky, int64_t utc) {
    const time_t t = time_t(utc);
    tm now{};
    gmtime_r(&t, &now);
    const int minute = now.tm_hour * 60 + now.tm_min;
    if (sky.day == now.tm_mday)
        return minute - sky.minute;
    const time_t before = t - 86400;
    gmtime_r(&before, &now);
    return sky.day == now.tm_mday ? minute + 1440 - sky.minute : 1 << 20;
}

// ---- asking for it ------------------------------------------------------------------------------

constexpr const char *station = "KMIA";
constexpr const char *address = "https://aviationweather.gov/api/site/metar?ids=KMIA&format=raw";

// One question at a time. curl runs beside the game, and its answer is read a little in every frame, so nothing waits for it.
struct Question {
    int from = -1;
    double left = 0;
    std::string answer;

    bool busy() const { return from >= 0; }
    int ask() {
        const char *const args[] = {"curl",      "-q",    "-s", "-f", "--proto", "=https", "--max-time", "20", "--max-filesize", "65536",
                                    "-A", "game-weather-mod/1.0", address};
        pengvin_program_run_t run{};
        run.size = sizeof run;
        run.argc = uint32_t(std::size(args));
        run.argv = args;
        run.input = -1;
        run.flags = PENGVIN_PROGRAM_NETWORK;
        pengvin_program_started_t started{};
        started.size = sizeof started;
        started.output = started.errors = -1;
        const auto &programs = pengvin::host->programs;
        if (!programs.run)
            return ENOSYS;
        if (const int refused = programs.run(programs.ctx, &run, &started))
            return refused;
        if (started.errors >= 0)
            close(started.errors);  // -s keeps it silent
        from = started.output;
        if (from < 0)
            return EIO;
        fcntl(from, F_SETFL, fcntl(from, F_GETFL) | O_NONBLOCK);
        answer.clear();
        left = 30;
        return 0;
    }
    // True once, when the answer is complete or none will come.
    bool step(double dt) {
        char part[2048];
        for (int i = 0; i < 4; ++i) {
            const ssize_t n = read(from, part, sizeof part);
            if (n > 0) {
                answer.append(part, size_t(n));
                if (answer.size() <= 65536)
                    continue;
                answer.clear();
            } else if (n < 0 && errno == EINTR) {
                continue;
            } else if (n < 0 && errno == EAGAIN) {
                if ((left -= dt) > 0)
                    return false;
                answer.clear();
            } else if (n < 0) {
                answer.clear();
            }
            stop();
            return true;
        }
        return false;
    }
    void stop() {
        if (from >= 0)
            close(from);
        from = -1;
    }
};

// ---- the game -----------------------------------------------------------------------------------

enum Native : uint64_t {
    SET_CLOCK_TIME = 0x04D21127C5AD3A60,
    GET_CLOCK_HOURS = 0x3D4E6E6637D30DF7,
    GET_CLOCK_MINUTES = 0x47DC2440B1E9DDCE,
    GET_CLOCK_SECONDS = 0x9D4A0F7F49EFE541,
    GET_MS_PER_GAME_MINUTE = 0x9AFE13AD1B3472ED,
    SET_MS_PER_GAME_MINUTE = 0xB7253097FB1124C7,
    RESET_MS_PER_GAME_MINUTE = 0xD20E6BAF34F4CF18,
    SET_WEATHER_TYPE = 0x01F6A4A5A6E8B0E5,
    GET_NEXT_WEATHER = 0x09D5557CAEFDE2C9,
    GET_FORCED_WEATHER = 0x0A2C87B322A9F541,
    CLEAR_OVERRIDE_WEATHER = 0x9001C33C7F5C670E,
    CLEAR_WEATHER_TYPE_PERSIST = 0xECE1B51627A201A3,
    IS_CUTSCENE_PLAYING = 0x5729033625EDA6F2,
};
constexpr uint32_t real_minute = 60000;  // ms

inline uint32_t hash_of(const char *name) {  // the game's own, of a name in small letters
    uint32_t h = 0;
    for (; *name; ++name) {
        h += uint8_t(*name);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}
inline bool call(uint64_t native, std::initializer_list<uint64_t> args, uint64_t &out) {
    uint64_t cells[4] = {};
    if (!pengvin::host->natives.exists(native) || !pengvin::invoke(native, args, cells))
        return false;
    out = cells[0];
    return true;
}
inline bool call(uint64_t native, std::initializer_list<uint64_t> args) {
    uint64_t out;
    return call(native, args, out);
}
inline void say(const char *format, const char *a = "", const char *b = "") {
    char line[200];
    snprintf(line, sizeof line, format, a, b);
    pengvin::log(line);
}
inline int64_t (*now)() = [] { return int64_t(time(nullptr)); };

// Whether a mission is on. The game has no call that tells, but the one that sets it shows where it is kept, on 1.0.2.1.
inline bool on_mission() {
    static uintptr_t kept = 0;
    static bool looked = false;
    const auto &memory = pengvin::host->memory;
    if (!looked) {
        looked = true;
        const uintptr_t at = pengvin::host->title_base + 0x3E95DE0;
        uint8_t code[15];
        int32_t a, b;
        if (pengvin::host->title_base && memory.read(at, code, sizeof code) && code[0] == 0x38 && code[1] == 0x0D && code[6] == 0x74 &&
            code[7] == 0x06 && code[8] == 0x88 && code[9] == 0x0D && code[14] == 0xC3) {
            memcpy(&a, code + 2, sizeof a);
            memcpy(&b, code + 10, sizeof b);
            if (at + 6 + a == at + 14 + b)
                kept = at + 6 + a;
        }
        say(kept ? "florida: missions keep their own time and weather" : "florida: this version does not tell when a mission is on");
    }
    uint8_t on = 0;
    return kept && memory.read(kept, &on, 1) && on;
}

struct Follow {
    bool holding = false;      // the clock and the weather are ours
    double wait = 0;           // before the clock and weather are looked at again
    double settle = 0;         // after a mission or a loading screen
    double ask_in = 0;         // before the next question
    int failed = 0;            // questions in a row without an answer
    bool told_failure = false, told_weather = false, first_look = true;
    Question question;
    Sky sky;
    uint32_t set = 0;          // the weather that was set, by the game's hash
    uint32_t before = 0;       // the game's own, from before
    int again = 0;             // how often it had to be set again

    static uint32_t forced() {
        alignas(16) uint32_t kept[4] = {}, coming[4] = {};
        return call(GET_FORCED_WEATHER, {reinterpret_cast<uint64_t>(kept), reinterpret_cast<uint64_t>(coming)}) ? kept[0] : 0;
    }
    static uint32_t next() {
        uint64_t h = 0;
        return call(GET_NEXT_WEATHER, {}, h) ? uint32_t(h) : 0;
    }
    static uint32_t rate() {
        uint64_t ms = 0;
        return call(GET_MS_PER_GAME_MINUTE, {}, ms) ? uint32_t(ms) : 0;
    }

    void hold_clock() {
        uint64_t h, m, s;
        if (rate() != real_minute)
            call(SET_MS_PER_GAME_MINUTE, {real_minute});
        if (!call(GET_CLOCK_HOURS, {}, h) || !call(GET_CLOCK_MINUTES, {}, m) || !call(GET_CLOCK_SECONDS, {}, s))
            return;
        const int want = seconds_of_day(now()), is = int32_t(h) * 3600 + int32_t(m) * 60 + int32_t(s);
        const int off = std::abs(want - is) % 86400;
        if (std::min(off, 86400 - off) > 90)
            call(SET_CLOCK_TIME, {uint64_t(want / 3600), uint64_t(want / 60 % 60), uint64_t(want % 60), 0});
    }
    void hold_weather() {
        if (sky && age(sky, now()) > 180) {
            say("florida: the last weather report is too old, the game has its own weather again");
            sky = {};
            release_weather();
        }
        if (!sky)
            return;
        const uint32_t want = hash_of(sky.type);
        if (set == want && forced() == want) {
            again = 0;
            return;
        }
        if (set == want && ++again > 5 && again % 30)
            return;  // something else insists on its own
        if (!set)
            before = next();
        // Now, and kept until it is given back. The clouds change over at once only the first time.
        call(SET_WEATHER_TYPE, {want, 1, 1, 0, pengvin::cell(0.f), set ? 0ull : 2ull, 0});
        if (set != want)
            say("florida: %s (%s)", sky.words, sky.type);
        set = want;
    }
    void release_weather() {
        const uint32_t ours = set;
        set = 0, again = 0;
        if (!ours || forced() != ours)
            return;  // a mission may have set its own by now
        call(CLEAR_OVERRIDE_WEATHER, {});
        call(CLEAR_WEATHER_TYPE_PERSIST, {});
        // A weather that is not in the game's own cycle stays after that. One that is, set without keeping it, starts the cycle again.
        for (const uint32_t h : {before, next()})
            if (h && forced())
                call(SET_WEATHER_TYPE, {h, 1, 0, 0, pengvin::cell(0.f), 0, 0});
        if (forced())
            say("florida: the game did not take its weather back");
    }
    void release() {
        if (!holding)
            return;
        holding = false;
        if (rate() == real_minute)
            call(RESET_MS_PER_GAME_MINUTE, {});
        release_weather();
    }

    void look_for_weather(double dt) {
        if (question.busy()) {
            if (!question.step(dt))
                return;
            const Sky found = read_report(question.answer, station);
            if (found && age(found, now()) >= -30 && age(found, now()) <= 180) {
                sky = found;
                failed = 0;
                ask_in = 600;
                wait = 0;
                say("florida: %.150s", question.answer.substr(0, question.answer.find('\n')).c_str());
            } else {
                failure(question.answer.empty() ? "no answer" : "an answer without the weather");
            }
        }
        if ((ask_in -= dt) > 0)
            return;
        ask_in = 600;
        if (const int refused = question.ask())
            failure(refused == ENOENT ? "curl is not installed" : strerror(refused));
    }
    void failure(const char *why) {
        ask_in = std::min(600, 60 << std::min(failed, 4));
        if (failed++ == 0)
            say("florida: no weather from Miami: %s", why);
        if (failed == 2 && !sky && !told_failure) {
            told_failure = true;
            pengvin::notify("Off The Rails: Miami's weather can't be reached. The time still follows Florida.", 8000);
        }
    }

    // Every frame, from a script of the launcher: the game crashes when it is called from elsewhere.
    void tick(bool on, double dt, bool ready) {
        if (!on) {
            if (question.busy())
                question.stop();
            if (ready && first_look && rate() == real_minute)
                call(RESET_MS_PER_GAME_MINUTE, {});  // in case it was kept from the last time
            if (ready) {
                first_look = false;
                release();
            }
            sky = {};
            ask_in = 0, failed = 0, settle = 0, wait = 0;
            told_failure = told_weather = false;
            return;
        }
        look_for_weather(dt);
        if (!ready) {
            settle = 3;
            return;
        }
        first_look = false;
        uint64_t scene = 0;
        if (on_mission() || (call(IS_CUTSCENE_PLAYING, {}, scene) && (scene & 0xFF))) {
            settle = 5;
            release();
            return;
        }
        if ((settle -= dt) > 0)
            return;
        settle = 0;
        if ((wait -= dt) > 0)
            return;
        wait = 2;
        holding = true;
        hold_clock();
        hold_weather();
        if (set && !told_weather) {
            told_weather = true;
            pengvin::notify((std::string("Off The Rails: Miami right now, ") + sky.words).c_str(), 6000);
        }
    }
};
inline Follow follow;

}  // namespace florida
