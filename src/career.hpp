// The driver's career: experience for driving, ranks, and which trains a rank may drive. It makes no game calls, so it can be
// tested without the game. Everything that is easy to want different is in the two tables at the top.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

namespace career {

// ---- what to change to change the game

struct Rank {
    const char *name;
    int64_t xp;           // from here on
    const char *unlocks;  // in the player's words
    int pay;              // in percent of the pay in the settings
};
constexpr Rank ranks[] = {
    {"Trainee", 0, "Metro and airport shuttles", 70},
    {"Driver", 400, "Amloco with up to 5 cars", 85},
    {"Freight Driver", 1200, "Freight up to 5 cars, freight runs", 100},
    {"Senior Driver", 3000, "Amloco with up to 10 cars", 115},
    {"Heavy Freight Driver", 6000, "Freight up to 11 cars", 130},
    {"Express Driver", 10000, "The longest Amloco trains", 150},
    {"Master Driver", 16000, "The longest freight trains", 175},
    {"Chief Driver", 25000, "The special train", 200},
};
constexpr int top_rank = int(sizeof ranks / sizeof *ranks) - 1;

constexpr double per_km = 20;           // for driving, within the speed limit
constexpr double per_stop = 25;         // a station stop from start to end
constexpr double per_mark = 15;         // on top, for stopping at the marker
constexpr double per_passenger = 1;     // for each one who got on or off there
constexpr double per_dollar = .2;       // of what the freight job pays before the rank counts, so higher pay is not faster promotion
constexpr double per_rescue = 20;       // braked in time for someone on a crossing
constexpr double per_timetable = 300;   // a whole timetable on time; half of it if it was late all the way

// ---- which train needs which rank

constexpr uint64_t metro = 0x0D9CA116D9C1B64A, mule = 0xFC6D3606FCE5C4B4, airmule = 0x36D5B35F2DB4DECF, amloco = 0xB93E52D4DD9036FF,
                   freight = 0x9C1EF98E53D915CF;
constexpr uint32_t special_kind = 0xCDFF2218;  // the game's one train with three kinds of cars that no other train has

// To drive a train, by its locomotive. The number of cars does not count, or shunting could lock you out of your own train.
inline int rank_to_drive(uint64_t lead) { return lead == freight ? 2 : lead == amloco ? 1 : 0; }  // what we do not know is free
// To get one from the menu or the depot.
inline int rank_to_get(uint32_t kind, uint64_t lead, size_t cars) {
    if (kind == special_kind)
        return top_rank;
    if (lead == amloco)
        return cars <= 5 ? 1 : cars <= 10 ? 3 : 5;
    if (lead == freight)
        return cars <= 5 ? 2 : cars <= 11 ? 4 : 6;
    return 0;
}

// ---- the driver

struct Driver {
    double xp = 0, metres = 0;
    int64_t stops = 0, passengers = 0, timetables = 0;
    bool moved = false;  // the player chose where the office is
    float office_x = 0, office_y = 0;
};
inline int64_t whole(double xp) { return int64_t(xp + .001); }  // many small steps do not add up exactly
inline int rank_at(double xp) {
    int r = 0;
    while (r < top_rank && whole(xp) >= ranks[r + 1].xp)
        ++r;
    return r;
}
inline std::string number(int64_t n) {  // 12,345
    std::string s = std::to_string(n);
    for (int i = int(s.size()) - 3; i > (n < 0 ? 1 : 0); i -= 3)
        s.insert(size_t(i), ",");
    return s;
}

inline std::string to_text(const Driver &d) {
    char text[320];
    int n = snprintf(text, sizeof text, "Off The Rails driver 1\nxp=%.1f\nmetres=%.0f\nstops=%lld\npassengers=%lld\ntimetables=%lld\n", d.xp, d.metres,
                     static_cast<long long>(d.stops), static_cast<long long>(d.passengers), static_cast<long long>(d.timetables));
    if (d.moved)
        snprintf(text + n, sizeof text - size_t(n), "office=%.1f,%.1f\n", double(d.office_x), double(d.office_y));
    return text;
}
// False if this is not such a file, or it was cut off before the experience.
inline bool from_text(const std::string &text, Driver &d) {
    Driver in;
    bool has_xp = false;
    if (text.rfind("Off The Rails driver ", 0) != 0)
        return false;
    for (size_t at = text.find('\n'); at != std::string::npos && at + 1 < text.size();) {
        const size_t end = text.find('\n', at + 1);
        const std::string line = text.substr(at + 1, end == std::string::npos ? end : end - at - 1);
        at = end;
        const size_t is = line.find('=');
        if (is == std::string::npos)
            continue;
        const std::string key = line.substr(0, is), value = line.substr(is + 1);
        char *rest = nullptr;
        const double v = strtod(value.c_str(), &rest);
        if (rest == value.c_str() || !std::isfinite(v))
            continue;
        const double most = std::clamp(v, 0., 1e12);
        if (key == "xp")
            in.xp = most, has_xp = true;
        else if (key == "metres")
            in.metres = most;
        else if (key == "stops")
            in.stops = int64_t(most);
        else if (key == "passengers")
            in.passengers = int64_t(most);
        else if (key == "timetables")
            in.timetables = int64_t(most);
        else if (key == "office" && *rest == ',') {
            const double y = strtod(rest + 1, nullptr);
            if (std::fabs(v) < 20000 && std::fabs(y) < 20000)
                in.moved = true, in.office_x = float(v), in.office_y = float(y);
        }
    }
    if (has_xp)
        d = in;
    return has_xp;
}

// ---- the one there is. Everything below can be called from any thread.

namespace detail {
inline std::recursive_mutex lock;
inline Driver driver;
inline std::string path;       // of driver.txt, once it was read
inline bool dirty = false;
inline double save_in = 0;
inline double shift = 0;       // earned since the last shift ended
inline int promoted = 0;       // to this rank, not told yet
inline bool locks = true;      // the setting: trains are unlocked by rank
inline double rate = 1;        // the setting: how fast it goes
inline bool pays = false;      // ranks are on, so pay goes by rank
}  // namespace detail
using Hold = std::lock_guard<std::recursive_mutex>;

inline Driver now() {
    Hold h(detail::lock);
    return detail::driver;
}
inline int rank() { return rank_at(now().xp); }

// Reads driver.txt. One that makes no sense is kept beside it, not written over. False if there was such a one.
inline bool load(const std::string &path) {
    Hold h(detail::lock);
    if (!detail::path.empty())
        return true;
    detail::path = path;
    std::string text;
    if (FILE *f = fopen(path.c_str(), "rb")) {
        char part[512];
        for (size_t n; (n = fread(part, 1, sizeof part, f)) > 0 && text.size() < 65536;)
            text.append(part, n);
        fclose(f);
    } else {
        return true;  // a new driver
    }
    Driver d;
    if (!from_text(text, d)) {
        rename(path.c_str(), (path + ".unreadable").c_str());
        return false;
    }
    // What was earned before the file was read is not lost.
    d.xp += detail::driver.xp, d.metres += detail::driver.metres, d.stops += detail::driver.stops;
    d.passengers += detail::driver.passengers, d.timetables += detail::driver.timetables;
    detail::driver = d;
    return true;
}
// Whole or not at all: a crash while it writes leaves the file from before.
inline bool save() {
    Hold h(detail::lock);
    if (!detail::dirty || detail::path.empty())
        return true;
    const std::string part = detail::path + ".new", text = to_text(detail::driver);
    FILE *f = fopen(part.c_str(), "wb");
    if (!f)
        return false;
    bool good = fwrite(text.data(), 1, text.size(), f) == text.size();
    good &= fclose(f) == 0;
    if (!good || rename(part.c_str(), detail::path.c_str()) != 0)
        return false;
    detail::dirty = false;
    return true;
}
// Every frame. False if it could not be saved.
inline bool tick(double dt, bool locks, double rate) {
    Hold h(detail::lock);
    detail::locks = locks;
    detail::rate = std::clamp(rate, 0., 10.);
    if ((detail::save_in -= dt) > 0 || !detail::dirty)
        return true;
    detail::save_in = 20;
    return save();
}

inline void earn(double xp) {
    Hold h(detail::lock);
    xp *= detail::rate;
    if (!(xp > 0) || !std::isfinite(xp))
        return;
    const int was = rank_at(detail::driver.xp);
    detail::driver.xp += xp;
    detail::shift += xp;
    detail::dirty = true;
    if (const int is = rank_at(detail::driver.xp); is > was) {
        detail::promoted = is;
        detail::save_in = 0;
    }
}
inline void drove(double metres, bool speeding) {
    Hold h(detail::lock);
    if (!(metres > 0) || metres > 100)  // in one frame
        return;
    detail::driver.metres += metres;
    detail::dirty = true;
    if (!speeding)
        earn(metres / 1000 * per_km);
}
inline void served(bool on_mark, int people) {  // a station stop is over
    Hold h(detail::lock);
    ++detail::driver.stops;
    detail::driver.passengers += std::max(people, 0);
    detail::dirty = true;
    earn(per_stop + (on_mark ? per_mark : 0) + per_passenger * std::max(people, 0));
}
enum What { TIMETABLE };
// A whole timetable was driven. `on_time` is the share of its stops that were on time, 0 to 1.
inline void finished(What, double on_time) {
    Hold h(detail::lock);
    ++detail::driver.timetables;
    detail::dirty = true;
    earn(per_timetable * (.5 + .5 * std::clamp(on_time, 0., 1.)));
}

// Pay by rank: what an amount from the settings is multiplied with.
inline void pay_by_rank(bool on) {
    Hold h(detail::lock);
    detail::pays = on;
}
inline double raise() {
    Hold h(detail::lock);
    return detail::pays ? ranks[rank()].pay / 100. : 1;
}
inline int64_t paid(double dollars) { return int64_t(std::floor(dollars * raise() + .5)); }

inline bool allowed(int needs) {
    Hold h(detail::lock);
    return !detail::locks || rank() >= needs;
}
inline const char *name_of(int r) { return ranks[std::clamp(r, 0, top_rank)].name; }
inline std::string why_not(int needs) {
    return std::string("you need to be ") + (name_of(needs)[0] == 'E' ? "an " : "a ") + name_of(needs) + " for this train. You have " +
           number(whole(now().xp)) + " of " + number(ranks[std::clamp(needs, 0, top_rank)].xp) + " XP";
}

// "Driver, 640 XP"
inline std::string standing() { return std::string(name_of(rank())) + ", " + number(whole(now().xp)) + " XP"; }
// After a shift: "+84 XP. 560 more to become Freight Driver". Empty if nothing was earned.
inline std::string shift_over() {
    Hold h(detail::lock);
    const int64_t got = int64_t(detail::shift + .5);
    if (got < 1)
        return {};
    detail::shift = 0;
    const int r = rank();
    std::string text = "+" + number(got) + " XP. ";
    if (r == top_rank)
        return text + "You are Chief Driver";
    return text + number(std::max<int64_t>(1, int64_t(std::ceil(double(ranks[r + 1].xp) - detail::driver.xp - .001)))) + " more to become " + name_of(r + 1);
}
// Once for each promotion, else empty.
inline std::string promotion() {
    Hold h(detail::lock);
    if (!detail::promoted)
        return {};
    const Rank &r = ranks[detail::promoted];
    detail::promoted = 0;
    return std::string("You are now ") + r.name + "!" + (detail::locks ? std::string(" Unlocked: ") + r.unlocks + "." : std::string()) +
           (detail::pays ? " Your pay is now " + std::to_string(r.pay) + "%" : std::string());
}

inline void move_office(float x, float y) {
    Hold h(detail::lock);
    detail::driver.moved = true, detail::driver.office_x = x, detail::driver.office_y = y;
    detail::dirty = true;
    detail::save_in = 0;
}

}  // namespace career
