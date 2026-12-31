// Hi-Rail: puts the road vehicle you drive on the rails, and keeps it there.
//
// The track is read from the game's own network of points (type 11), live, so the player's own track
// and the switches as they are set count too. Rails that are only scenery have no points: there it feels for the two
// rails on the ground ahead, makes points of its own from them, and saves those as nodes for own track. Nothing of the game's is written: the vehicle keeps its own
// engine, brakes and wheels, and each frame this only turns its speed and its nose along the rails.
//
// The addresses are those of game 1.0.2.1.
#include "parts.hpp"
#include "placer.hpp"

#include <pengvin_mod.hpp>

#include "ui.hpp"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>
#include <unordered_map>
#include <vector>

#include <unistd.h>

namespace {

enum : uint64_t {
    PLAYER_PED_ID = 0x6471F11FF69D8A77,
    DOES_ENTITY_EXIST = 0xD1F0E9882BD42914,
    IS_ENTITY_DEAD = 0x18AFB44582A4E077,
    GET_ENTITY_COORDS = 0x6C660BB25792A0F9,
    GET_ENTITY_HEADING = 0x91D0AAF83DCF226A,
    GET_ENTITY_FORWARD_VECTOR = 0xA44F6468DBED263F,
    GET_ENTITY_ROTATION = 0x3CD34B701F635079,
    GET_ENTITY_MODEL = 0x6DEF2C9A2589560C,
    GET_ENTITY_SPEED = 0x5ACC207E04945AEF,
    GET_ENTITY_VELOCITY = 0x27306B56B7FA2D4E,
    GET_ENTITY_UPRIGHT_VALUE = 0xAE9F3C41A9C67419,
    GET_VEHICLE_PED_IS_USING = 0xE5D157829F6B52FE,
    GET_PED_IN_VEHICLE_SEAT = 0x8F49AC9944BF22DD,
    GET_MODEL_DIMENSIONS = 0x2FAB58182347222A,
    IS_THIS_MODEL_A_TRAIN = 0x3E120E8B03F73707,
    IS_THIS_MODEL_A_BOAT = 0xA48BC4EA86630383,
    IS_THIS_MODEL_A_HELI = 0x6241EB3F464A92E9,
    IS_THIS_MODEL_A_PLANE = 0x535078529427C5E3,
    IS_THIS_MODEL_A_BIKE = 0xDEDA33888CCE42E0,
    IS_THIS_MODEL_A_BICYCLE = 0xD7CA5AE9D45F5198,
    IS_THIS_MODEL_A_JETSKI = 0xB9874E62FB539C94,
    SET_ENTITY_VELOCITY = 0x91692E90E3664484,
    SET_ENTITY_ANGULAR_VELOCITY = 0x6C024422F1CAC1EA,
    SET_ENTITY_HEADING = 0xBA3B9AE430D463F9,
    SHAPE_TEST_LOS_PROBE = 0x5CE1AA79C886F927,
    GET_SHAPE_TEST_RESULT = 0xAEF704E212175383,
};

constexpr uint32_t path_find = 0xA9E88C0, junction_table = 0xA4ACAB0, throw_switch = 0x31278E0;
constexpr uint8_t throw_switch_code[] = {0x41, 0x81, 0xF9, 5, 0xDB, 0xA8, 0x14, 0x74, 9, 0x41, 0x81, 0xF9, 0x2F, 0x99, 0x81, 0xCF};
constexpr uint32_t regions = 4800, none = 0xFFFFFFFF;
constexpr float pi = 3.14159265f;

using Cells = uint64_t[4];
struct Entity {
    uint64_t a = 0, b = 0;
    explicit operator bool() const { return a || b; }
    bool operator==(const Entity &o) const { return a == o.a && b == o.b; }
};
struct Vec3 {
    float x = 0, y = 0, z = 0;
};
Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 operator*(Vec3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float flat(Vec3 v) { return std::hypot(v.x, v.y); }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y; }
float cross(Vec3 a, Vec3 b) { return a.x * b.y - a.y * b.x; }  // above zero: b is to the left of a
Vec3 along(Vec3 v) {
    const float len = flat(v);
    return len > 1e-4f ? Vec3{v.x / len, v.y / len, 0} : Vec3{0, 1, 0};
}
float angle(Vec3 from, Vec3 to) { return std::atan2(cross(from, to), dot(from, to)); }

void logf(const char *format, ...) __attribute__((format(printf, 1, 2)));
void logf(const char *format, ...) {
    char line[400];
    va_list args;
    va_start(args, format);
    const int before = snprintf(line, sizeof line, "hi-rail: ");
    vsnprintf(line + before, sizeof line - size_t(before), format, args);
    va_end(args);
    pengvin::log(line);
}
double frame_time = 0, said_left = 0;
std::string said;
void say(const std::string &text, double seconds = 5) {
    logf("said: %s", text.c_str());
    said = text, said_left = seconds;
}

// ---- the game's own calls (from the fiber only)

bool call(uint64_t native, std::initializer_list<uint64_t> args, Cells &out) {
    memset(out, 0, sizeof out);
    return pengvin::invoke(native, args, out);
}
bool call(uint64_t native, std::initializer_list<uint64_t> args) {
    Cells out;
    return call(native, args, out);
}
bool ask(uint64_t native, std::initializer_list<uint64_t> args) {
    Cells out;
    return call(native, args, out) && (out[0] & 0xFF);
}
Entity entity(uint64_t native, std::initializer_list<uint64_t> args) {
    Cells out;
    return call(native, args, out) ? Entity{out[0], out[1]} : Entity{};
}
float real(uint64_t cell) {
    const uint32_t bits = uint32_t(cell);
    float value;
    memcpy(&value, &bits, sizeof value);
    return std::isfinite(value) ? value : 0;
}
uint64_t xy(Vec3 v) { return pengvin::cell(v.x) | pengvin::cell(v.y) << 32; }
Vec3 vec(const Cells &out) { return {real(out[0]), real(out[0] >> 32), real(out[1])}; }
bool exists(Entity e) { return e && ask(DOES_ENTITY_EXIST, {e.a, e.b}); }
float number(uint64_t native, Entity e) {
    Cells out;
    return call(native, {e.a, e.b}, out) ? real(out[0]) : 0;
}
Vec3 coords(Entity e) {
    Cells out;
    call(GET_ENTITY_COORDS, {e.a, e.b, 0}, out);
    return vec(out);
}
Vec3 facing(Entity e) {
    const float h = number(GET_ENTITY_HEADING, e);  // radians, 0 is north, anticlockwise
    return {-std::sin(h), std::cos(h), 0};
}

// ---- the game's memory: read, never written

bool peek(uintptr_t at, void *to, size_t size) {
    return at >= 0x10000 && pengvin::host->memory.read(at, static_cast<uint8_t *>(to), size);
}
template <class T> T peek(uintptr_t at, T otherwise = {}) {
    T value;
    return peek(at, &value, sizeof value) ? value : otherwise;
}
uintptr_t place(uint32_t rva) { return pengvin::host->title_base + rva; }

// ---- track

struct Point {
    uint32_t id = none;
    Vec3 at;
    std::vector<uint32_t> next;
};
bool is_found(uint32_t id);
bool read_found(uint32_t id, Point &p);
// One point of the track as it is this moment, with the switches as they lie.
bool read_point(uint32_t id, Point &p) {
    if (is_found(id))
        return read_found(id, p);
    const uint32_t index = id & 0xFFFF, number_ = id >> 16;
    const uintptr_t paths = index < regions ? peek<uintptr_t>(place(path_find)) : 0;
    const uintptr_t region = paths ? peek<uintptr_t>(paths + 0xC30 + index * 8) : 0;
    struct {
        uintptr_t points;
        uint16_t count, pad[3];
        uintptr_t links;
    } head;
    uint8_t raw[0x34], links[16 * 0x20];
    if (!region || !peek(region, &head, sizeof head) || number_ >= head.count || !peek(head.points + number_ * 0x34, raw, sizeof raw))
        return false;
    int16_t first;
    memcpy(&p.id, raw + 0x14, 4), memcpy(&p.at, raw, 12), memcpy(&first, raw + 0x26, 2);
    const uint8_t count = raw[0x2C];
    if (p.id != id || raw[0x2B] != 11 || count > 16 || !std::isfinite(p.at.x) || !std::isfinite(p.at.y) || !std::isfinite(p.at.z) ||
        (count && !peek(head.links + int(first) * 0x20, links, count * 0x20u)))
        return false;
    p.next.clear();
    for (int k = 0; k < count; ++k) {
        uint32_t to;
        memcpy(&to, links + k * 0x20 + 4, 4);
        p.next.push_back(to);
    }
    return true;
}

// All track that is loaded, for finding the closest. Roads are in the same regions, so this is refreshed a bit at a time.
struct Region {
    uintptr_t at = 0, points = 0;
    uint16_t count = 0;
    std::vector<Point> track;
};
std::vector<Region> known(regions);
std::unordered_map<uint32_t, std::vector<uint32_t>> inbound;  // which points lead to this one, also over a switch that is set the other way
size_t track_points = 0;
bool scan(int budget) {
    static uint32_t from = 0;
    static std::vector<uintptr_t> table(regions);
    static bool changed = false;
    const uintptr_t paths = peek<uintptr_t>(place(path_find));
    if (!paths || !peek(paths + 0xC30, table.data(), regions * sizeof(uintptr_t)))
        return false;
    for (; from < regions && budget; ++from) {
        Region &r = known[from];
        struct {
            uintptr_t points;
            uint16_t count;
        } head{};
        if (table[from] && !peek(table[from], &head, 10))
            head = {};
        if (r.at == table[from] && r.points == head.points && r.count == head.count)
            continue;
        r.at = table[from], r.points = head.points, r.count = head.count;
        changed |= !r.track.empty();
        r.track.clear();
        if (!head.points || !head.count)
            continue;
        --budget;
        std::vector<uint8_t> raw(size_t(head.count) * 0x34);
        if (!peek(head.points, raw.data(), raw.size()))
            continue;
        Point p;
        for (uint32_t i = 0; i < head.count; ++i)
            if (raw[size_t(i) * 0x34 + 0x2B] == 11 && read_point(i << 16 | from, p))
                r.track.push_back(p), changed = true;
    }
    if (from < regions)
        return false;
    from = 0;
    if (changed) {
        changed = false;
        inbound.clear();
        track_points = 0;
        for (const Region &r : known)
            for (const Point &p : r.track) {
                ++track_points;
                for (uint32_t to : p.next)
                    inbound[to].push_back(p.id);
            }
    }
    return true;
}

// The game's own switches.
struct Way {
    uintptr_t at;
    uint32_t from, to[2];
};
std::unordered_map<uint32_t, std::vector<Way>> junctions;
void read_junctions() {
    const uint32_t groups = peek<uint32_t>(place(junction_table));
    const uintptr_t data = peek<uintptr_t>(place(junction_table) + 8);
    if (!groups || groups > 4096 || !data)
        return;
    std::vector<uint8_t> raw(groups * size_t(0x1210));
    if (!peek(data, raw.data(), raw.size()))
        return;
    junctions.clear();
    for (uint32_t g = 0; g < groups; ++g)
        for (uint32_t k = 0; k < 16; ++k) {
            const size_t record = g * size_t(0x1210) + 0x10 + k * 0x120 + 0x10;
            uint32_t id, count;
            memcpy(&id, &raw[record - 0x10], 4), memcpy(&count, &raw[record + 0x14], 4);
            if ((raw[g * size_t(0x1210) + k] & 0x80) || count > 8)
                continue;
            std::vector<Way> ways;
            for (uint32_t w = 0; w < count; ++w) {
                const size_t at = record + 0x18 + w * 0x18;
                Way way{data + at, 0, {}};
                memcpy(&way.from, &raw[at], 4), memcpy(way.to, &raw[at + 8], 8);
                ways.push_back(way);
            }
            junctions[id] = std::move(ways);
        }
    logf("switches: %zu junctions of the game's", junctions.size());
}

enum class Stop { open, end, unloaded };
constexpr float sharpest = .9f;  // radians: no track turns more than this at a point

// Where the rails lead from `here` for one who comes from `back`, the way the game sends its trains.
Stop onward_known(const Point &here, const Point &back, Point &next) {
    uint32_t to = none;
    if (const auto j = junctions.find(here.id); j != junctions.end())
        for (const Way &w : j->second)
            if (w.from == back.id) {
                const int set = (peek<uint8_t>(w.at + 0x12) & 1) ^ 1;
                to = w.to[set] != none ? w.to[set] : w.to[set ^ 1];
            }
    const auto &n = here.next;
    // A plain point leads on to its first link, or to its second for one who came from the first.
    if (to == none && n.size() == 2 && (n[0] == back.id || n[1] == back.id))
        to = n[0] == back.id ? n[1] : n[0];
    const Vec3 in = here.at - back.at;
    if (to == none) {  // the straightest: also from a branch whose switch is set against us
        bool missing = false;
        float least = sharpest;
        for (uint32_t id : n) {
            if (id == back.id)
                continue;
            Point p;
            if (!read_point(id, p)) {
                missing = true;
                continue;
            }
            if (const float bend = std::fabs(angle(in, p.at - here.at)); bend < least)
                least = bend, next = p, to = id;
        }
        return to != none ? Stop::open : missing ? Stop::unloaded : Stop::end;
    }
    if (!read_point(to, next))
        return Stop::unloaded;
    return std::fabs(angle(in, next.at - here.at)) < sharpest ? Stop::open : Stop::end;
}

Stop onward(const Point &here, const Point &back, Point &next);

struct Near {
    Point a, b;  // on either side, b the one ahead
    float in = 0, aside = 1e9f, up = 0;
};
Near closest(Vec3 at, Vec3 nose, float reach) {
    Near best;
    best.aside = reach;
    uint32_t ahead = none;
    for (const Region &r : known)
        for (const Point &p : r.track) {
            if (std::fabs(p.at.x - at.x) > reach + 60 || std::fabs(p.at.y - at.y) > reach + 60)
                continue;
            for (uint32_t id : p.next) {
                const uint32_t index = id & 0xFFFF;
                if (index >= regions)
                    continue;
                const auto &list = known[index].track;
                const auto o = std::lower_bound(list.begin(), list.end(), id >> 16, [](const Point &q, uint32_t n) { return q.id >> 16 < n; });
                if (o == list.end() || o->id != id)
                    continue;
                const Vec3 d = o->at - p.at;
                if (dot(d, nose) < 0)
                    continue;  // the same rails are there the other way round too
                const float len2 = std::max(dot(d, d), .01f), t = std::clamp(dot(at - p.at, d) / len2, 0.f, 1.f);
                const Vec3 on = p.at + d * t;
                const float aside = flat(at - on);
                if (aside < best.aside && std::fabs(at.z - on.z) < 4)
                    best.aside = aside, best.a = p, best.in = t * std::sqrt(len2), best.up = at.z - on.z, ahead = id;
            }
        }
    if (ahead == none || !read_point(best.a.id, best.a) || !read_point(ahead, best.b))
        return {};
    return best;
}

// ---- rails that are only scenery: feeling for them on the ground

bool ready = false;
double clock_ = 0;
// The height of the ground, or of what stands on it, vehicles aside.
float ground(Vec3 p, float up, float down) {
    Cells out;
    if (!call(SHAPE_TEST_LOS_PROBE, {xy(p), pengvin::cell(p.z + up), xy(p), pengvin::cell(p.z - down), 1 | 16, 0, 0, 4}, out) || !uint32_t(out[0]))
        return NAN;
    const uint64_t test = uint32_t(out[0]);
    alignas(16) float at[4] = {}, normal[4] = {};
    alignas(16) uint64_t what[2] = {};
    alignas(16) int32_t hit[4] = {};
    if (call(GET_SHAPE_TEST_RESULT, {test, reinterpret_cast<uint64_t>(hit), reinterpret_cast<uint64_t>(at), reinterpret_cast<uint64_t>(normal),
                                     reinterpret_cast<uint64_t>(what), 0}, out) && uint32_t(out[0]) == 2 && hit[0])
        return at[2];
    return NAN;
}

struct Rail {
    float off, z;
};
// What sticks up like a rail between two places on a line across: narrow, and 5 cm or more above both of its sides.
// `rest` is for a long line, and lets the game go on in between.
bool rest() {
    pengvin::host->fibers.wait(pengvin::host->fibers.ctx, 0);
    clock_ += frame_time;
    return ready;
}
std::vector<Rail> rails_in(Vec3 mid, Vec3 side, float from, float to, float up, float down, bool slowly = false) {
    constexpr float step = .04f, edge = .03f;
    constexpr int beyond = 4;
    const int count = int((to - from) / step) + 1 + 2 * beyond;
    std::vector<float> z;
    for (int i = 0; i < count; ++i) {
        if (slowly && i % 120 == 119 && !rest())
            return {};
        z.push_back(ground(mid + side * (from + step * float(i - beyond)), up, down));
    }
    std::vector<Rail> rails;
    for (int i = beyond; i + beyond < count; ++i) {
        const float top = z[size_t(i)];
        if (std::isnan(top))
            continue;
        int a = i, b = i;
        while (b + 1 < count && std::fabs(z[size_t(b + 1)] - top) < edge)
            ++b;
        while (a > 0 && std::fabs(z[size_t(a - 1)] - top) < edge)
            --a;
        const auto lower = [&](int k) { return k < 0 || k >= count || std::isnan(z[size_t(k)]) || z[size_t(k)] < top - .05f; };
        if (b - a < 5 && (lower(a - 1) || lower(a - 2)) && (lower(b + 1) || lower(b + 2)) && a > 0 && b + 1 < count && !(z[size_t(a - 1)] > top) && !(z[size_t(b + 1)] > top)) {
            const auto reach_ = [&](int k, float by) {
                float off = from + step * float(k - beyond);
                for (int n = 0; n < 3 && std::fabs(ground(mid + side * (off + by), up, down) - top) < edge; ++n)
                    off += by;
                return off;
            };
            rails.push_back({(reach_(a, -.01f) + reach_(b, .01f)) / 2, top});
        }
        i = std::max(i, b);
    }
    return rails;
}
constexpr float gauge = 1.5f;  // from the middle of one rail to the middle of the other, as measured in the game

constexpr float stride = 2;     // metres from one look across to the next
constexpr size_t thin = 3;      // so many of those to a point, about as far apart as the game's own
constexpr float look_far = 90;  // how far ahead of the vehicle
constexpr uint32_t found_region = 0xF000;

struct Fork {
    size_t at;  // the first place where the two ways are apart
    bool left;  // the way that is not taken goes left, as seen by the one that feels its way there
    std::vector<Vec3> other;
};
// One that feels its way along the rails, outwards from where it started.
struct Feeler {
    Vec3 start, dir;
    size_t first = 2;                    // which look across is its first point
    uint32_t origin = none, origin_back = none;  // what it goes on from
    uint32_t join = none, join_next = none;      // the known track it ran into
    Vec3 origin_at, origin_back_at, join_at, join_next_at;
    std::vector<Vec3> seen;              // the middle of the rails, every 2 m
    std::vector<Fork> forks;
    std::vector<Vec3> branch[2];         // another way that may be parting now: right, left
    float apart[2] = {};
    size_t fit_from = 0;
    int gap = 0, loose = 3, on_known = 0;
    float known_aside = 1;
    bool from_known = false, ended = false;
    double again = 0;
    int from_point = -1, to_point = -1;  // which of its points the vehicle was over

    size_t points() const {
        const size_t need = first + (ended || join != none ? 1 : 3);
        return seen.size() < need ? 0 : (seen.size() - need) / thin + 1;
    }
    Vec3 point(size_t k) const {
        const size_t i = first + k * thin;
        if (i < 2 || i + 2 >= seen.size())
            return seen[i];
        return (seen[i - 2] + seen[i + 2]) * (-3 / 35.f) + (seen[i - 1] + seen[i + 1]) * (12 / 35.f) + seen[i] * (17 / 35.f);
    }
};
std::deque<Feeler> feelers;
bool is_found(uint32_t id) { return id != none && (id & 0xFFFF) >= found_region; }
uint32_t found_id(size_t feeler, size_t k) { return uint32_t(k) << 16 | (found_region + uint32_t(feeler)); }
bool read_found(uint32_t id, Point &p) {
    const size_t i = (id & 0xFFFF) - found_region, k = id >> 16;
    if (i >= feelers.size() || k >= feelers[i].points())
        return false;
    p.id = id, p.at = feelers[i].point(k), p.next.clear();
    return true;
}
Stop onward(const Point &here, const Point &back, Point &next) {
    if (is_found(here.id)) {
        const size_t i = (here.id & 0xFFFF) - found_region, k = here.id >> 16;
        if (i >= feelers.size())
            return Stop::end;
        const Feeler &e = feelers[i];
        const uint32_t in = k ? found_id(i, k - 1) : e.origin, out = k + 1 < e.points() ? found_id(i, k + 1) : e.join;
        const bool outward = back.id == in;
        const uint32_t to = outward ? out : in;
        if (to == none)
            return outward && !e.ended ? Stop::unloaded : Stop::end;
        return read_point(to, next) ? Stop::open : Stop::unloaded;
    }
    const Stop s = onward_known(here, back, next);
    if (s != Stop::end)
        return s;
    for (size_t i = 0; i < feelers.size(); ++i) {  // known track that ends where the rails go on
        const Feeler &e = feelers[i];
        if (!e.points())
            continue;
        if (e.origin == here.id && e.origin_back == back.id)
            return read_point(found_id(i, 0), next) ? Stop::open : Stop::unloaded;
        if (e.join == here.id && e.join_next == back.id)
            return read_point(found_id(i, e.points() - 1), next) ? Stop::open : Stop::unloaded;
    }
    return s;
}

// Where the rails should be `by` metres after the last place they were seen, from the bend they are in.
void expect(const Feeler &e, float by, Vec3 &at, Vec3 &way) {
    const size_t n = e.seen.size(), m = std::min<size_t>(n - std::min(n, e.fit_from), by > 5 ? 8 : 5);  // closer by, a new bend counts sooner
    if (m < 3) {
        way = n && !e.from_known && m == 2 ? along(along(e.seen[n - 1] - e.seen[n - 2]) + e.dir * 2) : e.dir;
        at = (n ? e.seen.back() : e.start) + way * by;
        at.z = (n ? e.seen.back() : e.start).z + e.dir.z * by;
        return;
    }
    const Vec3 o = e.seen.back(), d = along(o - e.seen[n - m]), left{-d.y, d.x, 0};
    const bool curved = m >= 5;
    double sum[5] = {}, side[3] = {}, up[2] = {};
    for (size_t i = n - m; i < n; ++i) {
        const Vec3 q = e.seen[i] - o;
        const double t = dot(q, d), l = dot(q, left);
        double power = 1;
        for (int k = 0; k < 5; ++k, power *= t) {
            sum[k] += power;
            if (k < 3) side[k] += l * power;
            if (k < 2) up[k] += q.z * power;
        }
    }
    const double det2 = sum[0] * sum[2] - sum[1] * sum[1];
    double a = (side[0] * sum[2] - side[1] * sum[1]) / det2, b = (sum[0] * side[1] - sum[1] * side[0]) / det2, c = 0;
    if (curved) {
        const double s0 = sum[0], s1 = sum[1], s2 = sum[2], s3 = sum[3], s4 = sum[4];
        const double det = s0 * (s2 * s4 - s3 * s3) - s1 * (s1 * s4 - s3 * s2) + s2 * (s1 * s3 - s2 * s2);
        c = (s0 * (s2 * side[2] - side[1] * s3) - s1 * (s1 * side[2] - side[1] * s2) + side[0] * (s1 * s3 - s2 * s2)) / det;
        c = std::clamp(c, -.014, .014);  // no track bends more than this
        const double y0 = side[0] - c * s2, y1 = side[1] - c * s3;
        a = (y0 * s2 - y1 * s1) / det2, b = (s0 * y1 - s1 * y0) / det2;
    }
    const double za = (up[0] * sum[2] - up[1] * sum[1]) / det2, zb = (sum[0] * up[1] - sum[1] * up[0]) / det2;
    at = o + d * by + left * float(a + b * by + c * by * by);
    at.z = o.z + float(za + zb * by);
    way = along(d + left * float(b + 2 * c * by));
}

struct Pair {
    float off, z;
};
std::vector<Pair> pairs_at(Vec3 at, Vec3 way, float wide, float high) {
    const Vec3 left{-way.y, way.x, 0};
    std::vector<Pair> pairs;
    const std::vector<Rail> l = rails_in(at, left, gauge / 2 - wide, gauge / 2 + wide, 1.1f, 1.1f);
    if (l.empty())
        return pairs;
    for (const Rail &b : rails_in(at, left, -gauge / 2 - wide, -gauge / 2 + wide, 1.1f, 1.1f))
        for (const Rail &a : l)
            if (std::fabs(a.off - b.off - gauge) < .06f && std::fabs(a.z - b.z) < .15f && std::fabs((a.z + b.z) / 2 - at.z) < high)
                pairs.push_back({(a.off + b.off) / 2, (a.z + b.z) / 2});
    return pairs;
}
// Whether the rails it is on are those of known track by now.
void meet_known(Feeler &e) {
    const Vec3 at = e.seen.back(), way = along(at - e.seen[e.seen.size() - 3]);
    const Near near = closest(at, way, .45f);
    const bool on = near.a.id != none && near.a.id != e.origin && std::fabs(angle(way, near.b.at - near.a.at)) < .06f && std::fabs(near.up) < 1 && near.aside < e.known_aside + .03f;
    e.on_known = on ? e.on_known + 1 : 0;
    e.known_aside = near.a.id != none ? near.aside : 1;
    if (e.on_known < 3)
        return;
    Point back = near.a, to = near.b, next;
    // Far enough on from the last point, which is a little before this place or at it.
    while (dot(to.at - at, way) < 3) {
        if (onward_known(to, back, next) != Stop::open)
            return;
        back = to, to = next;
    }
    e.join = to.id, e.join_at = to.at;
    if (onward_known(to, back, next) == Stop::open)
        e.join_next = next.id, e.join_next_at = next.at;
    logf("rails: they run into known track at %08x, %.2f m aside, %.2f m above it", to.id, double(near.aside), double(near.up));
}
// One look across, a step further on. False when there is nothing to do for now.
bool feel(Feeler &e, float to_vehicle) {
    if (e.ended || e.join != none || clock_ < e.again || e.seen.size() > 60000)
        return false;
    const float by = stride * float(e.gap + 1);
    Vec3 at, way;
    expect(e, by, at, way);
    const bool begin = e.from_known && e.seen.size() < 2;
    const float most = begin ? .7f : e.loose > 0 ? .3f : std::min(.3f + .02f * (by - stride), .5f), high = begin ? .9f : .12f + .02f * by;
    const std::vector<Pair> pairs = pairs_at(at, way, .7f, high);
    const Pair *best = nullptr;
    for (const Pair &p : pairs)
        if (std::fabs(p.off) < most && (!best || std::fabs(p.off) < std::fabs(best->off)))
            best = &p;
    const Vec3 left{-way.y, way.x, 0};
    if (best && e.gap > 2) {  // after a gap, it has to go on from there
        const Vec3 there = at + left * best->off + way * stride;
        const std::vector<Pair> more = pairs_at({there.x, there.y, best->z}, way, .2f, .2f);
        if (more.empty())
            best = nullptr;
    }
    if (!best) {
        // Level crossings and switches hide the rails for a bit. Something that stands on them is the end of the way.
        const auto stands = [&](float side) {
            const float z = ground(at + left * side, 3, 1.1f);
            return !std::isnan(z) && z > at.z + .3f + .02f * by;
        };
        if (++e.gap * stride > 26 || (stands(gauge / 2) && stands(-gauge / 2))) {
            e.gap = 0;
            e.again = clock_ + .5;
            if (to_vehicle < 32) {
                const Vec3 last = e.seen.empty() ? e.start : e.seen.back();
                e.ended = true;
                logf("rails: they end at %.1f %.1f %.1f, or something is on them", double(last.x), double(last.y), double(last.z));
            }  // else the ground there may not be loaded yet
        }
        return true;
    }
    std::vector<Vec3> hidden;
    for (int i = 1; i <= e.gap; ++i) {  // what was hidden, in the same bend
        Vec3 p, w;
        const float x = stride * float(i), part = x / by;
        expect(e, x, p, w);
        p = p + Vec3{-w.y, w.x, 0} * (best->off * part * part);
        p.z += (best->z - at.z) * part;
        hidden.push_back(p);
    }
    if (e.gap)
        e.seen.insert(e.seen.end(), hidden.begin(), hidden.end()), e.branch[0].clear(), e.branch[1].clear();
    e.gap = 0;
    const Vec3 mid = at + left * best->off;
    e.seen.push_back({mid.x, mid.y, best->z});
    e.loose = std::max(0, e.loose - 1);
    // Another pair of rails that parts from this one is another way to go.
    for (int side : {0, 1}) {
        const Pair *other = nullptr;
        for (const Pair &p : pairs)
            if (const float d = (p.off - best->off) * (side ? 1.f : -1.f); d > .08f && (!other || std::fabs(p.off - best->off) < std::fabs(other->off - best->off)))
                other = &p;
        auto &branch = e.branch[side];
        const float apart = other ? std::fabs(other->off - best->off) : 0;
        if (!other || (branch.empty() ? apart > .35f : apart < e.apart[side] + .02f || apart > e.apart[side] + .4f)) {
            branch.clear();
            continue;
        }
        e.apart[side] = apart;
        const Vec3 o = at + left * other->off;
        branch.push_back({o.x, o.y, other->z});
        if (branch.size() == 2) {
            const size_t first = e.seen.size() - 2;
            if (e.forks.empty() || e.forks.back().at + 8 < first || e.forks.back().left != bool(side)) {
                e.forks.push_back({first, bool(side), branch});
                logf("rails: another way to the %s at %.1f %.1f", side ? "left" : "right", double(o.x), double(o.y));
            }
        }
    }
    if (e.seen.size() >= 4)
        meet_known(e);
    return true;
}

// The rails closest to the vehicle, felt for on a line across in front of its middle and one behind it.
struct Seed {
    Vec3 at, dir;
    float aside;
};
std::vector<Seed> rails_across(Vec3 at, Vec3 nose, float wide, bool tell) {
    constexpr float ahead = 2.5f;
    struct Row {
        float off, gap, z;
    };
    const Vec3 left{-nose.y, nose.x, 0};
    std::vector<Row> rows[2];
    std::vector<Rail> spikes[2];
    for (int k : {0, 1}) {
        const std::vector<Rail> rails = rails_in(at + nose * (k ? ahead : -ahead), left, -wide - .8f, wide + .8f, 1, 3, true);
        spikes[k] = rails;
        for (const Rail &b : rails)
            for (const Rail &a : rails)
                if (a.off - b.off > gauge - .06f && a.off - b.off < 1.95f && std::fabs(a.z - b.z) < .15f)
                    rows[k].push_back({(a.off + b.off) / 2, a.off - b.off, (a.z + b.z) / 2});
    }
    if (tell)  // for the log: what looked like a rail, if they are not found
        for (int k : {0, 1}) {
            std::string line;
            for (const Rail &q : spikes[k])
                line += " " + std::to_string(int(std::lround(q.off * 100))) + "/" + std::to_string(int(std::lround((q.z - at.z) * 100)));
            logf("rails: %s of us, cm to the left/up:%s", k ? "in front" : "behind", line.substr(0, 250).c_str());
        }
    std::vector<Seed> seeds;
    for (const Row &b : rows[0])
        for (const Row &f : rows[1]) {
            const float turned = std::atan2(f.off - b.off, 2 * ahead), across = gauge / std::cos(turned);
            if (std::fabs(turned) > .7f || std::fabs(f.gap - across) > .08f || std::fabs(b.gap - across) > .08f || std::fabs(f.z - b.z) > .6f)
                continue;
            Vec3 dir = along(nose * (2 * ahead) + left * (f.off - b.off));
            const float mid = (f.off + b.off) / 2, aside = mid * std::cos(turned);
            Vec3 on = at + left * mid + dir * (-mid * std::sin(turned));  // the place on the rails right beside the vehicle
            on.z = (f.z + b.z) / 2;
            dir.z = (f.z - b.z) / (2 * ahead) * std::cos(turned);
            seeds.push_back({on, dir, std::fabs(aside)});
        }
    std::sort(seeds.begin(), seeds.end(), [](const Seed &x, const Seed &y) { return x.aside < y.aside; });
    return seeds;
}
// Makes the first points of them, both ways.
Near find_rails(Vec3 at, Vec3 nose, float wide) {
    int tries = 0;
    for (const Seed &seed : rails_across(at, nose, wide, true)) {
        if (++tries > 6 || seed.aside > wide)
            break;
        feelers.assign(2, {});
        for (size_t i : {0, 1}) {
            Feeler &e = feelers[i];
            e.start = seed.at, e.dir = i ? seed.dir * -1 : seed.dir;
            e.first = i ? 0 : 2;  // the two first points are 8 m apart
            e.origin = found_id(1 - i, 0);
            for (int n = 0; n < 24 && e.seen.size() < 9 && feel(e, 100); ++n)
                if (!rest())
                    return {};
        }
        const size_t ahead = feelers[0].seen.size(), behind = feelers[1].seen.size();
        logf("rails: %.2f m beside us, seen for %zu m ahead and %zu m behind", double(seed.aside), ahead * 2, behind * 2);
        Near near;
        if (ahead >= 5 && behind >= 3 && read_point(found_id(1, 0), near.a) && read_point(found_id(0, 0), near.b)) {
            near.in = dot(at - near.a.at, along(near.b.at - near.a.at));
            near.aside = seed.aside, near.up = at.z - seed.at.z;
            return near;
        }
    }
    feelers.clear();
    return {};
}

// The rails under the vehicle. A point stays in here while the vehicle is over it, so a switch that changes below it
// changes nothing, and it backs up over the way it came. Further off, the switches count as they lie.
struct Path {
    std::deque<Point> n;
    float s = 0;  // how far the middle of the vehicle is past n[0]
    Stop front = Stop::open, back = Stop::open;

    float gap(size_t i) const { return std::max(flat(n[i + 1].at - n[i].at), .01f); }
    float total() const {
        float sum = 0;
        for (size_t i = 0; i + 1 < n.size(); ++i)
            sum += gap(i);
        return sum;
    }
    void fit(float half) {
        for (float first; n.size() > 2 && s - (first = gap(0)) > half + 5;)
            n.pop_front(), s -= first;
        while (n.size() > 2 && total() - gap(n.size() - 2) - s > half + 5)
            n.pop_back();
        // The links as they are now: they may have changed since the point came in.
        Point p;
        for (Point *end : {&n.front(), &n.back()})
            if (read_point(end->id, p))
                *end = p;
        front = back = Stop::open;
        while (total() - s < half + 1 && (front = onward(n.back(), n[n.size() - 2], p)) == Stop::open)
            n.push_back(p);
        while (s < half + 1 && (back = onward(n[0], n[1], p)) == Stop::open)
            n.push_front(p), s += gap(0);
        have_after = onward(n.back(), n[n.size() - 2], after) == Stop::open;
        have_before = onward(n[0], n[1], before) == Stop::open;
    }
    // A smooth line through the points.
    Vec3 at(float along_) const {
        size_t i = 0;
        while (i + 2 < n.size() && along_ > gap(i))
            along_ -= gap(i), ++i;
        const float len = gap(i), t = along_ / len;
        const Vec3 a = n[i].at, b = n[i + 1].at, d = b - a;
        if (t < 0 || t > 1)
            return a + d * t;
        const auto slope = [&](const Vec3 &p, const Vec3 &q, float other) { return (q - p) * (len / (len + std::max(other, .01f))); };
        const Vec3 ma = i ? slope(n[i - 1].at, b, gap(i - 1)) : have_before ? slope(before.at, b, flat(a - before.at)) : d;
        const Vec3 mb = i + 2 < n.size() ? slope(a, n[i + 2].at, gap(i + 1)) : have_after ? slope(a, after.at, flat(after.at - b)) : d;
        const float t2 = t * t, t3 = t2 * t;
        return a * (2 * t3 - 3 * t2 + 1) + ma * (t3 - 2 * t2 + t) + b * (3 * t2 - 2 * t3) + mb * (t3 - t2);
    }
    // Moves along to the place on the rails beside `p`.
    void follow(Vec3 p, float half, float most) {
        float moved = 0;
        for (int i = 0; i < 4; ++i) {
            const Vec3 f = at(s + half), r = at(s - half), way = along(f - r);
            const float by = std::clamp(dot(p - (f + r) * .5f, way), -most - moved, most - moved);
            s += by, moved += by;
        }
    }

  private:
    Point before, after;
    bool have_before = false, have_after = false;
};

// ---- what lies ahead

struct Ahead {
    Point last, before;    // the last of the known track, and the one before it
    float end = -1;        // metres to where the known track stops, -1: further than we looked
    Stop why = Stop::open;
    float to_switch = -1;
    bool left = false;
};
Ahead look(const Path &path, bool forward, float reach) {
    Ahead a;
    const size_t last = path.n.size() - 1;
    Point back = forward ? path.n[last - 1] : path.n[1], here = forward ? path.n[last] : path.n[0], next;
    float gone = forward ? path.total() - path.s : path.s;
    for (int i = 0; i < 200 && gone < reach; ++i) {
        if (const Stop s = onward(here, back, next); s != Stop::open) {
            a.end = gone, a.why = s, a.last = here, a.before = back;
            return a;
        }
        if (a.to_switch < 0 && gone > 0) {
            // Another way on from here, whether it is the game's switch or one on own track.
            std::vector<uint32_t> others = here.next;
            if (const auto in = inbound.find(here.id); in != inbound.end())
                others.insert(others.end(), in->second.begin(), in->second.end());
            const Vec3 in = here.at - back.at, on = next.at - here.at;
            for (uint32_t id : others) {
                Point o;
                if (id == next.id || id == back.id || !read_point(id, o) || std::fabs(angle(in, o.at - here.at)) > sharpest)
                    continue;
                a.to_switch = gone;
                a.left = angle(on, o.at - here.at) < 0;
            }
        }
        gone += flat(next.at - here.at);
        back = here, here = next;
    }
    return a;
}

// ---- settings and keys

pengvin_config_id_t reach_id = 0, metric_id = 0, prompt_id = 0, hud_id = 0, nodes_id = 0;
std::atomic<float> stick{0};
std::atomic<int> pressed{0};
std::atomic<bool> riding{false};  // the pad's stick is read on another thread
bool begun = false, usable = false;
bool setting(pengvin_config_id_t id, bool otherwise) { return id ? pengvin::host->config.get_bool(pengvin::host->config.ctx, id) : otherwise; }
float reach() { return reach_id ? float(pengvin::host->config.get_float(pengvin::host->config.ctx, reach_id)) : 8; }
std::string far(float metres) {
    char text[32];
    if (setting(metric_id, false))
        snprintf(text, sizeof text, "%.0f m", double(metres));
    else
        snprintf(text, sizeof text, "%.0f ft", double(metres) * 3.28084);
    return text;
}
pengvin_action_id_t rails_key = 0;
std::string key_name() { return depot::key_text(rails_key, "I"); }
bool keys_are_ours() {
    const auto &in = pengvin::host->input;
    const auto &ext = pengvin::host->input_ext;
    return in.window_focused() && !ext.focus_held(ext.ctx);
}
float pedal() {  // 1 power, -1 brake or reverse
    if (!keys_are_ours())
        return 0;
    const auto &in = pengvin::host->input;
    float p = float(in.is_key_down(PENGVIN_VK_W)) - float(in.is_key_down(PENGVIN_VK_S));
    pengvin_pad_t pad{};
    if (in.pad_state(0, &pad) && std::fabs(pad.right_trigger - pad.left_trigger) > .08f)
        p = std::clamp(p + pad.right_trigger - pad.left_trigger, -1.f, 1.f);
    return p;
}

// ---- the vehicle on the rails

constexpr float gravity = 9.8f;
enum class Mode { off, lifting, on };
struct Ride {
    Mode mode = Mode::off;
    Entity car;
    Path path;
    float half = 1.5f;   // from its middle to its axles
    float low = .5f;     // from its middle down to its wheels
    float lift_to = 0;
    float time = 0, since_on = 0, off_line = 0;
    float ride_height = 0;  // its middle above the track, once it has settled
    bool settled = false, held_up = false;
    Vec3 last;
    bool mixed = false;  // over the place where track of one kind goes on as the other
    int side_key = 0;
    float worst = 0, tell = 0;
    Ahead front, back;
    double look_in = 0;
    // Does the turning do what it is told?
    float last_heading = 0, told_turn = 0, asked = 0, got = 0;
    int doubts = 0;
    // How the body lies: nose up and leaning right are above zero, in radians.
    bool lies_known = false;
    bool lies_bad = false;  // the tilt can't be read, so it is left to the game for the rest of this ride
    float lies_wrong = 0;   // for how long it could not be
    float pitch = 0, roll = 0, pitch_rate = 0, roll_rate = 0, slope = 0;
    Vec3 told;  // the last turning over and up that was asked, as the two readings of it below would have it
    bool told_tilt = false;
    float as_world = 0, as_own = 0, tilt_asked = 0;
} ride;
enum class Turning { radians, degrees, heading } turning = Turning::radians;
bool turning_known = false, velocity_bad = false;
bool settled_radians = false;
bool own_axes = false;  // whether the game takes the turning by the vehicle's own axes, not the world's

struct Probe {  // what the ground looks like across the rails, for the log: can rails be found without any nodes?
    int step = -1;
    Vec3 at, side;
    std::vector<float> height;
} probe;
void probe_rails() {
    constexpr int steps = 65;
    if (probe.step < 0)
        return;
    for (int i = 0; i < 6 && probe.step < steps; ++i, ++probe.step) {
        const Vec3 p = probe.at + probe.side * (.05f * float(probe.step - steps / 2));
        const float z = ground(p, 1.5f, 1.5f) - probe.at.z;
        probe.height.push_back(z);
    }
    if (probe.step < steps)
        return;
    probe.step = -1;
    std::string line;
    for (float z : probe.height) {
        char text[16];
        snprintf(text, sizeof text, std::isnan(z) ? " -" : " %.0f", double(z) * 100);
        line += text;
    }
    logf("ground across the track at %.1f %.1f, cm from the known track, every 5 cm from right to left:%s", double(probe.at.x), double(probe.at.y), line.c_str());
}

// ---- nodes for own track, from the rails it went along

std::string way_text;
size_t ridden_points() {
    size_t n = 0;
    for (const Feeler &e : feelers)
        n += e.to_point < 0 ? 0 : size_t(e.to_point - e.from_point + 1);
    return n;
}
std::string folder() {
    const pengvin_utf8_t dir = pengvin::host->data_dir;
    return std::string(reinterpret_cast<const char *>(dir.data), dir.len) + "/";
}
std::vector<Vec3> read_nodes(const std::string &name) {
    std::vector<Vec3> nodes;
    if (FILE *f = fopen(name.c_str(), "r")) {
        char text[128];
        Vec3 p;
        while (fgets(text, sizeof text, f))
            if (sscanf(text, "%f,%f,%f", &p.x, &p.y, &p.z) == 3 && std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z))
                nodes.push_back(p);
        fclose(f);
    }
    return nodes;
}
constexpr float node_height = 1;  // nodes are where a player would be, not on the rails
constexpr int most_lines = 199;   // as many files as own track looks for

// Writes a line of nodes to the first free file. An existing one is never touched, also not when the menu makes it just now.
int write_nodes(const std::vector<Vec3> &nodes) {
    const std::string dir = folder(), part = dir + "hi-rail.new";
    FILE *f = fopen(part.c_str(), "w");
    if (!f)
        return 0;
    bool good = true;
    for (Vec3 p : nodes)
        good &= fprintf(f, "%.3f,%.3f,%.3f,%.2f\n", double(p.x), double(p.y), double(p.z), 999.) > 0;
    good &= fclose(f) == 0;
    int number_ = 0;
    for (int i = 1; good && i <= most_lines && !number_; ++i)
        if (link(part.c_str(), (dir + "my-track-" + std::to_string(i) + ".csv").c_str()) == 0)
            number_ = i;
        else if (errno != EEXIST)
            break;
    remove(part.c_str());
    return number_;
}
// What has nodes by now.
std::vector<std::pair<Vec3, Vec3>> pieces;
void read_pieces() {
    pieces.clear();
    for (int n = 1; n <= most_lines; ++n) {
        const std::vector<Vec3> nodes = read_nodes(folder() + "my-track-" + std::to_string(n) + ".csv");
        for (size_t i = 1; i < nodes.size(); ++i)
            if (flat(nodes[i] - nodes[i - 1]) < 30)
                pieces.emplace_back(nodes[i - 1], nodes[i]);
    }
}
bool has_nodes(Vec3 p, float within = 1.2f) {
    return std::any_of(pieces.begin(), pieces.end(), [&](const auto &l) {
        const Vec3 d = l.second - l.first;
        const float t = std::clamp(dot(p - l.first, d) / std::max(dot(d, d), .01f), 0.f, 1.f);
        return flat(p - (l.first + d * t)) < within && std::fabs(p.z + node_height - l.first.z) < 4;
    });
}
void save_nodes(const std::string &also) {
    if (!setting(nodes_id, true) || !ridden_points())
        return;
    std::vector<std::vector<Vec3>> ways;
    // Outwards from its first point: what the vehicle went over, and up to the end of it where that is close.
    const auto part = [](const Feeler &e) {
        std::vector<Vec3> p;
        if (e.to_point < 0)
            return p;
        size_t last = size_t(e.to_point);
        const bool finished = e.ended || e.join != none;
        if (finished && last + 4 >= e.points())
            last = e.points() - 1;
        for (size_t k = size_t(e.from_point); k <= last && k < e.points(); ++k)
            p.push_back(e.point(k));
        if (e.join != none && last + 1 >= e.points()) {  // onto the known track, so that own track gets a switch there
            p.push_back(e.join_at);
            if (e.join_next != none)
                p.push_back(e.join_next_at);
        }
        return p;
    };
    for (size_t i = 0; i < feelers.size(); ++i) {
        const Feeler &e = feelers[i];
        std::vector<Vec3> way = part(e);
        if (is_found(e.origin)) {  // the two that started from the vehicle are one line
            std::vector<Vec3> back = part(feelers[++i]);
            std::reverse(back.begin(), back.end());
            const bool whole = !way.empty() && !back.empty() && e.from_point == 0 && feelers[i].from_point == 0;
            if (whole)
                way.insert(way.begin(), back.begin(), back.end());
            else if (!back.empty())
                ways.push_back(back);
        } else if (e.from_point == 0) {
            way.insert(way.begin(), {e.origin_back_at, e.origin_at});
        }
        if (!way.empty())
            ways.push_back(std::move(way));
    }
    for (auto &way : ways)  // own track takes a gap of more than 12 m for the end of a track
        for (size_t i = 1; i < way.size(); ++i)
            if (const float gap = flat(way[i] - way[i - 1]); gap > 10 && gap < 40)
                way.insert(way.begin() + long(i), (way[i] + way[i - 1]) * .5f), --i;
    // What has nodes already is left out, but for two on either side, to join on to.
    read_pieces();
    int lines = 0, last = 0, nodes = 0, known_ = 0;
    bool failed = false;
    for (const auto &way : ways) {
        std::vector<bool> there;
        for (Vec3 p : way)
            there.push_back(has_nodes(p));
        for (size_t i = 0; i < way.size();) {
            size_t n = i;
            while (n < way.size() && there[n] == there[i])
                ++n;
            if (!there[i] && n - i >= 3) {
                std::vector<Vec3> line(way.begin() + long(i - std::min<size_t>(i, 2)), way.begin() + long(std::min(n + 2, way.size())));
                for (Vec3 &p : line)
                    p.z += node_height;
                if (line.size() >= 4) {
                    if (const int number_ = write_nodes(line))
                        ++lines, last = number_, nodes += int(line.size()), logf("nodes: %zu in my-track-%d", line.size(), number_);
                    else
                        failed = true;
                }
            } else if (there[i]) {
                known_ += int(n - i);
            }
            i = n;
        }
    }
    const std::string first = also.empty() ? "" : also + ". ";
    if (failed)
        say(first + "The nodes could not be saved", 10);
    else if (lines)
        say(first + std::to_string(nodes) + " nodes saved as " + (lines == 1 ? "my-track-" + std::to_string(last) : std::to_string(lines) + " lines") +
                ". Turn Own track on again to use them", 12);
    else if (known_)
        say(first + "These rails have nodes already", 8);
}

// ---- while on them

// On the way it also looks to both sides for rails that are neither known track nor have nodes, and lists them.
struct {
    Vec3 mid, side;
    int step = -1;  // which piece of the line across is next
    std::vector<Rail> rails;
    std::vector<Vec3> before;  // what the last line across had
    float shown = 0;
    bool on_left = false;
    float aside = 0;
} scout;
std::vector<Vec3> listed;  // in rails-without-nodes.csv
void start_scout() {
    scout = {};
    read_pieces();
    listed = read_nodes(folder() + "rails-without-nodes.csv");
}
void look_aside(Vec3 middle, Vec3 way) {
    constexpr float apart = 12, piece = 4, near_ = 1.3f;
    constexpr int each = 4;  // pieces of 4 m to a side
    auto &c = scout;
    const Vec3 left{-way.y, way.x, 0};
    if (c.step < 0) {
        const float gone = flat(middle - c.mid);
        if (gone < apart)
            return;
        if (gone > apart * 2.5f)
            c.before.clear();
        c.mid = middle, c.side = left, c.step = 0, c.rails.clear();
        return;
    }
    const bool to_left = c.step < each;
    const float from = near_ + piece * float(c.step % each);
    const std::vector<Rail> some = to_left ? rails_in(c.mid, c.side, from, from + piece, 2, 2) : rails_in(c.mid, c.side, -from - piece, -from, 2, 2);
    c.rails.insert(c.rails.end(), some.begin(), some.end());
    if (++c.step < 2 * each)
        return;
    c.step = -1;
    std::vector<Vec3> now;
    for (const Rail &b : c.rails)
        for (const Rail &a : c.rails) {
            const float off = (a.off + b.off) / 2;
            if (a.off - b.off < gauge - .05f || a.off - b.off > gauge + .12f || std::fabs(a.z - b.z) > .12f || a.off * b.off < 0)
                continue;
            Vec3 at = c.mid + c.side * off;
            at.z = (a.z + b.z) / 2;
            const Vec3 on = {-c.side.y, c.side.x, 0};
            if (has_nodes(at, 1.6f) || closest(at, on, 1.6f).a.id != none || closest(at, on * -1, 1.6f).a.id != none)
                continue;
            now.push_back(at);
            // Seen twice in a row, it is no fence or kerb.
            const bool again = std::any_of(c.before.begin(), c.before.end(), [&](Vec3 q) { return std::fabs(dot(at - q, c.side)) < 2.5f && std::fabs(at.z - q.z) < 1; });
            if (!again)
                continue;
            c.shown = 3, c.on_left = off > 0, c.aside = std::fabs(off);
            const auto close = [&](float by) { return std::any_of(listed.begin(), listed.end(), [&](Vec3 q) { return flat(q - at) < by; }); };
            if (close(10))
                continue;
            if (!close(100)) {
                logf("rails without nodes: at %.1f %.1f %.1f, %.1f m to the side", double(at.x), double(at.y), double(at.z), double(off));
                say("Rails without nodes, " + far(std::fabs(off)) + (off > 0 ? " to the left" : " to the right"), 6);
            }
            listed.push_back(at);
            if (FILE *f = fopen((folder() + "rails-without-nodes.csv").c_str(), "a"))
                fprintf(f, "%.2f,%.2f,%.2f\n", double(at.x), double(at.y), double(at.z)), fclose(f);
        }
    c.before = std::move(now);
}

// Whether it had to look: then there is no time left in this frame.
bool feel_ahead(Vec3 at) {
    Ride &r = ride;
    for (const Point &p : r.path.n)
        if (is_found(p.id) && flat(p.at - at) < r.half + 4) {
            Feeler &e = feelers[(p.id & 0xFFFF) - found_region];
            const int k = int(p.id >> 16);
            e.from_point = e.from_point < 0 ? k : std::min(e.from_point, k);
            e.to_point = std::max(e.to_point, k);
        }
    // Known track that ends: do the rails go on?
    for (const Ahead *a : {&r.front, &r.back})
        if (r.mode == Mode::on && a->why == Stop::end && a->end >= 0 && a->end < look_far && a->last.id != none && !is_found(a->last.id) && feelers.size() < 200 &&
            std::none_of(feelers.begin(), feelers.end(), [&](const Feeler &e) {
                return (e.origin == a->last.id && e.origin_back == a->before.id) || e.join == a->last.id;
            })) {
            Feeler e;
            e.start = e.origin_at = a->last.at, e.origin_back_at = a->before.at;
            e.origin = a->last.id, e.origin_back = a->before.id;
            const Vec3 d = a->last.at - a->before.at;
            e.dir = along(d), e.dir.z = d.z / std::max(flat(d), .1f);
            e.from_known = true;
            feelers.push_back(e);
            logf("rails: known track ends at %08x, feeling for rails that go on", e.origin);
        }
    // One look across in a frame, so that the game never waits for it.
    for (Feeler &e : feelers) {
        const float away = flat((e.seen.empty() ? e.start : e.seen.back()) - at);
        if (away < look_far && feel(e, away))
            return true;
    }
    return false;
}

// Where the rails part and nobody knows the switch, the driver chooses.
void choose_way(Vec3 at, float speed) {
    Ride &r = ride;
    way_text.clear();
    float x = stick;
    if (keys_are_ours()) {
        const auto &in = pengvin::host->input;
        x += float(in.is_key_down(PENGVIN_VK_D)) - float(in.is_key_down(PENGVIN_VK_A));
    }
    const int key = x > .6f ? 1 : x < -.6f ? -1 : 0;
    const bool pressed_ = key && key != r.side_key;
    r.side_key = key;
    const bool forward = speed > -.5f;
    const Point &end = forward ? r.path.n.back() : r.path.n.front(), &before = forward ? r.path.n[r.path.n.size() - 2] : r.path.n[1];
    if (!is_found(end.id))
        return;
    Feeler &e = feelers[(end.id & 0xFFFF) - found_region];
    const size_t k = end.id >> 16;
    if (is_found(before.id) && (before.id & 0xFFFF) == (end.id & 0xFFFF) && before.id >> 16 > k)
        return;  // on the way back to where it started
    for (size_t i = 0; i < e.forks.size(); ++i) {
        const Fork f = e.forks[i];
        const float away = f.at < e.seen.size() ? flat(e.seen[f.at] - at) : 0;
        if (f.at < e.first + k * thin + 3 || away < r.half + 16)
            continue;  // too late for that one
        const bool left = f.left == forward;  // as the driver sees it
        if (pressed_ && left == (key < 0)) {
            Fork other{f.at, !f.left, {e.seen.begin() + long(f.at), e.seen.begin() + long(std::min(f.at + 2, e.seen.size()))}};
            e.seen.resize(f.at);
            e.seen.insert(e.seen.end(), f.other.begin(), f.other.end());
            e.forks.resize(i);
            e.forks.push_back(std::move(other));
            e.branch[0].clear(), e.branch[1].clear();
            e.fit_from = f.at > 0 ? f.at - 1 : 0, e.loose = 5, e.gap = 0, e.on_known = 0, e.again = 0;
            e.ended = false, e.join = e.join_next = none;
            r.look_in = 0;
            logf("rails: going %s at %.1f %.1f", left ? "left" : "right", double(f.other[0].x), double(f.other[0].y));
        } else {
            way_text = "   Rails part in " + far(away) + ": " + (left ? "A goes left" : "D goes right");
        }
        return;
    }
}

void let_go(const std::string &why) {
    if (ride.mode == Mode::off)
        return;
    logf("off the rails after %.1f s, furthest from the middle %.2f m", double(ride.time), double(ride.worst));
    ride.mode = Mode::off;
    riding = false;
    if (!why.empty())
        say(why);
    save_nodes(why);
    feelers.clear();
}

const char *not_for(uint64_t model) {
    if (ask(IS_THIS_MODEL_A_BOAT, {model}) || ask(IS_THIS_MODEL_A_JETSKI, {model}))
        return "A boat cannot go on the rails";
    if (ask(IS_THIS_MODEL_A_HELI, {model}) || ask(IS_THIS_MODEL_A_PLANE, {model}))
        return "An aircraft cannot go on the rails";
    if (ask(IS_THIS_MODEL_A_BIKE, {model}) || ask(IS_THIS_MODEL_A_BICYCLE, {model}))
        return "Two wheels cannot go on the rails. Take a car or a truck";
    return nullptr;
}
bool drives(Entity player, Entity car) { return entity(GET_PED_IN_VEHICLE_SEAT, {car.a, car.b, uint32_t(-1)}) == player; }

void get_on(Entity player, Entity car) {
    Cells model;
    if (!call(GET_ENTITY_MODEL, {car.a, car.b}, model) || !model[0] || ask(IS_THIS_MODEL_A_TRAIN, {model[0]}) || !drives(player, car))
        return;
    if (!usable)
        return say("This is not game version 1.0.2.1, so Hi-Rail is off");
    if (const char *why = not_for(model[0]))
        return say(why);
    if (number(GET_ENTITY_SPEED, car) > 8)
        return say("Slow down first, then press " + key_name());
    for (int i = 0; i < 100 && !scan(200); ++i) {}  // whatever has loaded or changed until now
    read_junctions();
    feelers.clear();
    Vec3 at = coords(car), nose = facing(car);
    Near near = closest(at, nose, 200);
    // Rails that are only scenery count when they are the closest: a yard is often right beside the main line.
    if (near.aside > .8f) {
        if (const Near seen = find_rails(at, nose, std::min(reach(), near.aside + 1)); seen.a.id != none && seen.aside + .7f < near.aside)
            near = seen;
        else
            feelers.clear();
        if (!ready || !exists(car) || !drives(player, car))
            return feelers.clear();
        at = coords(car), nose = facing(car);  // looking took a moment
    }
    if (near.a.id == none)
        return say("No rails close by. Get closer, in line with them");
    if (near.aside > reach())
        return say("The closest track is " + far(near.aside) + " away. Drive up to it first");
    alignas(16) float low[4] = {}, high[4] = {};
    call(GET_MODEL_DIMENSIONS, {model[0], reinterpret_cast<uint64_t>(low), reinterpret_cast<uint64_t>(high)});
    ride = {};
    if (turning == Turning::heading)  // that may have been this one vehicle
        turning = Turning::radians, turning_known = false;
    ride.car = car;
    const float len = high[1] - low[1];
    if (std::isfinite(len) && len > 1 && len < 30)
        ride.half = std::clamp(len * .3f, 1.f, 4.5f);
    if (std::isfinite(low[2]) && low[2] < 0 && low[2] > -4)
        ride.low = -low[2];
    ride.path.n = {near.a, near.b};
    ride.path.s = near.in;
    ride.path.fit(ride.half);
    ride.lift_to = std::clamp(at.z - near.up + ride.low + .3f, at.z + .25f, at.z + 1.3f);
    ride.last = at;
    ride.last_heading = number(GET_ENTITY_HEADING, car);
    ride.mode = Mode::lifting;
    riding = true;
    start_scout();
    logf("on: model %016llx, %.1f m long, axles %.1f m from the middle, wheels %.2f m below it, at %.1f %.1f %.1f", static_cast<unsigned long long>(model[0]),
         double(len), double(ride.half), double(ride.low), double(at.x), double(at.y), double(at.z));
    if (is_found(near.a.id))
        logf("on: these rails are only scenery, going by the rails themselves");
    logf("on: %.2f m beside the track between %08x and %08x, %.2f m above it, nose %.0f degrees off, lifting to %.2f", double(near.aside), near.a.id, near.b.id,
         double(near.up), double(angle(nose, near.b.at - near.a.at)) * 57.3, double(ride.lift_to));
}

// How the body lies now, and how fast that changes by itself: the springs do that, and are to keep doing it.
void read_lie(float heading, Vec3 nose, float dt) {
    Ride &r = ride;
    Cells out;
    const bool was_known = r.lies_known;
    r.lies_known = false;
    if (r.lies_bad)
        return;
    call(GET_ENTITY_FORWARD_VECTOR, {r.car.a, r.car.b}, out);
    const Vec3 f = vec(out);
    call(GET_ENTITY_ROTATION, {r.car.a, r.car.b, 2}, out);
    const Vec3 rot = vec(out);
    const float pitch = std::asin(std::clamp(f.z, -1.f, 1.f));
    // Only trusted while the answers agree with each other, in radians or in degrees.
    const float unit = std::fabs(std::remainder(rot.z - heading, 2 * pi)) < .05f && std::fabs(rot.x - pitch) < .05f ? 1.f
                       : std::fabs(std::remainder(rot.z / 57.29578f - heading, 2 * pi)) < .05f && std::fabs(rot.x / 57.29578f - pitch) < .05f ? 57.29578f : 0.f;
    if (std::fabs(std::hypot(flat(f), f.z) - 1) > .05f || (flat(f) > .3f && dot(along(f), nose) < .95f) || unit == 0) {
        if ((r.lies_wrong += dt) > 1) {
            r.lies_bad = true;
            logf("tilt: forward %.2f %.2f %.2f and rotation %.2f %.2f %.2f do not fit the heading %.2f, leaving the tilt to the game", double(f.x), double(f.y),
                 double(f.z), double(rot.x), double(rot.y), double(rot.z), double(heading));
        }
        return;
    }
    r.lies_wrong = 0;
    const float roll = rot.y / unit, up = pitch - r.pitch, over = roll - r.roll;
    if (was_known && std::fabs(up) < .2f && std::fabs(over) < .2f) {
        r.pitch_rate = up / dt, r.roll_rate = over / dt;
        if (r.told_tilt) {  // which of the two readings fits what it did?
            const Vec3 side{nose.y, -nose.x, 0};
            const float wu = dot(r.told, side) * dt, wo = dot(r.told, nose) * dt, ou = r.told.x * dt, oo = r.told.y * dt;
            const float apart = std::hypot(wu - ou, wo - oo);
            if (apart > .0005f) {
                r.as_world += std::hypot(up - wu, over - wo), r.as_own += std::hypot(up - ou, over - oo), r.tilt_asked += apart;
                if (r.tilt_asked > .08f) {
                    const bool own = r.as_own < r.as_world * (own_axes ? 1.4f : .7f);
                    if (own != own_axes)
                        logf("tilt: it turns by %s axes (off by %.3f, the other by %.3f)", own ? "its own" : "the world's", double(own ? r.as_own : r.as_world),
                             double(own ? r.as_world : r.as_own));
                    own_axes = own;
                    r.as_world = r.as_own = r.tilt_asked = 0;
                }
            }
        }
    } else {
        r.pitch_rate = r.roll_rate = 0;
    }
    r.pitch = pitch, r.roll = roll, r.lies_known = true;
}

// Turns the vehicle at this rate (radians a second, anticlockwise), and finds out how the game wants it told.
// `off` is how far the nose is from where it should be.
void turn(float rate, float heading, float off, float dt, bool in_air) {
    Ride &r = ride;
    if (off < .07f && !in_air) {  // near enough: what it corrects now is mostly the steering, which says nothing
        r.asked = r.got = 0;
    } else if (r.told_turn != 0) {
        r.asked += std::fabs(r.told_turn);
        r.got += std::remainder(heading - r.last_heading, 2 * pi) * (r.told_turn > 0 ? 1.f : -1.f);
        if (r.asked > (in_air ? .06f : .5f)) {
            const float part = r.got / r.asked;
            // Once can be a bump, or a wheel that catches the rail.
            r.doubts = part < .15f || part > 4 ? r.doubts + 1 : 0;
            if (part < .15f && (r.doubts < 2 || settled_radians)) {
            } else if (part < .15f && turning != Turning::heading) {
                turning = turning == Turning::radians ? Turning::degrees : Turning::heading;
                turning_known = false, r.doubts = 0;
                logf("turning: only %.3f of what was asked, trying %s", double(part), turning == Turning::degrees ? "degrees" : "the heading itself");
            } else if (part > 4 && turning == Turning::degrees) {
                turning = Turning::radians, settled_radians = true, r.doubts = 0;
                logf("turning: %.1f times what was asked, so it was radians after all", double(part));
            } else if (!turning_known) {
                turning_known = true;
                logf("turning: %.2f of what was asked, good", double(part));
            }
            r.asked = r.got = 0;
        }
    }
    r.last_heading = heading;
    r.told_turn = 0;
    r.told_tilt = false;
    if (std::fabs(rate) < .004f && !in_air)
        return;  // the wheels keep it straight, and the springs are left alone
    if (turning == Turning::heading)
        call(SET_ENTITY_HEADING, {r.car.a, r.car.b, pengvin::cell(std::remainder(heading + rate * dt, 2 * pi))});
    else {
        // This call sets all three turnings at once. Zeroes for the other two would hold the body as flat as it is, so
        // they get what the springs were doing, and a pull towards the slope of the rails.
        Vec3 all{0, 0, rate};
        if (r.lies_known) {
            const float pull = in_air ? 5.f : 3.f, keep = in_air ? 0.f : .9f;
            const float up = std::clamp(r.pitch_rate * keep + (r.slope - r.pitch) * pull, -1.5f, 1.5f);
            const float over = std::clamp(r.roll_rate * keep - r.roll * (in_air ? 5.f : 1.f), -1.5f, 1.5f);
            const Vec3 ahead{-std::sin(heading), std::cos(heading), 0}, side{ahead.y, -ahead.x, 0};
            all = own_axes ? Vec3{up, over, rate} : side * up + ahead * over + Vec3{0, 0, rate};
            r.told = all, r.told_tilt = true;
        }
        const Vec3 send = turning == Turning::degrees ? all * 57.29578f : all;
        call(SET_ENTITY_ANGULAR_VELOCITY, {r.car.a, r.car.b, xy(send), pengvin::cell(send.z)});
    }
    r.told_turn = rate * dt;
}

// The game's own answer, unless it does not fit the speed it gives.
Vec3 velocity_of(Entity car, Vec3 moved, float dt) {
    Cells out;
    const float speed = number(GET_ENTITY_SPEED, car);
    if (!velocity_bad && call(GET_ENTITY_VELOCITY, {car.a, car.b, 0}, out)) {
        const Vec3 v = vec(out);
        const float size = std::hypot(flat(v), v.z);
        static float wrong = 0;
        const bool fits = std::fabs(size - speed) < 1 + speed * .1f && (flat(moved) < .05f || flat(v) < 1 || dot(along(v), along(moved)) > .5f);
        wrong = fits ? std::max(0.f, wrong - dt) : wrong + dt;
        if (wrong > .7f) {
            velocity_bad = true;
            logf("velocity: the game says %.1f %.1f %.1f at %.1f m/s, moved %.2f %.2f in %.3f s: working it out from now on", double(v.x), double(v.y), double(v.z),
                 double(speed), double(moved.x), double(moved.y), double(dt));
        }
        if (fits)
            return v;
    }
    return moved * (1 / dt);
}

// For the prompt: rails close by, looked for once at every place it stops.
bool rails_beside(Vec3 at, Vec3 nose) {
    static Vec3 last{1e9f, 0, 0}, last_nose;
    static bool there = false;
    if (flat(at - last) > 1 || dot(nose, last_nose) < .99f) {
        const std::vector<Seed> seeds = rails_across(at, nose, reach(), false);
        there = !seeds.empty() && seeds[0].aside < reach();
        last = at, last_nose = nose;
    }
    return there;
}

void drive(Entity player, float dt) {
    Ride &r = ride;
    if (!exists(r.car) || ask(IS_ENTITY_DEAD, {r.car.a, r.car.b}))
        return let_go("");
    if (!drives(player, r.car))
        return let_go("");
    const Vec3 at = coords(r.car), moved = at - r.last;
    r.last = at;
    r.time += dt;
    const float heading = number(GET_ENTITY_HEADING, r.car);
    const Vec3 nose{-std::sin(heading), std::cos(heading), 0}, v = velocity_of(r.car, moved, dt);
    if (flat(moved) > 3 + 100 * dt)
        return let_go("");  // something else moved it
    r.path.follow(at, r.half, 3 + flat(v) * dt * 2);
    r.path.fit(r.half);
    const Vec3 f = r.path.at(r.path.s + r.half), b = r.path.at(r.path.s - r.half), middle = (f + b) * .5f, way = along(f - b), left{-way.y, way.x, 0};
    const float aside = dot(at - middle, left), askew = angle(nose, way), k = std::min(6.f, .4f / dt);
    // Track of the game's, own track and the rails themselves can differ in height by half a metre.
    r.mixed = false;
    for (const Point &p : r.path.n)
        r.mixed |= is_found(p.id) != is_found(r.path.n[0].id);
    if (!r.mixed)
        r.slope = std::atan2(f.z - b.z, flat(f - b));
    const bool busy = feel_ahead(at);
    read_lie(heading, nose, dt);
    // Something else may have to be in the way of the vehicle to move it this far.
    r.off_line = std::fabs(aside) > (r.mode == Mode::on ? 1.2f : 20.f) || std::fabs(askew) > (r.mode == Mode::on ? .5f : 4.f) ? r.off_line + dt : 0;
    if (r.off_line > .6f)
        return let_go("Knocked off the rails. Press " + key_name() + " to go back on");

    if (r.mode == Mode::lifting) {
        const float up = r.lift_to - at.z;
        const bool high_enough = up < .12f || r.time > 1;
        Vec3 to = way * (dot(v, way) * std::max(0.f, 1 - 4 * dt));
        if (high_enough)
            to = to + left * std::clamp(-aside * 3, -2.5f, 2.5f);
        const float size = std::clamp(up * 4, -1.f, 1.5f) + gravity * dt * .5f;
        call(SET_ENTITY_VELOCITY, {r.car.a, r.car.b, xy(to), pengvin::cell(size)});
        turn(high_enough ? std::clamp(askew * 3, -1.4f, 1.4f) : 0, heading, high_enough ? std::fabs(askew) : 0, dt, true);
        if (std::fabs(aside) < .06f && std::fabs(askew) < (r.time > 4 ? .2f : .03f)) {
            r.mode = Mode::on;
            logf("on: over the rails after %.1f s", double(r.time));
            say("On the rails. " + key_name() + " takes you off again", 4);
            const Vec3 spot = r.path.at(r.path.s + r.half + 5);
            if (r.path.total() > r.path.s + r.half + 5)
                probe = {0, spot, left, {}};
        } else if (r.time > 9) {
            logf("on: still %.2f m aside and %.0f degrees off", double(aside), double(askew) * 57.3);
            return let_go("Something is in the way. Get closer to the track, in line with it, and try again");
        }
        return;
    }

    r.since_on += dt;
    r.worst = std::max(r.worst, r.since_on > 1 ? std::fabs(aside) : 0.f);
    float speed = dot(v, way), up = v.z;
    const float height = at.z - middle.z;
    if (r.since_on < 1.2f) {
        up = std::max(up, -.8f);  // set it down gently
    } else {
        if (!r.settled)
            r.settled = true, r.ride_height = height, logf("on: it rides %.2f m above the known track", double(height));
        if (r.mixed)
            r.ride_height = height;
        const float under = r.ride_height - height;
        if (under < .25f)
            r.ride_height += (height - r.ride_height) * std::min(1.f, dt / 2);
        if (std::fabs(speed) > 1 && !r.mixed)
            up += (speed * std::tan(r.slope) - up) * std::min(1.f, 5 * dt);  // up and down with the rails, not only by what the wheels hit
        // Your own track may cross a gap where there is nothing below it.
        const bool falls = under > .3f;
        if (falls && !r.held_up)
            logf("on: nothing below the wheels at %.1f %.1f, holding it up", double(at.x), double(at.y));
        r.held_up = falls || (r.held_up && under > .22f);
        if (r.held_up) {
            up = std::clamp((under - .25f) * 6, -.5f, 3.f) + gravity * dt * .5f;
            speed += pedal() * 2.5f * dt;  // the wheels have nothing to push against
        }
    }

    if ((r.look_in -= dt) <= 0) {
        r.look_in = .1;
        const float need = 40 + speed * speed / 5;
        r.front = look(r.path, true, std::max(need, 300.f));
        r.back = look(r.path, false, need);
    } else {
        for (Ahead *a : {&r.front, &r.back}) {
            const float by = a == &r.front ? speed * dt : -speed * dt;
            if (a->end >= 0) a->end -= by;
            if (a->to_switch >= 0) a->to_switch = std::max(0.f, a->to_switch - by);
        }
    }
    const auto most = [&](const Ahead &a) { return a.end < 0 ? 1e9f : std::sqrt(std::max(0.f, 2 * 3 * (a.end - r.half - 1.5f))); };
    // Not harder than good brakes: the rails ahead may only have to be looked at again.
    const float hard = std::fabs(speed) - 12 * dt;
    const float slowed = std::clamp(speed, -std::max(most(r.back), hard), std::max(most(r.front), hard));
    const Ahead &to_end = speed > 0 ? r.front : r.back;
    if (slowed != speed && std::fabs(speed) > .5f && r.tell <= 0 && !(is_found(to_end.last.id) && to_end.why == Stop::unloaded)) {
        r.tell = 8;
        say(is_found(to_end.last.id) ? "The rails end here, or something stands on them. " + key_name() + " takes you off" : (speed > 0 ? r.front : r.back).why == Stop::unloaded ? "The track ahead has not loaded yet" : "The known track ends here. " + key_name() + " takes you off the rails");
    }
    r.tell -= dt;

    // Along the rails where it will be by the next frame, and back to the middle of them.
    const float next = r.path.s + slowed * dt * .5f;
    const Vec3 f2 = r.path.at(next + r.half), b2 = r.path.at(next - r.half), on = along(f2 - b2);
    const float bend = angle(along(b2 - r.path.at(next - 2 * r.half)), along(r.path.at(next + 2 * r.half) - f2)) / (3 * r.half);
    const bool still = std::fabs(speed) < .05f && std::fabs(aside) < .03f && !r.held_up && r.since_on > 1.2f;
    if (!still)
        call(SET_ENTITY_VELOCITY, {r.car.a, r.car.b, xy(on * slowed + left * std::clamp(-aside * k, -2.f, 2.f)), pengvin::cell(up)});
    choose_way(at, speed);
    if (!busy && probe.step < 0 && r.settled)
        look_aside(middle, way);
    scout.shown -= dt;
    turn(still || (std::fabs(askew) < .004f && std::fabs(bend * slowed) < .01f) ? 0 : std::clamp(askew * k + bend * slowed, -1.5f, 1.5f), heading, std::fabs(askew), dt, r.held_up);

    if (setting(hud_id, true)) {
        const Ahead &a = speed < -.5f ? r.back : r.front;
        std::string line = "HI-RAIL";
        if (is_found(r.path.n[0].id))
            line += "   Scenery rails: " + std::to_string(ridden_points()) + " nodes";
        if (scout.shown > 0)
            line += "   No nodes yet: " + far(scout.aside) + (scout.on_left ? " to the left" : " to the right");
        line += way_text;
        if (a.end >= 0 && a.end < 300 && !(is_found(a.last.id) && a.why == Stop::unloaded))
            line += a.why == Stop::end ? "   Track ends in " + far(std::max(0.f, a.end - r.half)) : "   Track not loaded ahead";
        if (a.to_switch >= 0 && a.to_switch < 300)
            line += "   Switch in " + far(a.to_switch) + ": " + (a.left ? "left" : "right");
        ui::bottom("", line);
    }
    static float note = 0;
    if ((note -= dt) <= 0) {
        note = 5;
        logf("riding: %.1f m/s, %.2f m aside, %.1f degrees off, %.2f m up, slope %.1f, nose %.1f, leaning %.1f, %.1f %.1f, between %08x and %08x%s", double(speed), double(aside), double(askew) * 57.3,
             double(height), double(r.slope) * 57.3, double(r.pitch) * 57.3, double(r.roll) * 57.3, double(at.x), double(at.y), r.path.n[0].id, r.path.n.back().id, r.held_up ? ", held up" : "");
    }
}

void run(uintptr_t) {
    uint8_t code[sizeof throw_switch_code];
    usable = peek(place(throw_switch), code, sizeof code) && !memcmp(code, throw_switch_code, sizeof code);
    logf("game %08x, %s", pengvin::host->title_timestamp, usable ? "1.0.2.1 as expected" : "NOT the expected version: off");
    double prompt_in = 0;
    bool near = false, told = false;
    for (;; pengvin::host->fibers.wait(pengvin::host->fibers.ctx, 0)) {
        if (!ready) {
            let_go("");
            pressed = 0, near = false;
            continue;
        }
        const bool press = pressed.exchange(0);
        const float dt = std::clamp(float(frame_time), .002f, .1f);
        clock_ += dt;
        const Entity player = entity(PLAYER_PED_ID, {});
        if (!exists(player))
            continue;
        if (usable && scan(20) && !told && track_points)
            told = true, logf("track: %zu points loaded", track_points);
        if (ride.mode != Mode::off) {
            if (press) {
                let_go("Off the rails. Steer away from the track");
                continue;
            }
            near = false;
            if (keys_are_ours()) {
                const auto &ext = pengvin::host->input_ext;
                for (uint8_t key : {PENGVIN_VK_A, PENGVIN_VK_D})
                    ext.block_key(ext.ctx, key);
            }
            drive(player, dt);
            probe_rails();
            continue;
        }
        const Entity car = entity(GET_VEHICLE_PED_IS_USING, {player.a, player.b, 0});
        if (press) {
            if (car)
                get_on(player, car);
            continue;
        }
        if ((prompt_in -= dt) <= 0) {
            prompt_in = .3;
            near = false;
            Cells model;
            if (usable && car && setting(prompt_id, true) && number(GET_ENTITY_SPEED, car) < 4 && drives(player, car) &&
                call(GET_ENTITY_MODEL, {car.a, car.b}, model) && !ask(IS_THIS_MODEL_A_TRAIN, {model[0]}) && !not_for(model[0]))
                near = closest(coords(car), facing(car), reach()).a.id != none || (number(GET_ENTITY_SPEED, car) < 1 && rails_beside(coords(car), facing(car)));
        }
        if (near)
            ui::bottom(key_name(), "Go on the rails");
    }
}

void run_safely(uintptr_t) try {
    run(0);
} catch (...) {
    riding = false;
    logf("the script ended with an uncaught C++ exception");
}

}  // namespace

namespace hirail {

pengvin_action_id_t key() { return rails_key; }

void tick(double dt, bool player_ready) {
    frame_time = std::isfinite(dt) && dt > 0 ? dt : 0;
    ready = player_ready;
    if (ready && !begun) {
        const auto &fibers = pengvin::host->fibers;
        begun = fibers.spawn(fibers.ctx, run_safely, 0) != 0;
    }
    if (ready && said_left > 0) {
        said_left -= frame_time;
        ui::bottom("", said, true);
    }
}

void attach(const pengvin_host_api_t *host, pengvin_mod_callbacks_t *callbacks, pengvin_config_id_t metric) {
    static uint32_t (*earlier)(uintptr_t, uint32_t, bool, pengvin_pad_t *) = nullptr;
    earlier = callbacks->on_gamepad;  // the train menu's
    callbacks->on_gamepad = [](uintptr_t user, uint32_t slot, bool connected, pengvin_pad_t *pad) -> uint32_t {
        const uint32_t taken = earlier ? earlier(user, slot, connected, pad) : 0;
        static std::atomic<uint32_t> from{0};  // asked for every slot in turn: an empty one says nothing about the stick
        if (connected && pad)
            stick = pad->left_x, from = slot;
        else if (slot == from)
            stick = 0;
        if (connected && pad && riding)
            pad->left_x = 0;  // the rails steer
        return taken;
    };
    metric_id = metric;
    pengvin_action_desc_t action{};
    action.size = sizeof action;
    action.id = PENGVIN_UTF8_LIT("rails");
    action.label = PENGVIN_UTF8_LIT("Go on / off the rails");
    action.description = PENGVIN_UTF8_LIT("In a car or truck next to a track.");
    action.default_key = {'I', 0};
    action.default_pad = {PENGVIN_PAD_RIGHT_THUMB | PENGVIN_PAD_DPAD_UP};
    action.consume = true;
    action.callback = [](uintptr_t, pengvin_action_id_t) {
        if (!placer::on())
            ++pressed;
    };
    rails_key = host->actions.register_action(host->actions.ctx, &action);
    const auto &c = host->config;
    reach_id = c.register_float(c.ctx, PENGVIN_UTF8_LIT("hirail_reach"), PENGVIN_UTF8_LIT("Hi-rail: reach (metres)"),
                                PENGVIN_UTF8_LIT("How far from the track a car or truck may be when you press the key."), 8, 3, 15, 1, nullptr, 0);
    prompt_id = c.register_bool(c.ctx, PENGVIN_UTF8_LIT("hirail_prompt"), PENGVIN_UTF8_LIT("Hi-rail: show the key near track"),
                                PENGVIN_UTF8_LIT("Shows a prompt when you stop a car or truck next to track it can go on."), true, nullptr, 0);
    hud_id = c.register_bool(c.ctx, PENGVIN_UTF8_LIT("hirail_hud"), PENGVIN_UTF8_LIT("Hi-rail: show switches and track ends"),
                             PENGVIN_UTF8_LIT("A line at the bottom while a car or truck is on the rails."), true, nullptr, 0);
    nodes_id = c.register_bool(c.ctx, PENGVIN_UTF8_LIT("hirail_nodes"), PENGVIN_UTF8_LIT("Hi-rail: save nodes on scenery rails"),
                               PENGVIN_UTF8_LIT("Where the rails are only scenery, saves the way you drove as a line of nodes for your own track."), true, nullptr, 0);
}

}  // namespace hirail
