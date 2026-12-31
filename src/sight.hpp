// Whether a place in the world is in sight, for what the mod draws over the picture: the game does not know of those drawings,
// so nothing in front of them would cover them. Included by main.cpp inside vise_link, before tick().
//
//   float sight::of({owner, part}, place)   how much to show of something there, 0 to 1. Asked every frame while it is drawn, with
//                                           the same key; what is not asked for any more is forgotten.
//   float sight::at(piece, place)           the same for the pieces of the stop marker
//
// The game itself can tell how much of a small disc it could see in the picture it drew (a tracked point). That counts leaves,
// fences and things far away, just as the player sees them. Until it has been seen to say both yes and no, and where there are too
// many places, a line from the camera decides: it meets walls, vehicles, objects and trees, if they are loaded.
namespace sight {

struct Key {
    uint64_t owner;
    int part;
    bool operator==(const Key &o) const { return owner == o.owner && part == o.part; }
};
struct Point {
    Key key;
    Vec3 at;
    float radius = 0;     // of the disc, as the game was told last
    int slot = -1;        // the game's number for it
    int ticks = 0;        // since the game knows this place
    double idle = 0;      // since it was asked for
    bool by_line = false, by_game = false;
    float shown = 0;
};
constexpr uint64_t marker = ~0ull;
constexpr int most_slots = 24, lines_in_a_tick = 4, settled = 30;

std::vector<Point> points;
Vec3 eye;
Entity past;  // the vehicle the player is in does not count for the line
size_t next = 0;
bool covered = false;  // for a menu of the game over the picture: nothing shows while it is set
bool no_slots = false, said_yes = false, said_no = false;

bool trusted() { return said_yes && said_no; }

void look_from(Vec3 camera, Entity own) { eye = camera, past = own; }

float of(Key key, Vec3 place) {
    auto p = std::find_if(points.begin(), points.end(), [&](const Point &one) { return one.key == key; });
    if (p == points.end()) {
        Point one;
        one.key = key, one.at = place;
        p = points.insert(points.end(), one);
    }
    if (length(p->at - place) > .3f)
        p->radius = 0;  // the game has to be told
    p->at = place;
    p->idle = 0;
    return covered ? 0 : p->shown;
}
float at(int piece, Vec3 place) { return of({marker, piece}, place); }

void look_along(Point &one) {
    constexpr uint64_t probe = 0x5CE1AA79C886F927, result_of = 0xAEF704E212175383, loaded = 0xEC63BA54940423B9;
    constexpr uint64_t map_vehicles_objects_trees = 1 | 2 | 16 | 256, not_glass = 1 | 4;
    static bool told = false;
    const Vec3 d = one.at - eye;
    const float far = length(d);
    if (far < 3) {
        one.by_line = true;
        return;
    }
    uint64_t test = 0, state = 0;
    if (far > 100 && invoke(loaded, {xy(one.at), pengvin::cell(one.at.z)}, state) && !(state & 0xFF)) {
        one.by_line = false;  // nothing there to stop the line yet
        return;
    }
    // Not from the camera itself, which may be in a cab, and not up to the place: what stands there is no obstacle.
    const auto along = [&](float part) { return Vec3{eye.x + d.x * part, eye.y + d.y * part, eye.z + d.z * part}; };
    const Vec3 from = along(1.5f / far), to = along((far - .8f) / far);
    if (!told)
        logf("sight: looking along a line");
    if (!invoke(probe, {xy(from), pengvin::cell(from.z), xy(to), pengvin::cell(to.z), map_vehicles_objects_trees, past.a, past.b,
                        not_glass}, test) || int32_t(test) == 0)
        return;
    alignas(16) int32_t hit[4] = {};
    alignas(16) float place[4] = {}, normal[4] = {};
    alignas(16) uint64_t what[2] = {};
    const auto cell = [](void *p) { return reinterpret_cast<uint64_t>(p); };
    if (invoke(result_of, {uint32_t(test), cell(hit), cell(place), cell(normal), cell(what), 0}, state) && int32_t(state) == 2)
        one.by_line = !(hit[0] & 0xFF);
    if (!told)
        logf("sight: it is %s", one.by_line ? "clear" : "blocked");
    told = true;
}

void give_back(Point &one) {
    constexpr uint64_t destroy = 0xEF6070E3C85A66DD;
    uint64_t unused = 0;
    if (one.slot >= 0)
        invoke(destroy, {uint32_t(one.slot)}, unused);
    one.slot = -1;
}

bool in_picture(Vec3 place) {
    constexpr uint64_t on_screen = 0x3374F13934AF2850;
    alignas(16) float x[4] = {}, y[4] = {};
    uint64_t there = 0;
    return invoke(on_screen, {xy(place), pengvin::cell(place.z), reinterpret_cast<uint64_t>(x), reinterpret_cast<uint64_t>(y)}, there) &&
           (there & 0xFF) && x[0] > .02f && x[0] < .98f && y[0] > .02f && y[0] < .98f;
}

void ask_the_game(Point &one, int &used) {
    constexpr uint64_t available = 0x9A94E2D4E005DF1F, create = 0xA839634604BFA34C, set = 0xBFB2B0D309025C2B, visible = 0xEA604B72344FA945;
    static bool told = false;
    uint64_t result = 0;
    if (one.slot < 0) {
        if (no_slots || used >= most_slots || !invoke(available, {}, result) || !(result & 0xFF))
            return;
        if (!told)
            logf("sight: asking the game to watch a point");
        if (!invoke(create, {}, result) || int32_t(result) < 0) {
            logf("sight: it watches none, lines have to do");
            no_slots = true;
            return;
        }
        one.slot = int32_t(result);
        one.radius = 0;
        ++used;
    }
    // Some pixels wide, also from far away.
    const float want = std::max(.12f, length(one.at - eye) * .003f);
    if (one.radius <= 0 || want > one.radius * 1.3f || want < one.radius / 1.3f) {
        if (one.radius <= 0)
            one.ticks = 0, one.by_game = false;
        one.radius = want;
        invoke(set, {uint32_t(one.slot), xy(one.at), pengvin::cell(one.at.z), pengvin::cell(want)}, result);
    }
    ++one.ticks;
    if (!invoke(visible, {uint32_t(one.slot)}, result))
        return;
    one.by_game = result & 0xFF;
    if (!told)
        logf("sight: point %d is watched", one.slot);
    told = true;
    if (trusted() || one.ticks < settled || !in_picture(one.at))
        return;
    (one.by_game ? said_yes : said_no) = true;
    if (trusted())
        logf("sight: the game tells what is hidden, so it decides from now on");
}

void step(double dt) {
    int used = 0;
    for (Point &one : points)
        if ((one.idle += dt) > .5)
            give_back(one);
    points.erase(std::remove_if(points.begin(), points.end(), [](const Point &one) { return one.idle > .5; }), points.end());
    for (const Point &one : points)
        used += one.slot >= 0;
    for (Point &one : points)
        ask_the_game(one, used);
    const auto by_game = [](const Point &one) { return trusted() && one.slot >= 0; };
    int lines = 0;
    for (size_t i = 0; i < points.size() && lines < lines_in_a_tick; ++i) {
        Point &one = points[next++ % points.size()];
        if (!by_game(one))
            look_along(one), ++lines;
    }
    const float change = float(dt) / .12f;  // a leaf that moves does not make it flicker
    for (Point &one : points) {
        const bool clear = by_game(one) ? one.by_game : one.by_line;
        one.shown = std::clamp(one.shown + (clear ? change : -change), 0.f, 1.f);
    }
}

}  // namespace sight
