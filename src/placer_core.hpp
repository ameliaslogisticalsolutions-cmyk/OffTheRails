// The object placer without the game: what is placed, its file, undo, and the geometry. Tested by tests/placer_test.cpp.
#pragma once

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace placing {

struct V {
    float x = 0, y = 0, z = 0;
};
inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V operator*(V a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(V v) { return std::sqrt(dot(v, v)); }
inline bool finite(V v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
constexpr float per_degree = 3.14159265f / 180;

struct Turn {  // degrees. The game turns by the roll first, then the pitch, then the heading
    float pitch = 0, roll = 0, heading = 0;
};
inline float wrap(float degrees) {
    degrees = std::fmod(degrees, 360.f);
    return degrees > 180 ? degrees - 360 : degrees <= -180 ? degrees + 360 : degrees;
}

struct Thing {
    uint64_t id = 0, model = 0;
    std::string name;
    V at;  // of the model's own point
    Turn turn;
};
inline bool same(const Thing &a, const Thing &b) {
    return a.id == b.id && a.model == b.model && length(a.at - b.at) < .0005f && std::fabs(wrap(a.turn.pitch - b.turn.pitch)) < .005f &&
           std::fabs(wrap(a.turn.roll - b.turn.roll)) < .005f && std::fabs(wrap(a.turn.heading - b.turn.heading)) < .005f;
}

// ---- model names. A model's number is the low half of MurmurHash3 (x64, 128 bits, seed 0) of its name.

inline uint64_t rotl(uint64_t x, int r) { return x << r | x >> (64 - r); }
inline uint64_t mix(uint64_t k) {
    k ^= k >> 33, k *= 0xff51afd7ed558ccdull, k ^= k >> 33, k *= 0xc4ceb9fe1a85ec53ull;
    return k ^ k >> 33;
}
inline uint64_t model_of(const std::string &name) {
    constexpr uint64_t c1 = 0x87c37b91114253d5ull, c2 = 0x4cf5ad432745937full;
    const size_t size = name.size(), blocks = size / 16;
    uint64_t h1 = 0, h2 = 0, k1, k2;
    for (size_t i = 0; i < blocks; ++i) {
        memcpy(&k1, name.data() + i * 16, 8), memcpy(&k2, name.data() + i * 16 + 8, 8);
        h1 ^= rotl(k1 * c1, 31) * c2, h1 = (rotl(h1, 27) + h2) * 5 + 0x52dce729;
        h2 ^= rotl(k2 * c2, 33) * c1, h2 = (rotl(h2, 31) + h1) * 5 + 0x38495ab5;
    }
    uint8_t tail[16] = {};
    memcpy(tail, name.data() + blocks * 16, size - blocks * 16);
    memcpy(&k1, tail, 8), memcpy(&k2, tail + 8, 8);
    h2 ^= rotl(k2 * c2, 33) * c1, h1 ^= rotl(k1 * c1, 31) * c2;
    h1 ^= size, h2 ^= size, h1 += h2, h2 += h1, h1 = mix(h1), h2 = mix(h2);
    return h1 + h2;
}
// "prop_am_bench_wait_03a" as a person reads it: "bench wait 03a".
inline std::string plain(const std::string &name) {
    std::string text = name.rfind("prop_am_", 0) == 0 && name.size() > 8 ? name.substr(8) : name;
    std::replace(text.begin(), text.end(), '_', ' ');
    return text;
}
// Whether every word that was typed is somewhere in the name.
inline bool matches(const std::string &name, const std::string &typed) {
    for (size_t from = 0; from < typed.size();) {
        const size_t to = std::min(typed.find_first_of(" _", from), typed.size());
        if (to > from && name.find(typed.substr(from, to - from)) == std::string::npos)
            return false;
        from = to + 1;
    }
    return true;
}

// ---- geometry

struct Axes {
    V x, y, z;  // where the model's own directions point in the world
};
inline Axes axes_of(Turn t) {
    const float cp = std::cos(t.pitch * per_degree), sp = std::sin(t.pitch * per_degree), cr = std::cos(t.roll * per_degree),
                sr = std::sin(t.roll * per_degree), ch = std::cos(t.heading * per_degree), sh = std::sin(t.heading * per_degree);
    return {{ch * cr - sh * sp * sr, sh * cr + ch * sp * sr, -cp * sr}, {-sh * cp, ch * cp, sp}, {ch * sr + sh * sp * cr, sh * sr - ch * sp * cr, cp * cr}};
}
inline V turned(const Axes &a, V v) { return a.x * v.x + a.y * v.y + a.z * v.z; }

struct Box {
    V low, high;
    V middle() const { return (low + high) * .5f; }
    V half() const { return (high - low) * .5f; }
    float size() const { return length(high - low); }
};
inline void corners(const Thing &t, const Box &b, V (&out)[8]) {
    const Axes a = axes_of(t.turn);
    for (int i = 0; i < 8; ++i)
        out[i] = t.at + turned(a, {i & 1 ? b.high.x : b.low.x, i & 2 ? b.high.y : b.low.y, i & 4 ? b.high.z : b.low.z});
}
// How far the turned box reaches from its middle, the way `n` points.
inline float reach_along(Turn t, const Box &b, V n) {
    const Axes a = axes_of(t);
    const V h = b.half();
    return std::fabs(dot(a.x, n)) * h.x + std::fabs(dot(a.y, n)) * h.y + std::fabs(dot(a.z, n)) * h.z;
}
// Where the model's own point goes, so that the box touches the surface at `hit` with its middle over it.
inline V resting(Turn t, const Box &b, V hit, V normal) { return hit + normal * reach_along(t, b, normal) - turned(axes_of(t), b.middle()); }
// How far along the ray it meets the box, or -1. Thin things are made easier to hit.
inline float ray(V from, V way, const Thing &t, const Box &b) {
    const Axes a = axes_of(t.turn);
    const V to = t.at + turned(a, b.middle()) - from;
    V h = b.half();
    float near = 0, far = 1e9f;
    const V ax[3] = {a.x, a.y, a.z};
    const float half[3] = {std::max(h.x, .08f), std::max(h.y, .08f), std::max(h.z, .08f)};
    for (int i = 0; i < 3; ++i) {
        const float e = dot(ax[i], to), f = dot(ax[i], way);
        if (std::fabs(f) < 1e-6f) {
            if (std::fabs(e) > half[i])
                return -1;
            continue;
        }
        float one = (e - half[i]) / f, two = (e + half[i]) / f;
        if (one > two)
            std::swap(one, two);
        near = std::max(near, one), far = std::min(far, two);
        if (near > far)
            return -1;
    }
    return near;
}
// The way something is moved by an arrow: along its own sides, by the one that is closest to where the camera looks.
inline V step_way(float object_heading, float camera_heading, int right, int ahead) {
    const float a = (object_heading + 90 * std::round(wrap(camera_heading - object_heading) / 90)) * per_degree;
    const V front{-std::sin(a), std::cos(a), 0}, side{std::cos(a), std::sin(a), 0};
    return side * float(right) + front * float(ahead);
}

// ---- what is placed, its file and undo
//
// <data folder>/objects/my-objects.csv has everything that was placed or changed here, and a "gone" line for what was deleted.
// <mod folder>/objects/*.csv come with the mod, in the same form, in the order of their names; a later one goes before an earlier
// one, and what is in the player's own file before both. So a release can bring more objects without touching the player's.

constexpr const char *head = "# Off The Rails objects 1: id,model,name,x,y,z,pitch,roll,heading (metres and degrees), or gone,id";

inline std::string hex(uint64_t v) {
    char text[17];
    snprintf(text, sizeof text, "%016llx", static_cast<unsigned long long>(v));
    return text;
}
inline std::string line_of(const Thing &t) {
    std::string text = hex(t.id) + "," + hex(t.model) + "," + t.name;
    for (const float v : {t.at.x, t.at.y, t.at.z, t.turn.pitch, t.turn.roll, t.turn.heading}) {
        char part[48];  // not printf: it follows the language that the launcher may have set
        const auto end = std::to_chars(part, part + sizeof part, v, std::chars_format::fixed, 3);
        text += "," + std::string(part, end.ptr);
    }
    return text;
}
struct Line {
    enum What { THING, GONE, NOTHING, UNREAD } what = NOTHING;
    Thing thing;
};
inline Line read_line(std::string text) {
    while (!text.empty() && (text.back() == '\r' || text.back() == ' '))
        text.pop_back();
    if (text.empty() || text[0] == '#')
        return {};
    std::vector<std::string> parts;
    for (size_t from = 0; from <= text.size();) {
        const size_t to = std::min(text.find(',', from), text.size());
        parts.push_back(text.substr(from, to - from));
        from = to + 1;
    }
    const auto id = [](const std::string &s, uint64_t &out) {
        const auto r = std::from_chars(s.data(), s.data() + s.size(), out, 16);
        return !s.empty() && r.ec == std::errc() && r.ptr == s.data() + s.size() && out;
    };
    const auto real = [](const std::string &s, float &out) {
        const auto r = std::from_chars(s.data(), s.data() + s.size(), out);
        return !s.empty() && r.ec == std::errc() && r.ptr == s.data() + s.size() && std::isfinite(out);
    };
    Line l;
    l.what = Line::UNREAD;
    Thing &t = l.thing;
    if (parts.size() == 2 && parts[0] == "gone" && id(parts[1], t.id))
        l.what = Line::GONE;
    else if (parts.size() == 9 && id(parts[0], t.id) && id(parts[1], t.model) && real(parts[3], t.at.x) && real(parts[4], t.at.y) && real(parts[5], t.at.z) &&
             real(parts[6], t.turn.pitch) && real(parts[7], t.turn.roll) && real(parts[8], t.turn.heading) && std::fabs(t.at.x) < 20000 &&
             std::fabs(t.at.y) < 20000 && std::fabs(t.at.z) < 5000)
        t.name = parts[2], l.what = Line::THING;
    return l;
}

class Store {
    struct Change {
        std::optional<Thing> before, after;
        std::string what;
        double at = 0;
        bool small = false;
    };
    std::map<uint64_t, Thing> shipped, own;
    std::set<uint64_t> gone;
    std::vector<std::string> unread;  // lines of the player's file that say nothing to this version: kept as they are
    std::deque<Change> done, undone;
    std::filesystem::path file;
    bool kept_copy = false, blocked = false;
    std::mt19937_64 chance{std::random_device{}()};

    void put(uint64_t id, const std::optional<Thing> &t) {
        if (t)
            things[id] = own[id] = *t, gone.erase(id);
        else {
            things.erase(id), own.erase(id);
            if (shipped.count(id))
                gone.insert(id);
        }
        dirty = true;
    }
    static uint64_t id_of(const Change &c) { return c.before ? c.before->id : c.after->id; }

public:
    std::map<uint64_t, Thing> things;  // all that is to stand in the world
    bool dirty = false;
    int bad_lines = 0;

    // False if the player's file is there but can't be read. Nothing is saved then, so that it isn't lost.
    bool open(const std::filesystem::path &data, const std::filesystem::path &mod) {
        namespace fs = std::filesystem;
        *this = Store{};
        std::error_code none;
        std::vector<fs::path> files;
        for (fs::directory_iterator i(mod / "objects", none), end; !none && i != end; i.increment(none))
            if (i->path().extension() == ".csv")
                files.push_back(i->path());
        std::sort(files.begin(), files.end());
        for (const fs::path &f : files) {
            std::ifstream in(f);
            for (std::string text; std::getline(in, text);)
                if (const Line l = read_line(text); l.what == Line::THING)
                    shipped[l.thing.id] = l.thing;
                else if (l.what == Line::GONE)
                    shipped.erase(l.thing.id);
                else
                    bad_lines += l.what == Line::UNREAD;
        }
        things = shipped;
        file = data / "objects" / "my-objects.csv";
        if (!fs::exists(file, none) && !none)
            return true;
        std::ifstream in(file);
        for (std::string text; std::getline(in, text);)
            if (const Line l = read_line(text); l.what == Line::THING)
                things[l.thing.id] = own[l.thing.id] = l.thing, gone.erase(l.thing.id);
            else if (l.what == Line::GONE)
                things.erase(l.thing.id), own.erase(l.thing.id), gone.insert(l.thing.id);
            else if (l.what == Line::UNREAD)
                unread.push_back(text), ++bad_lines;
        blocked = !in.eof();
        return !blocked;
    }
    // The old file stays as it is until the new one is whole. The one from before this session is kept as my-objects.before.csv.
    bool save() {
        namespace fs = std::filesystem;
        if (blocked)
            return false;
        std::error_code bad;
        fs::create_directories(file.parent_path(), bad);
        fs::path part = file, before = file;
        part += ".new", before.replace_extension(".before.csv");
        {
            std::ofstream out(part, std::ios::trunc);
            out << head << '\n';
            for (const auto &[id, t] : own)
                out << line_of(t) << '\n';
            for (const uint64_t id : gone)
                out << "gone," << hex(id) << '\n';
            for (const std::string &text : unread)
                out << text << '\n';
            if (!out.flush())
                return false;
        }
        if (!kept_copy && fs::exists(file, bad))
            fs::copy_file(file, before, fs::copy_options::overwrite_existing, bad);
        kept_copy = true;
        bad.clear();
        fs::rename(part, file, bad);
        if (bad)
            return false;
        dirty = false;
        return true;
    }

    uint64_t new_id() {
        for (;;)
            if (const uint64_t id = chance(); id && !things.count(id) && !gone.count(id) && !shipped.count(id))
                return id;
    }
    const Thing *find(uint64_t id) const {
        const auto i = things.find(id);
        return i == things.end() ? nullptr : &i->second;
    }
    // Places it, or changes the one with its number. Small steps of the same one that follow each other are undone together.
    void set(const Thing &t, const std::string &what, double now = 0, bool small = false) {
        const Thing *old = find(t.id);
        if (old && same(*old, t))
            return;
        if (small && !done.empty() && done.back().small && done.back().after && done.back().after->id == t.id && now - done.back().at < 1.5)
            done.back().after = t, done.back().at = now;
        else
            done.push_back({old ? std::optional<Thing>(*old) : std::nullopt, t, what, now, small});
        if (done.size() > 200)
            done.pop_front();
        undone.clear();
        put(t.id, t);
    }
    void remove(uint64_t id) {
        const Thing *old = find(id);
        if (!old)
            return;
        done.push_back({*old, std::nullopt, "delete", 0, false});
        undone.clear();
        put(id, std::nullopt);
    }
    // The number of the one that changed and what was undone, or 0.
    std::pair<uint64_t, std::string> undo() { return step(done, undone, true); }
    std::pair<uint64_t, std::string> redo() { return step(undone, done, false); }

private:
    std::pair<uint64_t, std::string> step(std::deque<Change> &from, std::deque<Change> &to, bool back) {
        if (from.empty())
            return {};
        Change c = from.back();
        from.pop_back();
        c.small = false;
        put(id_of(c), back ? c.before : c.after);
        to.push_back(c);
        return {id_of(c), c.what};
    }
};

}  // namespace placing
