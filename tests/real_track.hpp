// Track read from a player's own data folder, for tests.
#pragma once
#include "timetable.hpp"
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
struct Real {
    struct Pt { timetable::P at; std::vector<uint32_t> next; };
    std::unordered_map<uint32_t, Pt> pts;
    std::map<uint32_t, std::map<uint32_t, std::vector<uint32_t>>> sw;
    std::vector<timetable::Halt> halts;
    timetable::Track track;
    explicit Real(const std::string &dir) {
        std::string line;
        for (std::ifstream f(dir + "/track.csv"); std::getline(f, line);) {
            std::vector<std::string> w; std::stringstream s(line); for (std::string x; std::getline(s, x, ',');) w.push_back(x);
            Pt p{{std::stof(w[1]), std::stof(w[2]), std::stof(w[3])}, {}};
            for (size_t i = 4; i < w.size(); ++i) p.next.push_back(uint32_t(std::stoul(w[i], nullptr, 16)));
            pts[uint32_t(std::stoul(w[0], nullptr, 16))] = p;
        }
        for (std::ifstream f(dir + "/junctions.csv"); std::getline(f, line);) {
            unsigned a, b, c, d; float x, y, z; int pos, parts;
            if (sscanf(line.c_str(), "%x,%f,%f,%f,%x,%x,%x,%d,%d", &a, &x, &y, &z, &b, &c, &d, &pos, &parts) == 9) sw[a][b] = {c, d};
        }
        track.at = [this](uint32_t id, timetable::P &p) { auto i = pts.find(id); if (i == pts.end()) return false; p = i->second.at; return true; };
        track.ways = [this](uint32_t back, uint32_t here, std::vector<uint32_t> &on) {  // as ways_on() in depot.cpp
            const auto &h = pts.at(here), &b = pts.at(back);
            const auto dot = [&](uint32_t to) { const auto &n = pts.at(to); return (h.at.x - b.at.x) * (n.at.x - h.at.x) + (h.at.y - b.at.y) * (n.at.y - h.at.y); };
            if (auto j = sw.find(here); j != sw.end()) {
                if (auto w = j->second.find(back); w != j->second.end()) for (uint32_t to : w->second) if (pts.count(to) && dot(to) > 0) on.push_back(to);
                if (!on.empty()) return;
            }
            uint32_t next = timetable::nowhere; float best = 0;
            for (uint32_t to : h.next) if (to != back && pts.count(to)) if (float s = dot(to) / std::max(.01f, timetable::flat(h.at, b.at) * timetable::flat(pts.at(to).at, h.at)); s > best) best = s, next = to;
            if (next != timetable::nowhere) on.push_back(next);
        };
        for (std::ifstream f(dir + "/track-data.csv"); std::getline(f, line);) {
            if (line.rfind("stops,", 0)) continue;
            float v[6]; std::stringstream s(line.substr(6)); std::string w; int n = 0;
            while (n < 6 && std::getline(s, w, ',')) { uint32_t u = uint32_t(std::stoul(w.substr(0, 8), nullptr, 16)); memcpy(&v[n++], &u, 4); }
            timetable::Halt h{{v[0], v[1], v[2]}, v[4], v[5]};
            if (std::hypot(h.way_x, h.way_y) < .5f) continue;
            timetable::on_track(h, [this](const std::function<void(uint32_t, uint32_t)> &f) { for (auto &[a, p] : pts) for (uint32_t b : p.next) f(a, b); }, track);
            halts.push_back(h);
        }
    }
};
