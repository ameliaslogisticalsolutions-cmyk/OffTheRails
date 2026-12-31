// One way to describe a train, shared by the timetable and by the trains the player leaves behind. Knows nothing of the game.
// Places are coordinates and never points of the track: the numbers of the player's own track change when a line is added.
#pragma once

#include <cinttypes>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace train_state {

struct CarOf {
    uint64_t model = 0;
    bool turned = false;      // it faces the other way than the first car
    float x = 0, y = 0, z = 0;  // its middle, at the height of the rails. All 0 when that is not known
    bool placed() const { return x != 0 || y != 0 || z != 0; }
};
struct State {
    std::string id;            // letters, digits, '-', '_' and '.' only
    uint32_t kind = 0;         // the game's type of train, or 0 if the cars are not those of one
    std::vector<CarOf> cars;   // from the first one
    float x = 0, y = 0, z = 0;  // the middle of the first car, at the height of the rails
    float way_x = 0, way_y = 1;  // the way the first car faces
    float speed = 0;           // m/s, below 0 when it backs up
};

// One line of text for each train, without the line's end.
inline std::string write(const State &s) {
    std::string id;
    for (char c : s.id)
        id += (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == '.' ? c : '_';
    char text[240];
    snprintf(text, sizeof text, ",%08" PRIx32 ",%.3f,%.3f,%.3f,%.5f,%.5f,%.2f,%zu", s.kind, double(s.x), double(s.y), double(s.z), double(s.way_x),
             double(s.way_y), double(s.speed), s.cars.size());
    std::string line = (id.empty() ? "_" : id) + text;
    for (const CarOf &c : s.cars) {
        snprintf(text, sizeof text, ",%016" PRIx64 ",%d,%.3f,%.3f,%.3f", c.model, c.turned, double(c.x), double(c.y), double(c.z));
        line += text;
    }
    return line;
}
// False, and `s` as it was, if the line is not one that write() made.
inline bool read(const std::string &line, State &s) {
    constexpr size_t most = 200;  // cars
    State r;
    const size_t comma = line.find(',');
    if (comma == std::string::npos || !comma)
        return false;
    r.id = line.substr(0, comma);
    const char *at = line.c_str() + comma;
    size_t count = 0;
    int used = 0;
    if (sscanf(at, ",%" SCNx32 ",%f,%f,%f,%f,%f,%f,%zu%n", &r.kind, &r.x, &r.y, &r.z, &r.way_x, &r.way_y, &r.speed, &count, &used) != 8 || count > most)
        return false;
    for (float f : {r.x, r.y, r.z, r.way_x, r.way_y, r.speed})
        if (!std::isfinite(f))
            return false;
    for (size_t i = 0; i < count; ++i) {
        at += used, used = 0;
        CarOf c;
        int turned = 0;
        if (sscanf(at, ",%" SCNx64 ",%d,%f,%f,%f%n", &c.model, &turned, &c.x, &c.y, &c.z, &used) != 5 || !std::isfinite(c.x) || !std::isfinite(c.y) ||
            !std::isfinite(c.z))
            return false;
        c.turned = turned != 0;
        r.cars.push_back(c);
    }
    s = std::move(r);
    return true;
}

}  // namespace train_state
