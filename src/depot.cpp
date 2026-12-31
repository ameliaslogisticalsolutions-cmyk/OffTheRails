// Own track, switches, the train menu and the removed rail cars of Off The Rails.
//
// GTA VI keeps railway track in the same network of points as its roads (point type 11). Where tracks
// part it keeps a table with a position for every switch. This reads both, draws the track around the
// player, asks the game for a train of its own the way its missions do, and throws the switch ahead.
//
// The addresses are those of game 1.0.2.1. In another version this part stays off. Every step that was never
// tried in the running game is written to the log before it is taken, so a freeze shows which it was.
#include "car_tracks.h"
#include "freight.h"
#include "office.hpp"
#include "parts.hpp"
#include "placer.hpp"
#include "signalling.hpp"
#include "timetable.hpp"
#if __has_include("duty.hpp")
#include "career.hpp"
#include "duty.hpp"
#endif
#if __has_include("kept_trains.hpp")
#include "kept_trains.hpp"
#endif
#include "track_edit.hpp"
#include "world.hpp"
#include "yards.hpp"

#include <pengvin_mod.hpp>

#include "route.hpp"
#include "ui.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <set>
#include <sys/stat.h>
#include <vector>

namespace depot {
static void ways_on(uint32_t back, uint32_t here, std::vector<uint32_t> &on);
static bool barred(route::Place p);
}  // namespace depot

namespace {

enum : uint64_t {
    PLAYER_PED_ID = 0x6471F11FF69D8A77,
    DOES_ENTITY_EXIST = 0xD1F0E9882BD42914,
    GET_ENTITY_COORDS = 0x6C660BB25792A0F9,
    GET_ENTITY_HEADING = 0x91D0AAF83DCF226A,
    GET_ENTITY_MODEL = 0x6DEF2C9A2589560C,
    GET_ENTITY_SPEED = 0x5ACC207E04945AEF,
    GET_VEHICLE_PED_IS_USING = 0xE5D157829F6B52FE,
    GET_PED_NEARBY_VEHICLES = 0x05DEF27D30079634,
    IS_THIS_MODEL_A_TRAIN = 0x3E120E8B03F73707,
    GET_TRAIN_BY_CARRIAGE = 0x5E32AF5A98E5F836,
    IS_ENTITY_ON_TRAIN_TRACK = 0x4B42F2AA7A8534F5,
    SET_TRAIN_SPEED = 0x0833504420459440,
    SET_TRAIN_CRUISE_SPEED = 0x169486C3FEFDE14D,
    SET_TRAIN_STOPS_FOR_STATIONS = 0x55E0FF6EBE7D3FC8,
    REQUEST_MODEL = 0x9DB903CF05D701C5,
    HAS_MODEL_LOADED = 0x622A2E49ED7C4747,
    GET_PED_IN_VEHICLE_SEAT = 0x8F49AC9944BF22DD,
    IS_ENTITY_A_VEHICLE = 0xA03313B33C26950B,
    IS_ENTITY_AN_OBJECT = 0x5C8A0210F5D85AB9,
    IS_ENTITY_ATTACHED_TO_ANY_VEHICLE = 0xD18C98B6ED2091F2,
    SET_ENTITY_VISIBLE = 0x37B27ED0E86B4B03,
    SET_ENTITY_COLLISION = 0xF6BAC47309907DF6,
    GET_ENTITY_COLLISION_DISABLED = 0xF0BA562555D0522C,
    IS_ENTITY_VISIBLE = 0x805BFB3500369134,
    IS_ENTITY_IN_AIR = 0xB68DFF497791C813,
    IS_ENTITY_FROZEN = 0xA848BFF0F7C2B682,
    GET_MODEL_DIMENSIONS = 0x2FAB58182347222A,
    CREATE_MODEL_HIDE = 0x04C3BBD9F967B74C,
    REMOVE_MODEL_HIDE = 0x8909DEC5C0C7567A,
    START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE = 0x5CE1AA79C886F927,
    GET_SHAPE_TEST_RESULT = 0xAEF704E212175383,
    GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS = 0xEA19D1F9563AA0E3,
    CLEAR_PED_TASKS_IMMEDIATELY = 0x834CDF67555CB075,
    SET_ENTITY_COORDS = 0xF9F5FD94F97BC258,
    DELETE_VEHICLE = 0x73B58F071DF56F62,
    DELETE_PED = 0x066C9A3A33F10EBF,
    SET_RANDOM_TRAINS = 0x817D5675EEA93911,
};

// Where things are in game 1.0.2.1.
constexpr uint32_t path_find = 0xA9E88C0, junction_table = 0xA4ACAB0, track_data = 0xA4ACAA8, train_types = 0xA4A03D0,
                   line_up = 0x3119670, vehicle_of = 0xD35050, rails_of = 0xC45DD0, create_train = 0x4ABE850, throw_switch = 0x31278E0, script_threads = 0x98C1840, script_owner = 0x6309280,
                   handle_of = 0x2A6520, record_stride = 0xABBDFE4, record_slots = 0xABBDFF0, record_tables = 0xABBE000,
                   hide_list = 0x999EE80, hide_again = 0x2762720;
constexpr uint8_t line_up_code[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x88, 0, 0, 0};
constexpr uint8_t vehicle_of_code[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x76, 0x22, 0x70, 0xFF, 0x48, 0x85, 0xC0, 0x74, 0x1E, 0x48};
constexpr uint8_t rails_of_code[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCF, 0x48, 0x8D, 0x0D, 0x88, 0xC9, 0x3B, 7};
constexpr uint8_t create_train_code[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xC8, 8, 0, 0};
constexpr uint8_t throw_switch_code[] = {0x41, 0x81, 0xF9, 5, 0xDB, 0xA8, 0x14, 0x74, 9, 0x41, 0x81, 0xF9, 0x2F, 0x99, 0x81, 0xCF};
constexpr uint8_t handle_of_code[] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x57, 0xC0, 0x48, 0x89, 0xD6};
constexpr uint8_t hide_again_code[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x89, 0xCE, 0x48};
constexpr uint32_t regions = 4800, none = 0xFFFFFFFF;

using Cells = uint64_t[4];
struct Entity {
    uint64_t a = 0, b = 0;
    explicit operator bool() const { return a || b; }
    bool operator==(const Entity &o) const { return a == o.a && b == o.b; }
};
struct Vec3 {
    float x = 0, y = 0, z = 0;
};
Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float flat(Vec3 v) { return std::hypot(v.x, v.y); }
float length(Vec3 v) { return std::hypot(flat(v), v.z); }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y; }
float cross(Vec3 a, Vec3 b) { return a.x * b.y - a.y * b.x; }

void logf(const char *format, ...) __attribute__((format(printf, 1, 2)));
void logf(const char *format, ...) {
    char line[320];
    va_list args;
    va_start(args, format);
    const int before = snprintf(line, sizeof line, "track: ");
    vsnprintf(line + before, sizeof line - size_t(before), format, args);
    va_end(args);
    pengvin::log(line);
}
std::vector<std::string> said;  // the last message, in lines
double said_left = 0;           // seconds
double seconds = 0;             // since the start
bool for_job = false;  // a train is being made for the freight job, which has its own messages
void say(const std::string &text, uint32_t ms = 7000) {
    logf(for_job ? "for the job: %s" : "said: %s", text.c_str());
    if (for_job)
        return;
    pengvin::notify(("Off The Rails: " + text).c_str(), ms);
    // The launcher's own notices cut off after some 45 letters, so the whole of it is under the menu.
    said.clear();
    said_left = double(ms) / 1000 + 5;
    for (size_t from = 0; from < text.size() && said.size() < 6;) {
        size_t to = std::min(text.size(), from + 36);
        if (to < text.size())
            if (const size_t gap = text.rfind(' ', to); gap != std::string::npos && gap > from)
                to = gap;
        said.push_back(text.substr(from, to - from));
        from = to + (to < text.size() && text[to] == ' ');
    }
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
bool exists(Entity e) { return e && ask(DOES_ENTITY_EXIST, {e.a, e.b}); }
Vec3 coords(Entity e) {
    Cells out;
    call(GET_ENTITY_COORDS, {e.a, e.b, 0}, out);
    return {real(out[0]), real(out[0] >> 32), real(out[1])};
}
float number(uint64_t native, Entity e) {
    Cells out;
    return call(native, {e.a, e.b}, out) ? real(out[0]) : 0;
}
depot::Id driven_now{0, 0};  // the train the player drives in the cab, from main.cpp
std::vector<depot::HandedOver> handed;  // to main.cpp
depot::Shape shape_now;                 // for main.cpp
depot::Shaped shape_state = depot::Shaped::nothing;
bool shape_ready = false, shape_taken = false;
Vec3 facing(Entity e) {
    const float h = number(GET_ENTITY_HEADING, e);  // radians, 0 is north, anticlockwise
    return {-std::sin(h), std::cos(h), 0};
}
bool is_train(Entity e) {
    Cells model;
    return exists(e) && call(GET_ENTITY_MODEL, {e.a, e.b}, model) && model[0] && ask(IS_THIS_MODEL_A_TRAIN, {model[0]});
}
void pause(double ms) { pengvin::host->fibers.wait(pengvin::host->fibers.ctx, ms); }

// ---- the game's memory

bool peek(uintptr_t at, void *to, size_t size) {
    return at >= 0x10000 && pengvin::host->memory.read(at, static_cast<uint8_t *>(to), size);
}
template <class T> T peek(uintptr_t at, T otherwise = {}) {
    T value;
    return peek(at, &value, sizeof value) ? value : otherwise;
}
bool poke(uintptr_t at, const void *from, size_t size) {
    return at >= 0x10000 && pengvin::host->memory.write(at, static_cast<const uint8_t *>(from), size);
}
uintptr_t place(uint32_t rva) { return pengvin::host->title_base + rva; }
template <size_t N> bool matches(uint32_t rva, const uint8_t (&code)[N]) {
    uint8_t found[N];
    return peek(place(rva), found, N) && !memcmp(found, code, N);
}

// ---- track

struct Point {
    Vec3 at;
    std::vector<uint32_t> next;
};
std::unordered_map<uint32_t, Point> track;  // all track the game has had loaded, this time or earlier
struct Seen {
    uintptr_t region = 0, points = 0;
};
std::vector<Seen> seen(regions);
std::vector<Vec3> fresh;  // points that were not known before

// Track of our own lives in a region the game leaves empty, and is joined to the game's track at these points. The game
// leads a train on from a plain point to whichever of its two links it did not come from, so a switch of ours is a
// plain point of the game's whose second link is changed from the main line to our track, and back.
struct Join {
    uint32_t at = none, keep = none, main = none, own = none;  // the point; where both ways meet; the two ways
    bool on = false, want = false;                             // set to our track
    bool used = false;                                         // a train has come up to it since it was set
    bool through = false;                                      // the other way ends right there, so ours is simply where the track goes on
    double yields = 0, told = 0;                               // until when the main line has it, and nothing is said about that
    double waits = 0;                                          // until when it stays set for a train that only changed direction
    bool ready = false, odd = false;                           // its links are known, or not what we expected
    uint8_t links[2][0x40]{};                                  // the point's links as the game has them, and as we want them
};
std::vector<Join> joins;
// Every line of nodes that is track has a region to itself, so adding or taking out one leaves the others as they are.
struct OwnLine {
    alignas(16) uint8_t head[0x80]{};  // the region, as the game reads it
    std::vector<uint8_t> points, links;
    int number = 0;  // the file of nodes
    uint32_t region = none;
    bool there = false;
    std::vector<int> piece;  // which piece of the line each point is on
};
std::vector<std::unique_ptr<OwnLine>> own_lines, old_lines;  // the game may still be reading one that is out, so none is freed
bool own_slot[regions]{};
int changes = 0;  // goes up when there is more, or other, track to join
bool is_own(uint32_t id) { return (id & 0xFFFF) < regions && own_slot[id & 0xFFFF]; }
OwnLine *own_line(uint32_t id) {
    for (const auto &l : own_lines)
        if (l->region == (id & 0xFFFF))
            return l.get();
    return nullptr;
}
bool line_is_on(int number) {
    return std::any_of(own_lines.begin(), own_lines.end(), [&](const auto &l) { return l->number == number; });
}

std::string file(const char *name) {
    const pengvin_utf8_t dir = pengvin::host->data_dir;
    return std::string(reinterpret_cast<const char *>(dir.data), dir.len) + "/" + name;
}
void append(const char *name, const std::string &text) {
    if (FILE *f = fopen(file(name).c_str(), "a")) {
        fwrite(text.data(), 1, text.size(), f);
        fclose(f);
    } else {
        logf("cannot write %s", name);
    }
}

void load_track() {
    FILE *f = fopen(file("track.csv").c_str(), "r");
    if (!f)
        return;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        uint32_t id;
        Point p;
        int used = 0;
        if (sscanf(line, "%x,%f,%f,%f%n", &id, &p.at.x, &p.at.y, &p.at.z, &used) != 4)
            continue;
        for (const char *c = line + used; *c == ',';) {
            uint32_t to;
            int more = 0;
            if (sscanf(c, ",%x%n", &to, &more) != 1)
                break;
            p.next.push_back(to);
            c += more;
        }
        track[id] = std::move(p);
    }
    fclose(f);
    logf("%zu points known from earlier", track.size());
}

// One region of the network: its points, and the links of those that are track.
size_t read_region(uint32_t index, uintptr_t region) {
    struct {
        uintptr_t points;
        uint16_t count, pad[3];
        uintptr_t links;
    } head;
    if (!peek(region, &head, sizeof head) || !head.points || !head.count)
        return 0;
    std::vector<uint8_t> raw(size_t(head.count) * 0x34);
    if (!peek(head.points, raw.data(), raw.size()))
        return 0;
    std::string lines;
    size_t added = 0;
    for (uint32_t i = 0; i < head.count; ++i) {
        const uint8_t *p = &raw[size_t(i) * 0x34];
        if (p[0x2B] != 11)
            continue;
        uint32_t id;
        int16_t first;
        Point point;
        memcpy(&point.at, p, sizeof point.at);
        memcpy(&id, p + 0x14, sizeof id);
        memcpy(&first, p + 0x26, sizeof first);
        const uint8_t links = p[0x2C];
        // A point names itself; if it does not, this is not the layout we think it is.
        if (id != (i << 16 | index) || !std::isfinite(point.at.x) || !std::isfinite(point.at.y) || links > 16)
            continue;
        uint8_t raw_links[16 * 0x20];
        if (links && !peek(head.links + int(first) * 0x20, raw_links, links * 0x20u))
            continue;
        for (int k = 0; k < links; ++k) {
            uint32_t to;
            memcpy(&to, &raw_links[k * 0x20 + 4], sizeof to);
            if ((to & 0xFFFF) < regions)
                point.next.push_back(to);
        }
        if (track.count(id))
            continue;
        char text[96];
        snprintf(text, sizeof text, "%08x,%.2f,%.2f,%.2f", id, point.at.x, point.at.y, point.at.z);
        lines += text;
        for (uint32_t to : point.next) {
            snprintf(text, sizeof text, ",%08x", to);
            lines += text;
        }
        lines += '\n';
        fresh.push_back(point.at);
        track[id] = std::move(point);
        ++added;
    }
    if (added)
        append("track.csv", lines);
    return added;
}

size_t scan() {
    const uintptr_t paths = peek<uintptr_t>(place(path_find));
    std::vector<uintptr_t> table(regions);
    if (!paths || !peek(paths + 0xC30, table.data(), regions * sizeof(uintptr_t)))
        return 0;
    size_t added = 0;
    int budget = 60;
    for (uint32_t i = 0; i < regions && budget; ++i) {
        if (own_slot[i])
            continue;
        if (!table[i]) {
            seen[i] = {};
            continue;
        }
        const uintptr_t points = peek<uintptr_t>(table[i]);
        if (!points || (seen[i].region == table[i] && seen[i].points == points))
            continue;
        seen[i] = {table[i], points};
        added += read_region(i, table[i]);
        --budget;
    }
    return added;
}

// ---- switches

struct Way {
    uintptr_t at = 0;                  // where the game keeps it
    uint32_t from = none, to[2] = {none, none};
    bool parts = false;                // a train from here can go either way
    uint32_t across = none;            // no switch at all: another track only crosses here, and this is straight on
};
struct Junction {
    std::vector<Way> ways;
    Vec3 at;
};
std::unordered_map<uint32_t, Junction> junctions;
// The game has a switch in these places where the rails only cross. The curve of the first one comes from the two tracks further
// east, south of the drawbridges by Balsero Railyard: own track has it.
constexpr struct {
    uint32_t at, from, on;
    Vec3 place;
} crossings[] = {{0x010809b6, 0x011509b6, 0x00fd09b6, {-1599.32f, 610.33f, 3.48f}}};

// The next point of a train that arrives on this way, as the game picks it.
uint32_t set_to(const Way &w) { return w.to[(peek<uint8_t>(w.at + 0x12) & 1) ^ 1]; }

void read_junctions() {
    const uint32_t groups = peek<uint32_t>(place(junction_table));
    const uintptr_t data = peek<uintptr_t>(place(junction_table) + 8);
    if (!groups || groups > 4096 || !data)
        return;
    std::vector<uint8_t> raw(groups * size_t(0x1210));
    if (!peek(data, raw.data(), raw.size()))
        return;
    std::string lines = "junction,x,y,z,from,to0,to1,position,parts\n";
    for (uint32_t g = 0; g < groups; ++g)
        for (uint32_t k = 0; k < 16; ++k) {
            const size_t entry = g * size_t(0x1210) + 0x10 + k * 0x120;
            if (raw[g * size_t(0x1210) + k] & 0x80)
                continue;
            uint32_t id, count;
            Junction j;
            memcpy(&id, &raw[entry], 4);
            memcpy(&count, &raw[entry + 0x10 + 0x14], 4);
            memcpy(&j.at, &raw[entry + 0x10 + 0xF0], sizeof j.at);
            if (count > 8)
                continue;
            for (uint32_t w = 0; w < count; ++w) {
                const size_t at = entry + 0x10 + 0x18 + w * 0x18;
                Way way;
                way.at = data + at;
                memcpy(&way.from, &raw[at], 4);
                memcpy(way.to, &raw[at + 8], 8);
                way.parts = raw[at + 0x13] == 1;
                char text[160];
                snprintf(text, sizeof text, "%08x,%.2f,%.2f,%.2f,%08x,%08x,%08x,%d,%d\n", id, j.at.x, j.at.y, j.at.z,
                         way.from, way.to[0], way.to[1], raw[at + 0x12], way.parts);
                lines += text;
                for (const auto &c : crossings)
                    if (c.at == id && c.from == way.from && (way.to[0] == c.on || way.to[1] == c.on) && length(j.at - c.place) < 1)
                        way.across = c.on, way.parts = false;
                j.ways.push_back(way);
            }
            if (!j.ways.empty())  // where the game's track ends it has one that leads nowhere
                junctions[id] = std::move(j);
        }
    remove(file("junctions.csv").c_str());
    append("junctions.csv", lines);
    logf("switches: %zu junctions", junctions.size());
}

// The rest of the game's track data, as it is, for reading later.
void dump_track_data() {
    const uintptr_t root = peek<uintptr_t>(place(track_data));
    std::string out;
    const auto list = [&](const char *name, uintptr_t at, uint32_t size) {
        const uintptr_t items = peek<uintptr_t>(at);
        const uint16_t count = peek<uint16_t>(at + 8);
        logf("track data: %u %s", count, name);
        for (uint32_t i = 0; i < count; ++i) {
            uint32_t words[24];
            if (!peek(items + i * size, words, size))
                break;
            out += name;
            for (uint32_t w = 0; w < size / 4; ++w) {
                char text[32];
                float value;
                memcpy(&value, &words[w], 4);
                snprintf(text, sizeof text, std::fabs(value) > .001f && std::fabs(value) < 20000 ? ",%08x=%.3f" : ",%08x", words[w], double(value));
                out += text;
            }
            out += '\n';
        }
    };
    if (const uintptr_t tracks = peek<uintptr_t>(root)) {
        list("pairs", tracks, 0x60);
        list("junctions", tracks + 0x10, 0x40);
        list("names", tracks + 0x20, 0x20);
    }
    if (const uintptr_t stops = peek<uintptr_t>(root + 8))
        list("stops", stops, 0x40);
    remove(file("track-data.csv").c_str());
    append("track-data.csv", out);
}

// ---- where something is on the track, and what is ahead of it

struct Spot {
    uint32_t back = none, front = none;  // the points on either side
    Vec3 at, way;
    float aside = 1e9f;
};
Spot closest(Vec3 at, Vec3 way, bool own = true) {
    Spot best;
    for (const auto &[id, p] : track) {
        if (std::fabs(p.at.x - at.x) > 200 || std::fabs(p.at.y - at.y) > 200)
            continue;
        for (uint32_t to : p.next) {
            const auto other = track.find(to);
            if (other == track.end() || (!own && (is_own(id) || is_own(to))))
                continue;
            const Vec3 d = other->second.at - p.at;
            const float len = std::max(flat(d), .01f);
            if (dot(d, way) < 0)
                continue;  // its other direction is a link of its own
            const float t = std::clamp(dot(at - p.at, d) / (len * len), 0.f, 1.f);
            const Vec3 on{p.at.x + d.x * t, p.at.y + d.y * t, p.at.z + d.z * t};
            const float aside = length(at - on);
            if (aside < best.aside)
                best = {id, to, on, {d.x / len, d.y / len, d.z / len}, aside};
        }
    }
    return best;
}

// Where a train is. Tracks lie very close together where they part, so of those it is on the one that goes on from where it
// was before, not simply the closest.
struct {
    Entity train;
    uint32_t a = none, b = none;
} followed;
Spot spot_of(Entity train, Vec3 at, Vec3 way) {
    Spot best;
    if (followed.train == train && followed.a != none) {
        std::vector<uint32_t> near{followed.a, followed.b};
        size_t from = 0;
        for (int hop = 0; hop < 6; ++hop)
            for (const size_t end = near.size(); from < end; ++from)
                if (const auto p = track.find(near[from]); p != track.end())
                    for (uint32_t to : p->second.next)
                        if (track.count(to) && std::find(near.begin(), near.end(), to) == near.end())
                            near.push_back(to);
        for (uint32_t id : near) {
            const auto p = track.find(id);
            if (p == track.end())
                continue;
            for (uint32_t to : p->second.next) {
                const auto other = track.find(to);
                if (other == track.end())
                    continue;
                const Vec3 d = other->second.at - p->second.at;
                const float len = std::max(flat(d), .01f);
                if (dot(d, way) < 0)
                    continue;
                const float t = std::clamp(dot(at - p->second.at, d) / (len * len), 0.f, 1.f);
                const Vec3 on{p->second.at.x + d.x * t, p->second.at.y + d.y * t, p->second.at.z + d.z * t};
                if (const float aside = length(at - on); aside < best.aside)
                    best = {id, to, on, {d.x / len, d.y / len, d.z / len}, aside};
            }
        }
    }
    if (const Spot any = closest(at, way); best.aside > any.aside + 1)
        best = any;
    followed.train = train, followed.a = best.back, followed.b = best.front;
    return best;
}

struct Ahead {
    float to_switch = -1, to_end = -1;  // metres, -1: none found
    uint32_t junction = none, now = none, other = none;
    Way way;
    bool left = false;  // which way it is set
    std::vector<Vec3> path;
    std::vector<uint32_t> ids;  // the points of the path; the first place is none
    int join = -1;  // the switch is one of ours
    bool above = false;  // the train stands on a switch
    struct Pass {
        int join;
        uint32_t from;
        float in;
    };
    std::vector<Pass> passes;  // all of ours on the way
    struct Cross {
        Way way;
        uint32_t at;
        float in;
    };
    std::vector<Cross> to_cross;  // crossings of two tracks on the way that the game has set to turn off
};
// The switches closer than `under` are below the train itself, and those closer than `least` are too close to change. Of the
// others it is the first, or one further on after `skip` of them.
Ahead look_ahead(const Spot &from, float reach, float under = 0, float least = 0, int skip = 0) {
    least = std::max(least, under);
    Ahead a;
    uint32_t back = from.back, here = from.front;
    if (here == none)
        return a;
    Vec3 last = from.at;
    float gone = 0;
    a.path.push_back(last), a.ids.push_back(none);
    for (int i = 0; i < (reach > 3000 ? 6000 : 600) && gone < reach; ++i) {
        const auto p = track.find(here);
        if (p == track.end())
            return a;  // not loaded yet
        gone += length(p->second.at - last);
        last = p->second.at;
        a.path.push_back(last), a.ids.push_back(here);
        const Vec3 in = last - (track.count(back) ? track[back].at : from.at);
        uint32_t next = none;
        const auto parting = [&](uint32_t now, uint32_t other) {
            a.to_switch = gone;
            a.junction = here, a.now = now, a.other = other;
            const auto n = track.find(now), o = track.find(other);
            if (n != track.end() && o != track.end()) {
                const Vec3 dn = n->second.at - last, od = o->second.at - last;
                a.left = cross(in, dn) / std::max(flat(dn), .01f) > cross(in, od) / std::max(flat(od), .01f);
            }
        };
        for (size_t k = 0; k < joins.size(); ++k) {
            const Join &w = joins[k];
            if (w.at != here)
                continue;
            a.passes.push_back({int(k), back, gone});
            next = back != w.keep ? w.keep : w.want ? w.own : w.main;
            if (w.through)
                continue;
            a.above |= gone < under + 12;
            if (back == w.keep && a.junction == none && gone >= least && skip-- <= 0) {
                a.join = int(k);
                parting(next, w.want ? w.main : w.own);
            }
        }
        const auto j = junctions.find(here);
        if (next == none && j != junctions.end())
            for (const Way &w : j->second.ways) {
                if (w.from != back)
                    continue;
                if (w.across != none) {
                    next = w.across;
                    if (set_to(w) != next)
                        a.to_cross.push_back({w, here, gone});
                    break;
                }
                next = set_to(w);
                const uint32_t other = next == w.to[0] ? w.to[1] : w.to[0];
                a.above |= w.parts && gone < under + 12;
                if (w.parts && a.junction == none && gone >= least && other != none && next != none && other != next && skip-- <= 0) {
                    a.way = w;
                    parting(next, other);
                }
                if (next == none)
                    next = other;
            }
        if (next == none) {  // plain track: on in the straightest line
            float best = -2;
            for (uint32_t to : p->second.next) {
                const auto n = track.find(to);
                if (to == back)
                    continue;
                float straight = -1.5f;
                if (n != track.end()) {
                    const Vec3 d = n->second.at - last;
                    straight = dot(in, d) / std::max(flat(in) * flat(d), .01f);
                }
                if (straight > best)
                    best = straight, next = to;
            }
        }
        if (next == none) {
            a.to_end = gone;
            return a;
        }
        back = here;
        here = next;
    }
    return a;
}

// ---- kinds of train

struct Kind {
    uint32_t name = 0;
    std::vector<uint64_t> cars;
    std::string label;
};
std::vector<Kind> kinds;
int chosen = 0;

int rank_of(const Kind &k) { return career::rank_to_get(k.name, k.cars.empty() ? 0 : k.cars[0], k.cars.size()); }
const char *model_name(uint64_t model) {
    switch (model) {
    case 0xB93E52D4DD9036FF: return "train";
    case 0x2B33B0680B745963: return "traincar2";
    case 0xFC6D3606FCE5C4B4: return "metromule";
    case 0x0D9CA116D9C1B64A: return "metrotrain2";
    case 0x9C1EF98E53D915CF: return "freight";
    case 0x36D5B35F2DB4DECF: return "airmule";
    default: return "other";
    }
}
void read_kinds() {
    const uintptr_t table = peek<uintptr_t>(place(train_types));
    const uint16_t count = peek<uint16_t>(place(train_types) + 8);
    if (!table || !count || count > 255)
        return;
    for (uint32_t i = 0; i < count; ++i) {
        uint8_t raw[72];
        if (!peek(table + i * 72, raw, sizeof raw))
            return;
        Kind k;
        uintptr_t cars;
        uint16_t number;
        float top;
        memcpy(&k.name, raw, 4);
        memcpy(&cars, raw + 0x20, 8);
        memcpy(&number, raw + 0x28, 2);
        memcpy(&top, raw + 0x34, 4);
        for (uint32_t c = 0; c < number && c < 64; ++c)
            k.cars.push_back(peek<uint64_t>(cars + c * 0x28));
        std::string list;
        for (uint64_t car : k.cars) {
            char text[24];
            snprintf(text, sizeof text, " %016llx", static_cast<unsigned long long>(car));
            if (list.size() < 180)
                list += text;
        }
        logf("kind %u: %08x, %u cars, top %.1f, flags %d %d %d tram %d:%s", i, k.name, number, double(top), raw[0x19],
             raw[0x1A], raw[0x1B], raw[0x40], list.c_str());
        if (!k.cars.size() || !k.name)
            continue;
        k.label = std::string(model_name(k.cars[0])) + (k.cars.size() > 1 ? std::string(" + ") + model_name(k.cars[1]) : "") + ", " +
                  std::to_string(k.cars.size()) + (k.cars.size() == 1 ? " car" : " cars");
        kinds.push_back(std::move(k));
    }
    for (size_t i = 0; i < kinds.size(); ++i)  // start with a metro train: they are short
        if (kinds[i].cars[0] == 0x0D9CA116D9C1B64A) {
            chosen = int(i);
            break;
        }
}

// ---- state shared with the keys and the drawing

// The menu, one page at a time. Only F12, or the right stick's click with the D-pad, is a key of its own; the menu's keys are taken while it is open, and W and S are left alone,
// so the switch ahead can be changed with one press of Enter while driving.
enum Item { SPAWN, KIND, FACE, SPEED, SLOT, STORE, RECALL, CLEAR_ALL, TO_SAVES, SWITCH, NODE, NODES, UNDO, CLEAR, UNCLEAR, LAY, FRESH, TRACK, LINE, MAP, MARK, UNMARK, DELETE, AUTO, WORLD, OBJECTS, TIMETABLE,
            SERVICE, TO_TRAINS, TO_LINES, TO_EDITOR, TO_CARS, TO_VIEW, TO_CONTROLS, TO_OFFICE, RANK, DUTY, UNIFORM, SAVE_UNIFORM, OFFICE_HERE, TO_SEAT, SEAT_OWN, SEAT_UP, SEAT_AHEAD, SEAT_SIDE, SEAT_TURN, SEAT_RESET, PLAY, BACK, ITEMS };
enum Page { MAIN, TRAINS, LINES, EDITOR, CAR_TRACKS, VIEW, SAVES, CONTROLS, OFFICE, SEAT, PAGES };
struct Sheet {
    const char *name;
    std::vector<Item> rows;
};
const Sheet sheets[PAGES] = {
    {"Train menu", {SWITCH, TRACK, SERVICE, TO_TRAINS, TO_LINES, TO_EDITOR, TO_CARS, TO_VIEW, TO_SEAT, OBJECTS, TO_OFFICE, TO_CONTROLS, PLAY}},
    {"Trains", {SPAWN, KIND, FACE, SPEED, DELETE, TO_SAVES, TIMETABLE, BACK}},
    {"Own track and nodes", {LINE, NODE, NODES, UNDO, LAY, FRESH, BACK}},
    {"Track editor", {BACK}},  // below the editor's own rows
    {"Rail cars", {CLEAR, UNCLEAR, MARK, UNMARK, AUTO, BACK}},
    {"View", {MAP, WORLD, BACK}},
    {"Saved trains", {SLOT, STORE, RECALL, CLEAR_ALL, BACK}},
    {"Controls", {BACK}},  // the list itself is main.cpp's
    {"Driver's office", {DUTY, UNIFORM, SAVE_UNIFORM, RANK, OFFICE_HERE, BACK}},
    {"Your seat", {SEAT_UP, SEAT_AHEAD, SEAT_SIDE, SEAT_TURN, SEAT_OWN, SEAT_RESET, BACK}},
};
// Career or sandbox. The setting is main.cpp's: it tells which one it is, and is asked to change it. Spawning trains is for sandbox.
enum Play { UNTOLD = -1, CAREER, SANDBOX };
std::atomic<int> play{UNTOLD}, play_asked{UNTOLD};
const std::vector<Item> &rows_on(Page p) {
    static const std::vector<Item> career_trains{SPEED, DELETE, TO_SAVES, TIMETABLE, BACK};
    return p == TRAINS && play == CAREER ? career_trains : sheets[p].rows;
}
// The page that a row opens.
Page page_of(Item i) { return i == TO_SAVES ? SAVES : i == TO_TRAINS ? TRAINS : i == TO_LINES ? LINES : i == TO_EDITOR ? EDITOR : i == TO_CARS ? CAR_TRACKS : i == TO_VIEW ? VIEW : i == TO_CONTROLS ? CONTROLS : i == TO_OFFICE ? OFFICE : i == TO_SEAT ? SEAT : MAIN; }
std::atomic<bool> menu{false};
std::atomic<bool> by_pad{false};  // what the player pressed last was on a controller
std::atomic<int> page{MAIN}, at_row[PAGES]{};                   // the row that is chosen on each page
std::atomic<int> pressed[ITEMS]{}, turned[ITEMS]{};  // Enter, and left and right
void go_to(Page p, Item i) {
    const std::vector<Item> &rows = rows_on(p);
    page = p, at_row[p] = int(std::find(rows.begin(), rows.end(), i) - rows.begin());
}
depot::SeatView seat_now;           // as the player sits, from who holds them there
depot::SeatAsk seat_ask;            // what was chosen since
double seat_at = -1e9;       // when that was shown
std::string service_says;    // the row for a passenger train, from who drives it
double service_at = -1e9;    // when that was
bool ready = false, begun = false, usable = false, can_move = false, can_chain = false;
bool shown = false;         // the map
bool show_nodes = false;    // in the game's world
bool broken = false;    // a step failed inside the game: nothing more is asked of it
Entity player, ours;
bool other_way = false;  // spawn it facing away from where the player looks
bool behind = false;     // the switch to change is the one behind the train
int going = 0;           // which way it moved last, as the game has its front: 1 forward, -1 back, 0 not known yet
int further = 0;         // how many switches lie before the one to change
uint32_t chosen_switch = none;
Ahead up_next;           // that switch, and the way there
float tail = 15;         // metres from the middle of the car the player is in, or of our train's first, to the end behind it
float nose_side = 0;     // and to the end before it, if it is not the first
bool held = false;      // whether we set the speed of our train
float speed = 0, target = 0;
std::string line[3], label[ITEMS];
constexpr int editor_row_count = 6;
std::vector<std::string> editor_rows(editor_row_count);
std::atomic<int> editor_pressed{-1}, editor_turned{0};
std::string prompt;                               // shown on foot next to a switch
std::atomic<bool> at_stand{false};                // whether E is ours now
std::atomic<int> pulled{0};                       // E, next to a switch
std::atomic<bool> in_cab{false};                  // whether E is for the switch ahead of the train the player drives
std::atomic<int> thrown{0};                       // E, in the cab
double guided_at = -1e9;                          // when the drive last asked for guidance
struct Mark {
    float x, y, size;
    uint32_t colour;
};
std::vector<Mark> marks;  // metres east and north of the player
double frame_time = 0;

// The game's own array: a count at 16, two-cell references from 40.
std::vector<Entity> vehicles_near() {
    alignas(16) uint64_t buffer[8] = {};
    uint64_t count = 0;
    if (!call(GET_PED_NEARBY_VEHICLES, {player.a, player.b, reinterpret_cast<uint64_t>(buffer)}) || !buffer[0] ||
        !peek(buffer[0] + 16, &count, sizeof count) || !count || count > 512)
        return {};
    std::vector<Entity> found(count);
    if (!peek(buffer[0] + 40, found.data(), count * sizeof(Entity)))
        return {};
    return found;
}
// ---- the cars of a train

bool game(uint32_t what, std::initializer_list<uint64_t> args, uint64_t &out) {
    uint32_t signal = 0;
    out = 0;
    if (pengvin::host->memory.call_win64(place(what), args.begin(), args.size(), &out, &signal) && !signal)
        return true;
    logf("a step inside the game, %x, failed, signal %u", what, signal);
    usable = false, broken = true;
    return false;
}
using Car = uint64_t;  // the game's own vehicle
Car car_of(Entity e) {
    alignas(16) uint64_t handle[2] = {e.a, e.b};
    uint64_t found = 0;
    return can_chain && !broken && e && game(vehicle_of, {reinterpret_cast<uint64_t>(handle)}, found) ? found : 0;
}
// The game keeps the car before and the one after each car in a record.
Car beside_car(Car car, bool after) {
    const uint32_t id = peek<uint32_t>(car + 0x9C);
    if (!car || (id & 0x3E0000) != 0x40000)
        return 0;
    const uint64_t index = uint64_t(id & 0x1FFFF) * peek<uint32_t>(place(record_stride)) + 2;
    const uint16_t slot = peek<uint16_t>(peek<uintptr_t>(place(record_slots)) + index * 2, 0xFFFF);
    const uintptr_t tables = peek<uintptr_t>(place(record_tables)), first = tables ? peek<uintptr_t>(tables + 0x20) : 0;
    return slot != 0xFFFF && first ? peek<Car>(first + slot * peek<uint64_t>(tables + 0x28) + (after ? 0x28 : 0x20)) : 0;
}
// All cars of a train from the first to the last, however far away. The lists of what is close by reach only some 60 m.
struct Consist {
    std::vector<Entity> cars;
    std::vector<Car> own;  // the same, as the game has them. Empty if the records were no use
};
Consist consist_of(Entity any) {
    static std::unordered_map<Car, std::pair<uint32_t, Entity>> known;
    Consist c;
    Car first = car_of(any);
    bool fits = first != 0;
    for (int i = 0; fits; ++i) {
        const Car before = beside_car(first, false);
        if (!before)
            break;
        first = before, fits = i < 64;
    }
    if (known.size() > 2000)
        known.clear();
    bool met = false;
    for (Car car = first, before = 0; fits && car; before = car, car = beside_car(car, true)) {
        const uint8_t type = peek<uint8_t>(car + 0xFA);
        const uint32_t id = peek<uint32_t>(car + 0x9C);
        if (c.cars.size() > 64 || type < 12 || type > 14 || beside_car(car, false) != before) {
            fits = false;
            break;
        }
        auto &k = known[car];
        if (k.first != id || !exists(k.second)) {
            alignas(16) uint64_t handle[2] = {};
            uint64_t none_ = 0;
            if (!game(handle_of, {car, reinterpret_cast<uint64_t>(handle), 2}, none_))
                return {{any}, {}};
            k = {id, {handle[0], handle[1]}};
        }
        met |= k.second == any;
        c.cars.push_back(k.second), c.own.push_back(car);
    }
    if (fits && met)
        return c;
    // What is close by, one after the other from the last car, which is the one this native gives.
    c = {};
    const Entity end = entity(GET_TRAIN_BY_CARRIAGE, {any.a, any.b}), last = end ? end : any;
    std::vector<Entity> left;
    for (Entity v : vehicles_near())
        if (!(v == last) && is_train(v) && entity(GET_TRAIN_BY_CARRIAGE, {v.a, v.b}) == last)
            left.push_back(v);
    if (!(any == last) && std::find(left.begin(), left.end(), any) == left.end())
        left.push_back(any);
    c.cars.push_back(last);
    while (!left.empty()) {
        const Vec3 at = coords(c.cars.back());
        const auto next = std::min_element(left.begin(), left.end(), [&](Entity a, Entity b) { return length(coords(a) - at) < length(coords(b) - at); });
        c.cars.push_back(*next);
        left.erase(next);
    }
    std::reverse(c.cars.begin(), c.cars.end());
    return c;
}
Entity lead_of(Entity car) { return consist_of(car).cars.front(); }
std::vector<Entity> trains_near() {
    std::vector<Entity> found;
    for (Entity v : vehicles_near()) {
        if (!is_train(v))
            continue;
        const Entity head = lead_of(v);
        if (std::find(found.begin(), found.end(), head) == found.end())
            found.push_back(head);
    }
    return found;
}
void add_to(std::vector<Entity> &list, const std::vector<Entity> &more) {
    for (Entity e : more)
        if (std::find(list.begin(), list.end(), e) == list.end())
            list.push_back(e);
}
std::vector<Entity> used_cars;     // of every train the player spawned or drove
std::vector<Entity> spawned_cars;  // of those spawned from this menu: only these can be deleted
std::vector<Entity> deleted_cars;  // and those that were
// The page with the saves, for main.cpp, which has the trains.
int slot = 1;
depot::Saves saves_wanted = depot::Saves::NOTHING;
std::string slot_holds, slot_when;
bool keeps = false, putting_away = false;
bool among(const std::vector<Entity> &list, Entity e) { return std::find(list.begin(), list.end(), e) != list.end(); }

// How far the train reaches to either side of one of its cars.
void measure(Entity car) {
    const Consist c = consist_of(car);
    std::vector<Vec3> at;
    size_t me = 0;
    for (size_t i = 0; i < c.cars.size(); ++i) {
        at.push_back(coords(c.cars[i]));
        if (c.cars[i] == car)
            me = i;
    }
    float before = 0, after = 0;
    for (size_t i = 1; i < at.size(); ++i)
        (i <= me ? before : after) += length(at[i] - at[i - 1]);
    const Vec3 way = facing(car);
    const bool first_ahead = me > 0 ? dot(at[me - 1] - at[me], way) > 0 : at.size() > 1 ? dot(at[1] - at[0], way) < 0 : true;
    const float front = first_ahead ? before : after, back = first_ahead ? after : before;
    nose_side = front > 0 ? front + 15 : 0;
    tail = back + 15;
}

// Points that some car of the player's trains is on, or so close to that a switch there would part the train.
std::vector<uint32_t> held_points;
void find_held() {
    held_points.clear();
    used_cars.erase(std::remove_if(used_cars.begin(), used_cars.end(), [](Entity e) { return !exists(e); }), used_cars.end());
    std::vector<std::pair<uint32_t, float>> from;
    std::unordered_map<uint32_t, float> reached;
    for (Entity e : used_cars) {
        const Vec3 at = coords(e);
        const Car car = car_of(e);
        uint64_t rails = 0;
        uint32_t a = none, b = none;
        if (car && game(rails_of, {car}, rails) && rails)
            a = peek<uint32_t>(rails + 0x10, none), b = peek<uint32_t>(rails + 0x14, none);
        if (!track.count(a) || !track.count(b) || flat(track[a].at - at) > 80 || flat(track[b].at - at) > 80) {
            const Vec3 way = facing(e);
            const Spot s = closest(at, way);
            if (s.aside > 6)
                continue;
            a = s.back, b = s.front;
        }
        // Half of the most two cars are apart, and what it moves until the next look.
        const float reach = 14 + .25f * std::fabs(number(GET_ENTITY_SPEED, e));
        for (uint32_t p : {a, b})
            from.emplace_back(p, reach - flat(track[p].at - at));
        held_points.push_back(a), held_points.push_back(b);
    }
    for (size_t i = 0; i < from.size() && i < 5000; ++i) {
        const auto [id, left] = from[i];
        const auto p = track.find(id);
        if (p == track.end() || left < 0)
            continue;
        if (const auto [seen_, first] = reached.try_emplace(id, left); !first) {
            if (seen_->second >= left)
                continue;
            seen_->second = left;
        }
        held_points.push_back(id);
        std::vector<uint32_t> next = p->second.next;
        for (const Join &j : joins) {
            if (j.at == id)
                next.push_back(j.own), next.push_back(j.main);
        }
        for (uint32_t to : next)
            if (const auto o = track.find(to); o != track.end())
                from.emplace_back(to, left - flat(o->second.at - p->second.at));
    }
}
bool is_held(uint32_t point) { return std::find(held_points.begin(), held_points.end(), point) != held_points.end(); }

// The trains that run on the timetable. timetable_game.hpp has the rest.
namespace scheduled {
bool is_ours(Entity e);
bool holds_join(uint32_t at);
}  // namespace scheduled

// ---- a train of our own

// What the game's create function takes, as its own missions fill it in.
struct alignas(16) Request {
    uint32_t kind = 0, pad0[3]{};
    float x = 0, y = 0, z = 0, w = 0;
    float heading = 0, speed = 0;
    uint8_t network = 0, host = 0, plain = 0, people = 1;  // the last two as the game's own trains have them
    uint32_t pad1[3]{};
    uint32_t variation = 0, pad2 = 0;
    uint64_t script = 0;
    uint64_t rest[8]{};
};
static_assert(offsetof(Request, x) == 0x10 && offsetof(Request, heading) == 0x20 && offsetof(Request, network) == 0x28 &&
              offsetof(Request, variation) == 0x38 && offsetof(Request, script) == 0x40);

// A train made this way belongs to one of the game's scripts. Without one the game stops halfway: the cars are there,
// but never put on the track, so they all stay in one place and cannot move. The script that has run longest is
// the most likely to stay: the game cleans up a train whose script has ended.
struct Owner {
    uintptr_t at = 0;
    uint32_t script = 0;
} owner;
Owner find_owner() {
    const uint32_t size = peek<uint32_t>(place(script_threads));
    const uintptr_t table = peek<uintptr_t>(place(script_threads) + 8);
    if (!table || !size || size > 65536)
        return {};
    std::vector<uint64_t> raw(size * size_t(2));  // number, thread
    if (!peek(table, raw.data(), raw.size() * sizeof(uint64_t)))
        return {};
    Owner best;
    int running = 0, fit = 0;
    for (uint32_t i = 0; i < size; ++i) {
        const uint32_t script = uint32_t(raw[i * 2]);
        const uintptr_t thread = raw[i * 2 + 1];
        if (!script || peek<uint32_t>(thread + 0x348) != script || peek<uint8_t>(thread + 0x344, 7) == 7)
            continue;
        ++running;
        const uintptr_t at = peek<uintptr_t>(thread + 0x378);
        if (!at || peek<uintptr_t>(at) != place(script_owner) || peek<uint32_t>(at + 0x1C) != script)
            continue;
        ++fit;
        if (!best.at || script < best.script)
            best = {at, script};
    }
    logf("spawn: %d scripts running, %d can own a train, using %08x", running, fit, best.script);
    return best;
}

// What became of the train: how many cars it has, and the longest and shortest way from one to the next.
struct Cars {
    int count = 0;
    float most = 0, least = 1e9f;
};
Cars cars_of(Entity car) {
    const std::vector<Entity> cars = consist_of(car).cars;
    Cars c;
    c.count = int(cars.size());
    for (size_t i = 1; i < cars.size(); ++i) {
        const float gap = length(coords(cars[i]) - coords(cars[i - 1]));
        c.most = std::max(c.most, gap), c.least = std::min(c.least, gap);
    }
    return c;
}
struct {
    Vec3 from;
    double since = 0, stuck = 0;
    bool told = false;
} check;

void lend_way(uint32_t from, uint32_t to);
void end_way();
bool set_join(Join &j, bool on, bool always = false);
bool to_own_track(Entity train, const Spot &spot);
bool is_hidden(Entity e);

namespace rail_signals {
std::vector<Car> first_cars();
}
// The vehicles close by, and the cars of every train the game has. The game's list of what is close by leaves out what is further
// away, and a siding in the yard can be.
// Every vehicle around a place. The game's records only name cars that have a neighbour, and its list of vehicles near the player is
// short, so a locomotive by itself is found this way. VISE's tick looks, see look_for_vehicles().
struct PlaceLook {
    enum State { nothing, wanted, done } state = nothing;
    Vec3 at;
    float reach = 60;
    std::vector<Entity> found;
    std::mutex lock;
    void ask(Vec3 where, float how_far) {
        std::lock_guard<std::mutex> hold(lock);
        at = where, reach = how_far, state = wanted, found.clear();
    }
    bool open() {
        std::lock_guard<std::mutex> hold(lock);
        return state == wanted;
    }
    // True once for each look.
    bool take(std::vector<Entity> &all) {
        std::lock_guard<std::mutex> hold(lock);
        return state == done && (state = nothing, all = found, true);
    }
};
PlaceLook spawn_look;  // for a locomotive that was just spawned
std::vector<Entity> vehicles_and_trains() {
    std::vector<Entity> all = vehicles_near();
    for (Car c : rail_signals::first_cars()) {
        alignas(16) uint64_t handle[2] = {};
        uint64_t nothing = 0;
        if (!game(handle_of, {c, reinterpret_cast<uint64_t>(handle), 2}, nothing))
            break;
        if (const Entity e{handle[0], handle[1]}; exists(e))
            for (Entity v : consist_of(e).cars)
                if (!among(all, v))
                    all.push_back(v);
    }
    return all;
}

// Only trains on the very track the new one gets matter; those on the tracks beside it do not.
// With `tight`, `train` is its exact length, and other cars may stand up to its ends.
std::string in_the_way(const Spot &spot, float train, bool tight = false) {
    const std::vector<Vec3> paths[2] = {look_ahead(spot, 90).path,
                                        look_ahead(closest(spot.at, {-spot.way.x, -spot.way.y, 0}), train + 90).path};
    for (Entity v : vehicles_and_trains()) {
        if (!is_train(v) || is_hidden(v))
            continue;
        const Vec3 at = coords(v);
        const bool moves = std::fabs(number(GET_ENTITY_SPEED, v)) > 1;
        for (int k = 0; k < 2; ++k) {
            float gone = 0;
            for (size_t i = 1; i < paths[k].size(); ++i) {
                const Vec3 a = paths[k][i - 1], d = paths[k][i] - a;
                const float len = std::max(flat(d), .01f), t = std::clamp(dot(at - a, d) / len / len, 0.f, 1.f);
                const Vec3 on{a.x + d.x * t, a.y + d.y * t, a.z + d.z * t};
                const float along = gone + len * t;
                gone += len;
                if (flat(at - on) > 2.5f || std::fabs(at.z - on.z) > 5 || (!moves && along > (tight ? k ? train + 4 : 14 : k ? train + 15 : 30)))
                    continue;
                logf("spawn: a train car %.0f m %s on the same track, %s", double(along), k ? "behind" : "ahead", moves ? "moving" : "standing");
                return moves ? "a train is moving on this track close by. Let it pass first"
                             : "a train stands where yours would be. Use another place on the track";
            }
        }
    }
    return {};
}

Vec3 spawn_way() {
    const Vec3 look = facing(player);
    return other_way ? Vec3{-look.x, -look.y, 0} : look;
}
// What the freight job asks for. The script here makes it, so that nothing else changes the track meanwhile.
struct Order {
    uint32_t kind;
    Vec3 at, way;
    std::vector<Entity> cars;  // what was made, from the locomotive on
    bool good = false;         // it stands as asked
    float length = 0;          // from its first car to its rear end, if cars may stand right behind it
};
Order *order = nullptr;  // waiting to be made
// Takes cars away with everyone in them, never with the player in them.
bool wipe(const std::vector<Entity> &cars) {
    const Entity in = entity(GET_VEHICLE_PED_IS_USING, {player.a, player.b, 0});
    if (in && among(cars, in))
        return false;
    for (int round = 0; round < 3 && std::any_of(cars.begin(), cars.end(), exists); ++round) {
        for (size_t i = cars.size(); i--;) {
            const Entity c = cars[i];
            if (!exists(c))
                continue;
            Cells out;
            const int seats = call(GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS, {c.a, c.b}, out) ? std::clamp(int32_t(out[0]), 0, 64) : 0;
            for (int seat = -1; seat < seats; ++seat)
                if (const Entity ped = entity(GET_PED_IN_VEHICLE_SEAT, {c.a, c.b, uint32_t(seat)}); ped && !(ped == player) && exists(ped)) {
                    alignas(16) uint64_t reference[2] = {ped.a, ped.b};
                    call(DELETE_PED, {reinterpret_cast<uint64_t>(reference)});
                }
            alignas(16) uint64_t reference[2] = {c.a, c.b};
            call(DELETE_VEHICLE, {reinterpret_cast<uint64_t>(reference)});
        }
        for (int i = 0; i < 10 && std::any_of(cars.begin(), cars.end(), exists); ++i)
            pause(100);
    }
    return std::none_of(cars.begin(), cars.end(), exists);
}
std::vector<Vec3> no_train_came;  // places where a job's train did not come: another one could end up inside it
void spawn(Order *job = nullptr) {
    if (!usable)
        return say(broken ? "spawning is off after that failed step. Restart the game to try again"
                          : "this is not game version 1.0.2.1, so spawning is off");
    if (kinds.empty())
        return say("the game's list of trains was not found. The log has more");
    size_t which = size_t(chosen);
    if (job)
        for (which = 0; which < kinds.size() && kinds[which].name != job->kind;)
            ++which;
    if (which >= kinds.size())
        return say("this game has no such train");
    const Kind &kind = kinds[which];
    const Vec3 here = job ? job->at : coords(player), look = job ? job->way : spawn_way();
    const Spot spot = closest(here, look);
    const bool own = is_own(spot.back) || is_own(spot.front);
    if (spot.aside > 60)
        return say("no track within 60 m. Look at the map and get closer to it");
    if (job && std::any_of(no_train_came.begin(), no_train_came.end(), [&](Vec3 p) { return length(p - spot.at) < 200; }))
        return say("no cars came here before, so none are asked for again until you restart the game");
    if (job && spot.aside > 3)
        return say("that track is not loaded, or own track is off");
    if (!job && spot.aside < 2.5f)
        return say("you are standing on the track. Step a few metres aside and press it again");
    if (own) {
        if (!can_move)
            return say("a train cannot be put on your own track in this version of the game");
        // The cars stand behind the lead. They need track under them, set for them where it passes a switch of ours.
        const float needs = job && job->length > 0 ? job->length + 1 : 21 * float(kind.cars.size()) + 5;
        const Ahead rest = look_ahead(closest(spot.at, {-spot.way.x, -spot.way.y, 0}), needs);
        if (rest.to_end >= 0) {
            logf("spawn: %.0f m of track behind, %zu cars need %.0f m", double(rest.to_end), kind.cars.size(), double(needs));
            return say("your track ends " + std::to_string(int(rest.to_end)) + " m behind this spot, and this train needs about " +
                       std::to_string(int(needs)) + " m. Move forward, turn the train around, or choose a shorter one", 12000);
        }
        for (const Ahead::Pass &p : rest.passes)
            if (Join &j = joins[size_t(p.join)]; p.from != j.keep) {
                if (!set_join(j, p.from == j.own))
                    return say("the switch behind this spot could not be set, so there is no place for the train");
                j.want = p.from == j.own, j.used = false;
            }
    }
    const bool tight = job && job->length > 0;
    if (const std::string why = in_the_way(spot, tight ? job->length : 21 * float(kind.cars.size()), tight); !why.empty())
        return say(why);
    say("loading " + kind.label + " ...", 4000);
    std::vector<uint64_t> models;
    for (uint64_t m : kind.cars)
        if (m && std::find(models.begin(), models.end(), m) == models.end())
            models.push_back(m);
    for (uint64_t m : models) {
        logf("spawn: asking for model %016llx ...", static_cast<unsigned long long>(m));
        call(REQUEST_MODEL, {m});
    }
    for (uint64_t m : models) {
        double left = 20;
        while (!ask(HAS_MODEL_LOADED, {m}) && left > 0) {
            pause(100);
            left -= .1;
        }
        if (left <= 0) {
            logf("spawn: model %016llx did not load", static_cast<unsigned long long>(m));
            return say("the train did not load. Try another kind of train");
        }
    }
    owner = find_owner();
    if (!owner.at)
        return say("none of the game's scripts can own a train right now. Try again in a moment");
    std::vector<Entity> before = vehicles_and_trains();
    // The list of vehicles near the player is short in a busy place, and a locomotive by itself is in no other one.
    const bool alone = kind.cars.size() == 1;
    if (alone) {
        std::vector<Entity> more;
        spawn_look.ask(spot.at, own ? 300 : 60);
        for (int i = 0; i < 20 && !spawn_look.take(more); ++i)
            pause(100);
        if (!ready)
            return;
        add_to(before, more);
    }
    static Request request;
    alignas(16) static uint64_t handle[4], callbacks[32];
    static int32_t status;
    request = {};
    request.kind = kind.name;
    request.x = spot.at.x, request.y = spot.at.y, request.z = spot.at.z;
    request.heading = std::atan2(-spot.way.x, spot.way.y);
    request.script = owner.at;
    memset(handle, 0, sizeof handle);
    memset(callbacks, 0, sizeof callbacks);
    status = 0;
    logf("spawn: kind %08x at %.2f %.2f %.2f, heading %.3f, between %08x and %08x. Asking the game ...", request.kind,
         double(request.x), double(request.y), double(request.z), double(request.heading), spot.back, spot.front);
    const uint64_t args[] = {reinterpret_cast<uint64_t>(handle), reinterpret_cast<uint64_t>(&request),
                             reinterpret_cast<uint64_t>(callbacks), reinterpret_cast<uint64_t>(&status)};
    uint64_t result = 0;
    uint32_t signal = 0;
    lend_way(spot.back, spot.front);
    struct Back {
        ~Back() { end_way(); }
    } back;  // however this ends
    const bool ok = pengvin::host->memory.call_win64(place(create_train), args, 4, &result, &signal);
    logf("spawn: came back %d, signal %u, status %d, handle %llx %llx", ok, signal, status,
         static_cast<unsigned long long>(handle[0]), static_cast<unsigned long long>(handle[1]));
    if (!ok || signal) {
        usable = false, broken = true;
        return say("that step failed inside the game. Please restart the game. OffTheRails.log says more", 15000);
    }
    if (status != 3)
        return say("the game said no to this train here (" + std::to_string(status) + "). Try another kind or place");
    for (int i = 0; i < (job ? 300 : 100); ++i) {  // a late one would block the siding for the next try
        pause(100);
        // Any of its cars will do: the last ones of a long train are too far away to be listed.
        Entity t;
        float least = 80;
        std::vector<Entity> there = vehicles_and_trains();
        if (std::vector<Entity> more; alone && i > 5) {
            if (spawn_look.take(more))
                add_to(there, more);
            if (i % 5 == 0 && !spawn_look.open())
                spawn_look.ask(spot.at, own ? 300 : 60);
        }
        for (Entity v : there)
            if (!among(before, v) && is_train(v))
                if (const float d = length(coords(v) - spot.at); d < least)
                    least = d, t = v;
        // For track of ours the game puts it on the closest track it knows itself, and that can be further away.
        Cells model;
        if (!t && own && i > 5)
            for (Entity v : there)
                if (!among(before, v) && is_train(v) && length(coords(v) - spot.at) < 600 && number(GET_ENTITY_SPEED, v) < 1 &&
                    call(GET_ENTITY_MODEL, {v.a, v.b}, model) && std::find(models.begin(), models.end(), model[0]) != models.end() && consist_of(v).cars.size() == kind.cars.size()) {
                    logf("spawn: it came %.0f m from its place", double(length(coords(v) - spot.at)));
                    t = v;
                    break;
                }
        if (!t)
            continue;
        for (int k = 0; k < 30 && consist_of(t).cars.size() < kind.cars.size(); ++k)
            pause(100);  // the game puts all of its cars there first
        if (!ready || !exists(t))
            return;
        t = lead_of(t);
        if (job) {  // stays where it is; the player's own train is another one
            call(SET_TRAIN_CRUISE_SPEED, {t.a, t.b, pengvin::cell(0.f)});
            call(SET_TRAIN_SPEED, {t.a, t.b, pengvin::cell(0.f)});
        } else {
            ours = t;
            tail = 15, nose_side = 0;
            behind = false;
            held = true;
            speed = target = 0;
            go_to(TRAINS, SPEED);
        }
        const Consist made = consist_of(t);
        if (job)
            job->cars = made.cars;
        add_to(spawned_cars, made.cars), add_to(used_cars, made.cars);
        call(SET_TRAIN_STOPS_FOR_STATIONS, {t.a, t.b, 0});
        const Vec3 at = coords(t);
        const bool on = ask(IS_ENTITY_ON_TRAIN_TRACK, {t.a, t.b});
        if (own) {
            pause(300);
            // The game lines up the car it is given and all that come after it, so that has to be the first.
            if (!ready || !to_own_track(t, spot))
                return say("the train is here, but it could not be put on your own track. OffTheRails.log says more", 12000);
            pause(200);
        }
        logf("spawn: its handle is %llx %llx", static_cast<unsigned long long>(t.a), static_cast<unsigned long long>(t.b));
        logf("spawn: found it after %.1f s at %.2f %.2f %.2f, heading %.3f, %s, cars from %s", (i + 1) / 10., double(at.x), double(at.y),
             double(at.z), double(number(GET_ENTITY_HEADING, t)), on ? "on a track" : "NOT on a track", made.own.empty() ? "what is close by" : "the game's records");
        pause(500);
        const Cars cars = cars_of(t);
        const bool driver = bool(entity(GET_PED_IN_VEHICLE_SEAT, {t.a, t.b, uint32_t(-1)}));
        logf("spawn: %d of %zu cars, %.0f to %.0f m from one to the next, driver %s", cars.count, kind.cars.size(),
             cars.count > 1 ? double(cars.least) : 0., double(cars.most), driver ? "yes" : "no");
        if (!job) {
            check = {};
            check.from = coords(t);
        }
        if (cars.count > 1 && (cars.least < 5 || cars.most > 40))
            return say("the train is here, but its cars are not lined up. Delete my train takes it away. OffTheRails.log says more", 12000);
        const Vec3 faces = facing(t);
        if (length(coords(t) - spot.at) > 8)
            return say("your train is here, but the game put it on another line. OffTheRails.log says more", 12000);
        if (dot(faces, spot.way) < 0)
            return say("your train is here, but the game turned it around. OffTheRails.log says more", 12000);
        if (job)
            job->good = made.cars.size() == kind.cars.size();
        return say("your train is here. Choose Speed in the menu and press right to make it go", 12000);
    }
    if (job)
        no_train_came.push_back(spot.at);
    for (Entity v : vehicles_and_trains())
        if (!among(before, v) && is_train(v))
            logf("spawn: a train that was not there before, with %zu cars, %.0f m from the place", consist_of(v).cars.size(), double(length(coords(v) - spot.at)));
    say(std::string("the game took the request, but no train came in ") + (job ? "30" : "10") + " seconds. The log has more", 10000);
}

// ---- throwing the switch ahead

struct {
    Way way;
    uint32_t junction = none, to = none;
    int thrown_back = 0;
} wish;

bool set_switch(const Way &w, uint32_t to) {
    const uint64_t args[] = {w.at, w.from, to, 0x14A8DB05};
    uint64_t result = 0;
    uint32_t signal = 0;
    const bool ok = pengvin::host->memory.call_win64(place(throw_switch), args, 4, &result, &signal);
    if (!ok || signal) {
        logf("switch: failed, signal %u", signal);
        usable = false, broken = true;
        return false;
    }
    return set_to(w) == to;
}
void throw_ahead(const Ahead &ahead) {
    if (!usable)
        return say(broken ? "switches are off after that failed step. Restart the game to try again"
                          : "this is not game version 1.0.2.1, so switches are off");
    if (ahead.junction == none && ahead.above)
        return say("the train is still on the switch, or right next to it. Move past it first");
    if (ahead.junction == none)
        return say(std::string("no switch ") + (behind ? "behind" : "ahead") + " within 1.5 km of loaded track. Left or right looks the other way");
    if (ahead.to_switch < 12)
        return say("too close to that switch. Move away from it a little first");
    if (is_held(ahead.junction))
        return say("a train of yours is on that switch, or right next to it. Move it away first");
    const std::string where = "the switch " + std::to_string(int(ahead.to_switch)) + " m " + (behind ? "behind" : "ahead") + " now goes ";
    if (ahead.join >= 0) {
        Join &j = joins[size_t(ahead.join)];
        logf("own track: switch %08x, %.0f m %s, wanted to %s", j.at, double(ahead.to_switch), behind ? "behind" : "ahead",
             j.want ? "the main line" : "our track");
        if (!set_join(j, !j.want))
            return say("the switch did not change. The log has more");
        j.want = !j.want, j.used = false;
        return say(where + (is_own(j.at) ? ahead.left ? "right" : "left" : j.want ? "to your own track" : "to the main line"));
    }
    logf("switch: %08x, %.0f m ahead, from %08x: %08x to %08x ...", ahead.junction, double(ahead.to_switch), ahead.way.from, ahead.now,
         ahead.other);
    const bool ok = set_switch(ahead.way, ahead.other);
    logf("switch: %s", ok ? "thrown" : "it did not change");
    if (!ok)
        return say("the switch did not change. The log has more");
    wish = {ahead.way, ahead.junction, ahead.other, 0};
    say(where + (ahead.left ? "right" : "left"));
}
// The game may set it again for a train of its own; ours keeps its way until it is past.
void keep_switch(const Ahead &ahead) {
    if (wish.junction == none)
        return;
    if (ahead.junction != wish.junction || ahead.way.at != wish.way.at) {
        logf("switch: %08x is behind us, or out of sight", wish.junction);
        wish = {};
        return;
    }
    if (ahead.to_switch < 12 || is_held(wish.junction) || set_to(wish.way) == wish.to)
        return;
    if (++wish.thrown_back <= 5)
        logf("switch: the game threw %08x back, throwing it again", wish.junction);
    if (wish.thrown_back > 200 || !set_switch(wish.way, wish.to)) {
        say("the game keeps changing that switch");
        wish = {};
    }
}

bool first_time(const std::string &what);
// Where two tracks only cross, a train goes straight on. The game may have it set to the other track for a train of its own.
void go_across(const Ahead &ahead) {
    for (const Ahead::Cross &c : ahead.to_cross) {
        if (c.in < 12 || c.in > 600 || is_held(c.at))
            continue;
        const Vec3 at = track[c.at].at;
        const auto near_it = [&](Entity t) { return is_train(t) && !is_hidden(t) && flat(coords(t) - at) < 40; };
        const std::vector<Entity> close = vehicles_near();
        if (std::any_of(close.begin(), close.end(), near_it))
            continue;
        const bool ok = set_switch(c.way, c.way.across);
        if (first_time("across " + std::to_string(c.at) + (ok ? "y" : "n")))
            logf("switch: %08x is only a crossing of two tracks, %.0f m ahead, %s", c.at, double(c.in), ok ? "set straight on" : "it did not change");
    }
}

// ---- track nodes of our own

struct {
    bool on = false;  // whether nodes are placed on the way, without a key
    int number = 0;
    std::string name;
    std::vector<Vec3> points;
} tape;
std::string node_line(Vec3 at) {
    const Spot near = closest(at, {0, 1, 0});
    char text[96];
    snprintf(text, sizeof text, "%.3f,%.3f,%.3f,%.2f\n", double(at.x), double(at.y), double(at.z), double(std::min(near.aside, 999.f)));
    return text;
}
bool place_node(Vec3 at, float apart) {
    if (!tape.points.empty() && length(at - tape.points.back()) < apart)
        return false;
    if (tape.points.empty()) {  // a file of its own for every line of nodes
        for (int i = 1; i < 1000; ++i) {
            tape.number = i;
            tape.name = "my-track-" + std::to_string(i) + ".csv";
            FILE *f = fopen(file(tape.name.c_str()).c_str(), "r");
            if (!f)
                break;
            fclose(f);
        }
        logf("nodes: a new line in %s", tape.name.c_str());
    }
    tape.points.push_back(at);
    append(tape.name.c_str(), node_line(at));
    return true;
}
void remove_node() {
    if (tape.points.empty())
        return say("there is no node to remove");
    tape.points.pop_back();
    if (tape.points.empty())  // the last one of the line
        remove(file(tape.name.c_str()).c_str());
    std::string all;
    for (Vec3 p : tape.points)
        all += node_line(p);
    if (all.empty())
        return;
    // Written next to it first, so the line is never lost halfway.
    const std::string whole = file(tape.name.c_str()), part = whole + ".new";
    if (FILE *f = fopen(part.c_str(), "w")) {
        const bool good = fwrite(all.data(), 1, all.size(), f) == all.size();
        if (fclose(f) == 0 && good)
            rename(part.c_str(), whole.c_str());
    }
}

// ---- our nodes as real track

int line_number = 0;  // the file of nodes that is chosen in the menu

uintptr_t region_slot(uint32_t index) { return peek<uintptr_t>(place(path_find)) + 0xC30 + index * 8; }
// Each link says how many trains' worth of track runs its way and the other way. On the main lines one of them is 0, and
// the game puts a new train only on a line that runs the way it is to face: on another line, or turned around. So the
// one piece of track under the new train runs both ways while the game puts it there.
struct Lent {
    uint32_t from = none, to = none;
} lent;
uintptr_t link_at(uint32_t from, uint32_t to) {
    if ((from & 0xFFFF) >= regions || is_own(from))
        return 0;
    const uintptr_t region = peek<uintptr_t>(region_slot(from & 0xFFFF));
    const uintptr_t points = region ? peek<uintptr_t>(region) : 0, links = region ? peek<uintptr_t>(region + 0x10) : 0;
    uint8_t point[0x34];
    if (!points || !links || (from >> 16) >= peek<uint16_t>(region + 8) || !peek(points + (from >> 16) * 0x34, point, sizeof point))
        return 0;
    uint32_t own;
    int16_t first;
    memcpy(&own, point + 0x14, 4);
    memcpy(&first, point + 0x26, 2);
    for (int i = 0; own == from && first >= 0 && i < point[0x2C]; ++i)
        if (peek<uint32_t>(links + (first + i) * 0x20 + 4) == to)
            return links + (first + i) * 0x20;
    return 0;
}
void lend_way(uint32_t from, uint32_t to) {
    const uintptr_t link = link_at(from, to);
    uint8_t lanes[2] = {0, 0};  // the other way, this way
    if (!link || !peek(link + 0x1A, lanes, 2))
        return;
    logf("spawn: this track has %d the way it is to face and %d the other way", lanes[1], lanes[0]);
    const uint8_t one = 1;
    if (!lanes[1] && poke(link + 0x1B, &one, 1))
        lent = {from, to};
}
void end_way() {
    if (lent.from == none)
        return;
    const uint8_t zero = 0;
    if (const uintptr_t link = link_at(lent.from, lent.to))
        poke(link + 0x1B, &zero, 1);
    lent = {};
}

std::vector<Vec3> read_nodes(int number) {
    std::vector<Vec3> points;
    if (FILE *f = fopen(file(("my-track-" + std::to_string(number) + ".csv").c_str()).c_str(), "r")) {
        char text[128];
        Vec3 p;
        while (fgets(text, sizeof text, f))
            if (sscanf(text, "%f,%f,%f", &p.x, &p.y, &p.z) == 3 && std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z))
                points.push_back(p);
        fclose(f);
    }
    return points;
}
// Track that another tool lays: its file begins with "# laid track", or with "# every node" when the nodes are a metre apart and are to
// stay where they are, dips and all.
std::string first_line(int number) {
    char text[32]{};
    if (FILE *f = fopen(file(("my-track-" + std::to_string(number) + ".csv").c_str()).c_str(), "r")) {
        if (!fgets(text, sizeof text, f))
            text[0] = 0;
        fclose(f);
    }
    text[strcspn(text, "\r\n")] = 0;
    return text;
}
bool every_node(int number) { return first_line(number) == "# every node"; }
bool is_laid(int number) { return every_node(number) || first_line(number) == "# laid track"; }
// The next file with enough nodes, up or down from here.
int other_line(int from, int by) {
    for (int i = from + by; i > 0 && i < 200; i += by)
        if (read_nodes(i).size() >= 4)
            return i;
    return from;
}

struct Raw {
    uint8_t point[0x34];
    uintptr_t links = 0;
};
// A plain point of the game's track, if it is loaded.
bool read_plain(uint32_t id, Raw &raw) {
    if ((id & 0xFFFF) >= regions)
        return false;
    const uintptr_t region = peek<uintptr_t>(region_slot(id & 0xFFFF));
    const uintptr_t points = region ? peek<uintptr_t>(region) : 0, links = region ? peek<uintptr_t>(region + 0x10) : 0;
    if (!points || !links || (id >> 16) >= peek<uint16_t>(region + 8) || !peek(points + (id >> 16) * 0x34, raw.point, 0x34))
        return false;
    uint32_t own;
    int16_t first;
    memcpy(&own, raw.point + 0x14, 4);
    memcpy(&first, raw.point + 0x26, 2);
    raw.links = links + int(first) * 0x20;
    return own == id && raw.point[0x2B] == 11 && raw.point[0x2C] == 2;
}

// How far the closest of the game's track, or of ours, is to the side, and how high it is there.
struct Beside {
    float aside = 1e9f, z = 0;
    uint32_t a = none, b = none;  // between which points
};
Beside beside(Vec3 at, bool own) {
    Beside best;
    for (const auto &[id, p] : track) {
        if (is_own(id) != own || std::fabs(p.at.x - at.x) > 60 || std::fabs(p.at.y - at.y) > 60 || std::fabs(p.at.z - at.z) > 8)
            continue;
        for (uint32_t to : p.next)
            if (const auto o = track.find(to); o != track.end() && is_own(to) == own) {
                const Vec3 d = o->second.at - p.at;
                const float t = std::clamp(dot(at - p.at, d) / std::max(dot(d, d), .01f), 0.f, 1.f);
                const float aside = flat(at - Vec3{p.at.x + d.x * t, p.at.y + d.y * t, 0});
                if (aside < best.aside)
                    best = {aside, p.at.z + d.z * t, id, to};
            }
    }
    return best;
}
// Whether two places are on one and the same track: it leads from one to the other without a way round.
bool same_track(const Beside &a, const Beside &b, float apart) {
    std::vector<std::pair<uint32_t, float>> from{{a.a, 0.f}, {a.b, 0.f}};
    for (size_t i = 0; i < from.size() && i < 400; ++i) {
        const auto [id, gone] = from[i];
        if (id == b.a || id == b.b)
            return true;
        const auto p = track.find(id);
        if (p == track.end())
            continue;
        for (uint32_t to : p->second.next)
            if (const auto o = track.find(to); o != track.end() && gone + flat(o->second.at - p->second.at) < apart * 1.5f &&
                                               std::none_of(from.begin(), from.end(), [&](const auto &f) { return f.first == to; }))
                from.emplace_back(to, gone + flat(o->second.at - p->second.at));
    }
    return false;
}
float turn(Vec3 a, Vec3 b) { return std::atan2(std::fabs(cross(a, b)), dot(a, b)); }

// Where a line of nodes leaves another track, the game's or ours: a plain point before its first node, with that track
// leading into it.
// Where several tracks run side by side or cross, the nodes that follow on the other track show which one is meant: leads is
// the last of those, or nothing.
template <class Skip> Join find_join(Vec3 first, Vec3 second, const Skip &skip, float most = .3f, const Vec3 *leads = nullptr) {
    Join best, led;
    float least = 1e9f, least_led = 1e9f;
    const auto goes_there = [&](uint32_t at, uint32_t keep) {  // from the first node over that point and on along the track
        Vec3 a = first;
        float gone = 0;
        uint32_t back = none;
        for (int i = 0; i < 12 && gone < 45; ++i) {
            const auto q = track.find(at);
            if (q == track.end())
                return false;
            const Vec3 d = q->second.at - a;
            const float t = std::clamp(dot(*leads - a, d) / std::max(dot(d, d), .01f), 0.f, 1.f);
            if (flat(*leads - Vec3{a.x + d.x * t, a.y + d.y * t, 0}) < 1.2f)
                return true;
            gone += flat(d), a = q->second.at;
            uint32_t on = keep;
            if (back != none) {
                if (q->second.next.size() != 2 || junctions.count(at))
                    return false;
                on = q->second.next[0] == back ? q->second.next[1] : q->second.next[0];
            }
            back = at, at = on;
        }
        return false;
    };
    for (const auto &[id, p] : track) {
        const Vec3 d = first - p.at;
        if (skip(id) || junctions.count(id) || std::any_of(joins.begin(), joins.end(), [&](const Join &j) { return j.at == id; }) ||
            p.next.size() != 2 || flat(d) < 6 || flat(d) > 45 || std::fabs(d.z) > 3)
            continue;
        for (int k = 0; k < 2; ++k) {
            const auto from = track.find(p.next[size_t(k)]);
            if (from == track.end() || !track.count(p.next[size_t(1 - k)]))
                continue;
            // The bend at the point itself, and the one at the first node.
            const float bend = std::max(turn(p.at - from->second.at, d), turn(d, second - first));
            const float cost = bend * 100 + flat(d);
            if (bend < most && cost < least) {
                least = cost;
                best = {};
                best.at = id, best.keep = p.next[size_t(k)], best.main = p.next[size_t(1 - k)];
            }
            if (leads && bend < .5f && cost < least_led && goes_there(id, p.next[size_t(k)])) {
                least_led = cost;
                led = {};
                led.at = id, led.keep = p.next[size_t(k)], led.main = p.next[size_t(1 - k)];
            }
        }
    }
    if (led.at != none && led.at != best.at && !goes_there(best.at, best.keep)) {
        logf("own track: the nodes go on along the track of %08x, not that of %08x", led.at, best.at);
        return led;
    }
    return best;
}

// Puts a new train on our track. The game places a train on the track it finds in the square of the map around it, and our
// region is not one of those squares. So for the time of this one call it stands in for the square the train is in.
bool to_own_track(Entity train, const Spot &spot) {
    alignas(16) uint64_t handle[2] = {train.a, train.b};
    alignas(16) float at[4] = {spot.at.x, spot.at.y, spot.at.z, 0}, way[4] = {spot.way.x, spot.way.y, spot.way.z, 0};
    const float len = std::max(length(spot.way), .01f);
    for (int i = 0; i < 3; ++i)
        way[i] /= len;
    uint64_t vehicle = 0, rails = 0, none_ = 0;
    if (!game(vehicle_of, {reinterpret_cast<uint64_t>(handle)}, vehicle) || !vehicle || !game(rails_of, {vehicle}, rails) || !rails) {
        logf("own track: vehicle %llx, rails %llx", static_cast<unsigned long long>(vehicle), static_cast<unsigned long long>(rails));
        return false;
    }
    const int column = int(at[0] / 512 + 30), line = int(at[1] / 512 + 40);
    if (column < 0 || column > 59 || line < 1 || line > 79)
        return false;
    const OwnLine *const ours_ = own_line(is_own(spot.back) ? spot.back : spot.front);
    if (!ours_)
        return false;
    const uintptr_t slot = region_slot(uint32_t(line * 60 + column)), head = reinterpret_cast<uintptr_t>(ours_->head);
    uintptr_t theirs = 0;
    if (!peek(slot, &theirs, sizeof theirs) || !ours_->there)
        return false;
    logf("own track: moving the train from between %08x and %08x to %.2f %.2f %.2f ...", peek<uint32_t>(rails + 0x10),
         peek<uint32_t>(rails + 0x14), double(at[0]), double(at[1]), double(at[2]));
    if (!poke(slot, &head, sizeof head))
        return false;
    const bool ok = game(line_up, {vehicle, reinterpret_cast<uint64_t>(at), reinterpret_cast<uint64_t>(way), 1}, none_);
    if (peek<uintptr_t>(slot) == head)
        poke(slot, &theirs, sizeof theirs);
    const uint32_t back = peek<uint32_t>(rails + 0x10), front = peek<uint32_t>(rails + 0x14);
    logf("own track: the train is between %08x and %08x now", back, front);
    return ok && (is_own(back) || is_own(front));
}

// A line is made from what is known of the game's track, wherever the player is. The links of the point it joins are read
// once the game has that part of the map loaded.
bool ready_join(Join &j) {
    if (j.ready || j.odd)
        return j.ready;
    Raw raw;
    uint8_t now[0x40];
    if (!read_plain(j.at, raw) || !peek(raw.links, now, sizeof now))
        return false;
    uint32_t to[2];
    memcpy(&to[0], now + 4, 4), memcpy(&to[1], now + 0x24, 4);
    const int keep = to[0] == j.keep ? 0 : 1;
    if (to[keep] != j.keep || to[1 - keep] != j.main) {
        logf("own track: %08x links to %08x and %08x, not to %08x and %08x, so this switch stays as it is", j.at, to[0], to[1], j.keep, j.main);
        j.odd = true;
        return false;
    }
    // First where both ways meet: a train that comes from the other way still goes on along the main line.
    memcpy(j.links[0], now, 0x40);
    memcpy(j.links[1], now + keep * 0x20, 0x20);
    memcpy(j.links[1] + 0x20, now + (1 - keep) * 0x20, 0x20);
    memcpy(j.links[1] + 0x24, &j.own, 4);
    j.links[1][0x3C] = uint8_t(std::clamp(int(std::lround(length(track[j.own].at - track[j.at].at))), 1, 255));
    return j.ready = true;
}
bool set_join(Join &j, bool on, bool always) {
    if (on != j.on && !always && is_held(j.at))
        return false;  // never under a car
    Raw raw;
    uint8_t now[0x40];
    if (!ready_join(j) || !read_plain(j.at, raw) || !peek(raw.links, now, sizeof now))
        return false;  // not loaded: nothing to do
    if (memcmp(now, j.links[on], sizeof now)) {
        if (memcmp(now, j.links[!on], sizeof now)) {
            logf("own track: the links of %08x are not as we know them, leaving them alone", j.at);
            return false;
        }
        if (!poke(raw.links, j.links[on], sizeof now))
            return false;
        logf("own track: switch %08x set to %s", j.at, on ? "our track" : "the main line");
    }
    j.on = on;
    track[j.at].next = {j.keep, on ? j.own : j.main};
    return true;
}

// Where a track ends and ours starts there is a point that parts, but nothing to choose: the other way is only the last few
// metres of that track. It is no switch then, and it stays set to where the track goes on.
void find_through() {
    for (Join &j : joins) {
        const auto at = track.find(j.at), own = track.find(j.own);
        if (at == track.end() || own == track.end())
            continue;
        const float most = flat(own->second.at - at->second.at) + 3;
        float gone = 0;
        uint32_t back = j.at, here = j.main;
        bool ends = false;
        for (int i = 0; i < 10 && !ends; ++i) {
            const auto p = track.find(here);
            if (p == track.end() || junctions.count(here) || std::any_of(joins.begin(), joins.end(), [&](const Join &o) { return o.at == here || o.own == here; }))
                break;
            gone += flat(p->second.at - track[back].at);
            if (gone > most)
                break;
            const std::vector<uint32_t> &next = p->second.next;
            ends = next.size() == 1 && next[0] == back;
            if (next.size() != 2 || (next[0] != back && next[1] != back))
                break;
            const uint32_t on = next[0] == back ? next[1] : next[0];
            back = here, here = on;
        }
        // Or it leads onto a track that it only crosses: a train cannot turn off there, so ours is where the rails go.
        const bool crosses = std::any_of(std::begin(crossings), std::end(crossings), [&](const auto &c) {
            const auto p = track.find(c.at);
            return c.at == j.main && c.from != j.at && c.on != j.at && p != track.end() && length(p->second.at - c.place) < 1;
        });
        if (crosses && !j.through)
            logf("own track: after %08x the rails only cross another track, so ours goes on from there without a switch", j.at);
        else if (ends && !j.through)
            logf("own track: the track ends %.0f m after %08x, so ours goes on from there without a switch", double(gone), j.at);
        ends |= crosses;
        if (ends != j.through)
            j.through = j.want = ends;
    }
}

// Points the end of a line of ours at another point, in what the game reads as well.
void lead_end(uint32_t end, uint32_t from, uint32_t to, Vec3 where) {
    OwnLine *const l = own_line(end);
    Point &p = track[end];
    p.at = where;
    memcpy(&l->points[(end >> 16) * size_t(0x34)], &where, 12);
    uint8_t *const link = &l->links[(end >> 16) * size_t(0x40)];
    for (int i = 0; i < 2; ++i)
        if (uint32_t now; size_t(i) < p.next.size()) {
            memcpy(&now, link + i * 0x20 + 4, 4);
            const uint32_t next = now == from ? to : now;
            const uint8_t far = uint8_t(std::clamp(int(std::lround(length(track[next].at - where))), 1, 255));
            memcpy(link + i * 0x20 + 4, &next, 4), link[i * 0x20 + 0x1C] = far;
            if (now != from && own_line(now) == l)  // and back from there
                for (int k = 0; k < 2; ++k)
                    if (uint8_t *const o = &l->links[(now >> 16) * size_t(0x40) + size_t(k) * 0x20]; !memcmp(o + 4, &end, 4))
                        o[0x1C] = far;
        }
    std::replace(p.next.begin(), p.next.end(), from, to);
}
// Where the end of a line has to be to join a track at a point: where it is, or, if that is right at the point or past it, half
// way to the next point of its line. The points of a line are in the order of y for the game, and have to stay so.
bool end_for(uint32_t end, uint32_t old, Vec3 at, Vec3 keep, Vec3 &where) {
    const Point &e = track[end];
    uint32_t inner = none;
    for (uint32_t to : e.next)
        if (to != old)
            inner = to;
    if (inner == none || !track.count(inner))
        return false;
    const Vec3 in = track[inner].at, way = in - at;
    const auto good = [&](Vec3 p) {
        return flat(p - at) >= 2.5f && flat(p - at) <= 45 && flat(in - p) >= 2.5f && turn(at - keep, p - at) < .3f && turn(p - at, in - p) < .3f;
    };
    where = e.at;
    if (good(where))
        return true;
    const auto y_of = [&](int step) {
        const auto o = track.find(uint32_t(int(end >> 16) + step) << 16 | (end & 0xFFFF));
        return o == track.end() ? 1e9f * float(step) : o->second.at.y;
    };
    for (float t : {.5f, .45f, .55f, .4f, .6f, .35f, .65f}) {
        where = {at.x + way.x * t, at.y + way.y * t, at.z + way.z * t};
        if (good(where) && where.y >= y_of(-1) && where.y <= y_of(1))
            return true;
    }
    return false;
}
// A track of ours can come in on another track right before the next one leaves it. Each join takes the point that suits it
// best, and with few points around the two can end up the wrong way round. A train that comes in there would then be past the
// other switch already, and could never take it. The ends of the two show which is first, so the two points are exchanged.
void put_in_order() {
    const auto busy = [](const Join &j) { return j.through || j.on || j.want || is_held(j.at) || is_held(j.own); };
    for (Join &out : joins) {
        uint32_t back = out.at, here = out.main;  // on from the switch, to where the other one comes in
        float gone = 0;
        for (int i = 0; i < 6; ++i) {
            const auto p = track.find(here);
            if (p == track.end() || junctions.count(here) || (gone += flat(p->second.at - track[back].at)) > 45)
                break;
            const auto in = std::find_if(joins.begin(), joins.end(), [&](const Join &j) { return j.at == here; });
            if (in != joins.end()) {
                if (in->main != back || in->own == out.own || busy(out) || busy(*in))
                    break;
                const Vec3 a = track[out.at].at, b = p->second.at, d = b - a, leaves = track[out.own].at, comes = track[in->own].at;
                if (dot(leaves - comes, d) <= 0)
                    break;
                const uint32_t first = out.at, last = in->at, before = out.keep, after = in->keep, next = out.main;
                Vec3 out_end, in_end;  // both have to fit there: not too close, and without a sharp bend
                if (!end_for(out.own, first, b, track[back].at, out_end) || !end_for(in->own, last, a, track[next].at, in_end)) {
                    logf("own track: switches %08x and %08x are the wrong way round, and do not fit the other way", first, last);
                    break;
                }
                lead_end(out.own, first, last, out_end), lead_end(in->own, last, first, in_end);
                out.at = last, out.keep = back, out.main = after;
                in->at = first, in->keep = next, in->main = before;
                out.ready = out.odd = in->ready = in->odd = false;
                logf("own track: the track at %08x comes in before the one at %08x leaves, so their switches change places", first, last);
                break;
            }
            const std::vector<uint32_t> &on = p->second.next;
            if (on.size() != 2 || (on[0] != back && on[1] != back))
                break;
            const uint32_t to = on[0] == back ? on[1] : on[0];
            back = here, here = to;
        }
    }
}

// ---- parked cars on our track: scenery, and the game's own rail cars that stand still

// What stands on our track is found by looking straight down onto the rails. Scenery the size of a rail car is hidden
// while the line is track, and put back when it is not. Vehicles, so every real train too, are never touched.
// Lines of nodes have their number, sections of track that were marked have theirs below zero.
std::string line_name(int line_) { return (line_ < 0 ? "section-" : "my-track-") + std::to_string(std::abs(line_)); }
struct Parked {
    int line = 0;
    uint64_t model = 0;
    Vec3 at;  // where it was hit from above
    Entity object;
    bool by_model = false;  // hidden by its place and model: for what is part of the map
    int tries = 0;
    bool vehicle = false;  // one of the game's real rail cars
    bool by_hand = false;  // removed with the button, so it does not depend on a line
    int group = 0;         // a car, and what stands on it or in it
    bool car = false;      // the car itself
    bool by_far = false;   // left to the hiding from far away, which takes no other car with it
    double since = 0;
};
std::vector<Parked> parked;
bool is_hidden(Entity e) {
    return std::any_of(parked.begin(), parked.end(), [&](const Parked &p) { return p.vehicle && p.object == e; });
}
std::vector<std::string> noted_cars;  // lines of the log and of hidden-cars.csv, once each
constexpr float hide_reach = .5f;
struct Hit {
    bool hit = false;
    Vec3 at;
    Entity what;
};
Hit look_down(Vec3 rail, float from, float to) {
    const auto xy = [&] { return uint64_t(pengvin::cell(rail.x)) | uint64_t(pengvin::cell(rail.y)) << 32; };
    Cells out;
    // 1: the map, 2: vehicles, 16: objects
    if (!call(START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE,
              {xy(), pengvin::cell(rail.z + from), xy(), pengvin::cell(rail.z + to), 1 | 2 | 16, 0, 0, 4}, out) || !uint32_t(out[0]))
        return {};
    const uint64_t probe = uint32_t(out[0]);
    alignas(16) float at[4] = {}, normal[4] = {};
    alignas(16) uint64_t what[2] = {};
    alignas(16) int32_t hit[4] = {};
    if (!call(GET_SHAPE_TEST_RESULT, {probe, reinterpret_cast<uint64_t>(hit), reinterpret_cast<uint64_t>(at),
                                      reinterpret_cast<uint64_t>(normal), reinterpret_cast<uint64_t>(what), 0}, out) ||
        uint32_t(out[0]) != 2 || !hit[0])
        return {};
    return {true, {at[0], at[1], at[2]}, {what[0], what[1]}};
}
bool first_time(const std::string &what) {
    if (std::find(noted_cars.begin(), noted_cars.end(), what) != noted_cars.end())
        return false;
    noted_cars.push_back(what);
    return true;
}
// The game's passenger trains carry their walls, seats and luggage as objects. Those are no parked cars: hiding them takes a
// running train apart, and by its place it would do so with every train that passes there. The first six are from the logs of
// 0.5.29, the others are added as they are seen on a train.
std::vector<uint64_t> train_parts{0xfacfe31dc4741e4a, 0x02899a2c65f7a069, 0x5af5c3cdc6ab152d, 0x87b85ba00cf6bc27, 0x114059e6eb99674f, 0xbf0b2e30dd2f6181};
bool is_part(uint64_t model) { return std::find(train_parts.begin(), train_parts.end(), model) != train_parts.end(); }
bool on_vehicle(Entity e, uint64_t model) {
    if (!ask(IS_ENTITY_ATTACHED_TO_ANY_VEHICLE, {e.a, e.b}))
        return false;
    if (!is_part(model) && train_parts.size() < 500) {
        train_parts.push_back(model);
        logf("parked: %016llx is part of a vehicle, so it is left alone", static_cast<unsigned long long>(model));
    }
    return true;
}
bool like_a_rail_car(uint64_t model, Vec3 at) {
    alignas(16) float low[4] = {}, high[4] = {};
    if (!call(GET_MODEL_DIMENSIONS, {model, reinterpret_cast<uint64_t>(low), reinterpret_cast<uint64_t>(high)}))
        return false;
    const float x = high[0] - low[0], y = high[1] - low[1], z = high[2] - low[2];
    const bool fits = std::max(x, y) > 6 && std::max(x, y) < 32 && std::min(x, y) > 2 && std::min(x, y) < 4.6f && z > .8f && z < 7;
    char text[160];
    snprintf(text, sizeof text, "%016llx, %.1f by %.1f by %.1f m", static_cast<unsigned long long>(model), double(x), double(y), double(z));
    if (first_time(text))
        logf("parked: model %s, at %.1f %.1f %.1f: %s", text, double(at.x), double(at.y), double(at.z),
             fits ? "the size of a rail car" : "not a rail car, leaving it");
    return fits;
}
bool left_to_far(const Parked &p);
void hide_car(Parked &p) {
    if (!p.tries && p.by_model && left_to_far(p))
        p.by_far = true, p.since = seconds;
    if (p.by_far && seconds < p.since + 3)
        return;
    p.by_far = false;
    ++p.tries;
    if (!p.by_model && p.tries > 2) {  // the first way did not clear it
        logf("parked: %016llx at %.1f %.1f is still there, hiding it by its place", static_cast<unsigned long long>(p.model), double(p.at.x), double(p.at.y));
        p.by_model = true;
    }
    if (p.by_model) {
        call(CREATE_MODEL_HIDE, {uint64_t(pengvin::cell(p.at.x)) | uint64_t(pengvin::cell(p.at.y)) << 32, pengvin::cell(p.at.z),
                                 pengvin::cell(hide_reach), p.model, 0, 0});
    } else {
        call(SET_ENTITY_VISIBLE, {p.object.a, p.object.b, 0});
        call(SET_ENTITY_COLLISION, {p.object.a, p.object.b, 0, 0, 0});
    }
}
// Puts back what was hidden for this line, or for all of them.
// ---- what stands on a car or in it: containers, and all kinds of props. It goes and comes back with the car

struct Box {  // of a model, as it stands in the world
    Vec3 at, x, y;
    float low[3]{}, high[3]{};
    float size(int k) const { return high[k] - low[k]; }
    float longest() const { return std::max(size(0), size(1)); }
    Vec3 place(float a, float b, float c) const { return {at.x + x.x * a + y.x * b, at.y + x.y * a + y.y * b, at.z + c}; }
    Vec3 middle() const { return place((low[0] + high[0]) / 2, (low[1] + high[1]) / 2, (low[2] + high[2]) / 2); }
    bool holds(Vec3 p, float more) const {
        const Vec3 d = p - at;
        const float a = dot(d, x), b = dot(d, y);
        return a > low[0] - more && a < high[0] + more && b > low[1] - more && b < high[1] + more;
    }
};
bool box_of(Entity e, uint64_t model, Vec3 hit, Box &b) {
    alignas(16) float low[4] = {}, high[4] = {};
    if (!e || !model || !call(GET_MODEL_DIMENSIONS, {model, reinterpret_cast<uint64_t>(low), reinterpret_cast<uint64_t>(high)}))
        return false;
    memcpy(b.low, low, 12), memcpy(b.high, high, 12);
    const float turned_ = number(GET_ENTITY_HEADING, e);
    b.at = coords(e), b.x = {std::cos(turned_), std::sin(turned_), 0}, b.y = {-b.x.y, b.x.x, 0};
    return b.holds(hit, .6f) && b.longest() > 0;  // else the game gave no proper place for it
}
// ---- hidden from far away. A car can only be found and hidden by looking down on it once the player is close. The game's
// own list of hidden models has no such limit: it goes over every part of the map as that is loaded. So the place of every
// car, and of what stood on it, is kept in a file, and from the next time on the game hides it before it can be seen.

struct Far {
    int line = 0;      // of this line of nodes, or 0: removed by hand, and then where that was
    Vec3 owner;
    bool bound = false;  // the owner is known
    bool car = false;
    uint64_t model = 0;
    Vec3 at, middle, half;       // half: of its box, as long as the game runs
    float turned = 0, ball = 0;  // the ball around its box, as the game takes it
    int group = 0;
    bool on = false, looked = false, checked = false;
    float reach = 0;  // more than 0: every one of the model this far around, wherever it stands
};
std::vector<Far> far_ones;
// Belongs to no line of its own: gone as long as any own track is on.
constexpr int with_any_track = 1 << 30;
bool far_changed = false, can_hide_again = false;
bool far_fresh = false;  // the parts of the map that are loaded have to be gone over
constexpr float far_reach = .5f;
// The game hides all of a model whose ball touches the one given. Cars on the next track are only some 4.5 m to the side, so
// the ball given is not in the middle of the car but right above it, where it just touches that car's ball and no other.
Vec3 above(const Far &f) { return f.reach > 0 ? f.middle : Vec3{f.middle.x, f.middle.y, f.middle.z + f.ball + far_reach - .4f}; }
// The fourth value says that the game is to note the parts of the map around it. Without it the game only goes over what is loaded
// at that moment, right at the ball, and never again: that is why 1.17 hid nothing from far away.
void far_call(uint64_t native, const Far &f, Vec3 p, bool keep = true) {
    const uint64_t xy = uint64_t(pengvin::cell(p.x)) | uint64_t(pengvin::cell(p.y)) << 32;
    const float reach = f.reach > 0 ? f.reach : far_reach;
    if (native == CREATE_MODEL_HIDE)
        call(native, {xy, pengvin::cell(p.z), pengvin::cell(reach), f.model, keep, 0});
    else
        call(native, {xy, pengvin::cell(p.z), pengvin::cell(reach), f.model, 0});
}
// From further away the game draws a simpler model in the place of a car, one it does not count as the same. Hiding only the car
// itself leaves that one standing until the player comes close, and then it is gone in front of them.
constexpr struct {
    uint64_t model, simple;
} far_models[] = {
#include "far_models.inc"
};
void far_simple(uint64_t native, const Far &f) {
    Far simple = f;
    Vec3 p = above(f);
    p.z -= .5f;  // it is not quite as large as the car
    for (const auto &m : far_models)
        if (m.model == f.model)
            simple.model = m.simple, far_call(native, simple, p);
}
void learn(Entity e, const Box &b, uint64_t model, bool car, int group, int line) {
    if (line && is_part(model))
        return;
    Far f;
    f.line = line, f.bound = line != 0, f.car = car, f.model = model, f.at = b.at, f.middle = b.middle(), f.group = group;
    f.turned = number(GET_ENTITY_HEADING, e);
    f.half = {b.size(0) / 2, b.size(1) / 2, b.size(2) / 2};
    const float c = std::fabs(std::cos(f.turned)), k = std::fabs(std::sin(f.turned));
    f.ball = length({(b.size(0) * c + b.size(1) * k) / 2, (b.size(0) * k + b.size(1) * c) / 2, b.size(2) / 2});
    if (far_ones.size() >= 8000 || f.ball > 40)
        return;
    for (Far &o : far_ones)
        if (o.model == model && o.line == line && length(o.middle - f.middle) < .3f && (o.bound || o.group == group)) {
            if (!line && o.group != group)
                continue;
            o.group = group, o.half = f.half;
            return;
        }
    far_ones.push_back(f);
    far_changed = true;
}

bool far_soon = false;  // something is to be hidden that way right now
// Whether a place on top of something that was found is on this piece.
bool is_of(const Far &f, uint64_t model, Vec3 hit) {
    const float c = std::cos(f.turned), k = std::sin(f.turned);
    const Vec3 d = hit - f.middle;
    return f.model == model && std::fabs(d.x * c + d.y * k) < f.half.x + .2f && std::fabs(d.y * c - d.x * k) < f.half.y + .2f && std::fabs(d.z) < f.half.z + .2f;
}
bool left_to_far(const Parked &p) {
    const bool so = can_hide_again && std::any_of(far_ones.begin(), far_ones.end(), [&](const Far &f) { return f.group == p.group && is_of(f, p.model, p.at); });
    far_soon |= so;
    return so;
}
// One that is about to be hidden is still there for a moment.
bool pending(const Parked &p, uint64_t model, Vec3 hit) {
    return p.by_far && p.model == model && std::any_of(far_ones.begin(), far_ones.end(), [&](const Far &f) { return f.group == p.group && is_of(f, model, hit) && is_of(f, model, p.at); });
}

struct Load {
    int group = 0, line = 0;
    bool by_hand = false;
    Box box;
    uint64_t model = 0;
    size_t next = 0;
    int pieces = 0;
};
std::vector<Load> loads;
int groups = 0;
void hide_car(Parked &p);
void look_inside(Load &l, int probes) {
    const auto step = [](float size) { return std::max(1, int(std::ceil(size / .7f))); };
    for (; probes > 0; --probes) {
        const int nx = step(l.box.size(0)), ny = step(l.box.size(1));
        // Not one after the other but spread over the car, so that something large is found soon.
        const size_t all = size_t(nx * ny + ((nx * ny) % 7 == 0)), round = l.next / all % 4, k = (l.next * 7) % all;
        ++l.next;
        const float more_x = round == 1 || round == 2 ? .5f : 0, more_y = round == 1 || round == 3 ? .5f : 0;  // in between, the next time
        const int kx = int(k) % nx, ky = std::min(int(k) / nx, ny - 1);
        const Vec3 p = l.box.place(l.box.low[0] + l.box.size(0) * (float(kx) + .25f + more_x) / float(nx), l.box.low[1] + l.box.size(1) * (float(ky) + .25f + more_y) / float(ny), 0);
        const float floor = l.box.at.z + l.box.low[2];
        float from = floor + 8;
        for (int i = 0; i < 6 && from > floor + .4f; ++i) {
            const Hit h = look_down({p.x, p.y, 0}, from, floor - 1.5f);
            if (!h.hit)
                break;
            from = h.at.z - .05f;
            Cells model;
            Box b;
            if (!h.what || ask(IS_ENTITY_A_VEHICLE, {h.what.a, h.what.b}) || !call(GET_ENTITY_MODEL, {h.what.a, h.what.b}, model) ||
                !box_of(h.what, model[0], h.at, b))
                continue;
            const bool object = ask(IS_ENTITY_AN_OBJECT, {h.what.a, h.what.b});
            // What is fixed to a rail car that is hidden itself goes with it, but not what is fixed to a train that runs.
            if (on_vehicle(h.what, model[0]) && std::none_of(parked.begin(), parked.end(), [&](const Parked &q) { return q.vehicle && q.group == l.group; }))
                continue;
            const auto known = std::find_if(parked.begin(), parked.end(), [&](const Parked &q) {
                return q.model == model[0] && (object && !q.by_model ? q.object == h.what : flat(q.at - b.at) < 1 || flat(q.at - h.at) < 1 || pending(q, model[0], h.at));
            });
            if (known != parked.end()) {
                if (known->tries < 6 && known->group == l.group)
                    hide_car(*known);
                continue;
            }
            // The car below, when a container was found first.
            const bool below = b.longest() > l.box.longest() + 1 && b.at.z + b.low[2] < floor && b.holds(l.box.middle(), .3f) && like_a_rail_car(model[0], h.at);
            const bool same = model[0] == l.model && flat(b.at - l.box.at) < 2 && std::fabs(b.at.z - l.box.at.z) < 1;  // the car, made anew
            const bool on_it = !same && l.box.holds(b.middle(), .1f) && b.longest() < l.box.longest() + .5f && std::min(b.size(0), b.size(1)) < 3.7f &&
                               b.at.z + b.high[2] > floor + .6f && h.at.z > floor + .5f;
            if ((!below && !on_it) || parked.size() >= 3000 || l.pieces >= 80)
                continue;
            Parked q;
            q.line = l.line, q.model = model[0], q.at = h.at, q.object = object ? h.what : Entity{}, q.by_model = !object;
            q.by_hand = l.by_hand, q.group = l.group, q.car = below;
            if (below)
                for (Parked &o : parked)
                    o.car = o.car && o.group != l.group;
            parked.push_back(q);
            learn(h.what, b, model[0], below, l.group, l.line);
            hide_car(parked.back());
            ++l.pieces;
            char text[200];
            snprintf(text, sizeof text, "parked: %s %016llx, %.1f by %.1f by %.1f m, at %.1f %.1f %.1f, %s, goes too", below ? "the car below," : "on or in that car,",
                     static_cast<unsigned long long>(model[0]), double(b.size(0)), double(b.size(1)), double(b.size(2)), double(h.at.x), double(h.at.y),
                     double(h.at.z), object ? "object" : "map");
            if (noted_cars.size() < 1500 && first_time(text))
                logf("%s", text);
            if (below) {
                l.box = b, l.model = model[0], l.next = 0;
                break;
            }
        }
    }
}
// After the car itself is hidden: what is on it follows.
int add_load(Entity car, uint64_t model, Vec3 hit, int line_, bool by_hand) {
    Load l;
    l.group = ++groups, l.line = line_, l.by_hand = by_hand, l.model = model;
    if (box_of(car, model, hit, l.box)) {
        loads.push_back(l);
        if (!ask(IS_ENTITY_A_VEHICLE, {car.a, car.b}))
            learn(car, l.box, model, true, l.group, line_);
    } else
        logf("parked: no place known for %016llx at %.1f %.1f, so what is on it stays", static_cast<unsigned long long>(model), double(hit.x), double(hit.y));
    return l.group;
}
void show_again(const Parked &p) {
    if (p.by_model && !p.by_far)
        call(REMOVE_MODEL_HIDE, {uint64_t(pengvin::cell(p.at.x)) | uint64_t(pengvin::cell(p.at.y)) << 32, pengvin::cell(p.at.z),
                                 pengvin::cell(hide_reach), p.model, 0});
    if (exists(p.object) && ask(p.vehicle ? IS_ENTITY_A_VEHICLE : IS_ENTITY_AN_OBJECT, {p.object.a, p.object.b})) {
        call(SET_ENTITY_VISIBLE, {p.object.a, p.object.b, 1});
        call(SET_ENTITY_COLLISION, {p.object.a, p.object.b, 1, 1, 0});
    }
}
void end_group(int group, bool show) {
    if (!group)
        return;
    for (size_t i = 0; i < parked.size();)
        if (parked[i].group == group) {
            if (show)
                show_again(parked[i]);
            parked.erase(parked.begin() + long(i));
        } else {
            ++i;
        }
    loads.erase(std::remove_if(loads.begin(), loads.end(), [&](const Load &l) { return l.group == group; }), loads.end());
}
void put_back(int number = 0) {
    int back = 0;
    for (size_t i = 0; i < parked.size();) {
        const Parked p = parked[i];
        if (p.by_hand || (number ? p.line != number : p.line < 0)) {
            ++i;
            continue;
        }
        show_again(p);
        parked.erase(parked.begin() + long(i));
        back += p.car;
    }
    loads.erase(std::remove_if(loads.begin(), loads.end(), [&](const Load &l) { return !l.by_hand && (number ? l.line == number : l.line >= 0); }), loads.end());
    if (back)
        logf("parked: %d cars put back", back);
}
// The game's own rail cars. One that stands still, with nobody on it, can be made to go: it stays where it is, but is not
// seen and nothing hits it. It comes back at once if it starts to move.
struct Still {
    Entity car;
    Vec3 at;
    double since;
};
std::vector<Still> still;
double now_ = 0;
bool stands_still(Entity car, double how_long) {
    const Vec3 at = coords(car);
    auto s = std::find_if(still.begin(), still.end(), [&](const Still &q) { return q.car == car; });
    if (s == still.end()) {
        if (still.size() > 500)
            still.clear();
        s = still.insert(still.end(), {car, at, now_});
    }
    if (length(at - s->at) > .05f || std::fabs(number(GET_ENTITY_SPEED, car)) > .1f)
        s->at = at, s->since = now_;
    return now_ - s->since >= how_long;
}
bool has_driver(Entity lead) { return exists(entity(GET_PED_IN_VEHICLE_SEAT, {lead.a, lead.b, uint32_t(-1)})); }
int hide_vehicle(Entity car, int line_, bool by_hand) {
    const Vec3 at = coords(car);
    Cells model;
    call(GET_ENTITY_MODEL, {car.a, car.b}, model);
    Parked p;
    p.line = line_, p.model = model[0], p.at = at, p.object = car, p.vehicle = true, p.by_hand = by_hand, p.car = true;
    p.group = add_load(car, model[0], at, line_, by_hand);
    parked.push_back(p);
    call(SET_ENTITY_VISIBLE, {car.a, car.b, 0});
    call(SET_ENTITY_COLLISION, {car.a, car.b, 0, 0, 0});
    char text[160];
    snprintf(text, sizeof text, "parked: hid rail car %016llx at %.1f %.1f %.1f, %s, seen %d, solid %d", static_cast<unsigned long long>(model[0]),
             double(at.x), double(at.y), double(at.z), by_hand ? "by hand" : line_name(line_).c_str(),
             int(ask(IS_ENTITY_VISIBLE, {car.a, car.b})), int(!ask(GET_ENTITY_COLLISION_DISABLED, {car.a, car.b})));
    if (first_time(text))
        logf("%s", text);
    return p.group;
}
bool hide_standing(Entity car, int line_) {
    if (is_hidden(car) || parked.size() >= 3000 || !stands_still(car, 3))
        return false;
    const Entity lead = lead_of(car);
    if (among(used_cars, car) || scheduled::is_ours(car))
        return false;
    if (has_driver(lead)) {
        const Vec3 at = coords(car);
        char text[100];
        snprintf(text, sizeof text, "parked: a train with a driver stands at %.0f %.0f, leaving it", double(at.x), double(at.y));
        if (first_time(text))
            logf("%s", text);
        return false;
    }
    hide_vehicle(car, line_, false);
    return true;
}
// Hidden ones that start to move come back, those that are gone are forgotten, and those the game shows again are hidden.
void watch_hidden() {
    for (size_t i = 0; i < parked.size();) {
        Parked &p = parked[i];
        if (!p.vehicle) {
            // The game drops objects far away and makes new ones later.
            if (!p.by_model && !(p.car && p.by_hand) && !exists(p.object))
                parked.erase(parked.begin() + long(i));
            else
                ++i;
            continue;
        }
        const bool there = exists(p.object);
        if (!there || std::fabs(number(GET_ENTITY_SPEED, p.object)) > .3f || length(coords(p.object) - p.at) > 1) {
            if (there)
                logf("parked: the rail car at %.1f %.1f moves, so it is back", double(p.at.x), double(p.at.y));
            end_group(p.group, true);
            i = 0;
            continue;
        }
        if (ask(IS_ENTITY_VISIBLE, {p.object.a, p.object.b}) || !ask(GET_ENTITY_COLLISION_DISABLED, {p.object.a, p.object.b})) {
            call(SET_ENTITY_VISIBLE, {p.object.a, p.object.b, 0});
            call(SET_ENTITY_COLLISION, {p.object.a, p.object.b, 0, 0, 0});
            if (++p.tries == 3)
                logf("parked: the game keeps showing the rail car at %.1f %.1f, or keeps it solid", double(p.at.x), double(p.at.y));
        }
        ++i;
    }
}

// What is on the hidden cars close by is looked for again and again: the game loads it when it likes.
size_t next_load = 0;
void look_inside_all(Vec3 here) {
    for (int k = 0, left = 2; k < int(loads.size()) && left; ++k) {
        Load &l = loads[next_load++ % loads.size()];
        if (length(l.box.at - here) < (l.line == with_any_track ? 120 : 350))  // what is on those is mostly known
            look_inside(l, 20), --left;
    }
}

// ---- sections of track that were marked: for a yard with cars on some tracks and room on others

enum Mode { EMPTY, KEEP, CARS, DEPOT, LOCOMOTIVES, MODES };
const char *const mode_word[] = {"clear", "keep", "cars", "depot", "locomotives"};
const char *const mode_name[] = {"no cars", "keep scenery cars", "cars to couple to", "depot track", "locomotive track"};
struct Section {
    int number = 0;
    Mode mode = EMPTY;
    std::vector<Vec3> points;  // at the height of the rails
    bool found = false;        // not marked by hand
};
std::vector<Section> sections;
int marked_changes = 0;  // by hand
float along_height(Vec3 p, const std::vector<Vec3> &l, float &z) {  // how far beside it, and how high it is there
    float least = 1e9f;
    for (size_t i = 1; i < l.size(); ++i) {
        const Vec3 a = l[i - 1], d = l[i] - a;
        if (std::fabs(p.x - a.x) > 40 || std::fabs(p.y - a.y) > 40)
            continue;
        const float t = std::clamp(((p.x - a.x) * d.x + (p.y - a.y) * d.y) / std::max(d.x * d.x + d.y * d.y, .01f), 0.f, 1.f);
        if (const float aside = flat(p - Vec3{a.x + d.x * t, a.y + d.y * t, 0}); aside < least)
            least = aside, z = a.z + d.z * t;
    }
    return least;
}
// The section a place is on. Tracks of a yard are 4 m apart and more.
Section *section_at(Vec3 p, float most = 1.9f) {
    Section *best = nullptr;
    for (Section &q : sections) {
        float z = 0;
        if (const float aside = along_height(p, q.points, z); aside < most && p.z - z > -2 && p.z - z < 7)
            most = aside, best = &q;
    }
    return best;
}
bool own_hides_at(Vec3 p) { return !section_at(p); }  // on a section, that decides
void save_sections() {
    ++marked_changes;
    std::string all;
    for (const Section &q : sections)
        for (Vec3 p : q.found ? std::vector<Vec3>{} : q.points) {
            char text[120];
            snprintf(text, sizeof text, "%d,%s,%.2f,%.2f,%.2f\n", q.number, mode_word[q.mode], double(p.x), double(p.y), double(p.z));
            all += text;
        }
    const std::string whole = file("marked-tracks.csv"), part = whole + ".new";
    if (FILE *f = fopen(part.c_str(), "w")) {
        const bool good = fwrite(all.data(), 1, all.size(), f) == all.size();
        if (fclose(f) == 0 && good && rename(part.c_str(), whole.c_str()) == 0)
            return;
    }
    logf("cannot write %s", whole.substr(whole.find_last_of('/') + 1).c_str());
}
void load_sections() {
    FILE *f = fopen(file("marked-tracks.csv").c_str(), "r");
    if (!f)
        return;
    char text[160], word[16];
    int number;
    Vec3 p;
    while (fgets(text, sizeof text, f)) {
        if (sscanf(text, "%d,%15[^,],%f,%f,%f", &number, word, &p.x, &p.y, &p.z) != 5 || number < 1 || !std::isfinite(p.x + p.y + p.z))
            continue;
        const auto mode = std::find_if(std::begin(mode_word), std::end(mode_word), [&](const char *w) { return !strcmp(w, word); });
        if (mode == std::end(mode_word))
            continue;
        if (sections.empty() || sections.back().number != number) {
            sections.emplace_back();
            sections.back().number = number, sections.back().mode = Mode(mode - std::begin(mode_word));
        }
        sections.back().points.push_back(p);
    }
    fclose(f);
    logf("sections: %zu are marked", sections.size());
}
// The way along the track from one place to another, the shortest, through switches however they are set. Only forward: a
// train cannot turn on the spot either.
std::vector<Vec3> way_between(const Spot &a, const Spot &b) {
    constexpr float most = 3000;
    const auto near = [&](Vec3 p) { return std::fabs(p.x - a.at.x) < most && std::fabs(p.y - a.at.y) < most; };
    std::unordered_map<uint32_t, std::vector<uint32_t>> next;
    for (const auto &[id, p] : track)
        if (near(p.at))
            for (uint32_t to : p.next)
                if (const auto o = track.find(to); o != track.end() && near(o->second.at))
                    next[id].push_back(to), next[to].push_back(id);
    for (const Join &j : joins)
        next[j.at].push_back(j.main), next[j.main].push_back(j.at);
    for (const auto &[id, j] : junctions)
        for (const Way &w : j.ways)
            for (uint32_t to : {w.from, w.to[0], w.to[1]})
                if (to != none && track.count(to) && track.count(id))
                    next[id].push_back(to), next[to].push_back(id);
    if ((a.back == b.back && a.front == b.front) || (a.back == b.front && a.front == b.back))
        return {a.at, b.at};
    struct At {
        float gone;
        uint32_t from, id;
        bool operator<(const At &o) const { return gone > o.gone; }
    };
    std::vector<At> open;
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> before;
    for (const auto &[from, id] : {std::pair{a.back, a.front}, std::pair{a.front, a.back}})
        if (track.count(from) && track.count(id))
            open.push_back({flat(track[id].at - a.at), from, id}), before[{from, id}] = none;
    std::make_heap(open.begin(), open.end());
    std::map<std::pair<uint32_t, uint32_t>, bool> done;
    while (!open.empty()) {
        std::pop_heap(open.begin(), open.end());
        const At now = open.back();
        open.pop_back();
        if (now.gone > most || done.size() > 60000)
            break;
        if (!done.emplace(std::pair{now.from, now.id}, true).second)
            continue;
        if ((now.from == b.back && now.id == b.front) || (now.from == b.front && now.id == b.back)) {
            std::vector<Vec3> way{b.at};
            for (uint32_t from = before[{now.from, now.id}], id = now.from; from != none;) {
                way.push_back(track[id].at);
                const uint32_t earlier = before[{from, id}];
                id = from, from = earlier;
            }
            way.push_back(a.at);
            std::reverse(way.begin(), way.end());
            return way;
        }
        const Vec3 in = track[now.id].at - track[now.from].at;
        for (uint32_t to : next[now.id]) {
            const auto o = track.find(to);
            if (to == now.from || o == track.end() || before.count({now.id, to}) || turn(in, o->second.at - track[now.id].at) > .6f)
                continue;
            before[{now.id, to}] = now.from;
            open.push_back({now.gone + flat(o->second.at - track[now.id].at), now.id, to});
            std::push_heap(open.begin(), open.end());
        }
    }
    return {};
}
// Points at most 7 m apart, which is close enough to find every car.
std::vector<Vec3> filled(const std::vector<Vec3> &way) {
    std::vector<Vec3> all;
    for (size_t i = 0; i < way.size(); ++i) {
        if (i) {
            const Vec3 a = way[i - 1], d = way[i] - a;
            const float len = length(d);
            if (len < .5f)
                continue;
            for (int k = 1, n = int(std::ceil(len / 7)); k < n; ++k)
                all.push_back({a.x + d.x * float(k) / float(n), a.y + d.y * float(k) / float(n), a.z + d.z * float(k) / float(n)});
        }
        all.push_back(way[i]);
    }
    return all;
}
float length_of(const std::vector<Vec3> &l) {
    float all = 0;
    for (size_t i = 1; i < l.size(); ++i)
        all += flat(l[i] - l[i - 1]);
    return all;
}
// Looks at one piece of our track. Returns whether a car was hidden there for the first time.
bool clear_track(int line_, Vec3 rail, bool real_ones = true) {
    float from = 5.5f;
    for (int i = 0; i < 3 && from > 1; ++i) {
        const Hit h = look_down(rail, from, .9f);
        if (!h.hit)
            return false;
        from = h.at.z - rail.z - .3f;  // a bridge or a roof may be above the car
        if (h.what && ask(IS_ENTITY_A_VEHICLE, {h.what.a, h.what.b})) {
            if (!real_ones)
                return false;
            return is_train(h.what) && hide_standing(h.what, line_);
        }
        Cells model;
        if (!h.what || !call(GET_ENTITY_MODEL, {h.what.a, h.what.b}, model) || !model[0]) {
            char text[80];
            snprintf(text, sizeof text, "%.0f %.0f %.0f", double(h.at.x), double(h.at.y), double(h.at.z));
            if (noted_cars.size() < 400 && first_time(text))
                logf("parked: something without a model of its own at %s, %.1f m above the track", text, double(h.at.z - rail.z));
            continue;
        }
        if (on_vehicle(h.what, model[0]) || !like_a_rail_car(model[0], h.at))
            continue;
        const bool object = ask(IS_ENTITY_AN_OBJECT, {h.what.a, h.what.b});
        const auto known = std::find_if(parked.begin(), parked.end(), [&](const Parked &p) {
            return p.model == model[0] && (object && !p.by_model ? p.object == h.what : flat(p.at - h.at) < 1 || pending(p, model[0], h.at));
        });
        if (known != parked.end()) {
            if (known->tries < 6) {
                hide_car(*known);
                if (known->tries == 6) {
                    logf("parked: %016llx at %.1f %.1f cannot be hidden", static_cast<unsigned long long>(model[0]), double(h.at.x), double(h.at.y));
                    say("a parked car on your track will not go away. OffTheRails.log says more");
                }
            }
            return false;
        }
        if (parked.size() >= 3000)
            return false;
        Parked p;
        p.line = line_, p.model = model[0], p.at = h.at, p.object = object ? h.what : Entity{}, p.by_model = !object, p.car = true;
        p.group = add_load(h.what, model[0], h.at, line_, false);
        parked.push_back(p);
        hide_car(parked.back());
        // The list for later, when cars are to be kept or coupled: line, model, place, heading, kind.
        Vec3 at = object ? coords(h.what) : h.at;
        if (flat(at - h.at) > 40)
            at = h.at;
        char text[160];
        snprintf(text, sizeof text, "%s,%016llx,%.1f,%.1f,%.1f,%.2f,%s\n", line_name(line_).c_str(), static_cast<unsigned long long>(model[0]), double(at.x),
                 double(at.y), double(at.z), double(number(GET_ENTITY_HEADING, h.what)), object ? "object" : "map");
        if (!first_time(text))
            return false;  // the game loaded it again
        append("hidden-cars.csv", text);
        logf("parked: hid %.*s", int(strlen(text)) - 1, text);
        return true;
    }
    return false;
}
size_t next_look = 0, next_far_look = 0;
float aside_of(Vec3 p, const std::vector<Vec3> &line);
// A few pieces at a time, round and round: the game loads what stands there as the player comes near, and again later.
int clear_parked(Vec3 here) {
    std::vector<std::pair<int, Vec3>> close, farther;
    const auto sort_in = [&](int number, Vec3 at) {
        if (const float d = length(at - here); d < 350 && (number < 0 || own_hides_at(at)))
            (d < 150 ? close : farther).emplace_back(number, at);
    };
    const auto real_ones = [](int number) {  // on a section for cars to couple to, those of the game stay
        return number >= 0 || std::none_of(sections.begin(), sections.end(), [&](const Section &q) { return q.number == -number && q.mode == CARS; });
    };
    for (const Section &q : sections)
        if (q.mode != KEEP)
            for (Vec3 at : q.points)
                sort_in(-q.number, at);
    for (Vec3 at : tape.points)  // those that are being placed; the track is a little lower
        sort_in(tape.number, {at.x, at.y, at.z - .7f});
    for (const auto &l : own_lines)
        if (l->there)
            for (size_t i = 0; i + 0x34 <= l->points.size(); i += 0x34) {
                Vec3 at;
                memcpy(&at, &l->points[i], sizeof at);
                sort_in(l->number, at);
            }
    int hidden = 0;
    for (size_t i = 0; i < std::min<size_t>(close.size(), 12); ++i) {
        const auto &[number, at] = close[next_look++ % close.size()];
        hidden += clear_track(number, at, real_ones(number));
    }
    for (size_t i = 0; i < std::min<size_t>(farther.size(), 12); ++i) {
        const auto &[number, at] = farther[next_far_look++ % farther.size()];
        hidden += clear_track(number, at, real_ones(number));
    }
    // Rail cars that stand right beside it are in the way too, unless they stand on a track of the game's.
    if (!close.empty())
        for (Entity v : vehicles_near()) {
            if (!is_train(v) || is_hidden(v))
                continue;
            const Vec3 at = coords(v);
            float least = 1e9f;
            int line_ = 0;
            for (const auto &[number, p] : close)
                if (const float d = flat(at - p); d < least && std::fabs(at.z - p.z) < 5)
                    least = d, line_ = number;
            if (least > 12)
                continue;
            float aside = beside(at, true).aside;
            for (size_t i = 1; i < tape.points.size(); ++i)
                if (flat(tape.points[i] - tape.points[i - 1]) < 100)
                    aside = std::min(aside, aside_of(at, {tape.points[i - 1], tape.points[i]}));
            if (line_ > 0 && aside < 2.6f && beside(at, false).aside > 1.2f && own_hides_at(at))
                hidden += hide_standing(v, line_);
        }
    return hidden;
}

// ---- cars removed with the button. They stay gone after a restart, until they are brought back

struct Removed {
    uint64_t model = 0;
    Vec3 at;
    char kind = 'v';  // v: a rail car of the game's, o: an object, m: part of the map
    int group = 0;  // when it is hidden now
};
std::vector<Removed> removed;
constexpr size_t most_removed = 1000;
void save_removed() {
    std::string all;
    for (const Removed &q : removed) {
        char text[120];
        snprintf(text, sizeof text, "%c,%016llx,%.2f,%.2f,%.2f\n", q.kind, static_cast<unsigned long long>(q.model), double(q.at.x), double(q.at.y), double(q.at.z));
        all += text;
    }
    const std::string whole = file("removed-cars.csv"), part = whole + ".new";
    if (FILE *f = fopen(part.c_str(), "w")) {
        const bool good = fwrite(all.data(), 1, all.size(), f) == all.size();
        if (fclose(f) == 0 && good && rename(part.c_str(), whole.c_str()) == 0)
            return;
    }
    logf("cannot write %s", whole.substr(whole.find_last_of('/') + 1).c_str());
}
void load_removed() {
    FILE *f = fopen(file("removed-cars.csv").c_str(), "r");
    if (!f)
        return;
    char text[160];
    while (fgets(text, sizeof text, f)) {
        Removed q;
        unsigned long long model;
        if (sscanf(text, "%c,%llx,%f,%f,%f", &q.kind, &model, &q.at.x, &q.at.y, &q.at.z) == 5)
            q.model = model, removed.push_back(q);
    }
    // 1.17 took a car anew each time the button was pressed before it was gone.
    for (size_t i = 0; i < removed.size();)
        if (removed[i].kind == 'm' && std::any_of(removed.begin() + long(i) + 1, removed.end(), [&](const Removed &o) {
                return o.kind == 'm' && o.model == removed[i].model && length(o.at - removed[i].at) < 1.5f;
            }))
            removed.erase(removed.begin() + long(i));
        else
            ++i;
    fclose(f);
    logf("parked: %zu cars were removed by hand earlier", removed.size());
}
int hide_scenery(uint64_t model, Vec3 at, Entity what, bool object) {
    Parked p;
    p.model = model, p.at = at, p.object = object ? what : Entity{}, p.by_model = !object, p.by_hand = true, p.car = true;
    p.group = add_load(what, model, at, 0, true);
    parked.push_back(p);
    hide_car(parked.back());
    return p.group;
}
const Parked *car_of(int group) {
    const auto p = std::find_if(parked.begin(), parked.end(), [&](const Parked &q) { return group && q.group == group && q.car; });
    return p == parked.end() ? nullptr : &*p;
}
bool same_place(Vec3 a, Vec3 b) { return length(a - b) < .05f; }
void load_far() {
    if (FILE *f = fopen(file("far-cars.csv").c_str(), "r")) {
        char text[240];
        while (fgets(text, sizeof text, f)) {
            Far o;
            unsigned long long model;
            int car;
            if (sscanf(text, "%d,%f,%f,%f,%d,%llx,%f,%f,%f,%f,%f,%f,%f,%f", &o.line, &o.owner.x, &o.owner.y, &o.owner.z, &car, &model, &o.at.x, &o.at.y,
                       &o.at.z, &o.turned, &o.middle.x, &o.middle.y, &o.middle.z, &o.ball) == 14 && model && o.ball > 0 && o.ball <= 40)
                o.model = model, o.car = car, o.bound = true, far_ones.push_back(o);
        }
        fclose(f);
    }
    // A car that was removed more than once, before 1.18: the last entry stays.
    size_t twice = 0;
    for (size_t i = 0; i < far_ones.size();) {
        const Far f = far_ones[i];
        const auto same = std::find_if(far_ones.begin() + long(i) + 1, far_ones.end(), [&](const Far &o) {
            return f.car && o.car && !f.line && !o.line && o.model == f.model && length(o.middle - f.middle) < .3f;
        });
        if (same == far_ones.end()) {
            ++i;
            continue;
        }
        if (!same_place(same->owner, f.owner))
            for (size_t k = 0; k < removed.size(); ++k)
                if (same_place(removed[k].at, f.owner)) {
                    removed.erase(removed.begin() + long(k)), ++twice;
                    break;
                }
        far_ones.erase(far_ones.begin() + long(i)), far_changed = true;
    }
    if (twice)
        logf("parked: %zu cars were on the list of removed cars more than once", twice);
    logf("parked: %zu cars and things on them are known from earlier, to be hidden from far away", far_ones.size());
}
void save_far() {
    std::string all;
    for (const Far &o : far_ones) {
        if (!o.bound || o.line == with_any_track)
            continue;
        char text[240];
        snprintf(text, sizeof text, "%d,%.2f,%.2f,%.2f,%d,%016llx,%.2f,%.2f,%.2f,%.4f,%.2f,%.2f,%.2f,%.2f\n", o.line, double(o.owner.x), double(o.owner.y),
                 double(o.owner.z), int(o.car), static_cast<unsigned long long>(o.model), double(o.at.x), double(o.at.y), double(o.at.z), double(o.turned),
                 double(o.middle.x), double(o.middle.y), double(o.middle.z), double(o.ball));
        all += text;
    }
    const std::string whole = file("far-cars.csv"), part = whole + ".new";
    if (FILE *f = fopen(part.c_str(), "w")) {
        const bool good = fwrite(all.data(), 1, all.size(), f) == all.size();
        if (fclose(f) == 0 && good && rename(part.c_str(), whole.c_str()) == 0)
            return;
    }
    logf("cannot write %s", whole.substr(whole.find_last_of('/') + 1).c_str());
}
// Cars that go all along the track, whether anybody saw them before or not. Only models that are nothing but a parked car:
// flat cars and open boxcars carry things that would be left in the air, so those still go one by one, with all that is on them.
constexpr uint64_t only_cars[] = {0x4fa1919857bd96b2, 0x9c8515c40ee5e499, 0x681ef628e9d9d2a7, 0xef5de892e2e83506, 0x9d811212bbd10df9,
                                  0xd86219b61c70e622, 0xd1db8ea665e1b8bd, 0xb9028beccb0173c3, 0xbb6020292192d681, 0xac60c7943d8922c6};
// Those of a car that goes all along the track are hidden there already.
bool has_simple(const Far &f) {
    return f.reach <= 0 && (f.line != with_any_track || std::find(std::begin(only_cars), std::end(only_cars), f.model) == std::end(only_cars));
}
void far_off(Far &f) {
    if (!f.on)
        return;
    f.on = f.looked = f.checked = false;
    // The same thing may be known for a line and by hand as well: the game's list has it once.
    for (Far &o : far_ones)
        if (o.on && o.model == f.model && same_place(above(o), above(f)))
            return;
    far_call(REMOVE_MODEL_HIDE, f, above(f));
    if (has_simple(f))
        far_simple(REMOVE_MODEL_HIDE, f);
    if (f.reach > 0) {  // those are inside of it already
        far_fresh = true;
        return;
    }
    // What is loaded now only comes back for a place that is inside of it. Others of the model that this brings back too are
    // hidden again right after, when the parts of the map are gone over.
    far_call(CREATE_MODEL_HIDE, f, f.middle, false), far_call(REMOVE_MODEL_HIDE, f, f.middle);
    far_fresh = true;
}
// What the game's list has of ours, and which parts of the map it goes over for them.
struct Listed {
    uint64_t model;
    Vec3 at;
};
bool read_list(std::vector<Listed> &listed, std::vector<uint32_t> &parts) {
    uintptr_t at = 0;
    uint16_t count = 0;
    if (!peek(place(hide_list), &at, sizeof at) || !peek(place(hide_list) + 8, &count, sizeof count))
        return false;
    std::vector<uint8_t> raw(size_t(count) * 0x80);
    if (count && !peek(at, raw.data(), raw.size()))
        return false;
    for (size_t i = 0; i < raw.size(); i += 0x80) {
        Listed l;
        uint32_t n;
        uintptr_t list;
        memcpy(&l.model, &raw[i + 8], 8), memcpy(&l.at, &raw[i + 0x20], 12), memcpy(&n, &raw[i + 0x3C], 4), memcpy(&list, &raw[i + 0x40], 8);
        listed.push_back(l);
        std::vector<uint32_t> its(std::min<uint32_t>(n, 8192));
        if (its.empty() || !peek(list, its.data(), its.size() * 4))
            its.clear();
        parts.push_back(uint32_t(its.size()));
        for (uint32_t p : its)
            parts.push_back(p);
    }
    return true;
}
// Cars that are known from the start, so nobody has to come close to them once.
struct Known {
    bool car;
    uint64_t model;
    Vec3 at;
    float turned;
    Vec3 middle;
    float ball;
};
const Known known_cars[] = {
#include "known_cars.inc"
};
void add_known() {
    for (const Known &k : known_cars) {
        Far f;
        f.line = with_any_track, f.bound = true, f.car = k.car, f.model = k.model, f.at = k.at, f.turned = k.turned, f.middle = k.middle, f.ball = k.ball;
        far_ones.push_back(f);
    }
}
constexpr float square = 400, square_reach = 300;  // the ball around a square holds all of it
constexpr float squares_from = 2000, squares_until = 2800;  // from the player: further than such a car can be seen
void tend_squares(Vec3 here) {
    if (!can_hide_again)
        return;
    struct Square {
        int x, y, points = 0;
        float z = 0;
        Vec3 middle() const { return {(float(x) + .5f) * square, (float(y) + .5f) * square, std::round(z / float(points))}; }
    };
    static std::string done;
    static std::vector<Square> squares;  // all along the track, the game's and our own
    static double next = 0;
    std::string now;
    for (const auto &l : own_lines)
        if (l->there)
            now += std::to_string(l->number) + ":" + std::to_string(l->points.size()) + " ";
    const bool any = !now.empty();
    now += "/" + std::to_string(marked_changes) + "/" + std::to_string(sections.size()) + "/" + std::to_string(track.size());
    if (now == done && seconds < next)
        return;
    next = seconds + 1;
    if (now != done) {
        done = now;
        std::map<std::pair<int, int>, Square> all;
        const auto add = [&](Vec3 p) {
            const int x = int(std::floor(p.x / square)), y = int(std::floor(p.y / square));
            Square &q = all.try_emplace({x, y}, Square{x, y}).first->second;
            q.z += p.z, ++q.points;
        };
        if (any)
            for (const auto &[id, p] : track)
                add(p.at);
        for (const auto &l : own_lines)
            if (l->there)
                for (size_t i = 0; i + 0x34 <= l->points.size(); i += 0x34) {
                    Vec3 p;
                    memcpy(&p, &l->points[i], sizeof p);
                    add(p);
                }
        squares.clear();
        // Where the player keeps scenery cars, only the cars on own track go.
        for (const auto &[at, q] : all)
            if (std::none_of(sections.begin(), sections.end(), [&, m = q.middle()](const Section &s) {
                    return s.mode == KEEP && std::any_of(s.points.begin(), s.points.end(), [&](Vec3 p) { return flat(p - m) < square_reach + 40; });
                }))
                squares.push_back(q);
    }
    // Only those around the player, so that the game's list stays short.
    size_t went = 0, came = 0;
    for (size_t i = 0; i < far_ones.size();) {
        const Far &f = far_ones[i];
        if (f.reach > 0 && (flat(f.middle - here) > squares_until ||
                            std::none_of(squares.begin(), squares.end(), [&](const Square &q) { return same_place(q.middle(), f.middle); }))) {
            far_off(far_ones[i]);
            far_ones.erase(far_ones.begin() + long(i)), ++went;
        } else {
            ++i;
        }
    }
    for (const Square &q : squares) {
        const Vec3 at = q.middle();
        if (flat(at - here) > squares_from ||
            std::any_of(far_ones.begin(), far_ones.end(), [&](const Far &f) { return f.reach > 0 && same_place(f.middle, at); }))
            continue;
        const auto add = [&](uint64_t model) {
            Far f;
            f.line = with_any_track, f.bound = true, f.model = model, f.at = f.middle = at, f.reach = square_reach;
            far_ones.push_back(f);
        };
        ++came;
        for (uint64_t model : only_cars) {
            add(model);
            for (const auto &m : far_models)
                if (m.model == model)
                    add(m.simple);
        }
    }
    static bool told = false;
    if (came && !told) {
        told = true;
        int known = 0, all = 0;
        for (uint64_t model : only_cars)
            for (const auto &m : far_models)
                if (alignas(16) float low[4] = {}, high[4] = {}; m.model == model)
                    ++all, known += call(GET_MODEL_DIMENSIONS, {m.simple, reinterpret_cast<uint64_t>(low), reinterpret_cast<uint64_t>(high)}) && high[0] > low[0];
        logf("parked: the track lies in %zu squares, all cars of %zu models go there, and their %d simpler models, %d of them loaded now", squares.size(),
             std::size(only_cars), all, known);
    }
}
double next_check = 0;
void tend_far(Vec3 here) {
    tend_squares(here);
    // Whose the pieces are: those of a car that was removed by hand are found before it is on the list of those.
    for (Far &f : far_ones)
        if (!f.bound)
            for (const Removed &q : removed)
                if (q.group && q.group == f.group) {
                    f.bound = true, f.owner = q.at, far_changed = true;
                    break;
                }
    for (size_t i = 0; i < far_ones.size();) {
        Far &f = far_ones[i];
        const bool twice = far_changed && f.reach <= 0 && f.bound && !f.on && std::any_of(far_ones.begin(), far_ones.end(), [&](const Far &o) {
            return &o != &f && o.bound && o.line == f.line && (f.line || same_place(o.owner, f.owner)) && o.model == f.model && length(o.middle - f.middle) < .3f;
        });
        const bool gone = f.bound ? !f.line && std::none_of(removed.begin(), removed.end(), [&](const Removed &q) { return same_place(q.at, f.owner); })
                                  : std::none_of(loads.begin(), loads.end(), [&](const Load &l) { return l.group == f.group; });
        if (!twice && !gone && !(f.line && is_part(f.model))) {
            ++i;
            continue;
        }
        far_off(f);
        far_ones.erase(far_ones.begin() + long(i));
        far_changed = true;
    }
    const auto wanted = [&](const Far &f) {
        if (!f.bound)
            return false;
        if (!f.line)
            return true;
        const bool any_track = std::any_of(own_lines.begin(), own_lines.end(), [](const auto &l) { return l->there; });
        if (f.reach > 0)
            return any_track;
        const Section *const marked = section_at(f.middle);
        if (f.line < 0 || marked)
            return marked && marked->mode != KEEP;
        if (f.line == with_any_track)
            return any_track;
        const auto near = [&](Vec3 p) { return std::fabs(p.x - f.middle.x) < 14 && std::fabs(p.y - f.middle.y) < 14 && std::fabs(p.z - f.middle.z) < 10; };
        if (tape.number == f.line && std::any_of(tape.points.begin(), tape.points.end(), near))
            return true;
        for (const auto &l : own_lines)
            if (l->number == f.line && l->there)
                for (size_t i = 0; i + 0x34 <= l->points.size(); i += 0x34) {
                    Vec3 p;
                    memcpy(&p, &l->points[i], sizeof p);
                    if (near(p))
                        return true;
                }
        return false;
    };
    int left = 400;
    for (Far &f : far_ones) {
        if (f.on == wanted(f) || !left)
            continue;
        --left;
        if (f.on) {
            far_off(f);
            if (f.line && f.car)  // and what was looked for on it
                end_group(f.group, true);
        } else {
            f.on = true;
            if (std::none_of(far_ones.begin(), far_ones.end(), [&](const Far &o) { return &o != &f && o.on && o.model == f.model && same_place(above(o), above(f)); }))
            {
                far_call(CREATE_MODEL_HIDE, f, above(f));
                if (has_simple(f))
                    far_simple(CREATE_MODEL_HIDE, f);
                far_fresh |= f.reach <= 0;  // a large ball is gone over by the game itself
            }
        }
    }
    // Once all are in: the parts of the map that were loaded before are gone over as well. And the game may drop its list,
    // when another save is loaded.
    static int dropped = 0;
    if (left && dropped < 20 && (far_fresh || seconds > next_check)) {
        next_check = seconds + 5;
        std::vector<Listed> listed;
        std::vector<uint32_t> parts, ours_;
        if (read_list(listed, parts)) {
            size_t k = 0, no_part = 0, missing = 0, all = 0;
            std::vector<bool> is_ours(listed.size());
            std::vector<uint32_t> count_of(listed.size());
            for (size_t i = 0, at = 0; i < listed.size(); at += parts[at] + 1, ++i)
                count_of[i] = parts[at];
            std::vector<const Far *> nowhere;
            std::unordered_map<uint64_t, std::vector<size_t>> by_model;
            for (size_t i = 0; i < listed.size(); ++i)
                by_model[listed[i].model].push_back(i);
            for (Far &f : far_ones) {
                if (!f.on)
                    continue;
                ++all;
                const auto &those = by_model[f.model];
                const auto i = std::find_if(those.begin(), those.end(), [&, at = above(f)](size_t k_) { return same_place(listed[k_].at, at); });
                if (i == those.end())
                    ++missing, f.on = false;
                else if (is_ours[*i] = true; !count_of[*i])
                    nowhere.push_back(&f);
            }
            // Those that the game has no part of the map for are hidden the other way, without waiting.
            for (Parked &p : parked)
                if (p.by_far && std::any_of(nowhere.begin(), nowhere.end(), [&](const Far *f) { return f->group == p.group && is_of(*f, p.model, p.at); }))
                    p.since = -99, hide_car(p);
            for (size_t i = 0; i < listed.size(); ++i) {
                const uint32_t n = parts[k++];
                no_part += is_ours[i] && !n;
                for (uint32_t j = 0; j < n; ++j, ++k)
                    if (is_ours[i])
                        ours_.push_back(parts[k]);
            }
            std::sort(ours_.begin(), ours_.end());
            ours_.erase(std::unique(ours_.begin(), ours_.end()), ours_.end());
            dropped = missing ? dropped + 1 : 0;  // time after time: the list is not what we take it for
            if (far_fresh || missing)
                logf("parked: %zu hidden from far away, in %zu parts of the map, %zu in none, %zu not on the game's list", all, ours_.size(), no_part, missing);
            if (far_fresh && !missing && can_hide_again)
                for (uint32_t p : ours_) {
                    uint64_t result = 0;
                    uint32_t signal = 0;
                    const uint64_t args[] = {p, 0, 0, 0};
                    if (!pengvin::host->memory.call_win64(place(hide_again), args, 4, &result, &signal) || signal) {
                        logf("parked: going over part %08x again failed, signal %u", p, signal);
                        can_hide_again = false;
                        break;
                    }
                }
        }
        far_fresh = false;
    }
    // What stood on a car that is gone from the start is still looked for: the game may bring other things each time.
    for (Far &f : far_ones)
        if (f.on && f.car && !f.looked && length(f.middle - here) < (f.line == with_any_track ? 120 : 330)) {
            f.looked = true;
            if (std::any_of(loads.begin(), loads.end(), [&](const Load &l) { return length(l.box.at - f.at) < 1; }))
                continue;
            alignas(16) float low[4] = {}, high[4] = {};
            if (!call(GET_MODEL_DIMENSIONS, {f.model, reinterpret_cast<uint64_t>(low), reinterpret_cast<uint64_t>(high)}) || high[0] - low[0] < .5f) {
                f.looked = false;  // not loaded yet
                continue;
            }
            Load l;
            l.line = f.line, l.by_hand = !f.line, l.model = f.model, l.group = ++groups;
            memcpy(l.box.low, low, 12), memcpy(l.box.high, high, 12);
            l.box.at = f.at, l.box.x = {std::cos(f.turned), std::sin(f.turned), 0}, l.box.y = {-l.box.x.y, l.box.x.x, 0};
            f.group = l.group;
            if (!f.line)
                for (Removed &q : removed)
                    if (same_place(q.at, f.owner)) {
                        if (q.group)
                            l.group = f.group = q.group;
                        q.group = l.group;
                    }
            loads.push_back(l);
        }
    static double saved_at = 0;
    if (far_changed && seconds > saved_at + 5)
        save_far(), far_changed = false, saved_at = seconds;
}

// The game loads things as the player comes near, so what was removed is looked for again and again.
size_t next_removed = 0;
void keep_removed(Vec3 here) {
    int looks = 60;
    for (size_t n = 0; n < removed.size() && looks; ++n) {
        Removed &q = removed[next_removed++ % removed.size()];
        if (const Parked *p = car_of(q.group); p && (p->by_model || exists(p->object)))
            continue;
        const auto far_ = std::find_if(far_ones.begin(), far_ones.end(), [&](const Far &f) { return f.on && f.car && !f.line && same_place(f.owner, q.at); });
        if (far_ == far_ones.end()) {
            end_group(q.group, true);  // the car is gone, and what was on it may be new
            q.group = 0;
        }
        if (length(q.at - here) > 400)
            continue;
        --looks;
        if (q.kind == 'v') {
            for (Entity v : vehicles_near()) {
                Cells model;
                if (!is_hidden(v) && length(coords(v) - q.at) < 3 && call(GET_ENTITY_MODEL, {v.a, v.b}, model) && model[0] == q.model &&
                    stands_still(v, 2) && !among(used_cars, v) && !scheduled::is_ours(v) && !has_driver(lead_of(v))) {
                    q.group = hide_vehicle(v, 0, true);
                    break;
                }
            }
            continue;
        }
        float from = q.at.z + .3f;  // a container may be on top of it
        for (int i = 0; i < 4; ++i) {
            const Hit h = look_down({q.at.x, q.at.y, 0}, from, q.at.z - 3);
            if (!h.hit)
                break;
            from = h.at.z - .05f;
            Cells model;
            if (h.what && call(GET_ENTITY_MODEL, {h.what.a, h.what.b}, model) && model[0] == q.model) {
                if (far_ != far_ones.end()) {
                    if (!far_->checked)
                        logf("parked: %016llx at %.1f %.1f was still there from %.0f m, though the game was to hide it", static_cast<unsigned long long>(q.model),
                             double(q.at.x), double(q.at.y), double(length(q.at - here)));
                    far_->checked = true;
                    end_group(q.group, true);
                }
                q.group = hide_scenery(q.model, q.at, h.what, ask(IS_ENTITY_AN_OBJECT, {h.what.a, h.what.b}));
                break;
            }
        }
    }
}
// Whether it is still there, for someone who looks at it or walks into it.
bool still_there(uint64_t model, Vec3 at, const Box &b) {
    float from = at.z + .4f;
    for (int i = 0; i < 4; ++i) {
        const Hit h = look_down({at.x, at.y, 0}, from, at.z - 1);
        if (!h.hit)
            return false;
        from = h.at.z - .05f;
        Cells now;
        Box o;
        if (h.what && call(GET_ENTITY_MODEL, {h.what.a, h.what.b}, now) && now[0] == model && box_of(h.what, model, h.at, o) && length(o.middle() - b.middle()) < .6f)
            return true;
    }
    return false;
}
// The button says that a car is gone only when it is: one way after the other, each looked at.
bool hide_for_good(int group, uint64_t model, Vec3 at, const Box &b, Entity what) {
    const auto gone = [&](const char *how) {
        pause(200);
        if (still_there(model, at, b))
            return false;
        logf("parked: %016llx at %.1f %.1f is gone, %s", static_cast<unsigned long long>(model), double(at.x), double(at.y), how);
        return true;
    };
    if (gone("the first way"))
        return true;
    for (Parked &p : parked)
        if (group && p.group == group && p.car) {
            p.since = -99, hide_car(p);
            if (gone("by its place"))
                return true;
            break;
        }
    // Right in its middle, for one whose ball is not where it was taken to be.
    const Vec3 m = b.middle();
    call(CREATE_MODEL_HIDE, {uint64_t(pengvin::cell(m.x)) | uint64_t(pengvin::cell(m.y)) << 32, pengvin::cell(m.z), pengvin::cell(far_reach), model, 1, 0});
    if (gone("by its middle"))
        return true;
    call(REMOVE_MODEL_HIDE, {uint64_t(pengvin::cell(m.x)) | uint64_t(pengvin::cell(m.y)) << 32, pengvin::cell(m.z), pengvin::cell(far_reach), model, 0});
    if (exists(what))
        call(SET_ENTITY_VISIBLE, {what.a, what.b, 0});
    pause(200);
    const bool unseen = exists(what) && !ask(IS_ENTITY_VISIBLE, {what.a, what.b});
    logf("parked: %016llx at %.1f %.1f, middle %.1f %.1f %.1f, turned %.2f, is still solid after every way, %s, %s", static_cast<unsigned long long>(model),
         double(at.x), double(at.y), double(m.x), double(m.y), double(m.z), double(number(GET_ENTITY_HEADING, what)), unseen ? "but not seen" : "and seen",
         ask(IS_ENTITY_AN_OBJECT, {what.a, what.b}) ? "an object" : "part of the map");
    return unseen;
}
// The closest rail car the way the player looks, or the one they are in while they fly through it.
void remove_ahead(Vec3 here, Vec3 nose, Entity riding) {
    if (removed.size() >= most_removed)
        return say(std::to_string(most_removed) + " cars are removed already, and that is the most. Bring some back first");
    const Entity mine = riding && is_train(riding) ? lead_of(riding) : Entity{};
    Entity car;
    float least = 1e9f;
    std::string why;
    for (Entity v : vehicles_near()) {
        if (!is_train(v) || is_hidden(v))
            continue;
        const Vec3 d = coords(v) - here, side = {std::cos(number(GET_ENTITY_HEADING, v)), std::sin(number(GET_ENTITY_HEADING, v)), 0};
        const Vec3 way{-side.y, side.x, 0};
        // From the closest place on the car, which is about 20 m long.
        const float t = std::clamp(-dot(d, way), -9.f, 9.f);
        const Vec3 near{d.x + way.x * t, d.y + way.y * t, d.z};
        const float far = flat(near);
        if (std::fabs(d.z) > 8 || far > 30 || (far > 2 && dot(near, nose) < far * .8f) || far >= least)
            continue;
        if (mine && lead_of(v) == mine)
            continue;
        if (among(spawned_cars, v)) {
            why = "that is your own train. Use Delete my train for it";
            continue;
        }
        if (std::fabs(number(GET_ENTITY_SPEED, v)) > .1f) {
            why = "that train is moving, so it is left alone";
            continue;
        }
        if (has_driver(lead_of(v))) {
            why = "someone is driving that train, so it is left alone";
            continue;
        }
        least = far, car = v;
    }
    // Scenery is only found by looking down on it, step by step.
    Hit scenery;
    uint64_t scenery_model = 0;
    for (float on = 0; on < std::min(least, 28.f) && !scenery_model; on += 1.5f)
        for (float side : {0.f, 1.5f, -1.5f}) {
            const Hit h = look_down({here.x + nose.x * on - nose.y * side, here.y + nose.y * on + nose.x * side, here.z}, 5, -2);
            Cells model;
            if (!h.what || ask(IS_ENTITY_A_VEHICLE, {h.what.a, h.what.b}) || !call(GET_ENTITY_MODEL, {h.what.a, h.what.b}, model) ||
                !model[0] || !like_a_rail_car(model[0], h.at))
                continue;
            scenery = h, scenery_model = model[0];
            break;
        }
    if (scenery_model)
        for (Entity v : vehicles_near()) {
            Cells model;
            Box b;
            if (is_train(v) && !is_hidden(v) && call(GET_ENTITY_MODEL, {v.a, v.b}, model) && box_of(v, model[0], scenery.at, b) &&
                std::fabs(scenery.at.z - b.at.z) < 8) {
                if (!(v == car))
                    return say("what is there stands on a train that moves or is in use, so it is left alone");
                scenery_model = 0;
                break;
            }
        }
    Removed q;
    // Removed before, but still there: the same entry, and every way to hide it. A second entry for one car would only undo what
    // the first one hides.
    if (Box b; scenery_model && box_of(scenery.what, scenery_model, scenery.at, b))
        for (Removed &k : removed) {
            const bool same = k.model == scenery_model && std::any_of(far_ones.begin(), far_ones.end(), [&](const Far &f) {
                return f.car && !f.line && f.model == scenery_model && length(f.middle - b.middle()) < .6f && (same_place(f.owner, k.at) || (k.group && f.group == k.group));
            });
            if (!same)
                continue;
            const bool gone = hide_for_good(k.group, scenery_model, scenery.at, b, scenery.what);
            return say(gone ? "that rail car was removed before and is hidden again now" : "that rail car will not go away. OffTheRails.log says more", 6000);
        }
    if (scenery_model) {
        const bool object = ask(IS_ENTITY_AN_OBJECT, {scenery.what.a, scenery.what.b});
        q.group = hide_scenery(scenery_model, scenery.at, scenery.what, object);
    } else if (car) {
        Cells model;
        call(GET_ENTITY_MODEL, {car.a, car.b}, model);
        q.group = hide_vehicle(car, 0, true);
    } else {
        return say(why.empty() ? "no rail car within 30 m in front of you. Look at one and press it again" : why);
    }
    // All of what is on it at once. What is part of the map goes a moment later, so look more than once.
    size_t pieces = 0;
    for (int pass = 0; pass < 4; ++pass) {
        for (Load &l : loads)
            if (l.group == q.group)
                look_inside(l, std::clamp(int(l.box.size(0) * l.box.size(1) / .4f), 40, 300));
        pause(60);
    }
    for (const Parked &p : parked)
        pieces += p.group == q.group && !p.car;
    if (const Parked *p = car_of(q.group))
        q.model = p->model, q.at = p->at, q.kind = p->vehicle ? 'v' : p->by_model ? 'm' : 'o';
    else
        return;
    Box box;
    const bool boxed = scenery_model && box_of(scenery.what, scenery_model, scenery.at, box);
    removed.push_back(q);
    save_removed();
    tend_far(here);
    if (boxed && !hide_for_good(q.group, scenery_model, scenery.at, box, scenery.what)) {
        logf("parked: %016llx at %.1f %.1f did not go away", static_cast<unsigned long long>(scenery_model), double(scenery.at.x), double(scenery.at.y));
        end_group(q.group, true), removed.pop_back(), save_removed();
        return say("that rail car will not go away. OffTheRails.log says more", 6000);
    }
    logf("parked: removed %c %016llx at %.1f %.1f %.1f by hand with %zu things on it, %zu in all", q.kind, static_cast<unsigned long long>(q.model), double(q.at.x),
         double(q.at.y), double(q.at.z), pieces, removed.size());
    say("removed the rail car in front of you" + (pieces ? " and what was on it" : std::string()) + ". Bring back the last car undoes it", 4000);
}
void bring_back() {
    if (removed.empty())
        return say("there is no removed car to bring back");
    const Removed q = removed.back();
    end_group(q.group, true);
    removed.pop_back();
    save_removed();
    logf("parked: brought back %016llx at %.1f %.1f, %zu still removed", static_cast<unsigned long long>(q.model), double(q.at.x), double(q.at.y), removed.size());
    say("the last car is back. " + (removed.empty() ? std::string("No others are removed") : std::to_string(removed.size()) + " still removed"), 4000);
}

// ---- marking a section, with the menu

template <class Which> void drop_found(Which which);
Mode mark_mode = EMPTY;
int next_number() {  // of a section that is marked by hand
    int most = 0;
    for (const Section &q : sections)
        if (!q.found)
            most = std::max(most, q.number);
    return most + 1;
}
Spot mark_from;  // where a section begins that has no end yet
// What was hidden there for another reason comes back if it is to be seen now, and is found again if it is not.
void sort_again(const std::vector<Vec3> &points) {
    std::vector<int> groups_;
    for (const Parked &p : parked)
        if (float z = 0; !p.by_hand && p.car && along_height(p.at, points, z) < 1.9f)
            groups_.push_back(p.group);
    for (const Load &l : loads)
        if (float z = 0; !l.by_hand && along_height(l.box.at, points, z) < 1.9f)
            groups_.push_back(l.group);
    for (int g : groups_)
        end_group(g, true);
}
void mark_section(Vec3 here) {
    const Spot spot = closest(here, {0, 1, 0});
    if (spot.back == none || spot.aside > 6)
        return say("there is no track here that the small map shows. Stand on the track, or right beside it");
    if (mark_from.back == none) {
        if (Section *q = section_at({spot.at.x, spot.at.y, spot.at.z}); q && q->mode != mark_mode) {  // one that is there: only what it is for
            q->mode = mark_mode;
            if (q->found) {
                put_back(-q->number);
                q->number = next_number(), q->found = false;
            }
            const std::vector<Vec3> points = q->points;
            save_sections(), sort_again(points);
            logf("sections: %d is now for: %s", q->number, mode_word[q->mode]);
            return say("this whole section is now for: " + std::string(mode_name[q->mode]));
        }
        mark_from = spot;
        return say("the section begins here. Go along the track to where it is to end, and press Enter again");
    }
    const std::vector<Vec3> way = filled(way_between(mark_from, spot));
    if (way.size() < 2 || length_of(way) < 10) {
        const bool close_ = flat(spot.at - mark_from.at) < 10;
        return say(close_ ? "go on along the track first. A section is at least 10 m long. Remove a section starts over"
                          : "no way along the track from where the section begins to here, up to 3 km. Remove a section starts over", 9000);
    }
    Section q;
    q.mode = mark_mode, q.points = way;
    q.number = next_number();
    const float cars = length_of(way) / 21;
    // A part that another section has already stays with that one, so no place is in two.
    size_t both = 0;
    for (Vec3 p : way)
        if (const Section *o = section_at(p, 1.2f))
            both += !o->found;
    if (both * 5 > way.size())
        return mark_from = {}, say("part of this is in another section already. Remove that one first, or press Enter on it to change what it is for", 9000);
    drop_found([&](const Section &o) {  // what is marked by hand comes first
        float z = 0;
        return std::any_of(o.points.begin(), o.points.end(), [&](Vec3 p) { return along_height(p, way, z) < 1.9f; });
    });
    sections.push_back(q);
    mark_from = {};
    save_sections(), sort_again(q.points);
    logf("sections: %d, %s, %.0f m, %zu points, from %.0f %.0f to %.0f %.0f", q.number, mode_word[q.mode], double(length_of(way)), way.size(), double(way[0].x),
         double(way[0].y), double(way.back().x), double(way.back().y));
    char text[160];
    snprintf(text, sizeof text, "section %d is marked: %s, %.0f m, room for about %d cars", q.number, mode_name[q.mode], double(length_of(way)), int(cars));
    float z = 0;
    const auto by_hand = std::count_if(removed.begin(), removed.end(), [&](const Removed &k) { return along_height(k.at, way, z) < 1.9f; });
    say(text + (q.mode == KEEP && by_hand ? ". " + std::to_string(by_hand) + " that you removed with the button stay away" : std::string()), 9000);
}
void unmark_section(Vec3 here) {
    if (mark_from.back != none)
        return mark_from = {}, say("the section you had begun is dropped");
    Section *q = section_at(here, 4);
    if (!q)
        return say("you are not on a marked section");
    const int number = q->number;
    const std::vector<Vec3> points = q->points;
    put_back(-number);
    if (q->found) {  // it would only be found again
        q->number = next_number(), q->mode = EMPTY, q->found = false;
        save_sections(), sort_again(points);
        return say("this track was chosen for cars by itself. It is marked for no cars now, so it stays free");
    }
    sections.erase(sections.begin() + (q - &sections[0]));
    save_sections(), sort_again(points);
    logf("sections: %d is removed", number);
    say("section " + std::to_string(number) + " is no longer marked");
}

// Takes it out of the game's sight. Also while the game loads: it must not find a region it did not make.
void hide_line(OwnLine &l) {
    if (!l.there)
        return;
    for (Join &j : joins)
        if ((j.own & 0xFFFF) == l.region || (j.at & 0xFFFF) == l.region)
            set_join(j, false, true);
    const uintptr_t slot = region_slot(l.region), nothing = 0;
    if (peek<uintptr_t>(slot) == reinterpret_cast<uintptr_t>(l.head))
        poke(slot, &nothing, sizeof nothing);
    l.there = false;
}
void hide_track() {
    end_way();
    for (const auto &l : own_lines)
        hide_line(*l);
}
bool show_line(OwnLine &l) {
    const uintptr_t slot = region_slot(l.region), head = reinterpret_cast<uintptr_t>(l.head);
    const uintptr_t now = peek<uintptr_t>(slot, 1);
    l.there = now == head || (!now && poke(slot, &head, sizeof head));
    return l.there;
}
// Lines that start from another of our lines cannot stay when that one goes.
std::vector<int> with_branches(int number) {
    std::vector<int> all{number};
    for (size_t i = 0; i < all.size(); ++i)
        for (const Join &j : joins) {
            const OwnLine *from = own_line(j.at), *to = own_line(j.own);
            if (from && to && from->number == all[i] && std::find(all.begin(), all.end(), to->number) == all.end())
                all.push_back(to->number);
        }
    return all;
}
void remove_one(int number) {
    const auto l = std::find_if(own_lines.begin(), own_lines.end(), [&](const auto &o) { return o->number == number; });
    if (l == own_lines.end())
        return;
    put_back(number);
    hide_line(**l);
    const uint32_t region = (*l)->region;
    for (auto i = track.begin(); i != track.end();)
        i = (i->first & 0xFFFF) == region ? track.erase(i) : std::next(i);
    joins.erase(std::remove_if(joins.begin(), joins.end(), [&](const Join &j) { return (j.own & 0xFFFF) == region || (j.at & 0xFFFF) == region; }),
                joins.end());
    find_through();
    own_slot[region] = false;
    ++changes;
    logf("own track: my-track-%d is out of region %u", number, region);
    old_lines.push_back(std::move(*l));
    own_lines.erase(l);
}
void remove_line(int number) {
    const std::vector<int> all = with_branches(number);
    for (size_t i = all.size(); i--;)
        remove_one(all[i]);
}

const char *compass(Vec3 d) {
    static const char *const names[] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"};
    return names[int(std::lround(std::atan2(d.x, d.y) / .7853982f) + 8) % 8];
}
std::string where_is(Vec3 at) {
    const Vec3 d = at - coords(player);
    return std::to_string(int(flat(d))) + " m " + compass(d) + " of you";
}

bool quiet = false;  // lines that are added by themselves only say so once they are in
std::string reason;
bool waits = false;  // it can be track, only not at this moment
bool no(const std::string &why, uint32_t ms = 7000) {
    reason = why;
    if (!quiet)
        say(why, ms);
    return false;
}
// Nodes of one file that belong together. A new piece starts where the player jumped to another place or turned back;
// a gap on straight track, left where something stood in the way, does not end a piece.
// What lies in between is a smooth curve that leaves the nodes on either side the way they go.
std::vector<Vec3> across_gap(const std::vector<Vec3> &nodes, size_t next) {
    const Vec3 a = nodes[next - 1], b = nodes[next];
    const float gap = length(b - a);
    // Which way it goes at a node, from up to four nodes beside it.
    const auto way = [&](size_t from, int by, Vec3 &out) {
        size_t to = from;
        for (int i = 0; i < 4 && (by > 0 ? to + 1 < nodes.size() : to > 0); ++i) {
            const size_t on = to + size_t(by);
            if (length(nodes[on] - nodes[to]) > 12 || (to != from && turn(nodes[to] - nodes[from], nodes[on] - nodes[to]) > .3f))
                break;
            to = on;
        }
        const Vec3 d = by > 0 ? nodes[to] - nodes[from] : nodes[from] - nodes[to];
        const float len = length(d);
        if (len < 4)
            return false;
        out = {d.x / len * gap, d.y / len * gap, d.z / len * gap};
        return true;
    };
    Vec3 u, v;
    if (!way(next - 1, -1, u) || !way(next, 1, v))
        return {};
    std::vector<Vec3> all;
    float most = 0;
    for (int i = 1, n = int(std::ceil(gap / 5)); i < n; ++i) {
        const float t = float(i) / float(n), t2 = t * t, t3 = t2 * t;
        const float h0 = 2 * t3 - 3 * t2 + 1, h1 = t3 - 2 * t2 + t, h2 = 3 * t2 - 2 * t3, h3 = t3 - t2;
        const Vec3 p{h0 * a.x + h1 * u.x + h2 * b.x + h3 * v.x, h0 * a.y + h1 * u.y + h2 * b.y + h3 * v.y, a.z + (b.z - a.z) * t};
        most = std::max(most, std::fabs(cross(b - a, p - a)) / std::max(flat(b - a), .01f));
        all.push_back(p);
    }
    if (most < .4f || most > 8)  // straight enough, or not to be trusted
        return {};
    logf("own track: a gap of %.0f m at %.0f %.0f follows the curve, up to %.1f m beside the straight line", double(gap), double(a.x), double(a.y), double(most));
    return all;
}
// The line with that in its gaps. Only once it is known where it meets other track: these are not places where nodes were laid.
std::vector<Vec3> with_curves(const std::vector<Vec3> &nodes) {
    std::vector<Vec3> all;
    for (size_t i = 0; i < nodes.size(); ++i) {
        if (i && length(nodes[i] - nodes[i - 1]) > 12) {
            const std::vector<Vec3> curve = across_gap(nodes, i);
            all.insert(all.end(), curve.begin(), curve.end());
        }
        all.push_back(nodes[i]);
    }
    return all;
}
std::vector<std::vector<Vec3>> pieces_of(const std::vector<Vec3> &nodes) {
    std::vector<std::vector<Vec3>> pieces(1);
    for (size_t i = 0; i < nodes.size(); ++i) {
        std::vector<Vec3> &now = pieces.back();
        if (!now.empty()) {
            const Vec3 d = nodes[i] - now.back();
            const float bend = now.size() > 1 ? turn(now.back() - now[now.size() - 2], d) : 0;
            const float after = i + 1 < nodes.size() ? turn(d, nodes[i + 1] - nodes[i]) : 0;
            const float gap = length(d);
            if (gap < .3f)
                continue;
            if (bend > .87f || (now.size() == 1 && after > .87f) || (gap > 12 && (gap > 100 || bend > .21f || after > .21f)))
                pieces.emplace_back();
            else if (gap > 12)
                logf("own track: a straight gap of %.0f m at %.0f %.0f, taken as one track", double(gap), double(now.back().x), double(now.back().y));
        }
        pieces.back().push_back(nodes[i]);
    }
    return pieces;
}
float aside_of(Vec3 p, const std::vector<Vec3> &line) {
    float least = 1e9f;
    for (size_t i = 1; i < line.size(); ++i) {
        const Vec3 a = line[i - 1], d = line[i] - a;
        const float t = std::clamp(dot(p - a, d) / std::max(dot(d, d), .01f), 0.f, 1.f);
        if (std::fabs(p.z - a.z) < 8)
            least = std::min(least, flat(p - Vec3{a.x + d.x * t, a.y + d.y * t, 0}));
    }
    return least;
}
std::vector<Vec3> evened(std::vector<Vec3> line, bool as_they_are = false) {
    const float step = as_they_are ? 1 : 7;
    for (int pass = 0; pass < (as_they_are ? 0 : 2); ++pass) {
        const std::vector<Vec3> was = line;
        for (size_t i = 1; i + 1 < line.size(); ++i)
            line[i] = {(was[i - 1].x + 2 * was[i].x + was[i + 1].x) / 4, (was[i - 1].y + 2 * was[i].y + was[i + 1].y) / 4,
                       (was[i - 1].z + 2 * was[i].z + was[i + 1].z) / 4};
    }
    std::vector<Vec3> even{line[0]};  // about every 7 m, as the game has it
    float since = 0;
    for (size_t i = 1; i < line.size(); ++i) {
        const Vec3 a = line[i - 1], d = line[i] - a;
        const float len = length(d);
        if (as_they_are && std::fabs(len - step) < .25f && since < .01f) {
            even.push_back(line[i]);
            continue;
        }
        float at = step - since;
        for (; at <= len; at += step)
            even.push_back({a.x + d.x * at / len, a.y + d.y * at / len, a.z + d.z * at / len});
        since = len - (at - step);
    }
    if (length(line.back() - even.back()) > step * .43f || even.size() == 1)
        even.push_back(line.back());
    else
        even.back() = line.back();
    return even;
}

// ---- how far the nodes of a file are above the rails. That depends on what the player was in, or on, and is much the same for
// a whole file. The game's own track is at the height of its rails, and so is what Hi-Rail saves, less one metre: it feels for the
// rails and writes every node exactly that much above them. Both show how high the nodes of other files are.
constexpr float hi_rail_height = 1;
std::set<int> not_hi_rail;  // look like it, but are not that high
std::map<int, float> placed_height;  // of files placed by hand, where it could be measured
// Hi-Rail does not know the way to the game's track, so it has 999 on every line. It may also say so on a line of its own.
bool from_hi_rail(int number) {
    struct Seen {
        long long size = -1, time = 0;
        bool is = false;
    };
    static std::map<int, Seen> seen;
    if (not_hi_rail.count(number))
        return false;
    const std::string name = file(("my-track-" + std::to_string(number) + ".csv").c_str());
    struct stat now;
    if (stat(name.c_str(), &now) != 0)
        return false;
    Seen &q = seen[number];
    if (q.size == (long long)(now.st_size) && q.time == (long long)(now.st_mtime))
        return q.is;
    q.size = now.st_size, q.time = now.st_mtime, q.is = false;
    if (FILE *f = fopen(name.c_str(), "r")) {
        char text[128];
        float x, y, z, aside;
        size_t all = 0, far_ = 0;
        bool says = false;
        while (fgets(text, sizeof text, f)) {
            says = says || (text[0] == '#' && strstr(text, "Hi-Rail"));
            if (const int n = sscanf(text, "%f,%f,%f,%f", &x, &y, &z, &aside); n >= 3)
                ++all, far_ += n == 4 && aside >= 999;
        }
        fclose(f);
        q.is = says || (all >= 3 && far_ == all);
    }
    return q.is;
}
bool likely_height(float h) { return h > .2f && h < 2.2f; }  // else it is a track above or below
float middle_of(std::vector<float> v) {
    std::nth_element(v.begin(), v.begin() + long(v.size() / 2), v.end());
    return v[v.size() / 2];
}
// How high these nodes are above rails that Hi-Rail has felt.
std::vector<float> above_felt_rails(const std::vector<Vec3> &nodes, int number) {
    std::vector<float> all;
    std::vector<float> least(nodes.size(), 1.2f), height(nodes.size(), -1);
    for (int other = 1; other < 200; ++other) {
        if (other == number || !from_hi_rail(other))
            continue;
        const std::vector<Vec3> felt = read_nodes(other);
        for (size_t k = 1; k < felt.size(); ++k) {
            const Vec3 a = felt[k - 1], d = felt[k] - a;
            if (length(d) > 40)
                continue;
            for (size_t i = 0; i < nodes.size(); ++i) {
                const Vec3 p = nodes[i];
                if (std::fabs(p.x - a.x) > 45 || std::fabs(p.y - a.y) > 45)
                    continue;
                const float t = std::clamp(((p.x - a.x) * d.x + (p.y - a.y) * d.y) / std::max(d.x * d.x + d.y * d.y, .01f), 0.f, 1.f);
                const float aside = flat(p - Vec3{a.x + d.x * t, a.y + d.y * t, 0}), h = p.z - (a.z + d.z * t - hi_rail_height);
                if (aside < least[i] && likely_height(h))
                    least[i] = aside, height[i] = h;
            }
        }
    }
    for (float h : height)
        if (h > 0)
            all.push_back(h);
    return all;
}
// What is measured on the game's track and on felt rails comes first. Own track can be a little off itself, so that only counts
// when there is nothing else and it is more than a node or two. Else it is as in the files placed just before and after.
float height_of(int number, const std::vector<Vec3> &nodes, std::vector<float> on_game, std::vector<float> on_own, const char *&how) {
    const auto odd = [](float h) { return !likely_height(h); };
    on_game.erase(std::remove_if(on_game.begin(), on_game.end(), odd), on_game.end());
    on_own.erase(std::remove_if(on_own.begin(), on_own.end(), odd), on_own.end());
    if (from_hi_rail(number)) {
        const std::vector<float> &told = on_game.size() >= 3 ? on_game : on_own;
        if (told.size() < 3 || std::fabs(middle_of(told) - hi_rail_height) < .25f)
            return how = "as Hi-Rail writes them", hi_rail_height;
        not_hi_rail.insert(number);
    }
    std::vector<float> sure = above_felt_rails(nodes, number);
    how = sure.empty() ? "from the game's track" : on_game.empty() ? "from rails that Hi-Rail felt" : "from the game's track and rails that Hi-Rail felt";
    sure.insert(sure.end(), on_game.begin(), on_game.end());
    if (!sure.empty())
        return placed_height[number] = middle_of(sure);
    if (on_own.size() >= 3)
        return how = "from own track", placed_height[number] = middle_of(on_own);
    placed_height.erase(number);
    if (!placed_height.empty()) {
        std::vector<std::pair<int, float>> others(placed_height.begin(), placed_height.end());
        std::stable_sort(others.begin(), others.end(), [&](const auto &a, const auto &b) { return std::abs(a.first - number) < std::abs(b.first - number); });
        std::vector<float> h;
        for (size_t i = 0; i < std::min<size_t>(others.size(), 5); ++i)
            h.push_back(others[i].second);
        return how = "a guess, as in other files", middle_of(h);
    }
    return how = "a guess", on_own.empty() ? .6f : middle_of(on_own);
}

// Makes a file of nodes track: one line, or a whole yard of pieces that branch off each other and off the game's track.
// Lines that are track already stay as they are.
bool build_track(int number) {
    waits = false;
    if (!usable)
        return no("this is not game version 1.0.2.1, or a step failed, so own track is off");
    const std::vector<Vec3> nodes = read_nodes(number);
    if (nodes.size() < 4)
        return no("place at least 4 nodes first");
    if (line_is_on(number))
        return no("these nodes are track already");
    if (own_lines.size() >= 100)
        return no("100 lines are track already, and that is the most at one time");
    // Nodes are where the player was; the track is lower. Where they are on other track shows how much.
    std::vector<float> higher, higher_own;  // than the game's track, and than track of our own
    size_t twice = 0;
    std::vector<std::vector<Vec3>> lines;  // the pieces, without what is on other track already
    std::vector<bool> crosses;             // which of them lead from one track to another
    struct Leads {
        Vec3 to[2];  // before the start, after the end
        bool any[2]{};
    };
    std::vector<Leads> leads;
    const std::vector<std::vector<Vec3>> placed = pieces_of(nodes);
    for (const std::vector<Vec3> &piece : placed) {
        std::vector<bool> covered, crossing(piece.size());
        std::vector<Beside> next_to;
        for (Vec3 p : piece) {
            Beside b = beside(p, false);
            bool on = b.aside < 1.2f;
            if (on)
                higher.push_back(p.z - b.z);
            if (!on)
                if (const Beside o = beside(p, true); o.aside < 1.2f)
                    on = true, ++twice, b = o, higher_own.push_back(p.z - o.z);
            next_to.push_back(b);
            for (const auto &l : lines)
                on = on || aside_of(p, l) < 1.2f;
            covered.push_back(on);
        }
        // Where it only crosses other track it goes on; where it runs along it, it ends and starts again.
        for (size_t i = 0; i < piece.size();) {
            size_t n = i;
            while (n < piece.size() && covered[n] == covered[i])
                ++n;
            if (covered[i] && i > 0 && n < piece.size() && n - i < 3)
                std::fill(covered.begin() + long(i), covered.begin() + long(n), false);
            i = n;
        }
        // A crossover between two tracks close together has only a node or two that are clear of both. It starts where it
        // leaves the first track and ends where it is on the other, and has to be long enough to be track.
        for (size_t i = 0; i < piece.size();) {
            size_t n = i;
            while (n < piece.size() && covered[n] == covered[i])
                ++n;
            if (i > 0 && n < piece.size() && next_to[i - 1].a != none && next_to[n].a != none) {
                if (!covered[i] && n - i < 6 &&
                    !same_track(next_to[i - 1], next_to[n], flat(piece[n] - piece[i - 1]) + 10)) {
                    size_t a = i, b = n - 1;
                    while (a > 0 && covered[a - 1] && next_to[a - 1].aside > .35f)
                        --a;
                    while (b + 1 < piece.size() && covered[b + 1] && next_to[b + 1].aside > .35f)
                        ++b;
                    while (length(piece[b] - piece[a]) < 12 && ((a > 0 && covered[a - 1]) || (b + 1 < piece.size() && covered[b + 1]))) {
                        if (a > 0 && covered[a - 1])
                            --a;
                        if (b + 1 < piece.size() && covered[b + 1])
                            ++b;
                    }
                    std::fill(covered.begin() + long(a), covered.begin() + long(b + 1), false);
                    std::fill(crossing.begin() + long(a), crossing.begin() + long(b + 1), true);
                    logf("own track: %zu nodes at %.0f %.0f cross from one track to another", b - a + 1, double(piece[a].x), double(piece[a].y));
                    n = b + 1;
                }
            }
            i = n;
        }
        const size_t before = lines.size();
        std::vector<std::vector<Vec3>> parts;
        std::vector<bool> part_crosses;
        std::vector<size_t> part_from;
        // The nodes change from the game's track to a line of ours, or back, right where the two cross. All of them are on one or the
        // other, but it is a track of its own.
        bool at_crossing = false;
        if (std::all_of(covered.begin(), covered.end(), [](bool c) { return c; }))
            for (size_t i = 0, last = 0, was = 0; i < piece.size() && !at_crossing; ++i) {
                float ours_ = 1e9f;
                const std::vector<Vec3> *line_ = nullptr;
                for (const auto &l : lines)
                    if (const float a = aside_of(piece[i], l); a < ours_)
                        ours_ = a, line_ = &l;
                const float theirs = beside(piece[i], false).aside;
                const size_t on = theirs < 1.2f && ours_ > 1.5f ? 1 : ours_ < 1.2f && theirs > 1.5f ? 2 : 0;
                if (!on)
                    continue;
                if (was && on != was && i - last <= 6 && length(piece[i] - piece[last]) > 12 && length(piece[i] - piece[last]) < 45) {
                    const size_t k = on == 2 ? i : last;  // the node on our line
                    if (on == 1) {
                        line_ = nullptr;
                        for (const auto &l : lines)
                            if (aside_of(piece[k], l) < 1.2f)
                                line_ = &l;
                    }
                    // A real crossing: our line is on both sides of the game's track there. Else it is only a switch placed again.
                    const Beside b = beside(piece[on == 2 ? last : i], false);
                    if (line_ && b.a != none) {
                        const Vec3 a = track[b.a].at, d = track[b.b].at - a;
                        const float len_ = std::max(flat(d), .01f);
                        bool left = false, right = false;
                        for (Vec3 q : *line_)
                            if (flat(q - piece[k]) < 40) {
                                const float side = cross(d, q - a) / len_;
                                left = left || side > 1.5f, right = right || side < -1.5f;
                            }
                        at_crossing = left && right;
                    }
                    if (at_crossing) {
                        parts.emplace_back(piece.begin() + long(last), piece.begin() + long(i) + 1);
                        part_crosses.push_back(true), part_from.push_back(last);
                        logf("own track: %zu nodes at %.0f %.0f go from one track to another where they cross", i - last + 1, double(piece[last].x), double(piece[last].y));
                    }
                }
                was = on, last = i;
            }
        for (size_t i = 0; i < piece.size(); ++i) {
            if (covered[i])
                continue;
            if (i == 0 || covered[i - 1] || parts.empty())
                parts.emplace_back(), part_crosses.push_back(false), part_from.push_back(i);
            parts.back().push_back(piece[i]);
            if (crossing[i])
                part_crosses.back() = true;
        }
        for (size_t i = 0; i < parts.size(); ++i)
            if (std::vector<Vec3> &part = parts[i]; part.size() >= 3 || (part.size() == 2 && length(part[1] - part[0]) > 8)) {
                // The same short piece placed a second time, a little beside the first: tracks are never that close together.
                if (!at_crossing && length(part.back() - part[0]) < 60 && std::any_of(&placed[0], &piece, [&](const std::vector<Vec3> &l) {  // of the pieces before it
                        return std::all_of(part.begin(), part.end(), [&](Vec3 p) { return aside_of(p, l) < 2.6f; });
                    })) {
                    logf("own track: %zu nodes from %.0f %.0f are the same track placed twice", part.size(), double(part[0].x), double(part[0].y));
                    continue;
                }
                Leads l;
                const size_t begin_ = part_from[i], end_ = begin_ + part.size() - 1;
                for (size_t k = begin_; k > 0 && begin_ - k < 3 && covered[k - 1] && length(piece[k] - piece[k - 1]) < 12; --k)
                    l.to[0] = piece[k - 1], l.any[0] = true;
                for (size_t k = end_; k + 1 < piece.size() && k - end_ < 3 && covered[k + 1] && length(piece[k] - piece[k + 1]) < 12; ++k)
                    l.to[1] = piece[k + 1], l.any[1] = true;
                lines.push_back(std::move(part)), crosses.push_back(part_crosses[i]), leads.push_back(l);
            }
        if (piece.size() > 2 && lines.size() == before)
            logf("own track: %zu nodes from %.0f %.0f are on other track already", piece.size(), double(piece[0].x), double(piece[0].y));
    }
    if (lines.empty())
        return no(twice ? "these nodes are on own track that is on already. Turn that line off first, on One line"
                        : "these nodes are on the main line already. Follow the side track with them");
    // The nodes of a crossover are mostly on the two tracks it joins. Of anything else that is mostly on own track, what is
    // left are only the spots where the same track was placed less exactly.
    if (twice * 2 > nodes.size()) {
        size_t kept = 0;
        for (size_t i = 0; i < lines.size(); ++i)
            if (crosses[i]) {
                if (kept != i)
                    lines[kept] = std::move(lines[i]), leads[kept] = leads[i];
                ++kept;
            }
        lines.resize(kept);
    }
    if (lines.empty())
        return no("most of these nodes are on own track that is on already. Turn that line off first, on One line");
    const char *how = "";
    const float lower = height_of(number, nodes, higher, higher_own, how);
    const bool as_laid = every_node(number);
    logf("own track: %zu nodes in my-track-%d, %zu placed pieces, %zu of track, %zu nodes on track that was there, %.2f m above the rails (%s)", nodes.size(),
         number, placed.size(), lines.size(), higher.size() + higher_own.size(), double(lower), how);
    std::vector<Vec3> even;
    std::vector<int> piece_of;
    std::vector<std::pair<uint32_t, uint32_t>> span;  // the first and last point of each piece
    float sharpest = 0;
    Vec3 sharp_at;
    for (std::vector<Vec3> &l : lines) {
        for (Vec3 &p : l)
            p.z -= lower;
        const std::vector<Vec3> e = evened(with_curves(l), as_laid);
        for (size_t i = 1; i + 1 < e.size(); ++i)
            if (const float t = turn(e[i] - e[i - 1], e[i + 1] - e[i]); t > sharpest)
                sharpest = t, sharp_at = e[i];
        span.emplace_back(uint32_t(even.size()), uint32_t(even.size() + e.size() - 1));
        piece_of.insert(piece_of.end(), e.size(), int(span.size()) - 1);
        even.insert(even.end(), e.begin(), e.end());
    }
    if (even.size() < 3 || even.size() > 8000)
        return no(even.size() < 3 ? "this line of nodes is too short. Make it 20 m or longer" : "this line of nodes is too long");

    // A point and link of the game's own are the pattern for ours: from close by if that is loaded, else from anywhere.
    static struct {
        Raw raw;
        uint8_t links[0x40];
        uint32_t id = none;
    } pattern;
    const auto take = [&](uint32_t id) {
        Raw point;
        uint8_t its[0x40];
        if (!read_plain(id, point) || !peek(point.links, its, sizeof its))
            return false;
        pattern.raw = point, pattern.id = id;
        memcpy(pattern.links, its, sizeof its);
        return true;
    };
    std::vector<std::pair<float, uint32_t>> around;
    std::unordered_map<uint32_t, bool> loaded;
    for (const auto &[id, p] : track) {
        if (is_own(id) || p.next.size() != 2)
            continue;
        const auto [l, first] = loaded.try_emplace(id & 0xFFFF);
        if (first)
            l->second = peek<uintptr_t>(region_slot(id & 0xFFFF)) != 0;
        if (!l->second)
            continue;
        float least = 1e9f;
        for (const auto &[a, b] : span)
            least = std::min({least, flat(p.at - even[a]), flat(p.at - even[b])});
        around.emplace_back(least, id);
    }
    std::sort(around.begin(), around.end());
    std::any_of(around.begin(), around.end(), [&](const auto &a) { return take(a.second); });
    if (pattern.id == none) {
        waits = true;
        return no("the game has no train track loaded around you, so this waits until you are near some", 12000);
    }
    const Raw &raw = pattern.raw;
    const uint8_t *const links = pattern.links;

    // A region that the game has no data for: at the edge of the map, in the sea.
    const uintptr_t paths = peek<uintptr_t>(place(path_find));
    const auto no_data = [&](uint32_t i) { return (peek<uint32_t>(paths + 0x12B548 + i * 4) & 0x3FFFFF) == 0x3FFFFF; };
    if (no_data(pattern.id & 0xFFFF)) {
        logf("own track: the game's list of regions is not as expected");
        return no("own track cannot be added in this version of the game");
    }
    uint32_t region = none;
    for (uint32_t i = 0; i < 120 && region == none; ++i)
        if (peek<uintptr_t>(region_slot(i), 1) == 0 && no_data(i))
            region = i;
    if (region == none)
        return no("there is no free place for own track");

    const uint32_t count = uint32_t(even.size());
    std::vector<uint32_t> by_y(count), place_of(count);  // the game looks for points by y, so they have to be in that order
    for (uint32_t i = 0; i < count; ++i)
        by_y[i] = i;
    std::sort(by_y.begin(), by_y.end(), [&](uint32_t a, uint32_t b) { return even[a].y < even[b].y; });
    for (uint32_t i = 0; i < count; ++i)
        place_of[by_y[i]] = i;
    const auto id = [&](size_t i) { return place_of[i] << 16 | region; };
    auto made = std::make_unique<OwnLine>();
    made->number = number, made->region = region;
    made->piece.resize(count);
    std::vector<uint8_t> &own_points = made->points, &own_links = made->links;
    uint8_t *const own_head = made->head;
    own_points.assign(count * size_t(0x34), 0);
    own_links.assign(count * size_t(0x40), 0);
    std::vector<Point> added(count);
    // Each point has room for two links. The end of a piece has one, until it meets other track.
    const auto connect = [&](uint32_t i, uint32_t target, Vec3 there) {
        uint8_t *const p = &own_points[place_of[i] * size_t(0x34)];
        uint8_t *const l = &own_links[place_of[i] * size_t(0x40) + p[0x2C] * size_t(0x20)];
        memcpy(l, links, 0x20);
        memcpy(l + 4, &target, 4);
        l[0x1C] = uint8_t(std::clamp(int(std::lround(length(there - even[i]))), 1, 255));
        ++p[0x2C];
        added[i].next.push_back(target);
    };
    for (uint32_t i = 0; i < count; ++i) {
        uint8_t *p = &own_points[place_of[i] * size_t(0x34)];
        memcpy(p, raw.point, 0x34);
        memcpy(p, &even[i], 12);
        const uint32_t own = id(i);
        memcpy(p + 0x14, &own, 4);
        const int16_t first = int16_t(place_of[i] * 2);
        memcpy(p + 0x26, &first, 2);
        memset(p + 0x30, 0, 4);
        p[0x0D] &= 0xFE;
        p[0x2C] = 0;
        added[i].at = even[i];
        made->piece[place_of[i]] = piece_of[i];
    }
    for (uint32_t i = 0; i < count; ++i) {
        if (i > 0 && piece_of[i - 1] == piece_of[i])
            connect(i, id(i - 1), even[i - 1]);
        if (i + 1 < count && piece_of[i + 1] == piece_of[i])
            connect(i, id(i + 1), even[i + 1]);
    }

    // Where the pieces meet. Nothing of the game's is changed here: a switch is only thrown once it is asked for.
    const size_t pieces = span.size(), joins_before = joins.size();
    std::vector<size_t> group(pieces + 1);  // what hangs together; the last is the rest of the network
    for (size_t i = 0; i <= pieces; ++i)
        group[i] = i;
    const auto root = [&](size_t i) {
        while (group[i] != i)
            i = group[i];
        return i;
    };
    const auto give_up = [&] {
        joins.resize(joins_before);
        for (uint32_t i = 0; i < count; ++i)
            track.erase(id(i));
        own_slot[region] = false;
    };
    own_slot[region] = true;
    std::vector<uint32_t> index(count);
    for (uint32_t i = 0; i < count; ++i)
        index[place_of[i]] = i, track[id(i)] = added[i];
    std::vector<uint32_t> open;  // the ends that meet nothing
    std::vector<uint32_t> ends;
    for (const auto &[a, b] : span)
        ends.push_back(a), ends.push_back(b);
    for (uint32_t e : ends) {
        const int mine = piece_of[e];
        const bool at_start = e == span[size_t(mine)].first;
        const Vec3 first = even[e], second = even[at_start ? e + 1 : e - 1];
        // An end that is still on its way out from a switch: the nodes stop, but the track goes on. It must not be led back to
        // the track it comes from, which would be a second switch where there is none.
        std::vector<uint32_t> behind;
        for (bool own_ : {false, true}) {
            if (own_)  // its own points are the closest of all
                for (uint32_t i = 0; i < count; ++i)
                    if (piece_of[i] == mine)
                        track.erase(id(i));
            const Beside now = beside(first, own_), before = beside(second, own_);
            if (own_)
                for (uint32_t i = 0; i < count; ++i)
                    if (piece_of[i] == mine)
                        track[id(i)] = added[i];
            if (now.a == none || before.a == none || now.aside < 1.2f || now.aside > 6 || now.aside - before.aside < .06f * flat(first - second) ||
                !same_track(before, now, flat(first - second) + 10))
                continue;
            std::vector<std::pair<uint32_t, float>> from{{now.a, 0.f}, {now.b, 0.f}};
            for (size_t i = 0; i < from.size() && i < 100; ++i) {
                const auto [at, gone] = from[i];
                behind.push_back(at);
                if (const auto q = track.find(at); q != track.end())
                    for (uint32_t to : q->second.next)
                        if (const auto o = track.find(to); o != track.end() && gone < 80 && std::none_of(from.begin(), from.end(), [&](const auto &f) { return f.first == to; }))
                            from.emplace_back(to, gone + flat(o->second.at - q->second.at));
            }
        }
        const auto is_behind = [&](uint32_t at) { return std::find(behind.begin(), behind.end(), at) != behind.end(); };
        const auto skip = [&](uint32_t at) { return ((at & 0xFFFF) == region && piece_of[index[at >> 16]] == mine) || is_behind(at); };
        Join j;
        // An end that comes within 3.5 m of other track is meant to join it, and so is one that points right at it from
        // close by; a track that only ends beside another is not.
        Vec3 out = first - second;
        const float len = std::max(length(out), .01f);
        bool meets = false;
        for (int k = 0; k < 5 && !meets; ++k) {
            const float far = float(k) * 5 / len, near = k ? 1.2f : 3.5f;
            const Vec3 p{first.x + out.x * far, first.y + out.y * far, first.z + out.z * far};
            const Beside b = beside(p, false);
            meets = b.aside < near && !is_behind(b.a);
            for (const auto &[at, q] : track)
                if (!meets && is_own(at) && !skip(at) && std::fabs(q.at.x - p.x) < 20 && std::fabs(q.at.y - p.y) < 20 && std::fabs(q.at.z - p.z) < 8)
                    for (uint32_t to : q.next)
                        if (const auto o = track.find(to); o != track.end())
                            meets = meets || aside_of(p, {q.at, o->second.at}) < near;
        }
        if (meets)
            j = find_join(first, second, skip, .3f, leads[size_t(mine)].any[!at_start] ? &leads[size_t(mine)].to[!at_start] : nullptr);
        if (meets && j.at == none)  // a tight curve right from the switch
            j = find_join(first, second, skip, .5f, leads[size_t(mine)].any[!at_start] ? &leads[size_t(mine)].to[!at_start] : nullptr);
        if (j.at == none) {
            if (!behind.empty())
                logf("own track: piece %d ends on its way out from %08x, so it is not led back to it, at %.0f %.0f", mine + 1, behind[0], double(first.x), double(first.y));
            open.push_back(e);
            continue;
        }
        j.own = id(e);
        const bool inside = (j.at & 0xFFFF) == region;
        const float gap = length(first - track[j.at].at);
        connect(e, j.at, track[j.at].at);
        track[j.own].next = added[e].next;
        group[root(size_t(mine))] = root(inside ? size_t(piece_of[index[j.at >> 16]]) : pieces);
        logf("own track: piece %d %s joins %s at %08x, %.0f m away, coming from %08x, the other way on to %08x", mine + 1, at_start ? "start" : "end",
             inside ? "another piece" : is_own(j.at) ? "another line" : "the main line", j.at, double(gap), j.keep, j.main);
        joins.push_back(j);
    }
    // Two ends that almost meet become one track.
    for (size_t a = 0; a < open.size(); ++a)
        for (size_t b = a + 1; b < open.size(); ++b) {
            const uint32_t i = open[a], k = open[b];
            const Vec3 d = even[k] - even[i];
            const auto inner = [&](uint32_t e) { return even[e == span[size_t(piece_of[e])].first ? e + 1 : e - 1]; };
            if (piece_of[i] == piece_of[k] || length(d) > 25 || turn(even[i] - inner(i), d) > .3f || turn(d, inner(k) - even[k]) > .3f)
                continue;
            connect(i, id(k), even[k]), connect(k, id(i), even[i]);
            track[id(i)].next = added[i].next, track[id(k)].next = added[k].next;
            group[root(size_t(piece_of[i]))] = root(size_t(piece_of[k]));
            logf("own track: the ends of pieces %d and %d are one track, %.0f m apart", piece_of[i] + 1, piece_of[k] + 1, double(length(d)));
            open.erase(open.begin() + long(b)), open.erase(open.begin() + long(a));
            --a;
            break;
        }
    size_t loose = 0;
    Vec3 loose_at;
    for (size_t i = 0; i < pieces; ++i) {
        if (root(i) == root(pieces))
            continue;
        if (!loose++)
            loose_at = even[span[i].first];
        logf("own track: piece %zu, from %.0f %.0f to %.0f %.0f, meets no track that leads to the main line", i + 1, double(even[span[i].first].x),
             double(even[span[i].first].y), double(even[span[i].second].x), double(even[span[i].second].y));
    }
    if (loose == pieces) {
        give_up();
        return no("these nodes do not lead onto other track. Start on the line the trains use, or on track of your own that is on, a "
                  "little before the side track leaves it, and follow the side track from there", 12000);
    }
    const uintptr_t points_at = reinterpret_cast<uintptr_t>(own_points.data()), links_at = reinterpret_cast<uintptr_t>(own_links.data());
    const uint16_t points_n = uint16_t(count), links_n = uint16_t(count * 2);
    memcpy(own_head, &points_at, 8), memcpy(own_head + 8, &points_n, 2);
    memcpy(own_head + 0x10, &links_at, 8), memcpy(own_head + 0x18, &links_n, 2);
    logf("own track: %u points in region %u, sharpest bend %.0f degrees from point to point at %.0f %.0f. Adding it ...", count, region, double(sharpest) * 57.3,
         double(sharp_at.x), double(sharp_at.y));
    if (!show_line(*made)) {
        give_up();
        return no("the track could not be added. The log has more");
    }
    own_lines.push_back(std::move(made));
    find_through();
    put_in_order();
    const size_t ends_in = joins.size() - joins_before;
    const size_t switches = size_t(std::count_if(joins.begin() + long(joins_before), joins.end(), [](const Join &j) { return !j.through; }));
    size_t later = 0;
    for (size_t i = joins_before; i < joins.size(); ++i)
        later += !ready_join(joins[i]);
    logf("own track: %zu switches, %zu of them where the game has not loaded the track now", switches, later);
    logf("own track: added, %zu lines are track now", own_lines.size());
    if (!quiet) {
        std::string text = "your track is in, ";
        if (pieces == 1)
            text += ends_in == 2 ? "joined to the main line at both ends. " : "joined to the main line at one end. ";
        else
            text += std::to_string(pieces) + " pieces with " + std::to_string(switches) + (switches == 1 ? " switch. " : " switches. ");
        if (loose)
            text += std::to_string(loose) + (loose == 1 ? " piece leads" : " pieces lead") + " nowhere yet, " + where_is(loose_at) + ". ";
        text += later ? "It counts everywhere, also the parts that are far from you" : "The switches are on the map";
        if (sharpest > .35f)
            text += ". It has a sharp bend, so go slowly";
        say(text, 12000);
    }
    return true;
}

// All lines of nodes at once, wherever the player is.
struct Saved {
    int number;
    std::vector<Vec3> nodes, ends;  // the ends of every piece
    double again = 0;               // when to try it again
    int tried = -1;                 // what was known when it was tried last
    std::string reason;
    bool twice = false;  // all of it lies on other track that is there
};
std::vector<Saved> saved;
std::vector<int> left_out, chosen_on;  // turned off, and on, one by one
bool all_on = false;

void find_saved() {
    saved.clear();
    for (int i = 1; i < 200; ++i)  // in the order they were placed: a later one may start from an earlier one
        if (std::vector<Vec3> nodes = read_nodes(i); nodes.size() >= 4) {
            Saved l{};
            l.number = i, l.tried = -1;
            for (const auto &piece : pieces_of(nodes))
                l.ends.push_back(piece.front()), l.ends.push_back(piece.back());
            l.nodes = std::move(nodes);
            saved.push_back(std::move(l));
        }
}
bool has(const std::vector<int> &list, int number) { return std::find(list.begin(), list.end(), number) != list.end(); }
void drop(std::vector<int> &list, int number) { list.erase(std::remove(list.begin(), list.end(), number), list.end()); }
bool line_is_wanted(int number) { return has(chosen_on, number) || (all_on && !has(left_out, number)); }
float nearest_end(const Saved &l, Vec3 here) {
    float least = 1e9f;
    for (Vec3 end : l.ends)
        least = std::min(least, flat(end - here));
    return least;
}
// Whether the track that this line joins, the game's or ours, is known, from now or from an earlier time.
bool line_is_known(const Saved &l, Vec3 here) {
    return nearest_end(l, here) < 500 || std::any_of(l.ends.begin(), l.ends.end(), [](Vec3 end) {
        return std::any_of(track.begin(), track.end(), [&](const auto &p) {
            return std::fabs(p.second.at.z - end.z) < 8 && flat(p.second.at - end) < 45;
        });
    });
}
// Every line that is to be on and is not track yet. Not the one that is still being placed.
int add_loaded(Vec3 here) {
    int added = 0;
    for (bool more = true; more;) {
        more = false;
        for (Saved &l : saved) {
            if (seconds < l.again || l.tried == changes || line_is_on(l.number) || (!tape.points.empty() && tape.number == l.number) ||
                !line_is_wanted(l.number) || !line_is_known(l, here))
                continue;
            quiet = true;
            const bool in = usable && build_track(l.number);
            quiet = false;
            added += in;
            l.again = seconds + 5;
            if (waits) {  // the same goes for all the others
                for (Saved &other : saved)
                    other.again = seconds + 5;
                return added;
            }
            l.tried = changes;
            l.twice = !in && reason.find(" already") != std::string::npos;
            if (in) {
                logf("own track: my-track-%d joined, its closest end %.0f m away", l.number, double(nearest_end(l, here)));
                ++changes, more = true;
                for (Saved &other : saved)  // one that starts from this line can join now
                    other.again = 0;
            } else if (reason != l.reason) {
                l.reason = reason;
                logf("own track: my-track-%d is not track yet: %s", l.number, reason.c_str());
            }
        }
    }
    return added;
}
size_t lines_done() {
    return size_t(std::count_if(saved.begin(), saved.end(), [](const Saved &l) { return line_is_on(l.number) || (l.twice && line_is_wanted(l.number)); }));
}
// Track of the game's that turns up for the first time beside a line of ours: that line is made anew, to join it.
// ---- tracks for cars that nobody has to mark

bool find_tracks = true;
void save_found() {
    std::string all = find_tracks ? "" : "off\n";
    for (const Section &q : sections)
        for (Vec3 p : q.found ? q.points : std::vector<Vec3>{}) {
            char text[120];
            snprintf(text, sizeof text, "%d,%s,%.2f,%.2f,%.2f\n", q.number, mode_word[q.mode], double(p.x), double(p.y), double(p.z));
            all += text;
        }
    const std::string whole = file("found-tracks.csv"), part = whole + ".new";
    if (FILE *f = fopen(part.c_str(), "w")) {
        const bool good = fwrite(all.data(), 1, all.size(), f) == all.size();
        if (fclose(f) == 0 && good && rename(part.c_str(), whole.c_str()) == 0)
            return;
    }
    logf("cannot write found-tracks.csv");
}
void load_found() {  // only whether it is on: the tracks are looked for once they are there
    char text[8]{};
    if (FILE *f = fopen(file("found-tracks.csv").c_str(), "r")) {
        find_tracks = !fgets(text, sizeof text, f) || strncmp(text, "off", 3);
        fclose(f);
    }
}
template <class Which> void drop_found(Which which) {
    for (size_t i = sections.size(); i--;)
        if (sections[i].found && which(sections[i])) {
            const Section q = sections[i];
            put_back(-q.number);
            sections.erase(sections.begin() + long(i));
            sort_again(q.points);
        }
}
// What the freight job needs free: both sides of the passing loop before the dock, the dock track the cars go to, and the
// track in the yard for the cars that come back.
std::vector<car_tracks::Line> kept_free() {
    std::vector<car_tracks::Line> all;
    const auto add = [&](const auto &line) {
        car_tracks::Line l;
        for (freight::P p : line)
            l.push_back({p.x, p.y, p.z});
        all.push_back(std::move(l));
    };
    add(freight::loop_west), add(freight::loop_east), add(freight::west_track), add(freight::receiving);
    add(std::vector<freight::P>{{-812.5f, 7133.9f}, {-812.6f, 6968.4f}});  // the job puts its own cars there
    return all;
}
// Once all the lines are in, and again when they or the marks change.
std::unordered_set<uint64_t> running_lines;  // the steps of our track that are neither yard nor siding, for the speed limits
void find_car_tracks() {
    static std::vector<int> known;
    static double since = 0;
    static bool looked = false;
    std::vector<int> now{find_tracks && all_on, marked_changes, int(joins.size())};
    for (const auto &l : own_lines)
        now.push_back(l->number), now.push_back(int(l->region));
    if (now != known)
        known = now, since = seconds, looked = false;
    if (looked || seconds - since < 6)
        return;
    looked = true;
    std::vector<car_tracks::Line> lines;
    const auto start = std::chrono::steady_clock::now();
    running_lines.clear();
    if (!own_lines.empty()) {
        car_tracks::Track all;
        const auto put = [&](uint32_t id) -> car_tracks::Node & {
            car_tracks::Node &n = all[id];
            if (const auto p = track.find(id); p != track.end())
                n.at = {p->second.at.x, p->second.at.y, p->second.at.z}, n.own = is_own(id);
            return n;
        };
        for (const auto &[id, p] : track) {
            std::vector<uint32_t> next;
            for (uint32_t to : p.next)
                if (track.count(to))
                    next.push_back(to);
            put(id).next = std::move(next);
        }
        for (const Join &j : joins)
            for (uint32_t to : {j.keep, j.main, j.own})
                if (track.count(j.at) && track.count(to))
                    put(j.at).next.push_back(to), put(to);
        running_lines = yards::running_lines(all);
        std::vector<car_tracks::Line> taken, kept = kept_free();
        for (const Section &q : sections)
            if (now[0] && !q.found) {
                car_tracks::Line l;
                for (Vec3 p : q.points)
                    l.push_back({p.x, p.y, p.z});
                (q.mode == CARS ? taken : kept).push_back(std::move(l));
            }
        if (now[0])
            lines = car_tracks::choose(all, taken, kept);
    }
    const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    std::vector<Section> found;
    for (const car_tracks::Line &l : lines) {
        Section q;
        q.number = 1001 + int(found.size()), q.mode = CARS, q.found = true;
        for (car_tracks::P p : l)
            q.points.push_back({p.x, p.y, p.z});
        found.push_back(std::move(q));
    }
    const auto same = [](const Section &a, const Section &b) {
        return a.number == b.number && a.points.size() == b.points.size() && length(a.points.front() - b.points.front()) < .5f && length(a.points.back() - b.points.back()) < .5f;
    };
    drop_found([&](const Section &q) { return std::none_of(found.begin(), found.end(), [&](const Section &f) { return same(f, q); }); });
    for (Section &q : found)
        if (std::none_of(sections.begin(), sections.end(), [&](const Section &o) { return o.found && same(o, q); })) {
            sections.push_back(q);
            sort_again(q.points);
            logf("sections: %d, found for cars, %.0f m, from %.0f %.0f to %.0f %.0f", q.number, double(length_of(q.points)), double(q.points.front().x), double(q.points.front().y),
                 double(q.points.back().x), double(q.points.back().y));
        }
    save_found();
    logf("sections: %zu tracks for cars found, and %zu steps of running lines, in %.1f ms", found.size(), running_lines.size(), took);
}
// For the menu.
size_t count_found() {
    return size_t(std::count_if(sections.begin(), sections.end(), [](const Section &q) { return q.found; }));
}
std::string find_tracks_label() { return "Tracks for cars: automatic " + (find_tracks ? "ON, " + std::to_string(count_found()) + " found" : std::string("OFF")); }
void turn_find_tracks() {
    find_tracks = !find_tracks;
    save_found();
    say(find_tracks ? "tracks for cars are chosen automatically, once your lines are loaded. What you mark comes first" : "only the tracks that you mark are for cars");
}
bool in_use(int number, Entity train);
void join_fresh(Entity train) {
    if (fresh.empty())
        return;
    ++changes;
    std::vector<int> again;
    for (const Saved &l : saved) {
        const auto close = [&](Vec3 a, float most) {
            return std::any_of(fresh.begin(), fresh.end(), [&](Vec3 p) { return std::fabs(p.x - a.x) < most && std::fabs(p.y - a.y) < most && std::fabs(p.z - a.z) < 8; });
        };
        if (line_is_on(l.number) && (std::any_of(l.ends.begin(), l.ends.end(), [&](Vec3 e) { return close(e, 45); }) ||
                                     std::any_of(l.nodes.begin(), l.nodes.end(), [&](Vec3 n) { return close(n, 13); })))
            again.push_back(l.number);
    }
    if (std::any_of(again.begin(), again.end(), [&](int n) { return in_use(n, train); }))
        return;  // once the train is off it
    fresh.clear();
    for (int n : again)
        if (line_is_on(n)) {
            logf("own track: there is track beside my-track-%d that was not known, making it anew", n);
            remove_line(n);
        }
}
std::string lines_text(size_t n) { return std::to_string(n) + (n == 1 ? " line" : " lines"); }

namespace scheduled {
bool is_ours(Entity e);
}
#include "rail_signals.hpp"

// Keeps the switches of our track right for the train that uses them, and for the game's own trains.
void tend_track(Entity train) {
    if (own_lines.empty())
        return;
    for (const auto &l : own_lines)
        show_line(*l);
    Vec3 at, way;
    Ahead front, rear;
    Spot spot;
    if (train) {
        at = coords(train), way = facing(train);
        spot = spot_of(train, at, way);
        if (spot.aside < 6) {
            front = look_ahead(spot, 1500);
            rear = look_ahead(spot_of(train, at, {-way.x, -way.y, 0}), going <= 0 ? 1500 : tail + 200);
        } else {
            spot = {};
        }
    }
    const float fast = train ? std::fabs(number(GET_ENTITY_SPEED, train)) : 0;
    const Vec3 here = coords(player);
    for (size_t k = 0; k < joins.size(); ++k) {
        Join &j = joins[k];
        if (const OwnLine *l = own_line(j.own); !l || !l->there)
            continue;
        if (scheduled::holds_join(j.at)) {  // set for a train of the timetable, on its way to a depot track
            set_join(j, j.on);
            continue;
        }
        if (is_held(j.at)) {  // under a car: it stays as it is until the whole train is off it
            j.used = true, j.want = j.on;
            set_join(j, j.on);  // the game may have loaded that part of the map anew
            continue;
        }
        const Vec3 there = track[j.at].at;
        const float away = train ? flat(at - there) : 1e9f;
        // A track can lead round to the same switch from both sides. The way the train gets there first counts, and only the
        // way it goes: one that has passed the switch has no more use for it.
        bool under = false, coming = false, ours_near = false;
        const Ahead::Pass *next = nullptr;
        float least = 1e9f;
        const auto look = [&](const std::vector<Ahead::Pass> &passes, float cars, bool that_way) {
            for (const Ahead::Pass &p : passes)
                if (p.join == int(k)) {
                    under |= p.in < cars + 12;
                    coming |= p.in >= cars + 12;
                    ours_near |= p.in >= cars + 12 && p.in - cars < 150 && p.from == j.own;
                    if (that_way && p.in >= cars + 12 && p.in - cars < least)
                        least = p.in - cars, next = &p;
                }
        };
        look(front.passes, nose_side, going >= 0);
        look(rear.passes, tail, going <= 0);
        // From one of the two ways it has to be set for that one, but no sooner than it takes: a train that stands in a yard
        // does not keep the switch on the main line open for the game's own trains.
        const bool shut = rail_signals::keep_shut(j.at, next ? least : 1e9f, fast);
        if (shut && !under && !j.through)
            j.want = false;
        const bool soon = next && !shut && fast > .3f && least < std::max(150.f, 8 * fast);
        if (soon && next->from != j.keep) {
            j.want = next->from == j.own;
            j.used |= j.want;
            if (j.want)
                j.waits = seconds + 20;
        }
        // Away from the track it is not certain which way the train went.
        const bool clear = away > tail + nose_side + 40 || (spot.back != none && away > 25 && !under) || (coming && !under);
        j.used |= under;
        if (j.through && !j.want && !(soon && next->from == j.main) && seconds > j.yields)
            j.want = true;
        // Once the train is off it, it goes back, or the game's own trains would follow. One that is set with no train near stays
        // set until a train has used it, another train needs the main line, or it was left behind.
        // Between tracks of ours no other train comes, so there it waits for a train that may only be changing direction. On the
        // main line it does so for a moment, as long as the train is still on our side of it.
        const bool yard = is_own(j.at), waiting = ours_near && seconds < j.waits;
        if (j.want && !j.through && clear && !waiting && !(yard && coming) && !(soon && next->from == j.own) && (j.used || (away > 1500 && flat(here - there) > 300)))
            j.want = false;
        // What the player chose is only set for real once they or their train are close.
        const bool open = j.want && (j.through || yard || flat(here - there) < 300 || (next && least < std::max(300.f, 10 * fast)));
        if (clear || open == j.on)
            set_join(j, clear ? open : j.on);
    }
}
// A train of the game's that comes close gets the main line, unless ours is in the way.
void yield_track(Entity train) {
    const std::vector<Entity> cars = train ? consist_of(train).cars : std::vector<Entity>{};
    std::vector<Entity> others;
    bool looked = false;
    for (Join &j : joins)
        if (j.want && !is_own(j.at) && !is_held(j.at) && !scheduled::holds_join(j.at)) {  // the game's trains do not come onto our track
            const Vec3 there = track[j.at].at;
            if (std::any_of(cars.begin(), cars.end(), [&](Entity c) { return flat(coords(c) - there) < 300; }))
                continue;
            if (!looked)
                others = trains_near(), rail_signals::add_moving(others), looked = true;
            for (Entity t : others)
                if (!among(cars, t) && !among(used_cars, t) && std::fabs(number(GET_ENTITY_SPEED, t)) > .3f && flat(coords(t) - there) < 300) {
                    if (seconds > j.told && !j.through) {
                        logf("own track: another train is close to %08x, setting the main line", j.at);
                        say("another train is close to the switch of your track, so it goes to the main line");
                    }
                    j.told = seconds + 60, j.yields = seconds + 5;
                    j.want = false;
                    break;
                }
        }
}

// Whether a train is on this line, or about to be.
bool in_use(int number, Entity train) {
    if (!train)
        return false;
    const std::vector<int> all = with_branches(number);
    const auto ours_ = [&](uint32_t id) {
        const OwnLine *l = own_line(id);
        return l && std::find(all.begin(), all.end(), l->number) != all.end();
    };
    const Spot spot = spot_of(train, coords(train), facing(train));
    return (spot.aside < 6 && (ours_(spot.back) || ours_(spot.front))) ||
           std::any_of(joins.begin(), joins.end(), [&](const Join &j) { return j.on && (j.through ? is_held(j.at) : j.used) && ours_(j.own); });
}

// Files of laid track are looked for all the time, so track is there soon after it was laid. One that has changed is
// taken out and laid again, once nothing of the player's stands on it. True if there is something to add.
bool look_for_laid(Entity train) {
    struct Seen {
        long long size = -1, time = 0;
        bool laid = false, stale = false;
    };
    static std::map<int, Seen> seen;
    bool fresh = false;
    for (int i = 1; i < 200; ++i) {
        struct stat now;
        if (stat(file(("my-track-" + std::to_string(i) + ".csv").c_str()).c_str(), &now) != 0) {
            seen.erase(i);
            continue;
        }
        Seen &q = seen[i];
        const long long time = (long long)(now.st_mtim.tv_sec) * 1000 + now.st_mtim.tv_nsec / 1000000;
        if (q.size != (long long)(now.st_size) || q.time != time)
            q.size = now.st_size, q.time = time, q.laid = is_laid(i), q.stale = q.laid;
        if (!q.stale || !line_is_wanted(i))
            continue;
        const auto l = std::find_if(saved.begin(), saved.end(), [&](const Saved &s) { return s.number == i; });
        const std::vector<Vec3> nodes = read_nodes(i);
        const bool same = l != saved.end() && l->nodes.size() == nodes.size() &&
                          std::equal(nodes.begin(), nodes.end(), l->nodes.begin(), [](Vec3 a, Vec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; });
        if (!same && line_is_on(i)) {
            if (in_use(i, train) || std::any_of(used_cars.begin(), used_cars.end(), [&](Entity e) { return exists(e) && in_use(i, e); }))
                continue;  // later
            remove_line(i);
        }
        q.stale = false;
        if (!same)
            fresh = true, logf("own track: my-track-%d was laid, %zu nodes", i, nodes.size());
    }
    if (fresh)
        find_saved();
    return fresh;
}

// ---- the picture

// For the script that draws on the game's map.
void tell_map(const std::string &event) {
    const auto &events = pengvin::host->events;
    events.emit(events.ctx, PENGVIN_UTF8_LIT("vise:emit_event"), pengvin::utf8(event.c_str()), PENGVIN_EVENT_EXCLUDE_SELF);
}
#include "timetable_game.hpp"

constexpr float map_reach = 300;
void draw_map(Vec3 here, const Ahead &ahead, const Spot &spot) {
    marks.clear();
    const auto add = [&](Vec3 p, float size, uint32_t colour) {
        if (std::fabs(p.x - here.x) < map_reach && std::fabs(p.y - here.y) < map_reach && marks.size() < 3000)
            marks.push_back({p.x - here.x, p.y - here.y, size, colour});
    };
    const auto lay = [&](Vec3 a, Vec3 b, float size, uint32_t colour) {
        const int parts = std::clamp(int(flat(b - a) / 5), 1, 40);
        for (int i = 0; i < parts; ++i)
            add({a.x + (b.x - a.x) * i / parts, a.y + (b.y - a.y) * i / parts, 0}, size, colour);
    };
    for (const auto &[id, p] : track) {
        if (std::fabs(p.at.x - here.x) > map_reach + 60 || std::fabs(p.at.y - here.y) > map_reach + 60)
            continue;
        for (uint32_t to : p.next)
            if (const auto o = track.find(to); o != track.end() && (id < to || std::find(o->second.next.begin(), o->second.next.end(), id) == o->second.next.end()))
                lay(p.at, o->second.at, is_own(id) || is_own(to) ? 1.4f : 1, is_own(id) || is_own(to) ? 0x60B0FFFF : 0xC8C8C8FF);
    }
    for (size_t i = 1; i < ahead.path.size(); ++i)
        lay(ahead.path[i - 1], ahead.path[i], 1.6f, 0x40E070FF);
    for (const auto &[id, p] : track)
        if (std::fabs(p.at.x - here.x) < map_reach && std::fabs(p.at.y - here.y) < map_reach) {
            const auto j = std::find_if(joins.begin(), joins.end(), [&](const Join &o) { return o.at == id || (o.through && o.main == id); });
            if (j != joins.end() && j->through)
                continue;
            const auto own_switch = junctions.find(id);
            if (j != joins.end() || (own_switch != junctions.end() && std::none_of(own_switch->second.ways.begin(), own_switch->second.ways.end(), [](const Way &w) { return w.across != none; })))
                add(p.at, 2.6f, id == ahead.junction ? 0xFF9020FF : 0xF0E040FF);
            else if (p.next.size() == 1)
                add(p.at, 2.6f, 0xE04040FF);
        }
    for (const Section &q : sections)
        for (Vec3 p : q.points)
            add(p, 1.8f, q.mode == EMPTY ? 0xFFFFFFFF : q.mode == KEEP ? 0xB07040FF : q.mode == DEPOT ? 0x4080FFFF : q.mode == LOCOMOTIVES ? 0xB060FFFF : 0x30E0C0FF);
    if (mark_from.back != none)
        add(mark_from.at, 3.4f, 0xFFFFFFFF);
    for (Vec3 p : tape.points)
        add(p, 1.6f, 0xE060E0FF);
    if (spot.back != none)
        add(spot.at, 3, 0x40E070FF);
    if (Vec3 train; scheduled::to_collect(train))
        add(train, 4.5f, 0xFFD040FF);
}

// What the player chose to see, kept for the next time.
void save_view() {
    if (FILE *f = fopen(file("view.txt").c_str(), "w"))
        fprintf(f, "map %d\nnodes %d\n", shown, show_nodes), fclose(f);
}
void load_view() {
    int map = 0, nodes = 0;
    if (FILE *f = fopen(file("view.txt").c_str(), "r")) {
        if (fscanf(f, "map %d nodes %d", &map, &nodes) == 2)
            shown = map, show_nodes = nodes;
        fclose(f);
    }
}

// ---- on foot, at the stand beside a switch

// The closest switch within reach of the player, as a train sees it that comes from where both ways are one.
Ahead stand_at(Vec3 here) {
    float least = 12;
    Spot best;
    const auto look = [&](uint32_t at, uint32_t from) {
        const auto p = track.find(at), q = track.find(from);
        if (p == track.end() || q == track.end() || !peek<uintptr_t>(region_slot(at & 0xFFFF)))
            return;
        const Vec3 d = p->second.at - here;
        if (std::fabs(d.z) > 3 || flat(d) >= least)
            return;
        least = flat(d);
        best.back = from, best.front = at, best.at = q->second.at;
    };
    for (const Join &j : joins)
        if (const OwnLine *l = own_line(j.own); l && l->there && !j.through)
            look(j.at, j.keep);
    for (const auto &[id, j] : junctions)
        for (const Way &w : j.ways)
            if (w.parts)
                look(id, w.from);
    if (best.front == none)
        return {};
    Ahead a = look_ahead(best, 200);
    return a.junction == best.front ? a : Ahead{};
}
std::string way_of(const Ahead &a) {
    if (a.join >= 0 && !is_own(joins[size_t(a.join)].at))
        return joins[size_t(a.join)].want ? "to your own track" : "to the main line";
    return a.left ? "left" : "right";
}
// What stands right before the player goes into the log, so the lever can be found by its model later on.
void note_stand(Vec3 here, Vec3 nose) {
    for (int i = 0; i < 25; ++i) {
        const float on = .3f + .4f * float(i / 5), side = .4f * float(i % 5 - 2);
        const Vec3 at{here.x + nose.x * on - nose.y * side, here.y + nose.y * on + nose.x * side, here.z};
        const Hit h = look_down(at, 1, -1.5f);
        Cells model;
        alignas(16) float low[4] = {}, high[4] = {};
        if (!h.what || !call(GET_ENTITY_MODEL, {h.what.a, h.what.b}, model) || !model[0] ||
            !call(GET_MODEL_DIMENSIONS, {model[0], reinterpret_cast<uint64_t>(low), reinterpret_cast<uint64_t>(high)}))
            continue;
        const float x = high[0] - low[0], y = high[1] - low[1], z = high[2] - low[2];
        char text[200];
        snprintf(text, sizeof text, "stand: model %016llx, %.1f x %.1f x %.1f m, %s", static_cast<unsigned long long>(model[0]), double(x),
                 double(y), double(z), ask(IS_ENTITY_AN_OBJECT, {h.what.a, h.what.b}) ? "an object" : "part of the map");
        if (std::max({x, y, z}) < 6 && first_time(text))
            logf("%s, at %.1f %.1f %.1f", text, double(h.at.x), double(h.at.y), double(h.at.z));
    }
}
void pull(const Ahead &a, Vec3 here, Vec3 nose) {
    const Vec3 at = track[a.junction].at;
    note_stand(here, nose);
    for (Entity t : vehicles_near())
        if (is_train(t) && !is_hidden(t) && flat(coords(t) - at) < 18)
            return say("a train is on this switch. Wait until it is past");
    if (is_held(a.junction))
        return say("a train is on this switch. Wait until it is past");
    logf("switch: %08x, by hand from %.1f m away, it went %s", a.junction, double(flat(at - here)), way_of(a).c_str());
    bool ok;
    if (a.join >= 0) {
        Join &j = joins[size_t(a.join)];
        ok = set_join(j, !j.want);
        if (ok)
            j.want = !j.want, j.used = false;
    } else {
        ok = set_switch(a.way, a.other);
        wish = {};
    }
    if (!ok)
        say("the switch did not change. The log has more");
}

// ---- taking a train away

// The trains spawned from the menu, as they are now: one that was uncoupled is two. The closest first car, by any of its cars.
std::vector<Entity> closest_spawned(Vec3 here, float &away) {
    spawned_cars.erase(std::remove_if(spawned_cars.begin(), spawned_cars.end(), [](Entity e) { return !exists(e); }), spawned_cars.end());
    Entity best;
    away = 1e9f;
    for (Entity e : spawned_cars)
        if (const float d = length(coords(e) - here); d < away)
            away = d, best = e;
    if (!best)
        return {};
    std::vector<Entity> cars = consist_of(best).cars;  // without any car of the game's that was coupled to it
    cars.erase(std::remove_if(cars.begin(), cars.end(), [](Entity e) { return !among(spawned_cars, e); }), cars.end());
    return cars;
}
void put_player(Vec3 at) {
    call(SET_ENTITY_COORDS, {player.a, player.b, uint64_t(pengvin::cell(at.x)) | uint64_t(pengvin::cell(at.y)) << 32, pengvin::cell(at.z), 0, 0, 0, 0,
                             pengvin::cell(-1.f)});
}
// Ground beside the track at about the height of the rails. Not on a bridge without one, and not in the water below it.
bool ground_beside(Entity car, const std::vector<Entity> &cars, Vec3 &spot) {
    const Vec3 at = coords(car), way = facing(car);
    for (const float side : {4.f, -4.f, 5.5f, -5.5f, 7.f, -7.f}) {
        const Vec3 p{at.x + way.y * side, at.y - way.x * side, at.z};
        const Hit h = look_down(p, 2, -4);
        if (!h.hit)
            continue;
        const float clear = 3;
        bool free = std::fabs(h.at.z - at.z) < 3;
        for (Entity v : vehicles_near())
            free = free && (among(cars, v) || flat(coords(v) - p) > (is_train(v) ? 10 : clear));
        if (free) {
            spot = h.at;
            return true;
        }
    }
    return false;
}
void delete_train(Vec3 here) {
    if (broken)
        return say("this is off after a step that failed. Restart the game to try again");
    float away = 0;
    const std::vector<Entity> cars = closest_spawned(here, away);
    if (cars.empty())
        return say("there is no train that you spawned from this menu. The game's own trains are left alone");
    const Entity one = cars.front();
    logf("delete: %zu cars, the closest %.0f m away, first at %.1f %.1f", cars.size(), double(away), double(coords(one).x), double(coords(one).y));
    held = false, speed = target = 0;
    call(SET_TRAIN_CRUISE_SPEED, {one.a, one.b, pengvin::cell(0.f)});
    call(SET_TRAIN_SPEED, {one.a, one.b, pengvin::cell(0.f)});
    const auto inside = [&] {
        const Entity in = entity(GET_VEHICLE_PED_IS_USING, {player.a, player.b, 0});
        return in && among(cars, in);
    };
    // The player goes first: a car is never taken away with them in it.
    Entity under = cars.front();
    for (Entity c : cars)
        if (length(coords(c) - here) < length(coords(under) - here))
            under = c;
    const bool on_board = inside() || flat(coords(under) - here) < 14;
    Vec3 spot;
    const Vec3 rail = coords(under);
    const bool ground = on_board && ground_beside(under, cars, spot);
    if (inside()) {
        call(CLEAR_PED_TASKS_IMMEDIATELY, {player.a, player.b, 0, 0});
        for (int i = 0; i < 20 && inside(); ++i)
            pause(50);
        if (inside() && ground)
            put_player(spot), pause(200);
        if (!ready)
            return;
        if (inside()) {
            logf("delete: the player is still on board");
            return say("the game does not let you off the train, so it is still there. Get out and try again");
        }
    }
    if (on_board && ground)
        put_player(spot), pause(100);
    int people = 0, gone = 0;
    if (deleted_cars.size() > 2000)
        deleted_cars.clear();
    add_to(deleted_cars, cars);
    for (int round = 0; round < 3; ++round) {
        for (size_t i = cars.size(); i--;) {  // the last one first
            const Entity c = cars[i];
            if (!exists(c))
                continue;
            Cells out;
            const int seats = call(GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS, {c.a, c.b}, out) ? std::clamp(int32_t(out[0]), 0, 64) : 0;
            for (int seat = -1; seat < seats; ++seat)
                if (const Entity ped = entity(GET_PED_IN_VEHICLE_SEAT, {c.a, c.b, uint32_t(seat)}); ped && !(ped == player) && exists(ped)) {
                    alignas(16) uint64_t reference[2] = {ped.a, ped.b};  // the game clears it
                    call(DELETE_PED, {reinterpret_cast<uint64_t>(reference)});
                    ++people;
                }
            alignas(16) uint64_t reference[2] = {c.a, c.b};
            call(DELETE_VEHICLE, {reinterpret_cast<uint64_t>(reference)});
        }
        if (!round && on_board && !ground)  // a bridge: onto the track itself, now that nothing stands on it
            put_player({rail.x, rail.y, rail.z + .3f});
        for (int i = 0; i < 10 && std::any_of(cars.begin(), cars.end(), exists); ++i)
            pause(100);
        gone = int(std::count_if(cars.begin(), cars.end(), [](Entity e) { return !exists(e); }));
        if (gone == int(cars.size()) || !ready)
            break;
    }
    logf("delete: %d of %zu cars gone, %d people, the player %s", gone, cars.size(), people,
         !on_board ? "was not on it" : ground ? "stands beside the track" : "stands on the track");
    if (ours && !exists(ours))
        ours = {};
    wish = {};
    const size_t left = cars.size() - size_t(gone);
    say(left ? std::to_string(left) + " cars of your train are still there. OffTheRails.log says more"
             : "your train is gone" + std::string(spawned_cars.size() > cars.size() ? ". You have another one" : ""), 7000);
}

// ---- once a game

void begin() {
    const pengvin_host_api_t &h = *pengvin::host;
    can_chain = matches(vehicle_of, vehicle_of_code) && matches(handle_of, handle_of_code) && matches(rails_of, rails_of_code);
    can_move = matches(line_up, line_up_code) && matches(vehicle_of, vehicle_of_code) && matches(rails_of, rails_of_code);
    usable = matches(create_train, create_train_code) && matches(throw_switch, throw_switch_code);
    logf("game %08x, %s", h.title_timestamp, usable ? "1.0.2.1 as expected" : "NOT the expected version: only looking");
    load_track();
    load_removed();
    load_far();
    add_known();
    load_sections();
    load_found();
    load_view();
    can_hide_again = matches(hide_again, hide_again_code);
    if (!usable)
        return;
    read_kinds();
    read_junctions();
    dump_track_data();
}

#include "editor.hpp"
static_assert(editor::ROWS == editor_row_count, "the page of the editor");

// The nodes as they lie in the game's world: the player's, where they were placed, and the points of the game's own track.
constexpr float nodes_reach = 120;
constexpr size_t most_nodes = 300;
std::vector<editor::Shown> nodes_near(Vec3 here) {
    std::vector<editor::Shown> all = editor::nodes(here, nodes_reach);
    for (const auto &[id, p] : track)
        if (!is_own(id) && std::fabs(p.at.x - here.x) < nodes_reach && length(p.at - here) < nodes_reach) {
            const auto j = junctions.find(id);  // a switch, but not where another track only crosses
            const bool parts = j != junctions.end() && std::none_of(j->second.ways.begin(), j->second.ways.end(), [](const Way &w) { return w.across != none; });
            all.push_back({p.at, parts ? 0xF0E040FF : 0xD0D0D0FF, parts ? 1.3f : .7f, false});
        }
    if (all.size() <= most_nodes)
        return all;
    std::vector<float> far;  // only the closest ones, in the same order
    for (const editor::Shown &n : all)
        far.push_back(length(n.at - here));
    std::nth_element(far.begin(), far.begin() + most_nodes, far.end());
    std::vector<editor::Shown> kept;
    bool had = false;
    for (editor::Shown n : all) {
        const bool keeps = length(n.at - here) < far[most_nodes];
        n.joined = n.joined && had;
        if (keeps)
            kept.push_back(n);
        had = keeps;
    }
    return kept;
}
void nodes_in_world(Vec3 here) {
    static std::vector<editor::Shown> seen;
    static double since = 1e9;
    if (!show_nodes && !editor::on()) {
        if (since < 1e9)
            world::show(world::TRACK_NODES, {});
        since = 1e9;
        return;
    }
    if ((since += frame_time) > (editor::on() ? .05 : .2))
        since = 0, seen = nodes_near(here);
    const float aspect = world::aspect;
    std::vector<world::Quad> shapes, dots;
    float x = 0, y = 0, last_x = 0, last_y = 0;
    bool had = false;
    for (const editor::Shown &n : seen) {
        const bool there = editor::on_screen(n.at, x, y);
        const float far = std::max(length(n.at - here), 1.f), strength = std::clamp((nodes_reach - far) / 40, .25f, 1.f);
        const uint32_t plain = n.colour & ~0xFFu;
        if (there && had && n.joined)
            shapes.push_back(world::stroke(last_x, last_y, x, y, .002f, aspect, plain | uint32_t(140 * strength)));
        if (there)
            dots.push_back(world::dot(x, y, std::clamp(.35f * n.size / far, .006f * n.size, .03f * n.size), aspect, plain | uint32_t(255 * strength)));
        had = there, last_x = x, last_y = y;
    }
    shapes.insert(shapes.end(), dots.begin(), dots.end());
    world::show(world::TRACK_NODES, std::move(shapes));
}

// Each mode begins with own track on; career with the timetable as well, sandbox without it. The player can change both afterwards.
// If the game ends within a minute of that at its start, they stay off the next time, so nobody is locked out of their game.
// True when own track is to be turned on now.
bool mode_starts() {
    static int had = UNTOLD;
    static double since = 0, tried_at = -1;
    static bool looked = false;
    const std::string mark = file("mode-start.txt");
    if (tried_at >= 0 && seconds - tried_at > 60)
        tried_at = -1, remove(mark.c_str());
    if (play == UNTOLD || !usable || play == had)
        return false;
    if (!looked && (since += frame_time) < 3)  // the game is just there
        return false;
    had = play;
    if (!std::exchange(looked, true)) {
        if (FILE *f = fopen(mark.c_str(), "r")) {
            fclose(f), remove(mark.c_str());
            logf("mode: the game ended soon after the last start, so own track and the timetable stay off");
            say("the game ended soon after it started last time, so own track is off for now. You can turn it on in the menu", 12000);
            return false;
        }
        if (FILE *f = fopen(mark.c_str(), "w"))
            fclose(f), tried_at = seconds;
    }
    scheduled::wanted = had == CAREER;
    logf("mode: %s. Own track on, timetable trains %s", had == CAREER ? "career" : "sandbox", scheduled::wanted ? "on" : "off");
    return true;
}

void run(uintptr_t) {
    begin();
    double since_scan = 1e9, since_look = 1e9, since_note = 0, since_yield = 0, since_add = 0, since_watch = 0, since_laid = 0;
    Ahead ahead;
    Spot spot;
    size_t noted = track.size();
    bool compared = false;
    size_t taped = 0;
    Entity measured;
    Vec3 last_at;
    double since_measure = 0, since_clear = 0;
    int cleared = 0;
    float to_end = -1;
    Ahead stand;
    for (;; pause(0)) {
        seconds += frame_time, since_add += frame_time;
        since_scan += frame_time, since_look += frame_time, since_note += frame_time;
        if (!ready) {
            at_stand = false, prompt.clear(), stand = {};
            scheduled::forget();
            continue;
        }
        player = entity(PLAYER_PED_ID, {});
        if (!exists(player))
            continue;
        const Entity riding = entity(GET_VEHICLE_PED_IS_USING, {player.a, player.b, 0});
        if (ours && !exists(ours)) {
            logf("our train is gone, script %08x that owned it %s", owner.script,
                 peek<uint32_t>(owner.at + 0x1C) == owner.script ? "is still there" : "ended");
            say("your train is gone");
            ours = {};
            held = false;
        }
        if (usable && since_scan > 1) {
            since_scan = 0;
            scan();
            if (junctions.empty())
                read_junctions();
        }
        if (since_note > 30 && track.size() != noted) {
            since_note = 0;
            noted = track.size();
            const Vec3 at = coords(player);
            logf("%zu points known, player at %.0f %.0f", noted, double(at.x), double(at.y));
        }
        if (!compared && usable)  // are the places in the switch table those of the points?
            for (const auto &[id, j] : junctions)
                if (const auto p = track.find(id); p != track.end()) {
                    compared = true;
                    logf("switches: %08x is at %.1f %.1f, the table says %.1f %.1f, %zu links", id, double(p->second.at.x),
                         double(p->second.at.y), double(j.at.x), double(j.at.y), p->second.next.size());
                    break;
                }

        // Whatever is on the rails: the vehicle the player is in, else our train, else the player.
        const Vec3 here = coords(player);
        const bool near_ours = ours && length(coords(ours) - here) < 600;
        const Entity subject = riding ? riding : near_ours ? ours : player;
        if (since_look > .2) {
            since_look = 0;
            const Vec3 at = coords(subject), nose = facing(subject);
            const bool on_rails = !(subject == player) && is_train(subject);
            if (on_rails) {
                if (!(subject == measured)) {
                    measured = subject, tail = 15, nose_side = 0, since_measure = 1e9, going = 0, last_at = at;
                    behind = false, further = 0;
                }
                if ((since_measure += .2) > 1)
                    since_measure = 0, measure(subject);
                // Once it starts the other way, that way is the one to look.
                const float moved_by = dot(at - last_at, nose);
                last_at = at;
                if (const int now = std::fabs(moved_by) > 20 ? 0 : moved_by > .1f ? 1 : moved_by < -.1f ? -1 : 0; now && now != going) {
                    going = now;
                    if (behind != (now < 0))
                        further = 0;
                    behind = now < 0;
                }
            } else {
                measured = {};
            }
            const Vec3 back{-nose.x, -nose.y, 0};
            spot = on_rails ? spot_of(subject, at, behind ? back : nose) : closest(at, subject == player ? spawn_way() : nose);
            to_end = -1;
            if (spot.aside < 60) {
                const float under = on_rails ? behind ? tail : nose_side : 0;
                const float least = on_rails ? under + 12 : 0;
                ahead = look_ahead(spot, 1500, under, least, further);
                if (further) {  // the train passes the ones before it, so it comes closer
                    int n = 0;
                    Ahead a = look_ahead(spot, 1500, under, least, n);
                    while (n < further && a.junction != none && a.junction != chosen_switch)
                        a = look_ahead(spot, 1500, under, least, ++n);
                    if (n < further && a.junction == chosen_switch)
                        further = n, ahead = std::move(a);
                    else if (ahead.junction == none)
                        further = 0, ahead = look_ahead(spot, 1500, under, least);
                }
                chosen_switch = ahead.junction;
                if (under) {  // from the last car on
                    ahead.to_switch -= under;
                    if (ahead.to_end >= 0)
                        ahead.to_end = std::max(0.f, ahead.to_end - under);
                }
                if (subject == ours && held) {
                    // On some trains a speed above zero goes the way the last car faces, so what it really does counts.
                    const bool backs = speed != 0 ? (going ? going < 0 : speed < 0) : target < 0;
                    to_end = ahead.to_end;
                    if (backs != behind) {
                        to_end = look_ahead(closest(at, backs ? back : nose), 1500).to_end;
                        if (to_end >= 0)
                            to_end = std::max(0.f, to_end - (backs ? tail : nose_side));
                    }
                }
            } else {
                spot = {};
                ahead = {};
            }
            Ahead kept;
            if (wish.junction != none && wish.junction != ahead.junction && spot.aside < 60)
                for (int n = 0; n < 4; ++n)
                    if (kept = look_ahead(spot, 1500, on_rails ? behind ? tail : nose_side : 0, on_rails ? 12 : 0, n); kept.junction == wish.junction || kept.junction == none)
                        break;
            find_held();
            keep_switch(kept.junction != none ? kept : ahead);
            if (usable && on_rails)
                go_across(ahead);
            const Entity on = riding && is_train(riding) ? riding : ours;
            {
                const depot::Id told = driven_now;
                rail_signals::driven_train = told.a || told.b ? Entity{told.a, told.b} : held ? ours : Entity{};
            }
            rail_signals::frame(here);
            scheduled::frame(here, all_on || !chosen_on.empty());
            tend_track(on);
            join_fresh(on);
            if (usable)
                find_car_tracks();
            now_ = seconds;
            if (const Entity mine = riding && is_train(riding) ? riding : ours) {
                add_to(used_cars, consist_of(mine).cars);
            }
            if (usable) {
                cleared += clear_parked(at);
                if ((since_watch += .2) > 1) {
                    since_watch = 0;
                    watch_hidden();
                    keep_removed(here);
                    tend_far(here);
                }
                look_inside_all(here);
                if (far_soon)
                    far_soon = false, tend_far(here);
            }
            if (cleared && (since_clear += .2) > 2) {
                say("hid " + std::to_string(cleared) + (cleared == 1 ? " parked car that stood" : " parked cars that stood") +
                    " on or beside your track, or on a section for no cars");
                cleared = 0, since_clear = 0;
            }
            if ((since_yield += .2) > 1) {
                since_yield = 0;
                yield_track(on);
            }
            stand = {};
            if (usable && !riding && !ask(GET_ENTITY_COLLISION_DISABLED, {player.a, player.b}) &&
                !ask(IS_ENTITY_IN_AIR, {player.a, player.b}) && !ask(IS_ENTITY_FROZEN, {player.a, player.b}))
                stand = stand_at(here);
            at_stand = stand.junction != none;
            up_next = ahead;
            prompt = at_stand ? "Change this switch. Now it goes " + way_of(stand) : std::string();
            office::look(here.x, here.y, !riding);
            if (office::here && !at_stand && !menu)
                prompt = "Driver's office";
            if (menu && page == OFFICE)
                office::refresh();
            draw_map(here, at_stand ? stand : ahead, spot);
            char text[160];
            if (ahead.junction != none) {
                const std::string which = (further ? std::to_string(further + 1) + (further == 1 ? "nd " : further == 2 ? "rd " : "th ") : std::string()) +
                                          (on_rails && behind ? "behind" : "ahead");
                snprintf(text, sizeof text, "Switch < %s > %.0f m: %s", which.c_str(), double(ahead.to_switch),
                         ahead.join >= 0 && !is_own(joins[size_t(ahead.join)].at) ? (joins[size_t(ahead.join)].want ? "OWN TRACK" : "MAIN LINE") : ahead.left ? "LEFT" : "RIGHT");
                label[SWITCH] = text;
            } else {
                label[SWITCH] = std::string("Switch < ") + (on_rails && behind ? "behind" : "ahead") + " > none";
            }
            line[0] = spot.back == none ? "no track close by" : ahead.junction == none ? (on_rails && behind ? "no switch behind" : "no switch ahead") : label[SWITCH];
            line[1].clear();
            if (ahead.to_end >= 0) {
                snprintf(text, sizeof text, "track ends in %.0f m", double(ahead.to_end));
                line[1] = text;
            }
            line[2].clear();
            float best = 1e9f;
            for (const auto &[id, j] : junctions)
                if (const float d = flat(j.at - here); d < best && flat(j.at) > 1) {
                    best = d;
                    snprintf(text, sizeof text, "closest switch: %.1f km %s", double(d) / 1000, compass(j.at - here));
                    line[2] = text;
                }
            label[SPAWN] = "Spawn train here";
            label[KIND] = kinds.empty() ? "Train: none found" : "Train: < " + kinds[size_t(chosen)].label + " >" + (career::allowed(rank_of(kinds[size_t(chosen)])) ? "" : " locked");
            const Spot side = riding ? Spot{} : closest(here, spawn_way());
            label[FACE] = riding ? "Train faces: get out first" : side.aside > 60 ? "Train faces: no track here" : std::string("Train faces: < ") + compass(side.way) + " >";
            if (held) {
                snprintf(text, sizeof text, "Speed: < %.0f km/h > now %.0f", double(target) * 3.6, double(speed) * 3.6);
                label[SPEED] = text;
            } else {
                label[SPEED] = ours ? "Speed: < not set here >" : "Speed: no train yet";
            }
            label[NODE] = "Place a node (" + std::to_string(tape.points.size()) + (tape.points.empty() ? ")" : ", " + editor::placed_length() + ")");
            label[NODES] = std::string("Place nodes as I drive: ") + (tape.on ? "ON" : "OFF");
            label[UNDO] = "Remove the last node";
            label[CLEAR] = "Remove the rail car in front of me";
            label[UNCLEAR] = "Bring back the last car (" + std::to_string(removed.size()) + " removed)";
            label[LAY] = "Turn these nodes into track";
            label[FRESH] = "Start a new line of nodes";
            label[TRACK] = all_on ? "Own track: ON, " + std::to_string(lines_done()) + " of " + std::to_string(saved.size()) + " loaded"
                                  : std::string("Own track: ") + (own_lines.empty() && chosen_on.empty() ? "OFF" : "only what you chose");
            label[LINE] = line_number ? "One line: < my-track-" + std::to_string(line_number) + " > " +
                                            (line_is_on(line_number) ? "ON" : line_is_wanted(line_number) ? "ON, far off" : "OFF")
                                      : "One line: no nodes yet";
            float away_ = 0;
            const std::vector<Entity> mine_ = closest_spawned(here, away_);
            label[DELETE] = mine_.empty() ? "Delete my train: none here"
                                          : "Delete my train (" + std::to_string(mine_.size()) + (mine_.size() == 1 ? " car, " : " cars, ") + std::to_string(int(away_)) + " m)";
            const Section *const marked = section_at(here, 4);
            label[MARK] = std::string(mark_from.back == none ? "Mark track: < " : "End it here: < ") + mode_name[mark_mode] + " >";
            label[AUTO] = find_tracks_label();
            label[UNMARK] = mark_from.back != none ? "Remove a section: drop the one begun"
                            : marked ? "Remove section " + (marked->found ? "found automatically" : std::to_string(marked->number)) + ": " + mode_name[marked->mode]
                                     : "Remove a section: none here (" + std::to_string(sections.size() - count_found()) + ")";
            label[TIMETABLE] = scheduled::row(all_on || !chosen_on.empty());
            label[MAP] = std::string("Map: ") + (shown ? "ON" : "OFF");
            label[WORLD] = std::string("Show track nodes in the world: ") + (show_nodes ? "ON" : "OFF");
            label[SERVICE] = seconds - service_at < 1 ? service_says : "Out of service: drive a passenger train first";
            label[TO_TRAINS] = "Trains";
            label[TO_SAVES] = "Saved trains";
            label[SLOT] = "Save: < " + (slot ? std::to_string(slot) : std::string("before the last load")) + (slot_holds.empty() ? "" : ", " + slot_holds) + " >";
            label[STORE] = "Save my trains and cars here";
            label[RECALL] = "Load this save" + (slot_when.empty() ? "" : ", " + slot_when);
            label[CLEAR_ALL] = "Take all my trains and cars away";
            label[TO_LINES] = "Own track and nodes";
            label[TO_EDITOR] = "Track editor";
            label[TO_CARS] = "Rail cars";
            label[TO_VIEW] = "View";
            label[OBJECTS] = "Place objects";
            label[TO_CONTROLS] = "Controls";
            label[PLAY] = std::string("Mode: < ") + (play == SANDBOX ? "sandbox" : "career") + " >";
            label[TO_OFFICE] = "Driver's office";
            label[TO_SEAT] = "Your seat";
            const bool seated = seconds - seat_at < 1;
            const auto moved_by = [&](float metres) {
                snprintf(text, sizeof text, seat_now.metric ? "%+.0f cm" : "%+.0f in", double(metres) * (seat_now.metric ? 100 : 39.37));
                return !seated ? std::string("while you drive") : std::fabs(metres) < .01f ? std::string("< as it was >") : "< " + std::string(text) + " >";
            };
            label[SEAT_UP] = "Higher / lower: " + moved_by(seat_now.up);
            label[SEAT_AHEAD] = "Forward / back: " + moved_by(seat_now.ahead);
            label[SEAT_SIDE] = "Left / right: " + moved_by(seat_now.side);
            label[SEAT_TURN] = std::string("Face the other way: ") + (!seated ? "while you drive" : seat_now.turned ? "ON" : "OFF");
            label[SEAT_OWN] = std::string("Seat: ") + (!seated ? "while you drive" : seat_now.own ? "< adjustable >" : "< the game's own >");
            label[SEAT_RESET] = "Put the seat back";
            label[RANK] = office::rank_row();
            label[DUTY] = office::timetable_row();
            label[UNIFORM] = office::uniform_row();
            label[SAVE_UNIFORM] = "Save my clothes as uniform";
            label[OFFICE_HERE] = "Move the office here";
            label[BACK] = "Back";
        }

        const auto chose = [&](Item i) {
            const bool yes = pressed[i].exchange(0) > 0;
            if (yes)
                since_look = 1e9;  // show it at once
            return yes;
        };
        const auto moved = [&](Item i) {
            const int by = turned[i].exchange(0);
            if (by)
                since_look = 1e9;
            return by;
        };
        const Vec3 rail = coords(riding ? riding : player);
        {
            const Entity on = riding && is_train(riding) ? riding : ours;
            if (const int i = editor_pressed.exchange(-1); i >= 0)
                editor::press(i, here, on);
            const int row = page == EDITOR ? int(at_row[EDITOR]) : -1;
            if (const int by = editor_turned.exchange(0); by && row >= 0 && row < editor::ROWS)
                editor::turn(row, by);
            if (menu && page == EDITOR)
                editor_rows = editor::rows();
            const bool anew = editor::frame(here, rail, riding, on);
            nodes_in_world(here);
            if (anew) {
                ahead = {};
                continue;
            }
        }
        if (tape.on)
            place_node(rail, 5);
        if (chose(NODE) && !place_node(rail, .5f))
            say("there is a node here already. Move on a little first", 4000);
        if (chose(NODES))
            tape.on = !tape.on;
        if (chose(UNDO))
            remove_node();
        if (chose(CLEAR))
            remove_ahead(here, facing(riding ? riding : player), riding);
        if (chose(UNCLEAR))
            bring_back();
        if (const int by = moved(MARK))
            mark_mode = Mode(((int(mark_mode) + by) % MODES + MODES) % MODES);
        if (chose(MARK))
            mark_section(here);
        if (chose(UNMARK))
            unmark_section(here);
        if (chose(FRESH)) {
            if (!tape.points.empty())
                say(std::to_string(tape.points.size()) + " nodes are saved in " + tape.name);
            tape.points.clear();
            tape.on = false;
            find_saved();
        }
        if (!line_number)
            line_number = other_line(200, -1) % 200;  // the newest
        if (tape.points.size() != taped) {
            taped = tape.points.size();
            if (taped >= 4)
                line_number = tape.number;
        }
        if (const int by = moved(LINE))
            line_number = other_line(line_number, by > 0 ? 1 : -1);
        moved(TRACK);
        // From nodes to track in one step. If they cannot be track yet, the line stays open for more nodes.
        const auto lay = [&](int number) {
            if (!build_track(number))
                return false;
            drop(left_out, number);
            line_number = number;
            if (!tape.points.empty() && tape.number == number) {
                tape.points.clear();
                tape.on = false;
                taped = 0;
            }
            return true;
        };
        if (chose(PLAY) + moved(PLAY))
            play_asked = play == SANDBOX ? CAREER : SANDBOX;
        const bool starts = mode_starts();
        const bool lay_now = chose(LAY), turn_all = chose(TRACK) || (starts && !all_on), turn_line = chose(LINE);
        // Before own track goes out, what the player left on it is put away and remembered. Not the train they are in. False if
        // the track has to stay for now.
        const auto cars_put_away = [&] {
            const Entity in = riding && is_train(riding) ? riding : Entity{};
            if (!keeps || std::any_of(own_lines.begin(), own_lines.end(), [&](const auto &l) { return in && in_use(l->number, in); }))
                return true;
            if (order)
                return say("cars are on their way to you. Try again in a moment"), false;
            putting_away = true;
            for (int i = 0; i < 150 && putting_away && ready; ++i)
                pause(100);
            if (std::exchange(putting_away, false))
                logf("own track: the cars on it were not put away in time");
            return ready;
        };
        if (lay_now) {
            if (tape.points.size() < 4) {
                say("place at least 4 nodes first. For nodes from before, use Own track");
            } else if (lay(tape.number)) {
                all_on = true;
                find_saved();
            } else if (waits) {  // it is on, and becomes track once the game has some loaded
                drop(left_out, tape.number);
                line_number = tape.number;
                tape.points.clear();
                tape.on = false;
                taped = 0;
                all_on = true;
                find_saved();
            }
        } else if (turn_all && !all_on) {
            if (!usable) {
                say("this is not game version 1.0.2.1, or a step failed, so own track is off");
            } else {
                left_out.clear(), chosen_on.clear();
                find_saved();
                all_on = !saved.empty();
                add_loaded(rail);
                say(saved.empty() ? "there are no lines of 4 nodes or more yet"
                                  : "own track is on for " + lines_text(saved.size()) +
                                        (lines_done() >= saved.size() ? std::string()
                                                                      : ". " + std::to_string(lines_done()) + " loaded now. The rest join by themselves on your way there"),
                    12000);
            }
        } else if (turn_all) {
            if (!cars_put_away())
                continue;
            const Entity on_track = riding && is_train(riding) ? riding : exists(ours) ? ours : Entity{};
            if (std::any_of(own_lines.begin(), own_lines.end(), [&](const auto &l) { return in_use(l->number, on_track); })) {
                say("a train is on your track, or about to be. Drive it back onto the main line first");
            } else {
                all_on = false;
                chosen_on.clear();
                while (!own_lines.empty())
                    remove_line(own_lines.back()->number);
                say("all your track is out again");
            }
        } else if (turn_line) {
            if (line_is_on(line_number) && !cars_put_away())
                continue;
            const Entity on_track = riding && is_train(riding) ? riding : exists(ours) ? ours : Entity{};
            if (in_use(line_number, on_track)) {
                say("a train is on your track, or about to be. Drive it back onto the main line first");
            } else if (line_is_wanted(line_number) || line_is_on(line_number)) {
                if (line_is_on(line_number))
                    remove_line(line_number);
                drop(chosen_on, line_number);
                left_out.push_back(line_number);
                say("your track is out again");
            } else if (line_number) {
                find_saved();
                const auto l = std::find_if(saved.begin(), saved.end(), [](const Saved &l_) { return l_.number == line_number; });
                if (l != saved.end() && usable && !line_is_known(*l, rail)) {
                    drop(left_out, line_number), chosen_on.push_back(line_number);
                    say("my-track-" + std::to_string(line_number) + " is on. The game has not loaded that area yet, so it joins by itself on your way there", 12000);
                } else if (lay(line_number)) {
                    chosen_on.push_back(line_number);
                }
            }
        } else if ((all_on || !chosen_on.empty()) && since_add > .5) {
            since_add = 0;
            if ((since_laid += .5) >= 2)
                since_laid = 0, look_for_laid(riding && is_train(riding) ? riding : exists(ours) ? ours : Entity{});
            if (const int added = add_loaded(rail)) {
                say(added == 1 ? "my-track-" + std::to_string(own_lines.back()->number) + " is track now"
                               : std::to_string(added) + " more of your lines are track now");
                ahead = {};
                continue;
            }
        }
        if (lay_now || turn_all || turn_line) {
            ahead = {};  // the switches have changed
            continue;
        }
        const int kind_by = moved(KIND) + chose(KIND), many = int(kinds.size());
        if (kind_by && many)
            chosen = ((chosen + kind_by) % many + many) % many;
        if (const int by = moved(SLOT))
            slot = (slot + by + depot::save_slots + 1) % (depot::save_slots + 1), slot_holds.clear(), slot_when.clear();
        chose(SLOT), moved(STORE), moved(RECALL), moved(CLEAR_ALL);
        for (const auto &[item, what] : {std::pair{STORE, depot::Saves::SAVE}, {RECALL, depot::Saves::LOAD}, {CLEAR_ALL, depot::Saves::CLEAR}})
            if (chose(item))
                saves_wanted = what;
        moved(DELETE);
        if (chose(DELETE)) {
            delete_train(here);
            ahead = {}, measured = {};
            continue;
        }
        if (chose(AUTO))
            turn_find_tracks();
        moved(AUTO);
        if (chose(MAP) + moved(MAP))
            shown = !shown, save_view();
        if (chose(WORLD) + moved(WORLD))
            show_nodes = !show_nodes, save_view();
        if (chose(TIMETABLE) + moved(TIMETABLE)) {
            scheduled::wanted = !scheduled::wanted;
            say(scheduled::wanted ? all_on || !chosen_on.empty() ? "trains now run on a timetable. The closest ones appear about half a mile away" : "turn on Own track as well, then trains run on a timetable"
                                  : "the timetable is off, and its trains go", 9000);
        }
        {
            const int up = moved(SEAT_UP), ahead_ = moved(SEAT_AHEAD), side = moved(SEAT_SIDE), turn_ = moved(SEAT_TURN), own = moved(SEAT_OWN);
            const bool turns = chose(SEAT_TURN) || turn_, swaps = chose(SEAT_OWN) || own, resets = chose(SEAT_RESET);
            moved(SEAT_RESET), chose(SEAT_UP), chose(SEAT_AHEAD), chose(SEAT_SIDE);
            if (up || ahead_ || side || turns || swaps || resets) {
                if (seconds - seat_at < 1)
                    seat_ask.up += up, seat_ask.ahead += ahead_, seat_ask.side += side, seat_ask.turn ^= turns, seat_ask.swap ^= swaps, seat_ask.reset |= resets;
                else
                    say("take the driver's seat of a train first, with the menu closed");
            }
        }
        if (office::opened.exchange(false)) {
            at_row[OFFICE] = 0, page = OFFICE, menu = true;
            since_look = 1e9;
        }
        if (const int by = moved(DUTY))
            office::turn(office::chosen, by, int(office::offers.size()));
        if (const int by = moved(UNIFORM))
            office::turn(office::uniform, by, office::uniform_count);
        if (chose(DUTY))
            say(office::press_timetable(), 9000);
        if (chose(UNIFORM))
            say(office::press_uniform());
        if (chose(SAVE_UNIFORM))
            say(office::press_save(!riding));
        moved(SAVE_UNIFORM);
        if (chose(OFFICE_HERE))
            say(office::press_place(here.x, here.y, !riding));
        moved(RANK), chose(RANK), moved(OFFICE_HERE);
        moved(OBJECTS);
        if (chose(OBJECTS)) {
            menu = false;
            placer::open(!usable                        ? "This is not game version 1.0.2.1, or a step failed, so the placer is off"
                         : driven_now.a || driven_now.b ? "Hand the train back first"
                         : editor::on()                 ? "Turn off Edit track first, in the track editor"
                                                        : nullptr);
        }
        if (chose(FACE) + moved(FACE))
            other_way = !other_way;
        if (const int by = moved(SWITCH)) {
            // Right goes to the next one further on, left comes back, and before the first is the one on the other side.
            if (!(subject == player) && is_train(subject)) {
                const float least = (behind ? tail : nose_side) + 12;
                chosen_switch = none;
                const bool more = by > 0 && further < 8 && spot.back != none && look_ahead(spot, 1500, least - 12, least, further + 1).junction != none;
                if (more)
                    ++further;
                else if (by < 0 && further)
                    --further;
                else
                    behind = !behind, further = 0;
            }
            else {
                say("this looks along the train once you have one");
            }
            continue;  // look first
        }
        in_cab = riding && seconds - guided_at < 1 && ahead.junction != none && !at_stand;
        if (thrown.exchange(0) && in_cab)
            throw_ahead(ahead);
        if (pulled.exchange(0) && stand.junction != none) {
            pull(stand, here, facing(player));
            since_look = 1e9;
        }
        if (chose(SWITCH))
            throw_ahead(ahead);
        if (Order *const o = order) {
            for_job = true;
            spawn(o);
            for_job = false;
            order = nullptr;
            continue;
        }
        if (chose(SPAWN)) {
            if (riding)
                say("get out first and stand next to the track");
            else if (size_t(chosen) < kinds.size() && !career::allowed(rank_of(kinds[size_t(chosen)])))
                say(career::why_not(rank_of(kinds[size_t(chosen)])), 9000);
            else
                spawn();
            for (auto &p : pressed)
                p = 0;  // whatever was pressed while it loaded
            continue;
        }
        const int more = moved(SPEED);
        chose(SPEED);
        if (!ours)
            continue;
        if (held && riding && is_train(riding)) {
            held = false;
            go_to(MAIN, SWITCH);  // the one to have ready while driving
            logf("the player is in a train, letting go of the speed at %.1f", double(speed));
            say("you are on board, so the menu no longer sets the speed");
        }
        if (more && !(riding && is_train(riding))) {
            held = true;
            target = std::clamp(target + 2.f * float(more), -6.f, 20.f);
            logf("speed: asked for %.0f m/s", double(target));
        }
        if (!held)
            continue;
        float goal = target;
        if (to_end >= 0 && subject == ours)  // stop before the end of the track, whichever way
            goal = std::copysign(std::min(std::fabs(goal), std::sqrt(std::max(0.f, 1.2f * (to_end - 25)))), goal);
        const float step = float((std::fabs(goal) < std::fabs(speed) ? 1.5 : .8) * frame_time);
        speed += std::clamp(goal - speed, -step, step);
        call(SET_TRAIN_CRUISE_SPEED, {ours.a, ours.b, pengvin::cell(speed)});
        if (!call(SET_TRAIN_SPEED, {ours.a, ours.b, pengvin::cell(speed)})) {
            logf("the game refused the speed");
            held = false;
        }
        // Does it do what it is told?
        check.since += frame_time;
        if (check.since >= 2) {
            const Vec3 at = coords(ours);
            const float gone = length(at - check.from);
            if (speed != 0 || gone > .5f)
                logf("speed: set to %.1f, the train does %.1f, moved %.1f m in %.1f s, now at %.0f %.0f", double(speed),
                     double(number(GET_ENTITY_SPEED, ours)), double(gone), check.since, double(at.x), double(at.y));
            check.stuck = std::fabs(speed) > 1 && gone < .2f ? check.stuck + check.since : 0;
            check.from = at;
            check.since = 0;
            if (check.stuck > 5 && !check.told) {
                check.told = true;
                say("the train is not moving. OffTheRails.log says more", 10000);
            }
        }
    }
}

void draw() {
    const bool open = menu;
    if (!begun || !ready)
        return;
    editor::draw();
    ui::prompt("E", prompt, false);
    if (open && page == OFFICE)
        rows_on(OFFICE)[size_t(at_row[OFFICE])] == DUTY ? ui::list("Timetables and jobs", office::timetables()) : ui::list("Ranks", office::board());
    ui::Menu m;
    m.open = open, m.map = shown;
    const Page now = Page(int(page));
    const std::vector<Item> &rows = rows_on(now);
    m.title = sheets[now].name;
    if (now == EDITOR)
        m.rows = editor_rows;
    for (Item i : rows)
        m.rows.push_back(page_of(i) != MAIN ? label[i] + "  >" : label[i]);
    m.chosen = std::min(int(at_row[now]), int(m.rows.size()) - 1);  // the page can have become shorter
    // Below the rows: how far the track goes, on the first page, and the keys.
    const std::string hint = by_pad ? "D-pad, " + depot::pad_text("A") + ". " + depot::pad_text("B") + (now == MAIN ? " closes" : " goes back")
                             : now == MAIN ? "Arrows, Enter. " + depot::key_text(depot::key(), "F12") + " closes"
                                           : "Arrows, Enter. Backspace goes back";
    if (open)
        m.notes = now == MAIN ? std::vector<std::string>{line[1], line[2], hint}
                  : now == TRAINS && play == CAREER ? std::vector<std::string>{"Career: your trains come with a job from the driver's office", hint}
                                                    : std::vector<std::string>{hint};
    else if (shown)
        m.notes = {line[0], line[1], line[2]};
    m.notes.erase(std::remove(m.notes.begin(), m.notes.end(), std::string()), m.notes.end());
    if (said_left > 0) {
        said_left -= frame_time;
        m.said = said;
    }
    if (shown)
        for (const Mark &k : marks)
            m.dots.push_back({k.x / map_reach, k.y / map_reach, k.size, k.colour});
    ui::menu(m);
}

// The menu's keys: the arrows and Enter, or 8 2 4 6 5 on the number pad.
bool take_key(uint8_t vk, bool down, uint8_t modifiers) {
    static std::atomic<bool> holding{false};  // a held Enter counts once
    const bool is_enter = vk == PENGVIN_VK_RETURN || vk == PENGVIN_VK_NUMPAD5;
    const bool again = is_enter && holding.exchange(down);
    if (editor::key(vk, down, modifiers))
        return true;
    if (office::key(vk, down, modifiers, !ready || menu || at_stand || in_cab || world::behind))
        return true;
    if (vk == PENGVIN_VK_E) {  // the game's own key for this kind of thing: only taken from it next to a switch
        static std::atomic<bool> took{false};
        if (!down)
            return took.exchange(false);
        if (!(at_stand || in_cab) || !ready || modifiers || world::behind)
            return took;
        if (!took.exchange(true))
            ++(at_stand ? pulled : thrown);
        return true;
    }
    if (!menu || !ready || modifiers || world::behind)
        return false;
    int up = 0, side = 0;
    bool enter = false, back = false;
    switch (vk) {
    case PENGVIN_VK_UP: case PENGVIN_VK_NUMPAD8: up = -1; break;
    case PENGVIN_VK_DOWN: case PENGVIN_VK_NUMPAD2: up = 1; break;
    case PENGVIN_VK_LEFT: case PENGVIN_VK_NUMPAD4: side = -1; break;
    case PENGVIN_VK_RIGHT: case PENGVIN_VK_NUMPAD6: side = 1; break;
    case PENGVIN_VK_RETURN: case PENGVIN_VK_NUMPAD5: enter = true; break;
    case PENGVIN_VK_BACK: back = true; break;
    default: return false;
    }
    if (!down)
        return true;
    const Page now = Page(int(page));
    const std::vector<Item> &rows = rows_on(now);
    const int first = now == EDITOR ? editor_row_count : 0, many = first + int(rows.size()), at = std::min(int(at_row[now]), many - 1);
    const Item i = at < first ? ITEMS : rows[size_t(at - first)];  // ITEMS: one of the editor's
    if (up)
        at_row[now] = (at + up + many) % many;
    else if (back || (enter && !again && i == BACK))
        page = now == SAVES ? TRAINS : MAIN;
    else if (i == ITEMS && enter && !again)
        editor_pressed = at;
    else if (i == ITEMS)
        editor_turned += side;
    else if (page_of(i) != MAIN && ((enter && !again) || side > 0))
        at_row[page_of(i)] = 0, page = page_of(i);
    else if (side)
        turned[i] += side;
    else if (enter && !again)
        ++pressed[i];
    return true;
}
bool on_key(uintptr_t, uint8_t vk, bool down, uint16_t, uint8_t modifiers) {
    if (down)
        by_pad = false;
    if (placer::key(vk, down, modifiers))
        return true;
    return take_key(vk, down, modifiers);
}

// The same on a controller: the D-pad, A and B. Gives the buttons that the game is not to see. The launcher's own combinations,
// ours to open the menu too, still work, as it looks at the buttons by itself.
uint32_t on_pad(uint32_t slot, bool connected, const pengvin_pad_t *pad) {
    using Clock = std::chrono::steady_clock;
    struct Held {
        uint32_t was = 0, taken = 0, repeats = 0;
        Clock::time_point next;
    };
    static Held pads[8];
    if (slot >= std::size(pads))
        return 0;
    Held &h = pads[slot];
    const uint32_t now = connected && pad ? pad->buttons : 0, fresh = now & ~h.was;
    h.was = now;
    h.taken &= now;  // a button that was the menu's stays so until it is let go, also when it closed the menu
    if (fresh || (connected && pad && std::max(pad->left_trigger, pad->right_trigger) > .3f))
        by_pad = true;
    h.repeats &= now;
    if (!menu || !ready || world::behind)
        return h.repeats = 0, h.taken;
    if (fresh & (PENGVIN_PAD_MENU | PENGVIN_PAD_VIEW))  // to the game's own pause menu or map, which needs these buttons
        menu = false;
    if (now & ~PENGVIN_PAD_NAV_MASK)  // part of a combination, such as Y and the D-pad
        return h.repeats = 0, h.taken;
    h.taken |= now;
    const auto press = [](uint8_t vk) { take_key(vk, true, 0), take_key(vk, false, 0); };
    static constexpr struct {
        uint32_t button;
        uint8_t vk;
    } moves[] = {{PENGVIN_PAD_DPAD_UP, PENGVIN_VK_UP}, {PENGVIN_PAD_DPAD_DOWN, PENGVIN_VK_DOWN},
                 {PENGVIN_PAD_DPAD_LEFT, PENGVIN_VK_LEFT}, {PENGVIN_PAD_DPAD_RIGHT, PENGVIN_VK_RIGHT}};
    const auto time = Clock::now();
    for (const auto &m : moves)
        if (fresh & m.button) {
            press(m.vk);
            h.repeats = m.button, h.next = time + std::chrono::milliseconds(400);
        } else if ((h.repeats & m.button) && time >= h.next) {
            press(m.vk);
            h.next = time + std::chrono::milliseconds(110);
        }
    if (fresh & PENGVIN_PAD_A)
        press(PENGVIN_VK_RETURN);
    else if (fresh & PENGVIN_PAD_B) {
        if (editor::naming)
            press(PENGVIN_VK_ESCAPE);
        else if (page == MAIN)
            menu = false;
        else
            press(PENGVIN_VK_BACK);
    }
    return h.taken;
}

void run_safely(uintptr_t) try {
    run(0);
} catch (...) {
    hide_track();
    logf("the script ended with an uncaught C++ exception");
}

}  // namespace

namespace depot {

void tick(double dt, bool player_ready) {
    static const bool offered = (scheduled::offer_duties(), true);
    (void)offered;
    frame_time = std::isfinite(dt) && dt > 0 ? std::min(dt, .1) : 0;
    ready = player_ready;
    if (!ready)
        hide_track();
    if (ready && !begun) {
        const auto &fibers = pengvin::host->fibers;
        begun = fibers.spawn(fibers.ctx, run_safely, 0) != 0;
    }
    draw();
}

void shutdown() { hide_track(); }

// A place that far along a path, and the way it goes there. The end of the path if it is shorter.
static OnTrack at_metres(const std::vector<Vec3> &path, float metres) {
    float gone = 0;
    for (size_t i = 1; i < path.size(); ++i) {
        const Vec3 d = path[i] - path[i - 1];
        const float size = length(d);
        if (size > .01f && (gone + size >= metres || i + 1 == path.size())) {
            const float t = std::clamp((metres - gone) / size, 0.f, 1.f), flat_size = std::max(flat(d), .01f);
            return {path[i - 1].x + d.x * t, path[i - 1].y + d.y * t, path[i - 1].z + d.z * t, d.x / flat_size, d.y / flat_size};
        }
        gone += size;
    }
    return {};
}
bool along(OnTrack &p, float ahead) {
    if (!usable)
        return false;
    const Spot on = closest({p.x, p.y, p.z}, {p.way_x, p.way_y, 0});
    if (on.aside > 5)
        return false;
    const std::vector<Vec3> path = look_ahead(on, ahead + 1).path;
    if (path.size() < 2)
        return false;
    p = at_metres(path, ahead);
    return true;
}
std::vector<Spot3> route_ahead(const OnTrack &p, float reach) {
    // Where tracks part they lie so close together that the closest one can be the wrong one. So the train stays on the way
    // it was on, as long as it is there.
    static std::vector<uint32_t> before;
    const Vec3 at{p.x, p.y, p.z}, way{p.way_x, p.way_y, 0};
    Spot on;
    for (size_t i = 0; usable && i + 1 < before.size(); ++i) {
        const auto a = track.find(before[i]), b = track.find(before[i + 1]);
        if (a == track.end() || b == track.end())
            continue;
        const Vec3 d = b->second.at - a->second.at;
        const float len = std::max(flat(d), .01f);
        if (dot(d, way) < 0)
            continue;
        const float t = std::clamp(dot(at - a->second.at, d) / (len * len), 0.f, 1.f);
        const Vec3 there{a->second.at.x + d.x * t, a->second.at.y + d.y * t, a->second.at.z + d.z * t};
        if (const float aside = length(at - there); aside < on.aside)
            on = {before[i], before[i + 1], there, {d.x / len, d.y / len, d.z / len}, aside};
    }
    if (usable && (on.front == none || on.aside > 2.5f))
        on = closest(at, way);
    before.clear();
    if (!usable || on.front == none || on.aside > 5)
        return {};
    const Ahead a = look_ahead(on, reach);
    before.push_back(on.back);
    for (uint32_t id : a.ids)
        if (id != none)
            before.push_back(id);
    std::vector<Spot3> path;
    for (const Vec3 &v : a.path)
        path.push_back({v.x, v.y, v.z});
    return path;
}
bool track_between(Spot3 a, Spot3 b) {
    const auto side = [](Vec3 p, Vec3 q, Vec3 r) { return (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x); };
    const Vec3 from{a.x, a.y, a.z}, to{b.x, b.y, b.z};
    for (const auto &[id, p] : track) {
        if (std::fabs(p.at.x - a.x) > 120 || std::fabs(p.at.y - a.y) > 120 || std::fabs(p.at.z - a.z) > 6)
            continue;
        for (uint32_t next : p.next)
            if (const auto o = track.find(next); o != track.end() && side(from, to, p.at) * side(from, to, o->second.at) < 0 &&
                                                 side(p.at, o->second.at, from) * side(p.at, o->second.at, to) < 0)
                return true;
    }
    return false;
}
static std::vector<Vec3> &stops();
float next_stop(OnTrack &p, float train) {
    constexpr float none_there = 1e9f, reach = 900, past = 15;
    if (!usable)
        return none_there;
    const Spot on = closest({p.x, p.y, p.z}, {p.way_x, p.way_y, 0});
    if (on.aside > 5)
        return none_there;
    const std::vector<Vec3> path = look_ahead(on, train + reach).path;
    float gone = 0, best = none_there;
    for (size_t i = 1; i < path.size(); ++i) {
        const Vec3 a = path[i - 1], d = path[i] - a;
        const float size = std::max(flat(d), .01f);
        for (Vec3 s : stops()) {
            const float t = dot(s - a, d) / (size * size);
            if (t < 0 || t > 1 || std::fabs(s.z - a.z) > 4 || std::fabs(cross(d, s - a)) / size > 3.5f)
                continue;
            if (const float at = gone + length(d) * t + train / 2; at - train > -past && at < best)
                best = at;
        }
        gone += length(d);
    }
    if (best >= none_there)
        return none_there;
    p = at_metres(path, best);
    return best - train;
}

// Where a train can go on to, with every switch either way.
static void ways_on(uint32_t back, uint32_t here, std::vector<uint32_t> &on) {
    bool ours_ = false;
    for (const Join &j : joins)
        if (j.at == here) {
            ours_ = true;
            if (back != j.keep) {
                on.push_back(j.keep);
            } else {
                on.push_back(j.own);
                on.push_back(j.main);
            }
        }
    if (ours_)
        return;
    if (const auto j = junctions.find(here); j != junctions.end()) {
        // Of the two ways only those that go on: from the narrow side of a switch the other one is back round its point.
        const auto b = track.find(back);
        for (const Way &w : j->second.ways)
            if (w.from == back && b != track.end())
                for (uint32_t to : w.to)
                    if (const auto n = track.find(to); n != track.end() && (w.across == none || to == w.across) && dot(j->second.at - b->second.at, n->second.at - j->second.at) > 0)
                        on.push_back(to);
        if (!on.empty())
            return;
    }
    const auto p = track.find(here), b = track.find(back);
    if (p == track.end() || b == track.end())
        return;
    const Vec3 in = p->second.at - b->second.at;
    float best = -1;  // never sharply back
    uint32_t next = none;
    for (uint32_t to : p->second.next)
        if (const auto n = track.find(to); to != back && n != track.end()) {
            const Vec3 d = n->second.at - p->second.at;
            if (const float straight = dot(in, d) / std::max(flat(in) * flat(d), .01f); straight > std::max(best, 0.f))
                best = straight, next = to;
        }
    if (next != none)
        on.push_back(next);
}

// Track that no train should be led over, however short the way: the broken bridge south of the yard's river.
static bool barred(route::Place p) {
    constexpr float ax = -1724.9f, ay = 669.8f, dx = -25.8f, dy = -45.6f;
    const float t = std::clamp(((p.x - ax) * dx + (p.y - ay) * dy) / (dx * dx + dy * dy), 0.f, 1.f);
    return std::hypot(ax + dx * t - p.x, ay + dy * t - p.y) < 25;
}

static std::vector<Vec3> &stops() {  // the game's own list of where its trains stop
    static std::vector<Vec3> all;
    static double read_at = -1e9;
    if (seconds - read_at > 10) {
        read_at = seconds;
        all.clear();
        const uintptr_t list = peek<uintptr_t>(peek<uintptr_t>(place(track_data)) + 8), items = list ? peek<uintptr_t>(list) : 0;
        const uint16_t count = items ? peek<uint16_t>(list + 8) : 0;
        for (uint32_t i = 0; i < count && i < 500; ++i) {
            float f[6];
            if (peek(items + i * 0x40, f, sizeof f) && std::hypot(f[4], f[5]) > .5f)  // some have no place
                all.push_back({f[0], f[1], f[2]});
        }
    }
    return all;
}

// The first station on a path, from `skip` metres on, and the metres to it.
static const char *station_on(const std::vector<Vec3> &path, float skip, const std::function<const char *(float, float)> &name, float &far) {
    float gone = 0;
    for (size_t i = 1; i < path.size(); ++i) {
        const Vec3 a = path[i - 1], d = path[i] - a;
        const float size = std::max(flat(d), .01f);
        for (Vec3 s : stops()) {
            const float t = dot(s - a, d) / (size * size);
            if (t < 0 || t > 1 || std::fabs(s.z - a.z) > 4 || std::fabs(cross(d, s - a)) / size > 3.5f || gone + length(d) * t < skip)
                continue;
            if (const char *is = name(s.x, s.y)) {
                far = gone + length(d) * t;
                return is;
            }
        }
        gone += length(d);
    }
    return nullptr;
}

// The track under the train and on either side of it, for its speed limits. Of a train that is not on known track there is none.
static struct {
    std::vector<speed_limits::Point> path;
    float back = 0, nose = 0;  // the ends of the train, in metres along it
    int number = 0;            // another one each time
} limited;
static void find_limited(const Spot &spot, const Ahead &on, float nose, float tail_) {
    struct Known {
        Vec3 at;
        uint32_t id;
    };
    static std::vector<Known> known;  // the last path
    static size_t was_at = 0;         // the point behind the train on it
    // What lies behind is the way it came, not where the switches there lead by now: a limit must not change under the train.
    const auto there = [&](size_t i) {
        const auto p = track.find(known[i].id);
        return p != track.end() && length(p->second.at - known[i].at) < .1f;
    };
    std::vector<Known> gone;  // from the train on backwards
    size_t best = known.size();
    bool turned = false;
    for (size_t i = 0; i + 1 < known.size(); ++i)
        for (const bool other : {false, true})
            if (known[i + size_t(other)].id == spot.back && known[i + size_t(!other)].id == spot.front &&
                (best == known.size() || (i > was_at ? i - was_at : was_at - i) < (best > was_at ? best - was_at : was_at - best)))
                best = i, turned = other;
    const float most = tail_ + speed_limits::behind;
    float here = 0, long_ = 0;
    if (best < known.size()) {
        for (size_t i = best + size_t(turned); i < known.size() && here < most && there(i); turned ? ++i : --i) {  // below zero it is past the end too
            here += gone.empty() ? flat(spot.at - known[i].at) : flat(known[i].at - gone.back().at);
            gone.push_back(known[i]);
        }
    }
    if (here < tail_) {
        Spot round = spot;
        std::swap(round.back, round.front);
        round.way = {-spot.way.x, -spot.way.y, -spot.way.z};
        const Ahead back = look_ahead(round, most);
        gone.clear(), here = 0;
        for (size_t i = 1; i < back.path.size(); ++i)
            here += flat(back.path[i] - back.path[i - 1]), gone.push_back({back.path[i], back.ids[i]});
    }
    // The place of the train itself is left out: only the points of the track count, so a limit does not change as it moves.
    known.assign(gone.rbegin(), gone.rend());
    was_at = known.empty() ? 0 : known.size() - 1;
    for (size_t i = 1; i < on.path.size() && long_ < speed_limits::before; ++i) {
        long_ += flat(on.path[i] - on.path[i - 1]);
        known.push_back({on.path[i], on.ids[i]});
    }
    for (size_t i = 0; i < known.size(); ++i) {
        speed_limits::Point p{known[i].at.x, known[i].at.y};
        if (i && (is_own(known[i].id) || is_own(known[i - 1].id)))
            p.kind = running_lines.count(yards::step(known[i - 1].id, known[i].id)) ? speed_limits::Point::SIDE : speed_limits::Point::YARD;
        limited.path.push_back(p);
    }
    limited.back = here - tail_, limited.nose = here + nose;
}
speed_limits::Now speed_limit(bool metric, float speed_, float brakes) {
    static std::vector<speed_limits::Zone> zones;
    static int of = -1;
    static bool in_metric = false;
    if (of != limited.number || in_metric != metric)
        of = limited.number, in_metric = metric, zones = speed_limits::zones(limited.path, speed_limits::rules(metric));
    return speed_limits::look(zones, limited.back, limited.nose, speed_, brakes);
}

Guide guide(const std::vector<Spot3> &goals, const std::string &goal, const std::function<const char *(float x, float y)> &station) {
    if (Vec3 next; goals.empty())  // the stations of the player's timetable come in its order
        if (std::string name; scheduled::next_station(next, name))
            return guide({{next.x, next.y, next.z}}, name, station);
    static Guide told;
    static double at_ = -1e9, built_at = -1e9;
    static route::Net net;
    static size_t built_of = 0, built_joins = 0;
    static int built_changes = -1;
    static std::vector<Spot3> aimed;
    static std::string to_station;
    static float whole = 0;  // how far it was when the marks were made
    static int ways = 0;
    guided_at = seconds;
    if (seconds - at_ < .25)
        return told;
    at_ = seconds;
    limited.path.clear(), ++limited.number;
    const Entity in = entity(GET_VEHICLE_PED_IS_USING, {player.a, player.b, 0});
    if (!usable || !in || !is_train(in))
        return told = {};
    const Vec3 at = coords(in), nose = facing(in);
    const Vec3 on_way = going < 0 ? Vec3{-nose.x, -nose.y, 0} : nose;
    const Spot spot = spot_of(in, at, on_way);
    if (spot.aside > 6 || spot.front == none)
        return told = {};
    Guide g;
    g.way = told.way, g.marks = std::move(told.marks), g.passed = told.passed;
    const float under = going < 0 ? tail : nose_side;
    const auto place_of = [](Vec3 v) { return route::Place{v.x, v.y, v.z}; };

    // The graph, again when there is more track. That takes some milliseconds, so not for every new point.
    const bool more = track.size() != built_of || changes != built_changes || joins.size() != built_joins;
    bool anew = false;
    if (!goals.empty() && more && (built_changes < 0 || seconds - built_at > (changes != built_changes || joins.size() != built_joins ? 5 : 20))) {
        const auto start = std::chrono::steady_clock::now();
        built_at = seconds, built_of = track.size(), built_changes = changes, built_joins = joins.size();
        net.clear();
        for (const auto &[id, p] : track)
            net.add(id, place_of(p.at), p.next);
        for (const Join &j : joins)
            if (const auto p = track.find(j.at); p != track.end())
                net.add(j.at, place_of(p->second.at), {j.keep, j.main, j.own});
        net.link(ways_on, barred);
        anew = true;
        logf("way: a net of %zu points, made in %.1f ms", net.size(),
             std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    }
    const auto same = [](const std::vector<Spot3> &a, const std::vector<Spot3> &b) {
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](Spot3 p, Spot3 q) { return std::hypot(p.x - q.x, p.y - q.y) < 1; });
    };
    const bool other_goal = !same(goals, aimed);
    if (other_goal || anew) {
        aimed = goals;
        std::vector<route::Place> places;
        for (Spot3 p : goals)
            places.push_back({p.x, p.y, p.z});
        if (!places.empty() && !net.aim(places) && other_goal)
            logf("way: no known track at %s", goal.c_str());
    }

    // What comes up on the way the switches are set.
    const Ahead far_ahead = look_ahead(spot, 20000);
    if (const char *name = station_on(far_ahead.path, under + 5, station, g.station_far))
        g.station = name, g.station_far = std::max(0.f, g.station_far - under);
    if (far_ahead.to_end >= 0)
        g.end_far = std::max(0.f, far_ahead.to_end - under);
    find_limited(spot, far_ahead, under, going < 0 ? nose_side : tail);

    // The way to the goal.
    std::vector<route::Place> line;
    float left = route::unreachable;
    bool backs_in = false;  // the way has a place where the train goes back the other way
    if (!goals.empty()) {
        const float on = net.far(spot.back, spot.front, place_of(spot.at));
        const float round = net.far(spot.front, spot.back, place_of(spot.at));
        g.goal_behind = round + 500 < on;
        left = g.goal_behind ? round : on;
        // A siding that is only reached by backing into it: without that, the way there can be a loop of many kilometres.
        const float turn_on = net.far_turning(spot.back, spot.front, place_of(spot.at)), turn_round = net.far_turning(spot.front, spot.back, place_of(spot.at));
        if (left > 2000 && std::min(turn_on, turn_round) < left / 3) {
            backs_in = true, g.goal_behind = turn_round + 1 < turn_on;
            left = g.goal_behind ? turn_round : turn_on;
            g.goal_far = std::max(0.f, left - (g.goal_behind ? 0 : under));
            line = g.goal_behind ? net.way_turning(spot.front, spot.back) : net.way_turning(spot.back, spot.front);
        } else if (left < route::unreachable) {
            g.goal_far = std::max(0.f, left - (g.goal_behind ? 0 : under));
            line = g.goal_behind ? net.way(spot.front, spot.back) : net.way(spot.back, spot.front);
        }
    } else if (!g.station.empty()) {
        left = g.station_far + under;
        float gone = 0;
        for (size_t i = 0; i < far_ahead.path.size() && gone < left + 10; ++i) {
            line.push_back(place_of(far_ahead.path[i]));
            gone += i ? length(far_ahead.path[i] - far_ahead.path[i - 1]) : 0;
        }
    }
    // The line on the map stays as it is until it leads somewhere else, or the train is off it.
    static float before = 0;
    const std::string leads_to = goals.empty() ? g.station : goal;
    if (left >= route::unreachable || line.size() < 2) {
        if (!g.marks.empty())
            ++ways, g.marks.clear(), g.passed = 0;
        to_station = "?";
    } else if (other_goal || leads_to != to_station || left > before + 300) {
        to_station = leads_to, whole = before = left;
        constexpr size_t most = 48;
        const std::vector<route::Place> marks = route::marks(line, 60, most);
        g.marks.clear(), g.passed = 0, ++ways;
        for (route::Place p : marks)
            g.marks.push_back({p.x, p.y, p.z});
        logf("way: %.0f m to %s, %zu marks", double(left), leads_to.c_str(), g.marks.size());
    } else {
        before = std::min(before, left);
        g.passed = std::min(g.marks.size(), size_t(std::max(0.f, (whole - left) / std::max(whole, 1.f)) * float(g.marks.size())));
    }
    g.way = ways;

    // The next switch, the same one as in the menu.
    const Ahead &next = up_next;
    if (next.junction != none && (behind == (going < 0))) {
        g.switch_far = std::max(0.f, next.to_switch), g.switch_left = next.left;
        g.switch_free = next.to_switch >= 12 && !is_held(next.junction);
        const auto from = track.find(next.junction);
        const float now = net.far(next.junction, next.now, place_of(from->second.at)), other = net.far(next.junction, next.other, place_of(from->second.at));
        const bool counts = !goals.empty() && !backs_in && !g.goal_behind && left > next.to_switch + under + 5;
        g.switch_wrong = counts && other < route::unreachable && now > other + 400;
        if (counts && !g.switch_wrong && now < route::unreachable) {
            g.switch_leads = goal;
        } else {
            Spot there;
            there.back = next.junction, there.front = next.now, there.at = from->second.at, there.aside = 0;
            const Ahead beyond = look_ahead(there, 20000);
            float far = 0;
            const char *name = station_on(beyond.path, 0, station, far);
            if (name && (beyond.to_end < 0 || far < beyond.to_end))
                g.switch_leads = name;
            else if (beyond.to_end >= 0 && beyond.to_end < 3000)
                g.switch_leads = "end of track";
            else if (next.join >= 0 && !is_own(joins[size_t(next.join)].at))
                g.switch_leads = joins[size_t(next.join)].want ? "own track" : "main line";
        }
    }

    // Another train on the way. The game only lists those that are close.
    const std::vector<Entity> mine = consist_of(in).cars;
    float gone = 0;
    std::vector<Vec3> others;
    for (Entity e : vehicles_near())
        if (is_train(e) && !among(mine, e))
            others.push_back(coords(e));
    for (size_t i = 1; i < far_ahead.path.size() && !others.empty() && gone < 600; ++i) {
        const Vec3 a = far_ahead.path[i - 1], d = far_ahead.path[i] - a;
        const float size = std::max(flat(d), .01f);
        for (Vec3 o : others)
            if (const float t = dot(o - a, d) / (size * size); t >= 0 && t <= 1 && std::fabs(o.z - a.z) < 6 && std::fabs(cross(d, o - a)) / size < 2 &&
                gone + length(d) * t > under)
                if (const float gap = std::max(0.f, gone + length(d) * t - under - 10); g.train_far < 0 || gap < g.train_far)
                    g.train_far = gap;
        gone += length(d);
    }
    return told = g;
}

void play_mode(bool in_sandbox) { play = in_sandbox ? SANDBOX : CAREER; }
int mode_asked() { return play_asked.exchange(UNTOLD); }
bool sandbox() { return play == SANDBOX; }
std::vector<std::pair<int, std::vector<std::array<float, 3>>>> locomotive_tracks() {
    std::vector<std::pair<int, std::vector<std::array<float, 3>>>> all;
    for (const Section &q : sections)
        if (q.mode == LOCOMOTIVES && q.points.size() > 1) {
            all.emplace_back(q.number, std::vector<std::array<float, 3>>{});
            for (Vec3 p : q.points)
                all.back().second.push_back({p.x, p.y, p.z});
        }
    return all;
}

bool own_track() { return usable && all_on; }
void driving(Id lead) { driven_now = lead; }
void use_signals(bool yes) { rail_signals::wanted = yes; }
bool look_for_signals(Spot3 &from, float &reach) {
    std::lock_guard<std::mutex> hold(rail_signals::lock);
    if (!rail_signals::wanted || rail_signals::to_look.empty())
        return false;
    const auto [at, wide] = rail_signals::to_look.back();
    rail_signals::to_look.pop_back();
    from = {at.x, at.y, at.z}, reach = wide;
    return true;
}
void objects_seen(const std::vector<Id> &some) {
    std::lock_guard<std::mutex> hold(rail_signals::lock);
    for (Id i : some)
        if (rail_signals::objects.size() < 8000)
            rail_signals::objects.push_back({i.a, i.b});
}
PlaceLook *looking_now = nullptr;  // only for VISE's tick
bool look_for_vehicles(Spot3 &at, float &reach) {
    for (PlaceLook *l : {&spawn_look, &scheduled::look}) {
        std::lock_guard<std::mutex> hold(l->lock);
        if (l->state != PlaceLook::wanted)
            continue;
        looking_now = l, at = {l->at.x, l->at.y, l->at.z}, reach = l->reach;
        return true;
    }
    return false;
}
void vehicles_seen(const std::vector<Id> &some) {
    PlaceLook *const l = std::exchange(looking_now, nullptr);
    if (!l)
        return;
    std::lock_guard<std::mutex> hold(l->lock);
    l->found.clear();
    for (Id i : some)
        l->found.push_back({i.a, i.b});
    l->state = PlaceLook::done;
}
NextSignal next_signal(bool metric) {
    signalling::Next n;
    {
        std::lock_guard<std::mutex> hold(rail_signals::lock);
        n = rail_signals::shown;
    }
    NextSignal s;
    if (n.aspect != signalling::Aspect::none)
        s.far = n.away, s.aspect = int(n.aspect) - 1;
    if (n.why == signalling::Why::drawbridge)
        s.says = n.aspect == signalling::Aspect::stop ? "Drawbridge up: stop" : "Drawbridge ahead";
    else if (n.aspect == signalling::Aspect::stop && !n.signal)
        s.says = "Track taken: stop";
    else if (n.in_loop && n.aspect == signalling::Aspect::stop)
        s.says = "Wait: train passing";
    s.advice = signalling::advice_line(n, metric);
    s.urgent = n.passed || (n.aspect == signalling::Aspect::stop && !n.in_loop);
    return s;
}
std::vector<Id> train_of(Id car) {
    std::vector<Id> ids;
    for (Entity e : consist_of({car.a, car.b}).cars)
        ids.push_back({e.a, e.b});
    return ids;
}
bool remove(const std::vector<Id> &cars) {
    std::vector<Entity> all;
    for (Id c : cars)
        all.push_back({c.a, c.b});
    return wipe(all);
}
bool take_away(const std::vector<Id> &cars) {
    std::vector<Entity> all;
    for (Id c : cars)
        all.push_back({c.a, c.b});
    if (!wipe(all))
        return false;
    if (among(all, ours))
        ours = {}, held = false, speed = target = 0;
    return true;
}
std::vector<TrainKind> train_kinds() {
    std::vector<TrainKind> all;
    for (const Kind &k : kinds)
        all.push_back({k.name, k.cars});
    return all;
}
bool spawned(Id car) { return among(spawned_cars, {car.a, car.b}); }
bool deleted(Id car) { return among(deleted_cars, {car.a, car.b}); }
bool on_track(float x, float y, float z) {
    for (const Vec3 way : {Vec3{0, 1, 0}, Vec3{1, 0, 0}})  // it only looks along the ways that are no more than square to this one
        if (closest({x, y, z}, way).aside < 3)
            return true;
    return false;
}
bool on_own(float x, float y, float z) {
    Spot best;
    for (const Vec3 way : {Vec3{0, 1, 0}, Vec3{1, 0, 0}})
        if (const Spot s = closest({x, y, z}, way); s.aside < best.aside)
            best = s;
    return best.aside < 3 && (is_own(best.back) || is_own(best.front));
}
Id driven() { return driven_now; }
void let_shape(bool yes) { shape_ready = yes; }
bool shape_asked(Shape &what) {
    if (shape_state != Shaped::asked || shape_taken)
        return false;
    shape_taken = true;
    return what = shape_now, true;
}
void shape_done(bool good) { shape_state = good ? Shaped::good : Shaped::bad, shape_taken = false; }
bool can_shape() { return shape_ready; }
bool ask_to_shape(const Shape &what) {
    if (!shape_ready || shape_taken || shape_state == Shaped::asked)
        return false;
    return shape_now = what, shape_state = Shaped::asked, true;
}
Shaped shaped() { return shape_state; }
void shape_seen() { shape_state = Shaped::nothing; }
std::vector<HandedOver> handed_over() { return std::exchange(handed, {}); }
void hand_over(Id car, float x, float y, float z) { handed.push_back({car, x, y, z}); }
void tell(const std::string &text) { say(text); }
Saves saves_pressed() { return std::exchange(saves_wanted, Saves::NOTHING); }
int save_slot() { return slot; }
void show_save(const std::string &holds, const std::string &when) { slot_holds = holds, slot_when = when; }
void keeping(bool yes) { keeps = yes; }
bool put_away() { return putting_away; }
void put_away_done() { putting_away = false; }
std::vector<Id> make(uint32_t kind, float x, float y, float z, float way_x, float way_y, float length) {
    if (order || !own_track() || !ready)
        return {};
    static Order o;  // outlives this call if the script is ended meanwhile
    o = {kind, {x, y, z}, {way_x, way_y, 0}, {}, false, length};
    order = &o;
    while (order == &o)
        pause(50);
    std::vector<Id> ids;
    for (Entity e : o.cars)
        ids.push_back({e.a, e.b});
    if (o.good)
        return ids;
    remove(ids);
    return {};
}

pengvin_action_id_t menu_key = 0;
bool menu_open() { return begun && ready && menu; }
std::vector<std::array<float, 3>> roads_across(const std::vector<std::array<float, 3>> &line) {
    std::vector<std::array<float, 3>> found;
    const uintptr_t paths = usable ? peek<uintptr_t>(place(path_find)) : 0;
    std::vector<uintptr_t> table(regions);
    if (line.size() < 2 || !paths || !peek(paths + 0xC30, table.data(), regions * sizeof(uintptr_t)))
        return found;
    float low[2] = {1e9f, 1e9f}, high[2] = {-1e9f, -1e9f};
    for (const auto &p : line)
        for (int k = 0; k < 2; ++k)
            low[k] = std::min(low[k], p[size_t(k)] - 120), high[k] = std::max(high[k], p[size_t(k)] + 120);
    struct Head {
        uintptr_t points;
        uint16_t count, pad[3];
        uintptr_t links;
    };
    struct Road {
        Vec3 at;
        std::vector<uint32_t> to;
    };
    std::unordered_map<uint32_t, Road> roads;  // the points of roads around the line, track left out
    for (uint32_t index = 0; index < regions; ++index) {
        Head head;
        if (own_slot[index] || !table[index] || !peek(table[index], &head, sizeof head) || !head.points || !head.count)
            continue;
        std::vector<uint8_t> raw(size_t(head.count) * 0x34);
        if (!peek(head.points, raw.data(), raw.size()))
            continue;
        for (uint32_t i = 0; i < head.count; ++i) {
            const uint8_t *p = &raw[size_t(i) * 0x34];
            Road r;
            uint32_t id;
            int16_t first;
            memcpy(&r.at, p, sizeof r.at), memcpy(&id, p + 0x14, sizeof id), memcpy(&first, p + 0x26, sizeof first);
            const uint8_t links = p[0x2C];
            if (p[0x2B] == 11 || id != (i << 16 | index) || !(r.at.x > low[0] && r.at.x < high[0] && r.at.y > low[1] && r.at.y < high[1]) || links > 16)
                continue;
            uint8_t raw_links[16 * 0x20];
            if (links && peek(head.links + int(first) * 0x20, raw_links, links * 0x20u))
                for (int k = 0; k < links; ++k) {
                    uint32_t to;
                    memcpy(&to, &raw_links[k * 0x20 + 4], sizeof to);
                    r.to.push_back(to);
                }
            roads[id] = std::move(r);
        }
    }
    for (const auto &[id, r] : roads)
        for (uint32_t to : r.to) {
            const auto o = roads.find(to);
            if (o == roads.end())
                continue;
            const Vec3 a = r.at, b = o->second.at;
            for (size_t i = 1; i < line.size(); ++i) {
                const auto &p = line[i - 1], &q = line[i];
                const float ux = b.x - a.x, uy = b.y - a.y, vx = q[0] - p[0], vy = q[1] - p[1], area = ux * vy - uy * vx;
                if (std::fabs(area) < 1e-3f)
                    continue;
                const float s = ((p[0] - a.x) * vy - (p[1] - a.y) * vx) / area, t = ((p[0] - a.x) * uy - (p[1] - a.y) * ux) / area;
                // Not a bridge over it or under it.
                if (s < 0 || s > 1 || t < 0 || t > 1 || std::fabs(a.z + (b.z - a.z) * s - p[2]) > 3)
                    continue;
                const std::array<float, 3> at{p[0] + vx * t, p[1] + vy * t, p[2]};
                if (std::none_of(found.begin(), found.end(), [&](const auto &f) { return std::hypot(f[0] - at[0], f[1] - at[1]) < 2; }))
                    found.push_back(at);
            }
        }
    return found;
}
void show_seat(const SeatView &v) {
    if (seconds - seat_at > 1)
        seat_ask = {};
    seat_now = v, seat_at = seconds;
}
SeatAsk seat_asked() { return std::exchange(seat_ask, {}); }
bool controls_open() { return menu_open() && page == CONTROLS; }
pengvin_action_id_t key() { return menu_key; }
bool service_row(const std::string &says) {
    const bool chosen_ = seconds - service_at < 1 && pressed[SERVICE] > 0;
    pressed[SERVICE] = 0, turned[SERVICE] = 0;
    service_says = says, service_at = seconds;
    return chosen_;
}
bool on_a_pad() { return by_pad; }
std::string pad_text(const std::string &buttons) {
    static constexpr const char *names[][3] = {  // the launcher's, ours, and on a PlayStation controller
        {"DPadUp", "D-pad up", "D-pad up"}, {"DPadDown", "D-pad down", "D-pad down"}, {"DPadLeft", "D-pad left", "D-pad left"},
        {"DPadRight", "D-pad right", "D-pad right"}, {"LS", "LS", "L3"}, {"RS", "RS", "R3"}, {"LB", "LB", "L1"}, {"RB", "RB", "R1"},
        {"LT", "LT", "L2"}, {"RT", "RT", "R2"}, {"A", "A", "Cross"}, {"B", "B", "Circle"}, {"X", "X", "Square"}, {"Y", "Y", "Triangle"}};
    const auto &in = pengvin::host->input;
    const int kind = in.pad_vendor && in.pad_vendor(0) == PENGVIN_PAD_VENDOR_PLAYSTATION ? 2 : 1;
    std::string all;
    for (size_t from = 0; from <= buttons.size();) {
        const size_t to = std::min(buttons.find('+', from), buttons.size());
        std::string one = buttons.substr(from, to - from);
        for (const auto &n : names)
            if (one == n[0]) {
                one = n[kind];
                break;
            }
        all += (from ? " + " : "") + one;
        from = to + 1;
    }
    return all;
}
std::string key_text(pengvin_action_id_t id, const char *otherwise) {
    uint8_t text[80];
    const auto &ext = pengvin::host->actions_ext;
    const size_t len = id && ext.format_binding ? ext.format_binding(ext.ctx, id, text, sizeof text) : 0;
    if (!len || len > sizeof text)
        return otherwise;
    const std::string both(reinterpret_cast<const char *>(text), len);  // such as F12 / RS+DPadLeft
    const size_t cut = both.find(" / ");
    if (cut == std::string::npos)
        return both;
    return by_pad ? pad_text(both.substr(cut + 3)) : both.substr(0, cut);
}

void attach(const pengvin_host_api_t *host, pengvin_mod_callbacks_t *callbacks) {
    callbacks->on_key = on_key;
    static uint32_t (*earlier)(uintptr_t, uint32_t, bool, pengvin_pad_t *) = nullptr;
    earlier = callbacks->on_gamepad;
    callbacks->on_gamepad = [](uintptr_t user, uint32_t slot, bool connected, pengvin_pad_t *pad) -> uint32_t {
        const uint32_t others = earlier ? earlier(user, slot, connected, pad) : 0;
        return others | on_pad(slot, connected, pad);
    };
    pengvin_action_desc_t action{};
    action.size = sizeof action;
    action.id = PENGVIN_UTF8_LIT("menu");
    action.label = PENGVIN_UTF8_LIT("Train menu");
    action.description = PENGVIN_UTF8_LIT("Trains, switches, your own track, the track editor and rail cars.");
    action.default_key = {PENGVIN_VK_F12, 0};
    action.default_pad = {PENGVIN_PAD_RIGHT_THUMB | PENGVIN_PAD_DPAD_LEFT};
    action.consume = true;
    action.callback = [](uintptr_t, pengvin_action_id_t) {
        if (placer::on())
            return placer::leave();
        if (world::behind)
            return;
        if (!menu)
            go_to(MAIN, SWITCH);
        menu = !menu;
    };
    menu_key = host->actions.register_action(host->actions.ctx, &action);
}

}  // namespace depot
