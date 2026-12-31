// The object placer. A free camera flies through the world while the player stands still; objects from a list are put where it looks,
// moved, turned, copied and deleted. What is placed is in placer_core.hpp's store, which saves it with the mod; here it is kept
// standing around the player, made with VISE when it comes close and taken out again when it is far away.
//
// All calls to the game are made on a fiber of its own, but those of the item lists and the object maker: those only work from
// VISE's tick. Both run on the script thread. The keys, the mouse and the controller come on other threads and only leave notes.
#include "placer.hpp"
#include "handles.hpp"

#include "placer_core.hpp"
#include "ui.hpp"
#include "world.hpp"

#include <pengvin_mod.hpp>

#include <atomic>
#include <cstdarg>
#include <mutex>
#include <unordered_map>

namespace {

using namespace placing;

// ---- the game's calls

enum : uint64_t {
    PLAYER_PED_ID = 0x6471F11FF69D8A77,
    DOES_ENTITY_EXIST = 0xD1F0E9882BD42914,
    IS_ENTITY_DEAD = 0x18AFB44582A4E077,
    IS_ENTITY_FROZEN = 0xA848BFF0F7C2B682,
    GET_ENTITY_COORDS = 0x6C660BB25792A0F9,
    GET_ENTITY_MODEL = 0x6DEF2C9A2589560C,
    GET_VEHICLE_PED_IS_USING = 0xE5D157829F6B52FE,
    IS_PLAYER_SWITCH_IN_PROGRESS = 0xAD6886E212DF34E0,
    GET_MODEL_DIMENSIONS = 0x2FAB58182347222A,
    IS_MODEL_VALID = 0xF848F103C6D37271,
    REQUEST_MODEL = 0x9DB903CF05D701C5,
    HAS_MODEL_LOADED = 0x622A2E49ED7C4747,
    SET_MODEL_AS_NO_LONGER_NEEDED = 0xD742B065B5269106,
    GET_CLOSEST_OBJECT_OF_TYPE = 0xB6C9BC961EBC05DD,
    FREEZE_ENTITY_POSITION = 0x294E68AB82610485,
    SET_ENTITY_ROTATION = 0x0121BBE16337CEB2,
    SET_ENTITY_COORDS_NO_OFFSET = 0x53E25C7ADC65CCAE,
    SET_ENTITY_COLLISION = 0xF6BAC47309907DF6,
    SET_ENTITY_AS_MISSION_ENTITY = 0xF7D1A79123E63D77,
    DELETE_OBJECT = 0x78DD3D9C6CE6EBD9,
    SHAPE_TEST_LOS_PROBE = 0x5CE1AA79C886F927,
    GET_SHAPE_TEST_RESULT = 0xAEF704E212175383,
    GET_SCREEN_COORD_FROM_WORLD_COORD = 0x3374F13934AF2850,
    CREATE_CAMERA = 0x15B993B9A8320786,
    SET_CAM_ACTIVE = 0x9EC7FF3778D6A435,
    SET_CAM_COORD = 0x611B6219061182BE,
    SET_CAM_ROT = 0xF52878E69C20597E,
    SET_CAM_FOV = 0x77262BD6D89991A6,
    RENDER_SCRIPT_CAMS = 0x1B6BD1B0CCD7EE98,
    DESTROY_CAM = 0x2802AEBAB1981F49,
    IS_CAM_RENDERING = 0x3AC92C60BBEA0759,
    GET_GAMEPLAY_CAM_COORD = 0xF467A691A6ACDFDF,
    GET_GAMEPLAY_CAM_ROT = 0xA7D6A859FDAD2D4A,
    GET_GAMEPLAY_CAM_FOV = 0x311391AF095691A5,
    GET_FINAL_RENDERED_CAM_COORD = 0x13D4BE90ACAD1FDA,
    SET_FOCUS_POS_AND_VEL = 0x99BABF1DDA091077,
    CLEAR_FOCUS = 0x1B6C104179335083,
};
constexpr uint32_t scripted_camera = 0x019286A9;     // joaat of "default_scripted_camera"
constexpr uint32_t cameras_allowed = 0x0AB7F998;     // 1.0.2.1: a byte that has to be 1 while a camera is made

using Cells = uint64_t[4];
struct Entity {
    uint64_t a = 0, b = 0;
    explicit operator bool() const { return a || b; }
    bool operator==(const Entity &o) const { return a == o.a && b == o.b; }
};

void logf(const char *format, ...) __attribute__((format(printf, 1, 2)));
void logf(const char *format, ...) {
    char line[400];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    pengvin::log(line);
}
bool call(uint64_t native, std::initializer_list<uint64_t> args, Cells &out) {
    memset(out, 0, sizeof out);
    return pengvin::host->natives.exists(native) && pengvin::invoke(native, args, out);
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
uint64_t cell(float v) { return pengvin::cell(v); }
uint64_t xy(V v) { return cell(v.x) | cell(v.y) << 32; }
uint64_t at(void *p) { return reinterpret_cast<uint64_t>(p); }
V vector(const Cells &out) { return {real(out[0]), real(out[0] >> 32), real(out[1])}; }
V place(uint64_t native) {
    Cells out;
    return call(native, {}, out) ? vector(out) : V{};
}
bool exists(Entity e) { return e && ask(DOES_ENTITY_EXIST, {e.a, e.b}); }
V coords(Entity e) {
    Cells out;
    call(GET_ENTITY_COORDS, {e.a, e.b, 0}, out);
    return vector(out);
}
uint64_t model_at(Entity e) {
    Cells out;
    return call(GET_ENTITY_MODEL, {e.a, e.b}, out) ? out[0] : 0;
}

struct Hit {
    bool hit = false;
    float far = 0;
    V at, normal{0, 0, 1};
    Entity what;
};
Hit probe(V from, V to, Entity past) {  // the world and objects
    Cells out;
    if (!call(SHAPE_TEST_LOS_PROBE, {xy(from), cell(from.z), xy(to), cell(to.z), 1 | 16, past.a, past.b, 4}, out) || !uint32_t(out[0]))
        return {};
    const uint64_t test = uint32_t(out[0]);
    alignas(16) float where[4] = {}, normal[4] = {};
    alignas(16) uint64_t what[2] = {};
    alignas(16) int32_t hit[4] = {};
    if (!call(GET_SHAPE_TEST_RESULT, {test, at(hit), at(where), at(normal), at(what), 0}, out) || uint32_t(out[0]) != 2 || !(hit[0] & 0xFF))
        return {};
    Hit h{true, 0, {where[0], where[1], where[2]}, {normal[0], normal[1], normal[2]}, {what[0], what[1]}};
    if (!finite(h.at))
        return {};
    if (!finite(h.normal) || std::fabs(length(h.normal) - 1) > .1f)
        h.normal = {0, 0, 1};
    h.far = length(h.at - from);
    return h;
}

std::unordered_map<uint64_t, Box> boxes;
const Box *box_of(uint64_t model) {
    if (const auto i = boxes.find(model); i != boxes.end())
        return &i->second;
    alignas(16) float low[4] = {}, high[4] = {};
    if (!model || !ask(IS_MODEL_VALID, {model}) || !call(GET_MODEL_DIMENSIONS, {model, at(low), at(high)}))
        return nullptr;
    const Box b{{low[0], low[1], low[2]}, {high[0], high[1], high[2]}};
    const V s = b.high - b.low;
    if (!finite(b.low) || !finite(b.high) || s.x < 0 || s.y < 0 || s.z < 0 || length(s) < .001f || length(s) > 2000)
        return nullptr;
    return &(boxes[model] = b);
}

// ---- what everything below shares

double seconds = 0, frame_time = 0;
bool ready = false, begun = false, opened = false;
Store store;
enum Stage { AWAY, OPENING, FLYING, LANDING };  // LANDING: the camera is the player's again, who is held until there is ground
Stage stage = AWAY;
std::atomic<bool> active{false};  // the keys, mouse and controller are the placer's
std::atomic<int> asked{0};        // 1: open, 2: leave
std::atomic<const char *> refused{nullptr};

std::string said;
double said_until = -1;
void say(const std::string &text, double time = 5) {
    logf("placer: %s", text.c_str());
    said = text, said_until = seconds + time;
}

struct Carry {
    bool on = false, fresh = false, preview = false;  // fresh: not placed yet. preview: the one shown while the list is open
    Thing thing;
    float lift = 0;
} carry;
uint64_t chosen = 0, aimed = 0;  // the numbers of placed things
Hit seen;                        // what the middle of the picture shows
uint64_t seen_model = 0;

struct Camera {
    V at;
    float pitch = 0, heading = 0, fov = 50;  // degrees
    int handle = 0, tries = 0;
    double since = 0, next_try = 0;
    bool shown = false;  // known to be what the player sees
    V front() const { return axes_of({pitch, 0, heading}).y; }
} cam;
Entity player;
V player_at;
double landing_since = 0;

// ---- keeping the placed objects around the player

namespace vise_part {
const vise_host_api_v1 *host = nullptr;
uint64_t create_object = 0;

bool invoke(uint64_t native, std::initializer_list<uint64_t> args, vise_native_ctx_v1 &c, uint32_t values = 1) {
    c = {};
    c.size = sizeof c;
    for (const uint64_t a : args)
        c.args[c.arg_count++] = a;
    return host->invoke_native(host->ctx, native, &c) == VISE_OK && c.return_count >= values;
}
// Every object around a place. False: the game gives no list now.
bool objects_near(V where, float reach, std::vector<Entity> &found) {
    constexpr uint64_t create_set = 0xCCDFF9A55E50E9F7, destroy_set = 0xEFAB646D8ED43960, item_at = 0xF05489EDD8A5D1D3, entities_near = 0xF9ACE1E1A64A83B4,
                       object_of_item = 0xAFE31A23E7FECC6D, objects = 3;
    found.clear();
    vise_native_ctx_v1 c;
    if (!invoke(create_set, {1}, c) || int32_t(c.returns[0]) <= 0)
        return false;
    const uint64_t set = uint32_t(c.returns[0]);
    const int count = invoke(entities_near, {xy(where), cell(where.z), cell(reach), set, objects}, c) ? std::min(80, int32_t(c.returns[0])) : 0;
    for (int i = 0; i < count; ++i) {
        if (!invoke(item_at, {uint64_t(i), set}, c) || !int32_t(c.returns[0]) || !invoke(object_of_item, {uint64_t(uint32_t(c.returns[0]))}, c, 2))
            continue;
        if (const Entity e{c.returns[0], c.returns[1]}; e && e.a != ~0ull && e.b != ~0ull)
            found.push_back(e);
    }
    invoke(destroy_set, {set}, c, 0);
    return true;
}
}  // namespace vise_part

constexpr size_t most_standing = 250;  // the game has room for a limited number of objects
constexpr int most_at_once = 4;

struct Live {
    enum Stage { NEW, LOADING, ASKING, MADE, STANDS, UNKNOWN, FAILED } stage = NEW;
    Thing want, shown;
    bool wanted = true, placed = false, loose = false;
    bool list = false;  // it is VISE's turn: to ask for it, or to list what is there
    double since = 0, next = 0;
    V asked;                     // where VISE was asked to make it
    std::vector<Entity> before;  // what was there already
    std::vector<Entity> found;   // and what is there now
    Entity what;
};
std::map<uint64_t, Live> live;
std::unordered_map<uint64_t, int> strikes;  // of a model: asked for and never seen
double select_at = 0;

void to(Live &l, Live::Stage s) { l.stage = s, l.since = seconds; }

bool near_enough(const Thing &t, V eye, bool stands) {
    const auto i = boxes.find(t.model);
    const float reach = std::clamp(60 + 25 * (i == boxes.end() ? 6.f : i->second.size()), 100.f, 400.f);
    return length(t.at - eye) < reach + (stands ? 40 : 0);
}
void select(V eye) {
    std::vector<std::pair<float, uint64_t>> close;
    for (const auto &[id, t] : store.things)
        if (near_enough(t, eye, live.count(id)))
            close.push_back({length(t.at - eye), id});
    if (close.size() > most_standing)
        std::nth_element(close.begin(), close.begin() + most_standing, close.end()), close.resize(most_standing);
    for (auto &[id, l] : live)
        l.wanted = false;
    for (const auto &[far, id] : close)
        live[id].wanted = true;
}

bool taken(Entity e) {
    return std::any_of(live.begin(), live.end(), [&](const auto &l) { return l.second.what == e; });
}
bool is_ours(const Live &l, Entity e, V one, V other) {
    if (!exists(e) || taken(e) || std::find(l.before.begin(), l.before.end(), e) != l.before.end() || model_at(e) != l.want.model)
        return false;
    const V where = coords(e);
    return length(where - one) < 1.5f || length(where - other) < 1.5f;
}
Entity closest(uint64_t model, V where) { return entity(GET_CLOSEST_OBJECT_OF_TYPE, {xy(where), cell(where.z), cell(1.f), model, 0, 0}); }
V lifted(const Live &l) {  // the game stands a new object on the spot it is asked for, by what the model has below its own point
    const Box *const b = box_of(l.want.model);
    return l.asked + V{0, 0, b ? -b->low.z : 0};
}
void take_away(Entity &e) {
    if (exists(e)) {
        call(SET_ENTITY_AS_MISSION_ENTITY, {e.a, e.b, 1, 1});
        alignas(16) uint64_t handle[2] = {e.a, e.b};
        call(DELETE_OBJECT, {at(handle)});
    }
    e = {};
}
void show(Live &l, bool loose) {
    if (l.placed && l.loose == loose && same(l.shown, l.want))
        return;
    const Entity e = l.what;
    const Thing &t = l.want;
    if (!l.placed || l.loose != loose)
        call(SET_ENTITY_COLLISION, {e.a, e.b, !loose, !loose, 0});
    call(SET_ENTITY_ROTATION, {e.a, e.b, xy({t.turn.pitch * per_degree, t.turn.roll * per_degree, 0}), cell(t.turn.heading * per_degree), 2, 1});
    call(SET_ENTITY_COORDS_NO_OFFSET, {e.a, e.b, xy(t.at), cell(t.at.z), 0, 0, 0, cell(0.f)});
    l.shown = t, l.placed = true, l.loose = loose;
}
// Another one of the same kind that is about to appear close by: they could be taken for each other.
bool crowded(uint64_t id, const Live &l) {
    return std::any_of(live.begin(), live.end(), [&](const auto &o) {
        return o.first != id && o.second.want.model == l.want.model && (o.second.stage == Live::ASKING || o.second.stage == Live::MADE) &&
               length((o.second.stage == Live::MADE ? o.second.asked : o.second.want.at) - l.want.at) < 8;
    });
}

void keep(V eye) {
    if (seconds >= select_at)
        select_at = seconds + .25, select(eye);
    if (carry.on)
        live[carry.thing.id].wanted = true;
    int busy = 0;
    for (const auto &[id, l] : live)
        busy += l.stage == Live::LOADING || l.stage == Live::ASKING || l.stage == Live::MADE;
    for (auto i = live.begin(); i != live.end();) {
        const uint64_t id = i->first;
        Live &l = i->second;
        const bool carried = carry.on && carry.thing.id == id;
        const Thing *const t = carried ? &carry.thing : store.find(id);
        const bool wanted = t && l.wanted;
        if (t)
            l.want = *t;
        const uint64_t model = l.want.model;
        if (!wanted && l.stage != Live::MADE) {
            if (l.stage == Live::STANDS)
                take_away(l.what);
            else if (l.stage == Live::LOADING || l.stage == Live::ASKING)
                call(SET_MODEL_AS_NO_LONGER_NEEDED, {model});
            i = live.erase(i);
            continue;
        }
        const double waited = seconds - l.since;
        switch (l.stage) {
        case Live::NEW:
        case Live::UNKNOWN:
            if (seconds < l.next || !vise_part::host || (busy >= most_at_once && !carried))
                break;
            if (strikes[model] >= 2) {
                to(l, Live::FAILED);
            } else if (!box_of(model)) {
                to(l, Live::UNKNOWN), l.next = seconds + 5;  // pieces of the map are only known in their own part of it
            } else {
                call(REQUEST_MODEL, {model});
                ++busy, l.next = seconds + 1, to(l, Live::LOADING);
            }
            break;
        case Live::LOADING:
            if (ask(HAS_MODEL_LOADED, {model}) || waited > 5) {  // of a piece of the map the game never says so, and it still can be made
                if (!crowded(id, l))
                    l.list = false, to(l, Live::ASKING);
            } else if (seconds > l.next) {
                l.next = seconds + 1, call(REQUEST_MODEL, {model});
            }
            break;
        case Live::ASKING:
            if (waited > 6) {
                logf("placer: VISE would not make %s", l.want.name.c_str());
                call(SET_MODEL_AS_NO_LONGER_NEEDED, {model});
                l.next = seconds + 5, to(l, Live::NEW);
                break;
            }
            // What is there of this kind before. VISE's tick adds the rest of the list, and asks.
            l.asked = l.want.at, l.before.clear(), l.list = true;
            for (const V where : {l.asked, lifted(l)})
                if (const Entity e = closest(model, where))
                    l.before.push_back(e);
            break;
        case Live::MADE: {
            const V one = l.asked, other = lifted(l);
            Entity e;
            for (const V where : {one, other})
                if (!e)
                    if (const Entity c = closest(model, where); is_ours(l, c, one, other))
                        e = c;
            for (const Entity c : l.found)
                if (!e && is_ours(l, c, one, other))
                    e = c;
            l.list = !e;
            if (e) {
                l.what = e, l.placed = false, l.found.clear(), l.before.clear();
                call(FREEZE_ENTITY_POSITION, {e.a, e.b, 1});
                call(SET_ENTITY_AS_MISSION_ENTITY, {e.a, e.b, 1, 1});
                call(SET_MODEL_AS_NO_LONGER_NEEDED, {model});
                strikes.erase(model), l.next = seconds + 1;
                to(l, Live::STANDS);
                show(l, carried);
            } else if (waited > 12) {
                logf("placer: %s was asked for at %.1f %.1f %.1f and did not come", l.want.name.c_str(), double(one.x), double(one.y), double(one.z));
                ++strikes[model], call(SET_MODEL_AS_NO_LONGER_NEEDED, {model});
                l.next = seconds + 2, to(l, Live::NEW);
            }
            break;
        }
        case Live::STANDS:
            if (seconds > l.next) {
                l.next = seconds + 1;
                if (!exists(l.what)) {  // the game cleared it away
                    l.what = {}, l.next = seconds + 2, to(l, Live::NEW);
                    break;
                }
            }
            show(l, carried);
            break;
        case Live::FAILED: break;
        }
        ++i;
    }
}
const char *trouble(uint64_t id) {  // why it isn't there
    if (!vise_part::host)
        return "VISE is not connected, so no object can be made";
    const auto i = live.find(id);
    if (i == live.end() || i->second.stage == Live::STANDS)
        return nullptr;
    return i->second.stage == Live::UNKNOWN ? "The game does not know this one here" : i->second.stage == Live::FAILED ? "The game would not make this one" : "Loading";
}
void clear_all() {
    for (auto &[id, l] : live)
        if (l.what)
            take_away(l.what);
    live.clear();
}

// ---- the camera

void make_camera() {
    const pengvin_host_api_t &h = *pengvin::host;
    const uintptr_t allowed = h.title_base + cameras_allowed;
    uint8_t was = 1;
    constexpr uint8_t yes = 1;
    const bool set = h.title_base && h.memory.read(allowed, &was, 1) && was == 0 && h.memory.write(allowed, &yes, 1);
    Cells out;
    const bool made = call(CREATE_CAMERA, {scripted_camera, 0}, out);
    if (set)
        h.memory.write(allowed, &was, 1);
    cam.handle = made ? int32_t(out[0]) : 0;
    logf("placer: camera %d (made %d, allowed %d)", cam.handle, made, was);
}
void aim_camera() {
    const uint64_t c = uint32_t(cam.handle);
    call(SET_CAM_COORD, {c, xy(cam.at), cell(cam.at.z), 1});
    call(SET_CAM_ROT, {c, xy({cam.pitch * per_degree, 0, 0}), cell(cam.heading * per_degree), 2, 1});
    call(SET_CAM_FOV, {c, cell(cam.fov)});
    call(SET_CAM_ACTIVE, {c, 1});
    call(RENDER_SCRIPT_CAMS, {1, 0, 0, 1, 0, 0});
    call(SET_FOCUS_POS_AND_VEL, {xy(cam.at), cell(cam.at.z), 0, 0});  // the game loads the world around it
}
void drop_camera() {
    if (!cam.handle)
        return;
    const uint64_t c = uint32_t(cam.handle);
    call(RENDER_SCRIPT_CAMS, {0, 0, 0, 1, 0, 0});
    call(SET_CAM_ACTIVE, {c, 0});
    call(DESTROY_CAM, {c, 0});
    call(CLEAR_FOCUS, {});
    cam.handle = 0;
}

// Where something is in the picture, worked out from the camera, so that lines which leave the picture can be cut. How wide the
// picture is comes from the game, by one point, whenever the camera rests.
float scale_x = 0, scale_y = 0;
void measure_view() {
    static V last;
    static float last_pitch = 0, last_heading = 0;
    static int rests = 0;
    rests = length(cam.at - last) < 1e-4f && last_pitch == cam.pitch && last_heading == cam.heading ? rests + 1 : 0;
    last = cam.at, last_pitch = cam.pitch, last_heading = cam.heading;
    if (!scale_y) {
        scale_y = .5f / std::tan(cam.fov / 2 * per_degree);
        scale_x = scale_y / world::aspect;
    }
    if (rests < 4 || rests % 30 != 4)
        return;
    const Axes a = axes_of({cam.pitch, 0, cam.heading});
    const V p = cam.at + a.y * 10.f + a.x * 2.f + a.z * 1.f;
    alignas(16) float sx[4] = {}, sy[4] = {};
    if (!ask(GET_SCREEN_COORD_FROM_WORLD_COORD, {xy(p), cell(p.z), at(sx), at(sy)}))
        return;
    const float x = (sx[0] - .5f) * 5, y = (.5f - sy[0]) * 10;
    if (std::isfinite(x) && std::isfinite(y) && x > .1f && x < 5 && y > .1f && y < 5)
        scale_x = x, scale_y = y;
}
void outline(const Thing &t, uint32_t rgba, std::vector<world::Quad> &lines) {
    const Box *const b = box_of(t.model);
    if (!b)
        return;
    V c[8];
    corners(t, *b, c);
    const Axes a = axes_of({cam.pitch, 0, cam.heading});
    for (V &p : c)
        p = p - cam.at, p = {dot(p, a.x), dot(p, a.y), dot(p, a.z)};
    for (int i = 0; i < 8; ++i)
        for (const int bit : {1, 2, 4}) {
            if (i & bit)
                continue;
            V p = c[i], q = c[i | bit];
            constexpr float near = .1f;
            if (p.y < near && q.y < near)
                continue;
            if (p.y < near)
                p = p + (q - p) * ((near - p.y) / (q.y - p.y));
            else if (q.y < near)
                q = q + (p - q) * ((near - q.y) / (p.y - q.y));
            const float ax = .5f + p.x / p.y * scale_x, ay = .5f - p.z / p.y * scale_y, bx = .5f + q.x / q.y * scale_x, by = .5f - q.z / q.y * scale_y;
            if (std::max({std::fabs(ax), std::fabs(ay), std::fabs(bx), std::fabs(by)}) < 60)
                lines.push_back(world::stroke(ax, ay, bx, by, .0022f, world::aspect, rgba));
        }
}

// ---- the list of models

struct Model {
    int kind;
    std::string name;
    uint64_t model;
};
constexpr struct {
    const char *kind, *names;
} kinds[] = {
#include "placer_names.inc"
};
constexpr int kind_count = int(sizeof kinds / sizeof *kinds), rows_shown = 20;
std::vector<Model> models;
std::unordered_map<uint64_t, std::string> name_by_model;
void read_models() {
    if (!models.empty())
        return;
    for (int k = 0; k < kind_count; ++k) {
        const std::string all = kinds[k].names;
        for (size_t from = 0; from < all.size();) {
            const size_t end = std::min(all.find(' ', from), all.size());
            if (end > from) {
                const std::string name = all.substr(from, end - from);
                models.push_back({k, name, model_of(name)});
                name_by_model[models.back().model] = name;
            }
            from = end + 1;
        }
    }
}
struct List {
    std::atomic<bool> open{false};
    int kind = 0, row = 0;
    std::string typed;
    bool old = false;  // typed before it was closed: the first new letter starts anew
    std::vector<Model> rows;
    std::vector<bool> known;
    double known_at = 0, moved_at = 0;
    uint64_t previewed = 0;
} list;
void fill_list() {
    list.rows.clear(), list.row = 0, list.known_at = 0, list.moved_at = seconds;
    std::set<uint64_t> had;
    for (const Model &m : models)
        if (list.typed.empty() ? m.kind == list.kind : matches(m.name, list.typed) && had.insert(m.model).second)
            list.rows.push_back(m);
    // Names that begin with what was typed come first, and of those the short ones.
    if (!list.typed.empty())
        std::stable_sort(list.rows.begin(), list.rows.end(), [](const Model &a, const Model &b) {
            const auto rank = [](const Model &m) { return plain(m.name).rfind(list.typed, 0) == 0 ? m.name.size() : 1000; };
            return rank(a) < rank(b);
        });
    if (list.rows.empty() && list.typed.size() > 3) {  // a name that isn't in the list
        std::string name = list.typed;
        std::replace(name.begin(), name.end(), ' ', '_');
        list.rows.push_back({0, name, model_of(name)});
    }
}

// ---- keys, mouse and controller

struct Press {
    uint8_t vk;
    bool shift, ctrl, alt;
};
std::mutex input_lock;
std::vector<Press> presses;
std::set<uint8_t> took;  // the end of a key goes where its start went
int look_x = 0, look_y = 0, wheel = 0;
uint8_t mouse_now = 0, mouse_pressed = 0, mouse_kept = 0;
pengvin_pad_t pads[8] = {};
bool pad_there[8] = {};
uint32_t pad_kept = 0;  // pressed when the placer closed: kept from the game until they are let go
bool by_pad = false;    // the hints name its buttons
uint32_t (*pad_before)(uintptr_t, uint32_t, bool, pengvin_pad_t *) = nullptr;
bool (*mouse_before)(uintptr_t, uint8_t, int32_t, int32_t, int32_t) = nullptr;

bool on_mouse(uintptr_t user, uint8_t buttons, int32_t dx, int32_t dy, int32_t turned_by) {
    {
        std::lock_guard<std::mutex> hold(input_lock);
        const uint8_t fresh = buttons & ~mouse_now;
        mouse_now = buttons;
        if (active) {
            mouse_pressed |= fresh, look_x += dx, look_y += dy, wheel += turned_by;
            return true;
        }
        if (mouse_kept &= buttons)
            return true;
    }
    return mouse_before && mouse_before(user, buttons, dx, dy, turned_by);
}
uint32_t on_gamepad(uintptr_t user, uint32_t slot, bool connected, pengvin_pad_t *pad) {
    uint32_t kept = 0;
    bool mine;
    {
        std::lock_guard<std::mutex> hold(input_lock);
        mine = active;
        if (slot < 8)
            pad_there[slot] = connected && pad, pads[slot] = pad_there[slot] ? *pad : pengvin_pad_t{};
        if (!mine && connected && pad && pad_kept) {
            uint32_t down = 0;
            for (int i = 0; i < 8; ++i)
                down |= pads[i].buttons;
            pad_kept &= down, kept = pad_kept;
        }
    }
    if (!mine)
        return kept | (pad_before ? pad_before(user, slot, connected, pad) : 0);
    pengvin_pad_t still{};
    if (pad_before)
        pad_before(user, slot, connected, &still);  // for them nothing is pressed
    if (connected && pad) {  // the buttons stay for the launcher, whose own combinations have to go on working
        const uint32_t buttons = pad->buttons;
        *pad = {};
        pad->buttons = buttons;
    }
    return ~0u;
}
bool held(uint8_t vk) { return pengvin::host->input.is_key_down(vk); }

struct Pad {
    uint32_t now = 0, last = 0, pressed = 0, released = 0;
    float lx = 0, ly = 0, rx = 0, ry = 0, up = 0;
    double since[14] = {}, next[14] = {};
    bool list_spoiled = false;
} pad;
float soft(float v) {  // around the middle a stick says nothing, and small moves are slow
    const float a = std::fabs(v);
    return a < .15f ? 0 : std::copysign(std::pow(std::min((a - .15f) / .85f, 1.f), 1.7f), v);
}
void read_pad() {
    pengvin_pad_t all{};
    {
        std::lock_guard<std::mutex> hold(input_lock);
        for (int i = 0; i < 8; ++i) {
            const pengvin_pad_t &p = pads[i];
            all.buttons |= p.buttons;
            const auto more = [](float &a, float b) { a = std::isfinite(b) && std::fabs(b) > std::fabs(a) ? b : a; };
            more(all.left_x, p.left_x), more(all.left_y, p.left_y), more(all.right_x, p.right_x), more(all.right_y, p.right_y);
            more(all.left_trigger, p.left_trigger), more(all.right_trigger, p.right_trigger);
        }
    }
    pad.last = pad.now, pad.now = all.buttons;
    pad.pressed = pad.now & ~pad.last, pad.released = pad.last & ~pad.now;
    for (int i = 0; i < 14; ++i)
        if (pad.pressed >> i & 1)
            pad.since[i] = seconds, pad.next[i] = seconds + .35;
    pad.lx = soft(all.left_x), pad.ly = soft(all.left_y), pad.rx = soft(all.right_x), pad.ry = soft(all.right_y);
    pad.up = soft(all.right_trigger) - soft(all.left_trigger);
    if (pad.now || pad.lx || pad.ly || pad.rx || pad.ry || pad.up)
        by_pad = true;
}
bool hit_button(uint32_t button) { return pad.pressed & button; }
bool again(uint32_t button) {  // pressed, and over and over while it is held
    if (pad.pressed & button)
        return true;
    const int i = __builtin_ctz(button);
    if (!(pad.now & button) || seconds < pad.next[i])
        return false;
    pad.next[i] = seconds + .07;
    return true;
}
void forget_input() {
    std::lock_guard<std::mutex> hold(input_lock);
    presses.clear();
    look_x = look_y = wheel = 0, mouse_pressed = 0;
}
void want_text(bool yes) {
    const auto &ext = pengvin::host->input_ext;
    if (ext.set_want_text)
        ext.set_want_text(ext.ctx, yes);
    uint32_t some[64];
    while (yes && ext.drain_typed && ext.drain_typed(ext.ctx, some, 64) == 64) {
    }
}

// ---- what the player does

void close_list() {
    if (list.open.exchange(false))
        want_text(false);
    if (carry.on && carry.preview)
        carry = {};
    list.previewed = 0;
    pad.list_spoiled = true;  // the Y that closed it does not open it again
}
void let_go() {
    if (list.open)
        return close_list();
    if (carry.on)
        carry = {};
    else
        chosen = 0;
}
void carry_new(uint64_t model, const std::string &name, Turn turn, bool preview) {
    carry = {};
    carry.on = carry.fresh = true, carry.preview = preview;
    carry.thing = {store.new_id(), model, name, cam.at + cam.front() * 12.f, turn};
    chosen = 0;
}
std::string name_for(uint64_t model) {
    const auto i = name_by_model.find(model);
    return i != name_by_model.end() ? i->second : "model " + hex(model);
}
void open_list() {
    if (carry.on && !carry.preview)
        carry = {};
    chosen = 0;
    list.open = true, list.old = true, list.moved_at = seconds;
    want_text(true);
    if (list.rows.empty())
        fill_list();
}
void pick_up_or_put_down() {
    if (carry.on) {
        if (carry.fresh && !box_of(carry.thing.model))
            return say("The game does not know this one here, so it can't be placed");
        store.set(carry.thing, carry.fresh ? "place " + plain(carry.thing.name) : "move " + plain(carry.thing.name), seconds);
        chosen = carry.thing.id;
        carry = {};
    } else if (aimed) {
        const Thing *const t = store.find(aimed);
        if (t)
            carry = {}, carry.on = true, carry.thing = *t, chosen = aimed;
    } else if (chosen) {
        chosen = 0;
    } else {
        say(by_pad ? "Look at an object you placed, or press Y for the list" : "Look at an object you placed, or press Tab for the list");
    }
}
void copy_one() {
    const Thing *const t = carry.on ? &carry.thing : store.find(chosen ? chosen : aimed);
    if (!t)
        return say("Look at an object you placed to copy it");
    const Thing from = *t;
    if (carry.on && carry.fresh)
        return;
    carry_new(from.model, from.name, from.turn, false);
}
void take_model() {
    if (aimed)
        return copy_one();
    if (!seen_model || !ask(IS_MODEL_VALID, {seen_model}))
        return say("That is part of the map itself, so it can't be copied");
    carry_new(seen_model, name_for(seen_model), {0, 0, wrap(cam.heading)}, false);
}
void delete_one() {
    if (carry.on && carry.fresh)
        return let_go();
    const uint64_t id = carry.on ? carry.thing.id : chosen ? chosen : aimed;
    if (!store.find(id))
        return say("Look at an object you placed to delete it");
    carry = {}, chosen = 0, aimed = 0;
    store.remove(id);
    say(by_pad ? "Deleted. Menu brings it back" : "Deleted. Z brings it back");
}
void change(const Thing &t, const std::string &what) {
    if (carry.on)
        carry.thing = t;
    else
        store.set(t, what, seconds, true);
}
const Thing *in_hand() { return carry.on ? &carry.thing : store.find(chosen); }
void turn_by(float heading, float pitch, float roll) {
    const Thing *const t = in_hand();
    const Box *const b = t ? box_of(t->model) : nullptr;
    if (!b)
        return;
    Thing to = *t;
    to.turn = {wrap(to.turn.pitch + pitch), wrap(to.turn.roll + roll), wrap(to.turn.heading + heading)};
    // Around the middle of the object, not around the model's own point, which may be at a corner.
    to.at = to.at + turned(axes_of(t->turn), b->middle()) - turned(axes_of(to.turn), b->middle());
    change(to, "turn " + plain(to.name));
}
void step_by(int right, int ahead, int up, float size) {
    const Thing *const t = in_hand();
    if (!t)
        return;
    if (carry.on) {  // it goes where the camera looks; only its height is its own
        carry.lift += float(up) * size;
        return;
    }
    Thing to = *t;
    to.at = to.at + (step_way(to.turn.heading, cam.heading, right, ahead) + V{0, 0, float(up)}) * size;
    change(to, "move " + plain(to.name));
}
void to_ground() {
    const Thing *const t = in_hand();
    const Box *const b = t ? box_of(t->model) : nullptr;
    if (!b)
        return;
    if (carry.on) {
        carry.lift = 0;
        return;
    }
    const V middle = t->at + turned(axes_of(t->turn), b->middle());
    const float half = reach_along(t->turn, *b, {0, 0, 1});
    const auto l = live.find(t->id);
    const Hit h = probe(middle, middle - V{0, 0, half + 60}, l != live.end() ? l->second.what : Entity{});
    if (!h.hit)
        return say("There is no ground below it");
    Thing to = *t;
    to.at.z += h.at.z + half - middle.z;
    change(to, "move " + plain(to.name));
}
void upright() {
    if (const Thing *const t = in_hand())
        turn_by(0, -t->turn.pitch, -t->turn.roll);
}
void step_back(bool undo) {
    if (carry.on)
        carry = {};
    const auto [id, what] = undo ? store.undo() : store.redo();
    select_at = 0;
    if (!id)
        return say(undo ? "Nothing to undo" : "Nothing to do again");
    say((undo ? "Undone: " : "Done again: ") + what);
    if (!store.find(chosen))
        chosen = 0;
}

void leave_now(const std::string &why = "") {
    if (stage != OPENING && stage != FLYING)
        return;
    if (!why.empty())
        say(why, 8);
    close_list();
    carry = {}, chosen = aimed = 0;
    drop_camera();
    {
        std::lock_guard<std::mutex> hold(input_lock);
        active = false;
        mouse_kept = mouse_now, pad_kept = pad.now;
    }
    pengvin::host->input.focus(pengvin::host->input.ctx, false);
    world::show(world::PLACED, {});
    stage = LANDING, landing_since = seconds;
    logf("placer: closed, %zu objects placed", store.things.size());
}
void open_now() {
    if (const char *const why = refused.exchange(nullptr))
        return say(why);
    if (stage != AWAY)
        return;
    if (!opened)
        return say("Your placed objects could not be read, so nothing can be placed. OffTheRails.log says more", 10);
    if (!vise_part::host)
        return say("VISE is not connected, and it makes the objects. Turn it on in the Mods tab and start the game again", 10);
    if (!exists(player) || ask(IS_ENTITY_DEAD, {player.a, player.b}) || ask(IS_PLAYER_SWITCH_IN_PROGRESS, {}))
        return;
    if (entity(GET_VEHICLE_PED_IS_USING, {player.a, player.b, 0}))
        return say("Get out first. Objects are placed on foot");
    if (ask(IS_ENTITY_FROZEN, {player.a, player.b}))
        return say("Not now. Finish what you are doing first");
    read_models();
    Cells out;
    cam = {};
    cam.at = place(GET_GAMEPLAY_CAM_COORD);
    if (length(cam.at - player_at) > 50)
        cam.at = player_at + V{0, 0, 2};
    if (call(GET_GAMEPLAY_CAM_ROT, {2}, out)) {
        const V r = vector(out);
        cam.pitch = std::clamp(r.x / per_degree, -85.f, 85.f), cam.heading = wrap(r.z / per_degree);
    }
    if (call(GET_GAMEPLAY_CAM_FOV, {}, out))
        cam.fov = std::clamp(real(out[0]), 40.f, 70.f);
    scale_x = scale_y = 0;
    call(FREEZE_ENTITY_POSITION, {player.a, player.b, 1});
    forget_input();
    active = true;
    pengvin::host->input.focus(pengvin::host->input.ctx, true);
    pad.now = ~0u, pad.list_spoiled = true;  // what is held from before is no press
    stage = OPENING;
    logf("placer: opening at %.1f %.1f %.1f", double(cam.at.x), double(cam.at.y), double(cam.at.z));
}
void land() {
    if (exists(player)) {
        const Hit ground = probe(player_at + V{0, 0, .5f}, player_at - V{0, 0, 4}, player);
        if (!ground.hit && seconds - landing_since < 6)
            return;
        call(FREEZE_ENTITY_POSITION, {player.a, player.b, 0});
    }
    stage = AWAY;
}

void use_list(const std::vector<Press> &keys, int wheeled, uint8_t clicked) {
    const auto &ext = pengvin::host->input_ext;
    std::string before = list.typed;
    uint32_t letters[64];
    const size_t count = ext.drain_typed ? ext.drain_typed(ext.ctx, letters, 64) : 0;
    for (size_t i = 0; i < count; ++i) {
        const uint32_t c = letters[i];
        const char low = char(c >= 'A' && c <= 'Z' ? c + 32 : c);
        if (((c < 128 && low >= 'a' && low <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == ' ') && list.typed.size() < 40) {
            if (list.old)
                list.typed.clear();
            list.old = false, list.typed += low;
        }
    }
    int by = -wheeled, side = 0;
    bool enter = clicked & 1, close = clicked & 2;
    for (const Press &k : keys)
        switch (k.vk) {
        case PENGVIN_VK_BACK:
            list.old = false;
            if (!list.typed.empty())
                list.typed.pop_back();
            break;
        case PENGVIN_VK_UP: --by; break;
        case PENGVIN_VK_DOWN: ++by; break;
        case PENGVIN_VK_PRIOR: by -= rows_shown; break;
        case PENGVIN_VK_NEXT: by += rows_shown; break;
        case PENGVIN_VK_LEFT: --side; break;
        case PENGVIN_VK_RIGHT: ++side; break;
        case PENGVIN_VK_RETURN: enter = true; break;
        case PENGVIN_VK_TAB:
        case PENGVIN_VK_ESCAPE: close = true; break;
        default: break;
        }
    if (!(pad.now & PENGVIN_PAD_RIGHT_THUMB)) {
        by += again(PENGVIN_PAD_DPAD_DOWN) - again(PENGVIN_PAD_DPAD_UP);
        side += again(PENGVIN_PAD_DPAD_RIGHT) - again(PENGVIN_PAD_DPAD_LEFT);
    }
    by += rows_shown * (again(PENGVIN_PAD_RIGHT_SHOULDER) - again(PENGVIN_PAD_LEFT_SHOULDER));
    enter |= hit_button(PENGVIN_PAD_A), close |= hit_button(PENGVIN_PAD_B | PENGVIN_PAD_Y);
    if (side) {
        list.typed.clear(), before = "?";
        list.kind = ((list.kind + side) % kind_count + kind_count) % kind_count;
    }
    if (list.typed != before)
        fill_list();
    const int many = int(list.rows.size());
    if (by && many) {
        const int was = list.row;
        list.row = std::clamp(list.row + by, 0, many - 1);
        if (was == list.row && std::abs(by) == 1)
            list.row = by > 0 ? 0 : many - 1;
        list.moved_at = seconds, list.known_at = 0;
    }
    if (close)
        return close_list();
    if (!many) {
        if (carry.preview)
            carry = {};
        list.previewed = 0;
        return;
    }
    const Model &m = list.rows[size_t(list.row)];
    if (m.model != list.previewed && (enter || seconds - list.moved_at > .35)) {
        list.previewed = m.model;
        const Turn facing{0, 0, wrap(cam.heading)};
        carry_new(m.model, m.name, carry.on ? carry.thing.turn : facing, true);
    }
    if (enter) {
        if (!box_of(m.model))
            return say("The game does not know this one here");
        carry.preview = false;
        close_list();
    }
}

void use_keys(const std::vector<Press> &keys, int wheeled, uint8_t clicked) {
    for (const Press &k : keys) {
        const float size = k.shift ? 1.f : k.ctrl ? .02f : .1f;
        switch (k.vk) {
        case PENGVIN_VK_RETURN: pick_up_or_put_down(); break;
        case PENGVIN_VK_BACK: let_go(); break;
        case PENGVIN_VK_TAB: open_list(); return;
        case PENGVIN_VK_ESCAPE: return leave_now();
        case PENGVIN_VK_DELETE: delete_one(); break;
        case PENGVIN_VK_UP: step_by(0, 1, 0, size); break;
        case PENGVIN_VK_DOWN: step_by(0, -1, 0, size); break;
        case PENGVIN_VK_LEFT: step_by(-1, 0, 0, size); break;
        case PENGVIN_VK_RIGHT: step_by(1, 0, 0, size); break;
        case PENGVIN_VK_PRIOR: step_by(0, 0, 1, size); break;
        case PENGVIN_VK_NEXT: step_by(0, 0, -1, size); break;
        case 'X': copy_one(); break;
        case 'V': take_model(); break;
        case 'G': to_ground(); break;
        case 'N': upright(); break;
        case 'Z': step_back(!k.shift); break;
        case 'Y': step_back(false); break;
        default: break;
        }
    }
    if (clicked & 1)
        pick_up_or_put_down();
    if (clicked & 2)
        let_go();
    if (wheeled) {
        const bool tilt = held(PENGVIN_VK_CONTROL), roll = held(PENGVIN_VK_MENU);
        const float by = float(std::clamp(wheeled, -8, 8)) * (held(PENGVIN_VK_SHIFT) ? 1.f : 5.f);
        turn_by(tilt || roll ? 0 : by, tilt ? by : 0, roll && !tilt ? by : 0);
    }

    // The controller. A press of the right stick, and Y, start combinations of the menu's: the arrows are theirs then.
    const bool theirs = pad.now & (PENGVIN_PAD_RIGHT_THUMB | PENGVIN_PAD_Y);
    constexpr uint32_t arrows = PENGVIN_PAD_DPAD_UP | PENGVIN_PAD_DPAD_DOWN | PENGVIN_PAD_DPAD_LEFT | PENGVIN_PAD_DPAD_RIGHT;
    if (hit_button(PENGVIN_PAD_Y))
        pad.list_spoiled = false;
    pad.list_spoiled |= (pad.now & PENGVIN_PAD_Y) && (pad.now & arrows);
    if (hit_button(PENGVIN_PAD_A))
        pick_up_or_put_down();
    if (hit_button(PENGVIN_PAD_X))
        copy_one();
    if (hit_button(PENGVIN_PAD_LEFT_THUMB))
        take_model();
    if (hit_button(PENGVIN_PAD_VIEW))
        delete_one();
    if (hit_button(PENGVIN_PAD_MENU))
        step_back(true);
    if (in_hand()) {
        const float by = 5.f * float(again(PENGVIN_PAD_LEFT_SHOULDER) - again(PENGVIN_PAD_RIGHT_SHOULDER));
        if (by != 0)
            turn_by(by, 0, 0);
        if (!theirs) {
            const int up = again(PENGVIN_PAD_DPAD_UP) - again(PENGVIN_PAD_DPAD_DOWN), side = again(PENGVIN_PAD_DPAD_RIGHT) - again(PENGVIN_PAD_DPAD_LEFT);
            if (up || side)
                step_by(side, 0, up, .1f);
        }
    }
    if ((pad.released & PENGVIN_PAD_Y) && !pad.list_spoiled)
        return open_list();
    if (hit_button(PENGVIN_PAD_B)) {
        if (carry.on || chosen)
            let_go();
        else
            leave_now();
    }
}

// Moves the camera and says what it looks at.
void fly(int dx, int dy) {
    const bool typing = list.open;
    const float t = float(std::min(frame_time, .1));
    const auto way = [&](uint8_t more, uint8_t less) { return typing ? 0.f : float(held(more)) - float(held(less)); };
    const float look = .09f * cam.fov / 50, stick = 110 * t;
    cam.heading = wrap(cam.heading - float(dx) * look - pad.rx * stick - (typing ? 0 : float(held(0x66)) - float(held(0x64))) * 70 * t);
    cam.pitch = std::clamp(cam.pitch - float(dy) * look + pad.ry * stick * .8f + (typing ? 0 : float(held(0x68)) - float(held(0x62))) * 50 * t, -89.f, 89.f);
    const Axes a = axes_of({cam.pitch, 0, cam.heading});
    V go = a.y * (way('W', 'S') + pad.ly) + a.x * (way('D', 'A') + pad.lx) + V{0, 0, 1} * (way('E', 'Q') + pad.up);
    if (length(go) > 1)
        go = go * (1 / length(go));
    const bool hands = in_hand();
    const bool fast = (!typing && held(PENGVIN_VK_SHIFT)) || (!hands && !typing && (pad.now & PENGVIN_PAD_RIGHT_SHOULDER)),
               slow = (!typing && held(PENGVIN_VK_MENU)) || (!hands && !typing && (pad.now & PENGVIN_PAD_LEFT_SHOULDER));
    cam.at = cam.at + go * (t * (fast ? 40.f : slow ? 1.5f : 8.f));
    constexpr float leash = 300;  // the game only has the world around the player
    if (const V off = cam.at - player_at; length(off) > leash) {
        cam.at = player_at + off * (leash / length(off));
        if (seconds > said_until)
            say("This is as far as the camera goes. Leave, and walk or drive closer", 3);
    }
}
void look() {
    const V front = cam.front();
    const auto mine = carry.on ? live.find(carry.thing.id) : live.end();
    seen = probe(cam.at, cam.at + front * 150.f, mine != live.end() ? mine->second.what : Entity{});
    seen_model = seen.hit && seen.what ? model_at(seen.what) : 0;
    aimed = 0;
    if (!carry.on) {
        float least = 1e9f;
        for (const auto &[id, l] : live) {
            if (l.stage != Live::STANDS)
                continue;
            if (seen.hit && seen.what == l.what) {
                aimed = id;
                break;
            }
            // Pieces of the map can't be hit, so their box counts. Of two, the smaller one is meant.
            if (const Box *const b = box_of(l.want.model); b && b->size() < least)
                if (const float far = ray(cam.at, front, l.want, *b); far > 0 && far < (seen.hit ? seen.far + .1f : 150))
                    aimed = id, least = b->size();
        }
        return;
    }
    const Box *const b = box_of(carry.thing.model);
    if (!b)
        return;
    Thing &t = carry.thing;
    if (seen.hit && seen.far < 100)
        t.at = resting(t.turn, *b, seen.at, seen.normal);
    else
        t.at = cam.at + front * (6 + b->size()) - turned(axes_of(t.turn), b->middle());
    t.at.z += carry.lift;
}

std::vector<std::string> panel;
void write_panel() {
    panel.clear();
    const auto what = [](const Thing &t) { return plain(t.name); };
    const Thing *const t = in_hand(), *const a = store.find(aimed);
    if (carry.on)
        panel.push_back((carry.fresh ? "New: " : "Moving: ") + what(*t));
    else if (t)
        panel.push_back("Chosen: " + what(*t));
    else if (a)
        panel.push_back("Looking at: " + what(*a));
    else if (seen_model)
        panel.push_back("The game's own: " + plain(name_for(seen_model)));
    else
        panel.push_back("Nothing chosen");
    const Thing *const shown = t ? t : a;
    const char *const why = shown ? trouble(shown->id) : nullptr;
    char text[96];
    if (why)
        panel.push_back(why);
    else if (shown) {
        snprintf(text, sizeof text, "Turned %.0f, tilt %.0f, roll %.0f", double(shown->turn.heading), double(shown->turn.pitch), double(shown->turn.roll));
        panel.push_back(text);
    } else
        panel.push_back("");
    panel.push_back(std::to_string(store.things.size()) + (store.things.size() == 1 ? " object placed" : " objects placed") + (store.dirty ? "" : ", saved"));
    panel.push_back("");
    const std::vector<const char *> pad_loose{"A: pick up what you look at", "Y: list of objects", "X: copy it", "Left stick click: copy the game's own", "View: delete it",
                                              "Menu: undo", "Left stick, triggers: fly", "RB fast, LB slow", "B: leave"},
        pad_hand{"A: put down / pick up", "LB, RB: turn", "D-pad: height and sideways", "X: copy", "View: delete", "Menu: undo", "B: let go"},
        loose{"Click: pick up what you look at", "Tab: list of objects", "X: copy it    V: copy the game's own", "Del: delete it", "Z: undo    Y: again", "W A S D, E, Q: fly",
              "Shift fast, Alt slow", "Esc: leave"},
        hand{"Click: put down / pick up", "Wheel: turn (Shift fine)", "Ctrl + wheel: tilt    Alt: roll", "Page up, down: height", "Arrows: move (Shift more, Ctrl less)",
             "G: to the ground    N: upright", "X: copy    Del: delete", "Z: undo    Y: again", "Right click: let go"};
    for (const char *line : by_pad ? (t ? pad_hand : pad_loose) : (t ? hand : loose))
        panel.push_back(line);
}
bool show_help = true;

void work() {
    std::vector<Press> keys;
    int dx, dy, wheeled;
    uint8_t clicked;
    {
        std::lock_guard<std::mutex> hold(input_lock);
        keys.swap(presses);
        dx = look_x, dy = look_y, wheeled = wheel, clicked = mouse_pressed;
        look_x = look_y = wheel = 0, mouse_pressed = 0;
    }
    if (dx || dy || wheeled || clicked || !keys.empty())
        by_pad = false;
    read_pad();
    if (ask(IS_ENTITY_DEAD, {player.a, player.b}) || ask(IS_PLAYER_SWITCH_IN_PROGRESS, {}))
        return leave_now("The object placer closed");
    if (!cam.handle) {
        if (seconds < cam.next_try)
            return;
        if (++cam.tries > 5)
            return leave_now("The game gives no free camera now. Try again in a moment");
        make_camera();
        cam.next_try = seconds + 1.2;
        if (!cam.handle)
            return;
        cam.since = seconds;
        stage = FLYING;
    }
    for (const Press &k : keys)
        if (k.vk == 'H' && !list.open)
            show_help = !show_help;
    if (list.open)
        use_list(keys, wheeled, clicked);
    else
        use_keys(keys, wheeled, clicked);
    if (stage != FLYING)
        return;
    fly(dx, dy);
    aim_camera();
    if (!cam.shown) {
        cam.shown = ask(IS_CAM_RENDERING, {uint32_t(cam.handle)}) || length(place(GET_FINAL_RENDERED_CAM_COORD) - cam.at) < 2;
        if (cam.shown)
            logf("placer: the camera is on after %.1f s", seconds - cam.since);
        else if (seconds - cam.since > 3)
            return leave_now("The free camera does not show, so the placer closed. OffTheRails.log says more");
    }
    look();
    measure_view();
    std::vector<world::Quad> lines;
    if (const Thing *const t = in_hand())
        outline(*t, carry.on ? 0xFFB52EE0 : 0x4CD07DE0, lines);
    if (const Thing *const t = !carry.on && aimed != chosen ? store.find(aimed) : nullptr)
        outline(*t, 0xFFFFFFA0, lines);
    world::show(world::PLACED, std::move(lines));
    if (list.open && seconds >= list.known_at) {
        list.known_at = seconds + 1;
        list.known.assign(list.rows.size(), true);
        const int first = std::max(0, list.row - rows_shown);
        for (int i = first; i < std::min(int(list.rows.size()), list.row + rows_shown + 1); ++i)
            list.known[size_t(i)] = ask(IS_MODEL_VALID, {list.rows[size_t(i)].model});
    }
    write_panel();
}

void save(double wait) {
    static double since = -1, next = 0;
    if (!store.dirty) {
        since = -1;
        return;
    }
    if (since < 0)
        since = seconds;
    if (seconds - since < wait || seconds < next)
        return;
    if (!store.save()) {
        next = seconds + 10;
        say("Your placed objects could not be saved. Is the disk full?", 8);
    }
    since = -1;
}

std::filesystem::path folder(pengvin_utf8_t dir) { return std::string(reinterpret_cast<const char *>(dir.data), dir.len); }
void run() {
    opened = store.open(folder(pengvin::host->data_dir), folder(pengvin::host->mod_dir));
    logf("placer: %zu objects placed%s, %d lines not understood", store.things.size(), opened ? "" : ", but your file can't be read, so nothing is saved", store.bad_lines);
    for (;; pengvin::host->fibers.wait(pengvin::host->fibers.ctx, 0)) {
        const int what = asked.exchange(0);
        if (!ready) {
            if (stage == OPENING || stage == FLYING)
                leave_now("The object placer closed");
            save(0);
            continue;
        }
        player = entity(PLAYER_PED_ID, {});
        if (!exists(player))
            continue;
        player_at = coords(player);
        if (what == 1)
            open_now();
        else if (what == 2)
            leave_now();
        if (stage == OPENING || stage == FLYING)
            work();
        else if (stage == LANDING)
            land();
        keep(stage == FLYING ? cam.at : player_at);
        save(1);
    }
}
void run_safely(uintptr_t) {
    try {
        run();
    } catch (const std::exception &e) {
        logf("placer: ended by an error: %s", e.what());
    }
    active = false;
}

// ---- drawing

void draw_list() {
    constexpr float x = .012f, y = .1f, w = .27f, edge = .009f, top = .036f, row = .0235f, size = .0175f;
    const int many = int(list.rows.size()), first = std::clamp(list.row - rows_shown / 2, 0, std::max(0, many - rows_shown)), last = std::min(many, first + rows_shown);
    const float high = top * 2 + row * float(rows_shown) + .05f;
    ui::panel(x, y, w, high);
    const std::string kind = list.typed.empty() ? kinds[list.kind].kind : "All objects";
    ui::put("< " + kind + " >", x + edge, y, top, .0205f, ui::WHITE);
    ui::put(many ? std::to_string(list.row + 1) + " of " + std::to_string(many) : "none", x + w - edge, y, top, size, ui::GREY, 2);
    pengvin::rect(x + edge, y + top + .003f, w - 2 * edge, top - .008f, 0xFFFFFF18);
    ui::put(list.typed.empty() ? "Type to search" : list.typed + "|", x + edge + .005f, y + top, top - .002f, size, list.typed.empty() ? ui::GREY : ui::WHITE);
    float line = y + 2 * top;
    for (int i = first; i < last; ++i, line += row) {
        const bool here = i == list.row, known = size_t(i) >= list.known.size() || list.known[size_t(i)];
        if (here) {
            pengvin::rect(x, line, w, row, 0xFFFFFF24);
            pengvin::rect(x, line, .0022f, row, ui::AMBER);
        }
        ui::put(ui::fit(plain(list.rows[size_t(i)].name), size, w - 2 * edge - (known ? 0 : .07f)), x + edge, line, row, size, !known ? 0x8A9298FF : here ? ui::WHITE : 0xDCE1E4FF);
        if (!known)
            ui::put("not here", x + w - edge, line, row, .0155f, 0x8A9298FF, 2);
    }
    line = y + high - .047f;
    const char *const why = carry.on && carry.preview ? trouble(carry.thing.id) : nullptr;
    ui::put(why ? why : "", x + edge, line, .0225f, .016f, ui::AMBER);
    ui::put(by_pad ? "D-pad, LB, RB. A takes it, B closes" : "Arrows, wheel. Enter takes it, Tab closes", x + edge, line + .0215f, .0225f, .016f, ui::GREY);
}
void draw() {
    if (seconds < said_until)
        ui::bottom("", ui::fit(said, .0185f, .9f));
    if (stage != FLYING)
        return;
    pengvin::rect(.5f - .006f, .5f - .001f, .012f, .002f, 0xFFFFFFC0);
    pengvin::rect(.5f - .0006f, .5f - .0107f, .0012f, .0214f, 0xFFFFFFC0);
    if (list.open)
        return draw_list();
    std::vector<std::string> lines = panel;
    if (!show_help && lines.size() > 3)
        lines.resize(3);
    if (!by_pad)
        lines.push_back(show_help ? "H: hide the keys" : "H: show the keys");
    ui::list("Place objects", lines);
}

}  // namespace

namespace placer {

bool on() { return active; }
void open(const char *why_not) { refused = why_not, asked = 1; }
void leave() { asked = 2; }

bool key(uint8_t vk, bool down, uint8_t modifiers) {
    std::lock_guard<std::mutex> hold(input_lock);
    if (!down)
        return took.erase(vk) > 0;
    if (!active)
        return took.count(vk) > 0;  // still held from before it closed
    const bool repeated = !took.insert(vk).second;
    const bool repeats = (vk >= PENGVIN_VK_LEFT && vk <= PENGVIN_VK_DOWN) || vk == PENGVIN_VK_PRIOR || vk == PENGVIN_VK_NEXT || vk == PENGVIN_VK_BACK;
    if ((!repeated || (repeats && (vk != PENGVIN_VK_BACK || list.open))) && presses.size() < 64)
        presses.push_back({vk, (modifiers & PENGVIN_MOD_SHIFT) != 0, (modifiers & PENGVIN_MOD_CTRL) != 0, (modifiers & PENGVIN_MOD_ALT) != 0});
    return true;
}

void attach(const pengvin_host_api_t *, pengvin_mod_callbacks_t *callbacks) {
    pad_before = callbacks->on_gamepad, mouse_before = callbacks->on_mouse;
    callbacks->on_gamepad = on_gamepad, callbacks->on_mouse = on_mouse;
}

void tick(double dt, bool player_ready) {
    frame_time = std::isfinite(dt) && dt > 0 ? dt : 0;
    seconds += frame_time;
    ready = player_ready;
    const auto &fibers = pengvin::host->fibers;
    if (ready && !begun)
        begun = fibers.spawn(fibers.ctx, run_safely, 0) != 0;
    if (active)  // it lapses after a frame
        pengvin::host->input.block_title(pengvin::host->input.ctx, PENGVIN_BLOCK_KEYBOARD | PENGVIN_BLOCK_ALL_PAD | PENGVIN_BLOCK_MOUSE);
    draw();
}

void shutdown() {
    if (store.dirty)
        store.save();
    active = false;
    if (!pengvin::host->natives.on_script_thread())
        return;
    if (stage != AWAY) {
        drop_camera();
        if (exists(player))
            call(FREEZE_ENTITY_POSITION, {player.a, player.b, 0});
        stage = AWAY;
    }
    clear_all();
}

void vise_start(const vise_host_api_v1 *api) {
    vise_part::host = api;
    static const char name[] = "VISE::_CREATE_OBJECT";
    if (api && api->resolve_native_name(api->ctx, {name, sizeof name - 1}, &vise_part::create_object) != VISE_OK)
        vise_part::create_object = 0x5649534543524F31;  // its number in VISE since 0.5.2
}

void vise_tick() {
    if (!vise_part::host || !ready)
        return;
    if (!handles::enough())  // an object that is made and cannot be found again would stay
        return;
    // One object is asked for in a tick, and one place looked at.
    vise_native_ctx_v1 c;
    bool looked = false;
    for (auto &[id, l] : live) {
        if (l.stage == Live::ASKING && l.list && !looked) {
            looked = true;
            std::vector<Entity> there;
            vise_part::objects_near(l.asked, 4, there);
            l.before.insert(l.before.end(), there.begin(), there.end());
            if (vise_part::invoke(vise_part::create_object, {l.want.model, xy(l.asked), cell(l.asked.z), 0}, c) && int32_t(c.returns[0]) == 1)
                to(l, Live::MADE), l.found.clear();
            l.list = false;
        } else if (l.stage == Live::MADE && l.list && !looked) {
            looked = true;
            vise_part::objects_near(lifted(l), 4, l.found);
            l.list = false;
        }
    }
}

}  // namespace placer
