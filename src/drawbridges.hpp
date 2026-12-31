// Drawbridges. Included by rail_signals.hpp inside its namespace.
//
// Nothing the game tells says that one is up, and no list of them is known. So this feels for the deck under the track ahead of the player's
// train: where a stretch of it is missing, with track before and after it, a drawbridge is up. A place that was found is remembered, so the
// driver is warned of it before it is close enough to feel. The first one was put here by hand.
struct Drawbridge {
    Vec3 at;             // the middle of the opening
    float half = 0;      // metres along the track, to both sides
    enum State { unknown, down, up } state = unknown;
    double seen = -1e9;  // when that was last certain
    bool proven = false; // it was seen up and down. If not, the track may simply have no floor there
    int crossed = 0;     // how often our train was on it while it looked up
    bool over = false;   // our train is on it now
    bool odd() const { return !proven && crossed >= 2; }
};
std::vector<Drawbridge> drawbridges{{{-6825, 742, 10.6f}, 45, Drawbridge::unknown, -1e9, true}};
constexpr float feel_ahead = 260, warn_ahead = signalling::reach_ahead, warn_unseen = signalling::reach_ahead;
// The floor of a piece of track can come much later than that on both sides of it while the map loads, and then an ordinary place
// looks like a drawbridge that is up. So "up" is only believed this close, also at a real drawbridge, and until then one that is
// known is "ahead".
constexpr float sure_within = 100;

struct Felt {
    bool deck = false;
    double when = -1e9;
};
std::unordered_map<uint64_t, Felt> felt;
struct Spot3m {  // a place on the way ahead, about every three metres
    uint64_t key;
    Vec3 at, side;  // and one metre to the side
    float away;
    bool ours;      // on the player's own track, which has no floor
};
std::unordered_map<uint64_t, Entity> posts;  // the signals on posts that are there now, by their place
bool lamps_red = false;
double lamps_at = -1e9;

void load_drawbridges() {  // drawbridges.csv of earlier versions has places that are none
    FILE *f = fopen(file("drawbridges-2.csv").c_str(), "r");
    if (!f)
        return;
    char text[200];
    while (fgets(text, sizeof text, f)) {
        Drawbridge d;
        int proven = 0, crossed = 0;
        if (sscanf(text, "%f,%f,%f,%f,%d,%d", &d.at.x, &d.at.y, &d.at.z, &d.half, &proven, &crossed) < 4 || !(d.half > 0 && d.half < 100))
            continue;
        d.proven = proven, d.crossed = crossed;
        const auto old = std::find_if(drawbridges.begin(), drawbridges.end(), [&](const Drawbridge &o) { return length(o.at - d.at) < 60; });
        if (old == drawbridges.end())
            drawbridges.push_back(d);
        else
            old->proven |= d.proven, old->crossed = d.crossed, old->at = d.at, old->half = d.half;
    }
    fclose(f);
}
void note(const Drawbridge &d) {  // the last line about a place counts
    char text[160];
    snprintf(text, sizeof text, "%.1f,%.1f,%.1f,%.1f,%d,%d\n", double(d.at.x), double(d.at.y), double(d.at.z), double(d.half), d.proven, d.crossed);
    append("drawbridges-2.csv", text);
}

std::vector<Spot3m> way_ahead(const signalling::Edge &nose) {
    std::vector<Spot3m> way;
    uint32_t back = nose.back, here = nose.front;
    float gone = -nose.in;
    std::unordered_set<uint32_t> been;
    while (here != none && gone < warn_ahead + 150 && been.insert(here).second) {
        const auto a = track.find(back), b = track.find(here);
        if (a == track.end() || b == track.end())
            break;
        const Vec3 d = b->second.at - a->second.at;
        const float len = std::max(flat(d), .1f);
        const int n = std::clamp(int(std::ceil(len / 3)), 1, 60);
        for (int i = 0; i < n; ++i) {
            const float t = float(i) / float(n);
            if (gone + len * t > 0)
                way.push_back({((uint64_t(back) << 32 | here) * 0x9E3779B97F4A7C15ull) + uint64_t(i),
                               {a->second.at.x + d.x * t, a->second.at.y + d.y * t, a->second.at.z + d.z * t}, {-d.y / len, d.x / len, 0}, gone + len * t,
                               is_own(back) || is_own(here)});
        }
        gone += len;
        const uint32_t to = onward(back, here);
        back = here, here = to;
    }
    return way;
}
bool on_bridge(const Drawbridge &d, Vec3 at, float more = 0) { return std::fabs(at.z - d.at.z) < 8 && flat(at - d.at) < d.half + more; }

void touch(const Spot3m &s) {
    bool deck = false;
    for (const float aside : {0.f, .75f, -.75f})  // between the rails, and on them: an open deck has holes
        deck = deck || look_down({s.at.x + s.side.x * aside, s.at.y + s.side.y * aside, s.at.z}, 2.5f, -2.5f).hit;
    felt[s.key] = {deck, seconds};
}
void feel(const std::vector<Spot3m> &way) {
    int left = 24;
    const auto old = [&](const Spot3m &s, double than) { const auto f = felt.find(s.key); return f == felt.end() || seconds - f->second.when > than; };
    for (const Drawbridge &d : drawbridges)
        for (const Spot3m &s : way)
            if (left > 0 && !s.ours && s.away < warn_unseen && on_bridge(d, s.at, 40) && old(s, 1.5))
                touch(s), --left;
    for (const Spot3m &s : way)
        if (left > 0 && !s.ours && s.away < feel_ahead && old(s, 4))
            touch(s), --left;
    if (felt.size() > 4000)
        for (auto f = felt.begin(); f != felt.end();)
            f = seconds - f->second.when > 20 ? felt.erase(f) : std::next(f);
}
// Where the deck is missing on the way ahead, and what that says about each drawbridge.
void look_at_drawbridges(const signalling::Train &train) {
    core.closed = {};
    if (train.cars.empty())
        return;
    const std::vector<Spot3m> way = way_ahead(train.cars[0]);
    feel(way);
    const auto at = [&](size_t i) {  // 1 deck, 0 none, -1 not known
        const auto f = way[i].ours ? felt.end() : felt.find(way[i].key);
        return f == felt.end() || seconds - f->second.when > 8 ? -1 : int(f->second.deck);
    };
    const auto decks = [&](size_t from, size_t to) {
        int n = 0;
        for (size_t i = from; i < to && i < way.size(); ++i)
            n += at(i) == 1;
        return n;
    };
    // A place that was felt before its part of the map was loaded looks like a hole beside one that was felt later. So all of it is felt
    // again at once before it is believed.
    const auto is_gap = [&](size_t from, size_t to) {
        const float wide = to < way.size() ? way[to].away - way[from].away : 0;
        return to - from >= 4 && wide >= 9 && wide < 120 && decks(from - 4, from) >= 3 && decks(to, to + 4) >= 3;
    };
    const auto certain = [&](size_t from, size_t to) {
        const size_t last = std::min(to + 4, way.size());
        for (size_t i = from - 4; i < last; ++i)
            if (const auto f = felt.find(way[i].key); !way[i].ours && (f == felt.end() || seconds - f->second.when > .5))
                touch(way[i]);
        for (size_t i = from; i < to; ++i)
            if (at(i))
                return false;
        return is_gap(from, to);
    };
    // What the player needs to stop, with a second to think.
    const float brakes_in = std::min(train.speed * train.speed / 8 + train.speed, 140.f);
    float maybe = -1;
    std::vector<char> open_now(drawbridges.size(), 0);
    for (size_t i = 4; i < way.size(); ++i) {
        if (at(i))
            continue;
        size_t end = i;
        while (end < way.size() && at(end) == 0)
            ++end;
        const float wide = end < way.size() ? way[end].away - way[i].away : 0;
        if (way[i].away < std::max(sure_within, brakes_in) && is_gap(i, end) && certain(i, end)) {
            if (way[i].away >= sure_within) {  // too fast to wait until it is certain: to be ready for it
                maybe = way[i].away;
                break;
            }
            const Vec3 a = way[i].at, b = way[end].at, middle{(a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2};
            size_t k = 0;
            while (k < drawbridges.size() && length(drawbridges[k].at - middle) > 60)
                ++k;
            if (k == drawbridges.size()) {
                drawbridges.push_back({middle, wide / 2 + 5}), open_now.push_back(0);
                note(drawbridges[k]);
                logf("rail signals: no deck for %.0f m at %.1f %.1f %.1f, %.0f m ahead: a drawbridge that is up", double(wide), double(middle.x),
                     double(middle.y), double(middle.z), double(way[i].away));
            }
            Drawbridge &d = drawbridges[k];
            if (d.state != Drawbridge::up) {
                // What is above and below the opening is only written down: it may tell a raised deck from a floor that is not loaded.
                logf("rail signals: the drawbridge at %.0f %.0f is up, %.0f m of deck missing, seen from %.0f m at %.0f m/s, above it %s, below it %s",
                     double(middle.x), double(middle.y), double(wide), double(way[i].away), double(train.speed),
                     look_down(middle, 45, 4).hit ? "something" : "nothing", look_down(middle, -2.5f, -40).hit ? "something" : "nothing");
                if (length(d.at - middle) > 4)
                    d.at = middle, d.half = wide / 2 + 5, note(d);
            }
            d.state = Drawbridge::up, d.seen = seconds, open_now[k] = 1;
        }
        i = end;
    }
    for (size_t k = 0; k < drawbridges.size(); ++k) {
        Drawbridge &d = drawbridges[k];
        float first = -1;
        int with = 0, all = 0;
        for (size_t i = 0; i < way.size(); ++i)
            if (on_bridge(d, way[i].at)) {
                if (first < 0)
                    first = way[i].away;
                ++all, with += at(i) == 1 && seconds - felt[way[i].key].when < 4;
            }
        bool over = false;
        for (const signalling::Edge &e : train.cars)
            if (const auto p = track.find(e.front); p != track.end())
                over |= on_bridge(d, p->second.at);
        if (over && !d.over && d.state == Drawbridge::up && !d.proven)
            if (++d.crossed, note(d); d.odd())
                logf("rail signals: the track at %.0f %.0f has no floor but trains go over it, so it is no drawbridge", double(d.at.x), double(d.at.y));
        d.over = over;
        if (!open_now[k] && all && with >= all * 9 / 10 && !over) {
            if (d.state != Drawbridge::down)
                logf("rail signals: the drawbridge at %.0f %.0f is down, seen from %.0f m", double(d.at.x), double(d.at.y), double(first));
            if (d.state == Drawbridge::up && !d.proven)
                d.proven = true, note(d);
            d.state = Drawbridge::down, d.seen = seconds;
        } else if (!open_now[k] && seconds - d.seen > 10) {
            d.state = Drawbridge::unknown;
        }
        if (first < 0 || over || d.odd() || d.state == Drawbridge::down || first > (d.state == Drawbridge::up ? warn_ahead : warn_unseen))
            continue;
        if (core.closed.away < 0 || first < core.closed.away)
            core.closed = {first, d.state == Drawbridge::up};
    }
    if (maybe >= 0 && (core.closed.away < 0 || maybe < core.closed.away))
        core.closed = {maybe, false};
}
// The game's own lamps, at the posts by a drawbridge that is up. Whether the game listens is not known: its code takes the value for any
// object, but what reads it was not found. 1 is red and 3 gives them back.
void set_lamps() {
    constexpr uint64_t set_light = 0xB47B9FED1E77D95E;
    const auto up = std::find_if(drawbridges.begin(), drawbridges.end(), [](const Drawbridge &d) { return d.state == Drawbridge::up && !d.odd(); });
    const bool red = up != drawbridges.end();
    if ((!red && !lamps_red) || (red && lamps_red && seconds - lamps_at < 5))
        return;
    int n = 0;
    for (auto p = posts.begin(); p != posts.end();) {
        if (!exists(p->second)) {
            p = posts.erase(p);
            continue;
        }
        if (!red || flat(coords(p->second) - up->at) < 400)
            call(set_light, {p->second.a, p->second.b, uint64_t(red ? 1 : 3)}), ++n;
        ++p;
    }
    if (red != lamps_red)
        logf("rail signals: asked %d signal posts to show %s", n, red ? "red" : "what the game wants");
    lamps_red = red, lamps_at = seconds;
}
