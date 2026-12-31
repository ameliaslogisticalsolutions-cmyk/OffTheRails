// Leonida: Off The Rails: take over a nearby train and drive it along its track. Story mode, PengVIn.
// It was called TrainDriver up to 0.5.8; settings saved under that name are carried over once.
//
// The game has no way to enter a cab, so this finds the train closest to the player, puts the player
// where its driver sits and sets its speed every frame. Trains follow their track by themselves;
// only speed and direction are the driver's.
//
// The script must run on one of the launcher's fibers, never through pengvin::start_script. That helper
// runs it on a stack the game is not told about, and many game calls then fault (seating, moving,
// turning or freezing a person). PengVIn recovers the call, but the game stands still from then on.
#include "freight.h"
#include "side_job.h"
#include "handles.hpp"
#include "job_loco.h"
#include "duty.hpp"
#include "duty_freight.hpp"
#include "waiting_cars.h"
#include "kept_trains.hpp"
#include "parts.hpp"
#include "placer.hpp"
#include "office.hpp"
#include "world.hpp"
#include "florida.hpp"

#include <pengvin_mod.hpp>

#include "ui.hpp"
#include <vise.h>

#include <link.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace {

constexpr const char *version = "0.7.0";  // also in mod.toml

// ---- game calls ---------------------------------------------------------------------------------
// Hashes for title 1.0.2.1. An entity is two cells, a position is two cells (x|y, z).

enum : uint64_t {
    PLAYER_PED_ID = 0x6471F11FF69D8A77,
    DOES_ENTITY_EXIST = 0xD1F0E9882BD42914,
    IS_ENTITY_DEAD = 0x18AFB44582A4E077,
    GET_ENTITY_COORDS = 0x6C660BB25792A0F9,
    GET_ENTITY_MODEL = 0x6DEF2C9A2589560C,
    GET_ENTITY_SPEED = 0x5ACC207E04945AEF,
    GET_VEHICLE_PED_IS_USING = 0xE5D157829F6B52FE,
    GET_PED_NEARBY_VEHICLES = 0x05DEF27D30079634,
    GET_PED_NEARBY_PEDS = 0x8173B594DC070A03,
    IS_THIS_MODEL_A_TRAIN = 0x3E120E8B03F73707,
    GET_TRAIN_BY_CARRIAGE = 0x5E32AF5A98E5F836,
    REQUEST_DOOR_FLAGS = 0x395269F19E3F424E,
    SET_DOOR_OPEN_RATIO = 0xD86113579EC79365,
    SET_TRAIN_SPEED = 0x0833504420459440,
    SET_TRAIN_CRUISE_SPEED = 0x169486C3FEFDE14D,
    SET_TRAIN_STOPS_FOR_STATIONS = 0x55E0FF6EBE7D3FC8,
    TRIGGER_TRAIN_WHISTLE = 0x9CA33D4D301EDD13,
    GET_ENTITY_BONE_INDEX_BY_NAME = 0x3893EDB145357016,
    GET_WORLD_POSITION_OF_ENTITY_BONE = 0xCB97E35A7D305AF1,
    SET_ENTITY_COORDS = 0xF9F5FD94F97BC258,
    SET_ENTITY_HEADING = 0xBA3B9AE430D463F9,
    SET_ENTITY_COLLISION = 0xF6BAC47309907DF6,
    SET_ENTITY_VELOCITY = 0x91692E90E3664484,
    DRAW_LIGHT_WITH_RANGE = 0xF206D80B2D261FB3,
    GET_SCREEN_COORD_FROM_WORLD_COORD = 0x3374F13934AF2850,
    GET_FINAL_RENDERED_CAM_COORD = 0x13D4BE90ACAD1FDA,
    GET_CLOCK_HOURS = 0x3D4E6E6637D30DF7,
    SET_TRAIN_DESTRUCTION_ENABLED = 0x866F7F5FF81D1DE1,
    SET_VEHICLE_ENGINE_HEALTH = 0x74B9AB107423A466,  // 0 to 1
    GET_ENGINE_DAMAGE = 0xC26C7E69CF94CBB1,
    HAS_DERAILED = 0x3090BE32D0316550,
    FREEZE_ENTITY_POSITION = 0x294E68AB82610485,
    TASK_START_SCENARIO_IN_PLACE_HASH = 0xEDD6EAB0ADB4ABC9,
    CLEAR_PED_TASKS = 0xE9500D321E10C3ED,
    GET_PED_IN_VEHICLE_SEAT = 0x8F49AC9944BF22DD,
    GET_ENTITY_HEADING = 0x91D0AAF83DCF226A,
    SET_ENTITY_VISIBLE = 0x37B27ED0E86B4B03,
    SET_PED_INTO_VEHICLE = 0x61E3F9C208A4F29D,
    TASK_WARP_PED_INTO_VEHICLE = 0xEE3A097B6582F6EB,
    CLEAR_PED_TASKS_IMMEDIATELY = 0x834CDF67555CB075,
    SET_ENTITY_AS_MISSION_ENTITY = 0xF7D1A79123E63D77,
    SET_PED_AS_NO_LONGER_NEEDED = 0xC9AB631CDA6A22BD,
    DELETE_ENTITY = 0x42E65B68B32C7387,
    REQUEST_MODEL = 0x9DB903CF05D701C5,
    HAS_MODEL_LOADED = 0x622A2E49ED7C4747,
    SET_MODEL_AS_NO_LONGER_NEEDED = 0xD742B065B5269106,
    DELETE_PED = 0x066C9A3A33F10EBF,
    GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS = 0xEA19D1F9563AA0E3,
    IS_VEHICLE_SEAT_FREE = 0x355B131B1FAD3E4E,
    IS_ENTITY_A_MISSION_ENTITY = 0xB24B442EEC7E6F09,
    IS_PED_HUMAN = 0x566D8862467FF9E2,
    TASK_ENTER_VEHICLE = 0xB92F63573DF1AF55,
    GET_ENTITY_UPRIGHT_VALUE = 0xAE9F3C41A9C67419,
    TASK_VEHICLE_TEMP_ACTION = 0x4CC61ED63BD62311,
    SET_VEHICLE_FULLBEAM = 0x9408EC238C9C66B2,
    SET_LIGHTS_STATE = 0x322DBCF7D628E999,
    GET_TRAIN_CARRIAGE = 0xB3246CD32F04F6C5,
    GET_MODEL_DIMENSIONS = 0x2FAB58182347222A,
    GET_CLOCK_MINUTES = 0x47DC2440B1E9DDCE,
};

struct Entity {
    uint64_t a = 0, b = 0;
    explicit operator bool() const { return a || b; }
    bool operator==(const Entity &o) const { return a == o.a && b == o.b; }
};
struct Vec3 {
    float x = 0, y = 0, z = 0;
};

using Cells = uint64_t[4];

// Gives the frame back to the game. False once the launcher ends the script.
bool next_frame() { return pengvin::host->fibers.wait(pengvin::host->fibers.ctx, 0); }

bool call(uint64_t native, std::initializer_list<uint64_t> args, Cells &out) {
    out[0] = out[1] = out[2] = out[3] = 0;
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
    return value;
}

Entity me() { return entity(PLAYER_PED_ID, {}); }
bool exists(Entity e) { return e && ask(DOES_ENTITY_EXIST, {e.a, e.b}); }
Entity vehicle_of(Entity ped) { return entity(GET_VEHICLE_PED_IS_USING, {ped.a, ped.b, 0}); }
Vec3 vec(const Cells &out) { return {real(out[0]), real(out[0] >> 32), real(out[1])}; }
uint64_t xy(Vec3 v) { return pengvin::cell(v.x) | pengvin::cell(v.y) << 32; }
Vec3 coords(Entity e) {
    Cells out;
    call(GET_ENTITY_COORDS, {e.a, e.b, 0}, out);
    return vec(out);
}
Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float length(Vec3 v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
// Turns v by a heading (radians, anticlockwise from above).
Vec3 turned(Vec3 v, float by) {
    const float c = std::cos(by), s = std::sin(by);
    return {v.x * c - v.y * s, v.x * s + v.y * c, v.z};
}
float heading(Entity e) {
    Cells out;
    return call(GET_ENTITY_HEADING, {e.a, e.b}, out) && std::isfinite(real(out[0])) ? real(out[0]) : 0;
}
// A place in the world as seen from e (right, forward, up), and back. The game's own versions of
// these answered 0 0 0 for a train.
Vec3 to_local(Entity e, Vec3 world) { return turned(world - coords(e), -heading(e)); }
Vec3 to_world(Entity e, Vec3 local) { return coords(e) + turned(local, heading(e)); }
float distance(Entity a, Entity b) {
    const Vec3 p = coords(a), q = coords(b);
    return std::sqrt((p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y) +
                     (p.z - q.z) * (p.z - q.z));
}
float speed_of(Entity e) {
    Cells out;
    if (!call(GET_ENTITY_SPEED, {e.a, e.b}, out))
        return 0;
    const float v = real(out[0]);
    return std::isfinite(v) ? v : 0;
}
uint64_t model_of(Entity e) {
    Cells model;
    return exists(e) && call(GET_ENTITY_MODEL, {e.a, e.b}, model) ? model[0] : 0;
}
bool is_train(Entity e) {
    const uint64_t model = model_of(e);
    return model && ask(IS_THIS_MODEL_A_TRAIN, {model});
}

void logf(const char *format, ...) __attribute__((format(printf, 1, 2)));
void logf(const char *format, ...) {
    char line[256];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    pengvin::log(line);
}

// ---- VISE ----------------------------------------------------------------------------------------
// VISE pays the player and shows the job's messages. It takes the mod as one of its plugins: the
// launcher's event bus carries the entry point over, and VISE calls it with its own table. Its natives
// are only called from its tick, so the script leaves what it wants here.

namespace vise_link {

const vise_host_api_v1 *host = nullptr;
uint64_t add_cash = 0, show_subtitle = 0, create_ped = 0;
struct Birth { uint64_t model; Vec3 at; float heading; };
std::vector<Birth> births;       // people VISE is to put on a platform, one at a time
int born = 0, not_born = 0;
double birth_in = 0;
std::atomic<int64_t> owed{0};    // whole dollars not in the wallet yet
std::atomic<int> refused{0};     // tries in a row that did not go through
std::string message;             // shown at the next tick; both run on the script thread
double retry_in = 0;

// The vehicles around the gates that are closed. Only VISE's tick is sure to run in a game script that may
// keep a list, so the search is done there.
std::vector<Vec3> watched;        // the crossings to look at
std::vector<Entity> at_crossings; // what was there at the last look
double watch_for = 0, watch_in = 0;
bool watch_told = false, watch_off = false;

vise_str_view_t view(const char *text) { return {text, strlen(text)}; }

bool invoke(uint64_t native, std::initializer_list<uint64_t> args, uint64_t &result) {
    vise_native_ctx_v1 call{};
    call.size = sizeof call;
    for (const uint64_t a : args)
        call.args[call.arg_count++] = a;
    if (!native || host->invoke_native(host->ctx, native, &call) != VISE_OK || call.return_count < 1)
        return false;
    result = call.returns[0];
    return true;
}

void look_at_crossings() {
    constexpr uint64_t create_set = 0xCCDFF9A55E50E9F7, destroy_set = 0xEFAB646D8ED43960, item_at = 0xF05489EDD8A5D1D3,
                       entities_near = 0xF9ACE1E1A64A83B4, vehicle_of_item = 0xE8C8E64C1A873751, vehicles = 2;
    at_crossings.clear();
    for (const Vec3 &place : watched) {
        if (!handles::enough())
            return;
        const bool first = !watch_told;
        watch_told = true;
        if (first)
            logf("crossing: asking for a list");
        uint64_t set = 0, count = 0;
        if (!invoke(create_set, {1}, set) || int32_t(set) <= 0) {
            logf("crossing: the game gives no list, only vehicles near the train will stop");
            watch_off = true;
            return;
        }
        set = uint32_t(set);
        if (first)
            logf("crossing: list %u, looking around the gates", uint32_t(set));
        if (!invoke(entities_near, {xy(place), pengvin::cell(place.z), pengvin::cell(90.f), set, vehicles}, count))
            count = 0;
        const int found = std::max(0, std::min(100, int32_t(count)));
        if (first)
            logf("crossing: %d vehicles there", int32_t(count));
        for (int i = 0; i < found; ++i) {
            uint64_t item = 0;
            vise_native_ctx_v1 call{};
            call.size = sizeof call;
            call.arg_count = 1;
            if (!invoke(item_at, {uint64_t(i), set}, item) || int32_t(item) == 0)
                continue;
            call.args[0] = uint32_t(item);
            if (host->invoke_native(host->ctx, vehicle_of_item, &call) != VISE_OK || call.return_count < 2)
                continue;
            const Entity one{call.returns[0], call.returns[1]};
            if (one && one.a != ~0ull && one.b != ~0ull)
                at_crossings.push_back(one);
        }
        invoke(destroy_set, {set}, count);
        if (first)
            logf("crossing: %zu of them read", at_crossings.size());
    }
}

// The object of a crossing gate, which only a list gives. One gate is looked at in a tick.
struct GateObject { uint64_t gate; Vec3 at; std::vector<Entity> found; bool done; };
std::vector<GateObject> wanted_objects;

void look_for_objects(GateObject &one) {
    constexpr uint64_t create_set = 0xCCDFF9A55E50E9F7, destroy_set = 0xEFAB646D8ED43960, item_at = 0xF05489EDD8A5D1D3,
                       entities_near = 0xF9ACE1E1A64A83B4, object_of_item = 0xAFE31A23E7FECC6D, objects = 3;
    static bool told = false;
    one.done = true;
    if (!handles::enough())
        return;
    uint64_t set = 0, count = 0;
    if (!told)
        logf("signals: asking for the objects at a gate");
    if (!invoke(create_set, {1}, set) || int32_t(set) <= 0)
        return;
    set = uint32_t(set);
    if (!invoke(entities_near, {xy(one.at), pengvin::cell(one.at.z), pengvin::cell(4.f), set, objects}, count))
        count = 0;
    if (!told)
        logf("signals: %d objects there", int32_t(count));
    for (int i = 0; i < std::min(60, int32_t(count)); ++i) {
        uint64_t item = 0;
        vise_native_ctx_v1 call{};
        call.size = sizeof call;
        call.arg_count = 1;
        if (!invoke(item_at, {uint64_t(i), set}, item) || int32_t(item) == 0)
            continue;
        call.args[0] = uint32_t(item);
        if (host->invoke_native(host->ctx, object_of_item, &call) != VISE_OK || call.return_count < 2)
            continue;
        const Entity object{call.returns[0], call.returns[1]};
        if (object && object.a != ~0ull && object.b != ~0ull)
            one.found.push_back(object);
    }
    invoke(destroy_set, {set}, count);
    if (!told)
        logf("signals: %zu of them read", one.found.size());
    told = true;
}

// Every vehicle around a place. The game's own short lists miss the far end of a train.
struct Around { Vec3 at; bool wanted = false, done = false; std::vector<Entity> found; float reach = 150; } around;

void look_around(Around &around) {
    constexpr uint64_t create_set = 0xCCDFF9A55E50E9F7, destroy_set = 0xEFAB646D8ED43960, item_at = 0xF05489EDD8A5D1D3,
                       entities_near = 0xF9ACE1E1A64A83B4, vehicle_of_item = 0xE8C8E64C1A873751, vehicles = 2;
    around.wanted = false;
    around.done = true;
    uint64_t set = 0, count = 0;
    if (!handles::enough() || !invoke(create_set, {1}, set) || int32_t(set) <= 0)
        return;
    set = uint32_t(set);
    if (!invoke(entities_near, {xy(around.at), pengvin::cell(around.at.z), pengvin::cell(around.reach), set, vehicles}, count))
        count = 0;
    for (int i = 0; i < std::min(300, int32_t(count)); ++i) {
        uint64_t item = 0;
        vise_native_ctx_v1 call{};
        call.size = sizeof call;
        call.arg_count = 1;
        if (!invoke(item_at, {uint64_t(i), set}, item) || int32_t(item) == 0)
            continue;
        call.args[0] = uint32_t(item);
        if (host->invoke_native(host->ctx, vehicle_of_item, &call) != VISE_OK || call.return_count < 2)
            continue;
        const Entity one{call.returns[0], call.returns[1]};
        if (one && one.a != ~0ull && one.b != ~0ull)
            around.found.push_back(one);
    }
    invoke(destroy_set, {set}, count);
}

Around elsewhere;  // for the timetable, which makes trains far from the player

#include "sight.hpp"
#include "signal_look.hpp"

void VISE_CALL tick(void *, double dt) {
    placer::vise_tick();
    look_for_bridges(dt);
    if (around.wanted)
        look_around(around);
    if (depot::Spot3 at; handles::enough() && depot::look_for_vehicles(at, elsewhere.reach)) {  // one that is handed out is always answered
        elsewhere.at = {at.x, at.y, at.z}, elsewhere.found.clear();
        look_around(elsewhere);
        std::vector<depot::Id> found;
        for (const Entity &e : elsewhere.found)
            found.push_back({e.a, e.b});
        depot::vehicles_seen(found);
    }
    for (GateObject &one : wanted_objects)
        if (!one.done) {
            look_for_objects(one);
            break;
        }
    sight::step(dt);
    uint64_t result = 0;
    watch_for -= dt;
    if (watch_for <= 0 || watch_off) {
        at_crossings.clear();
    } else if ((watch_in -= dt) <= 0) {
        watch_in = .25;
        look_at_crossings();
    }
    if (!message.empty()) {
        const std::string text = std::move(message);
        message.clear();
        if (!invoke(show_subtitle, {reinterpret_cast<uint64_t>(text.c_str()), 6000}, result))
            pengvin::notify(text.c_str(), 6000);
    }
    if ((birth_in -= dt) <= 0 && !births.empty()) {
        birth_in = .12;
        const Birth b = births.back();
        births.pop_back();
        const bool made = invoke(create_ped, {b.model, xy(b.at), pengvin::cell(b.at.z), pengvin::cell(b.heading)}, result) &&
                          int32_t(result) == 1;
        ++(made ? born : not_born);
    }
    retry_in -= dt;
    const int64_t amount = owed;
    if (amount <= 0 || retry_in > 0)
        return;
    constexpr uint64_t wallet = 0x96F2DE61;
    retry_in = 2;
    if (!invoke(add_cash, {wallet, uint64_t(amount)}, result) || int64_t(result) < 0) {
        if (++refused == 1)
            logf("pay: VISE could not add $%lld, trying again", static_cast<long long>(amount));
        return;
    }
    owed -= amount;
    refused = 0;
    logf("pay: $%lld added, wallet now $%lld", static_cast<long long>(amount), static_cast<long long>(result));
}

vise_status_t VISE_CALL start(const vise_host_api_v1 *api, vise_plugin_info_v1 *info) {
    if (!api || !info || api->size < offsetof(vise_host_api_v1, resolve_native_name) + sizeof(void *))
        return VISE_ERR_INVALID_ARG;
    info->size = sizeof *info;
    info->abi_major = VISE_ABI_MAJOR;
    info->abi_minor = 1;  // what this uses
    info->name = view("Leonida: Off The Rails");
    info->version = view(version);
    info->author = view("Amelia");
    host = api;
    if (api->resolve_native_name(api->ctx, view("VISE::_ADD_CASH"), &add_cash) != VISE_OK)
        add_cash = 0x5649534543415331;  // "VISECAS1"
    if (api->resolve_native_name(api->ctx, view("VISE::_SHOW_SUBTITLE"), &show_subtitle) != VISE_OK)
        show_subtitle = 0x5649534553554231;  // "VISESUB1"
    if (api->resolve_native_name(api->ctx, view("VISE::_CREATE_PED"), &create_ped) != VISE_OK)
        create_ped = 0;  // this VISE cannot; people who are there still get on
    vise_handle_t handle{};
    const vise_status_t status = api->register_tick(api->ctx, tick, nullptr, &handle);
    logf("VISE: %s", status == VISE_OK ? "connected" : "refused the mod");
    if (status != VISE_OK)
        host = nullptr;
    placer::vise_start(host);
    return status;
}

void VISE_CALL stop(const vise_host_api_v1 *) {
    host = nullptr;
    placer::vise_start(nullptr);
}

// The station icons are a script of VISE's; it hears about the setting over the same bus.
void show_stations(bool on) {
    const auto &events = pengvin::host->events;
    events.emit(events.ctx, PENGVIN_UTF8_LIT("vise:emit_event"),
                pengvin::utf8(on ? "{\"name\":\"off_the_rails:stations\",\"payload\":{\"show\":true}}"
                                 : "{\"name\":\"off_the_rails:stations\",\"payload\":{\"show\":false}}"),
                PENGVIN_EVENT_EXCLUDE_SELF);
}

void offer() {
    const auto &events = pengvin::host->events;
    const auto &dir = pengvin::host->mod_dir;
    std::string path;
    for (size_t i = 0; i < dir.len; ++i) {
        const char c = static_cast<char>(dir.data[i]);
        if (c == '"' || c == '\\')
            path += '\\';
        path += c;
    }
    char ends[96];
    snprintf(ends, sizeof ends, "\"init\":\"%#zx\",\"shutdown\":\"%#zx\"}", reinterpret_cast<size_t>(&start),
             reinterpret_cast<size_t>(&stop));
    const std::string payload = "{\"name\":\"OffTheRails\",\"dir\":\"" + path + "\"," + ends;
    events.emit(events.ctx, PENGVIN_UTF8_LIT("vise:register_plugin"), pengvin::utf8(payload.c_str()),
                PENGVIN_EVENT_EXCLUDE_SELF);
    const std::string scripts = "{\"name\":\"OffTheRails\",\"dir\":\"" + path + "/scripts\"}";
    events.emit(events.ctx, PENGVIN_UTF8_LIT("vise:register_scripts"), pengvin::utf8(scripts.c_str()),
                PENGVIN_EVENT_EXCLUDE_SELF);
}

// VISE may start after this mod, so offer again when it says it is ready. It ignores a second offer.
void connect() {
    const auto &events = pengvin::host->events;
    events.subscribe(events.ctx, PENGVIN_UTF8_LIT("vise:ready"),
                     [](uintptr_t, pengvin_utf8_t, pengvin_utf8_t) { offer(); }, 0);
    offer();
}

void say(const std::string &text) {
    if (host)
        message = text;
    else
        pengvin::notify(text.c_str(), 6000);
}

}  // namespace vise_link
namespace sight = vise_link::sight;

// ---- settings and keys --------------------------------------------------------------------------

pengvin_config_id_t cfg_top, cfg_power, cfg_brakes, cfg_reach, cfg_metric, cfg_hud;
pengvin_config_id_t cfg_job, cfg_minute, cfg_fare, cfg_crossings, cfg_stations, cfg_gates, cfg_crowds, cfg_derail, cfg_bells, cfg_flashers, cfg_events, cfg_reverse, cfg_marker, cfg_waiting, cfg_side_jobs, cfg_way, cfg_signals, cfg_touch, cfg_limits, cfg_dwell, cfg_horn, cfg_rush, cfg_keep;
pengvin_config_id_t cfg_florida;
pengvin_config_id_t cfg_career, cfg_unlocks, cfg_xp, cfg_sandbox;
pengvin_config_id_t cfg_seat, cfg_game_seat, cfg_side, cfg_forward, cfg_height, cfg_turned;
std::atomic<bool> toggle_pressed{false}, service_pressed{false};
double frame_time = 0;
bool player_ready = false;
void (*sdk_tick)(uintptr_t, uint32_t, double, bool) = nullptr;

double number(pengvin_config_id_t id) {
    return pengvin::host->config.get_float(pengvin::host->config.ctx, id);
}
bool flag(pengvin_config_id_t id) {
    return pengvin::host->config.get_bool(pengvin::host->config.ctx, id);
}

struct Controls {
    float power = 0, brake = 0;
    bool emergency = false, whistle = false, other_end = false;
};

Controls read_controls() {
    const auto &in = pengvin::host->input;
    const auto &ext = pengvin::host->input_ext;
    Controls c;
    if (!in.window_focused() || ext.focus_held(ext.ctx))  // another mod's menu has the keys
        return c;
    if (in.is_key_down(PENGVIN_VK_W)) c.power = 1;
    if (in.is_key_down(PENGVIN_VK_S)) c.brake = 1;
    c.emergency = in.is_key_down(PENGVIN_VK_SPACE);
    c.whistle = in.is_key_down(PENGVIN_VK_G);
    c.other_end = in.is_key_down(PENGVIN_VK_X);
    pengvin_pad_t pad{};
    if (in.pad_state(0, &pad)) {
        if (pad.right_trigger > .08f) c.power = std::max(c.power, pad.right_trigger);
        if (pad.left_trigger > .08f) c.brake = std::max(c.brake, pad.left_trigger);
        c.emergency |= (pad.buttons & PENGVIN_PAD_RIGHT_SHOULDER) != 0;
        c.whistle |= (pad.buttons & PENGVIN_PAD_LEFT_THUMB) != 0;
        constexpr auto both = PENGVIN_PAD_DPAD_RIGHT | PENGVIN_PAD_Y;
        c.other_end |= (pad.buttons & both) == both;
    }
    return c;
}

// ---- finding a train ----------------------------------------------------------------------------

// The nearby-entity natives write a pointer to the game's own array into the first cell: a count
// in qword 2 and 16-byte entity references from qword 5. Read through the host's guarded reader.
std::vector<Entity> nearby(uint64_t native, Entity ped) {
    alignas(16) uint64_t buffer[8] = {};
    const uint64_t at = reinterpret_cast<uint64_t>(buffer);
    const bool called = native == GET_PED_NEARBY_PEDS
                            ? call(native, {ped.a, ped.b, at, uint64_t(uint32_t(-1))})
                            : call(native, {ped.a, ped.b, at});
    uint64_t count = 0;
    const auto &memory = pengvin::host->memory;
    if (!called || !buffer[0] ||
        !memory.read(buffer[0] + 16, reinterpret_cast<uint8_t *>(&count), sizeof count) ||
        count == 0 || count > 512)
        return {};
    std::vector<Entity> found(count);
    if (!memory.read(buffer[0] + 40, reinterpret_cast<uint8_t *>(found.data()),
                     count * sizeof(Entity)))
        return {};
    return found;
}

// The closest train car within reach, or the one the player is already riding. `cars` gets every
// train car seen on the way.
Entity find_train(Entity player, float reach, std::vector<Entity> &cars) {
    const Entity riding = vehicle_of(player);
    if (is_train(riding))
        return riding;
    std::vector<Entity> seen;
    Entity best;
    float best_distance = reach;
    auto look = [&](Entity ped) {
        for (const Entity &v : nearby(GET_PED_NEARBY_VEHICLES, ped)) {
            if (!v || std::find(seen.begin(), seen.end(), v) != seen.end())
                continue;
            seen.push_back(v);
            if (!is_train(v))
                continue;
            cars.push_back(v);
            const float d = distance(player, v);
            if (d <= best_distance) {
                best = v;
                best_distance = d;
            }
        }
    };
    look(player);
    // The player's own list is short and fills with traffic; people nearby have lists too, and
    // those along the train reach its other cars.
    for (const Entity &ped : nearby(GET_PED_NEARBY_PEDS, player))
        if (exists(ped))
            look(ped);
    logf("search: %zu vehicles seen, %s", seen.size(), best ? "train found" : "no train in reach");
    return best;
}

// ---- the seat -----------------------------------------------------------------------------------
// The driver is taken out and the player gets the game's own driver seat. Where the game has no such
// seat, and for passengers, the player is held in place the way noclip mods do it: frozen, without
// collision, moved every frame and playing the game's sitting animation.

Entity lead_of(Entity car) {
    const Entity lead = entity(GET_TRAIN_BY_CARRIAGE, {car.a, car.b});
    return is_train(lead) ? lead : car;
}

// Every car of the train. The lists of vehicles close by reach some 60 metres, and a train is longer.
// Says whether the game listed them.
bool add_cars(Entity lead, std::vector<Entity> &cars) {
    logf("train: %zu cars close by, asking for the others", cars.size());
    int count = 0;
    for (int i = 0; i < 60; ++i) {
        const Entity car = entity(GET_TRAIN_CARRIAGE, {lead.a, lead.b, uint64_t(i)});
        if (i < 3)
            logf("train: car %d is %016llx, %s", i, static_cast<unsigned long long>(car.a),
                 !car ? "nothing" : is_train(car) ? "a train car" : "something else");
        if (!car || !is_train(car)) {
            if (i == 0)
                continue;  // the first may have number 1
            break;
        }
        ++count;
        if (std::find(cars.begin(), cars.end(), car) == cars.end())
            cars.push_back(car);
    }
    logf("train: the game lists %d, now %zu", count, cars.size());
    return count > 1;
}

constexpr uint64_t metro_model = 0x0D9CA116D9C1B64A;  // metrotrain2

// Cars people can be inside: traincar2, metromule, metrotrain2.
bool has_cabin(Entity car) {
    const uint64_t model = model_of(car);
    return model == 0x2B33B0680B745963 || model == 0xFC6D3606FCE5C4B4 || model == metro_model;
}

bool is_metro(Entity car) { return model_of(car) == metro_model; }

// The car to sit in: the one found, or the closest of the same train that has a cabin.
Entity cabin_near(Entity player, Entity lead, Entity car, const std::vector<Entity> &cars) {
    if (has_cabin(car))
        return car;
    Entity best;
    float best_distance = 80;
    for (const Entity &c : cars) {
        const float d = distance(player, c);
        if (d < best_distance && has_cabin(c) && lead_of(c) == lead) {
            best = c;
            best_distance = d;
        }
    }
    return best;
}

uint32_t joaat(const char *text) {
    uint32_t h = 0;
    for (; *text; ++text) {
        h += uint8_t(*text);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}

// Where a bone of e is, in the world.
bool bone_at(Entity e, const char *name, Vec3 &at) {
    Cells out;
    if (!call(GET_ENTITY_BONE_INDEX_BY_NAME, {e.a, e.b, joaat(name)}, out) || int32_t(out[0]) < 0)
        return false;
    const uint64_t bone = uint32_t(out[0]);
    if (!call(GET_WORLD_POSITION_OF_ENTITY_BONE, {e.a, e.b, bone}, out))
        return false;
    at = vec(out);
    return at.x != 0 || at.y != 0 || at.z != 0;
}

// Where someone's body really is. The game puts a person in a train at the middle of the car, and does
// not know its people's bones by name, so this takes the first few by number: the hips and legs.
bool body_at(Entity ped, Vec3 &at) {
    if (bone_at(ped, "SKEL_Pelvis", at))
        return true;
    const Vec3 middle = coords(ped);
    Vec3 sum;
    int found = 0;
    for (uint64_t bone = 0; bone < 4; ++bone) {
        Cells out;
        if (!call(GET_WORLD_POSITION_OF_ENTITY_BONE, {ped.a, ped.b, bone}, out))
            continue;
        const Vec3 p = vec(out);
        if ((p.x == 0 && p.y == 0) || !(length(p - middle) < 30))
            continue;
        sum = sum + p;
        ++found;
    }
    if (!found)
        return false;
    at = {sum.x / float(found), sum.y / float(found), sum.z / float(found)};
    const Entity car = vehicle_of(ped);
    return !car || length(at - coords(car)) > .3f;
}

bool inside(Vec3 p) {
    return std::fabs(p.x) < 1.6f && std::fabs(p.y) < 16 && p.z > -1.5f && p.z < 3;
}

// Cars at the far end of the train, which only VISE can find.
void add_far_cars(Entity player, Entity lead, std::vector<Entity> &cars) {
    if (!vise_link::host)
        return;
    auto &around = vise_link::around;
    const size_t before = cars.size();
    Vec3 at = coords(player);
    for (int pass = 0; pass < 3; ++pass) {
        around = {at, true, false, {}};
        for (int i = 0; i < 15 && !around.done; ++i)
            if (!next_frame())
                return;
        around.wanted = false;
        bool more = false;
        for (const Entity &v : around.found)
            if (std::find(cars.begin(), cars.end(), v) == cars.end() && exists(v) && is_train(v) && lead_of(v) == lead) {
                cars.push_back(v);
                more = true;
            }
        if (pass > 0 && !more)
            break;
        // Then from the car that is furthest away.
        float far = 0;
        for (const Entity &c : cars)
            if (lead_of(c) == lead && distance(player, c) > far) {
                far = distance(player, c);
                at = coords(c);
            }
    }
    logf("train: VISE sees %zu vehicles, %zu more cars, now %zu", around.found.size(), cars.size() - before, cars.size());
}

// A place to drive from.
struct Place {
    Entity car;
    Vec3 at;             // the middle of someone who stands there
    float turn = 0;      // the way they look, from the front of the car
    bool rear = false;   // at the back of a car, where the game has no seat
};

struct Driver {
    Entity ped, car;
    Place place;         // when nobody drives
};

constexpr uint64_t driver_seat = uint32_t(-1);

Entity in_driver_seat(Entity car) { return entity(GET_PED_IN_VEHICLE_SEAT, {car.a, car.b, driver_seat}); }

// The last cab the player took over. Its driver is gone, so it is known only from here.
struct Cab {
    Entity car;
    Vec3 hips;
    float turn = 0;
    Entity driver;  // put out, and no passenger
} last_cab;

// The train's own driver: whoever holds the first seat of one of its cars. Without one, the cab the
// player emptied before, else anyone inside a car that takes no passengers.
// The driver's place in a car that has a cab, for a train nobody drives: the middle of someone who stands there, from the
// middle of the car. Only used when the game's own seat is refused. The metro's and the passenger engine's are where their
// own drivers were seen; a person's middle is a metre above the floor.
bool cab_of(Entity car, Vec3 &at) {
    switch (model_of(car)) {
        case 0x0D9CA116D9C1B64A: at = {-.96f, 10.22f, 2.2f}; return true;  // metrotrain2
        case 0xB93E52D4DD9036FF:                                           // the passenger engine
        case 0x9C1EF98E53D915CF: at = {-.78f, 7, 2.95f}; return true;      // the freight engine
        default: return false;
    }
}

// The cabs at the two ends of a train.
std::vector<Place> cabs_of(Entity lead, const std::vector<Entity> &all) {
    std::vector<Entity> cars;
    for (const Entity &c : all)
        if (exists(c) && lead_of(c) == lead)
            cars.push_back(c);
    if (cars.empty())
        return {};
    const auto furthest = [&](Entity from) {
        Entity best = from;
        for (const Entity &c : cars)
            if (distance(from, c) > distance(from, best))
                best = c;
        return best;
    };
    const Entity one = furthest(cars[0]), other = furthest(one);
    std::vector<Place> places;
    for (const Entity &car : {one, other}) {
        Vec3 at;
        if (!cab_of(car, at) || (!places.empty() && places[0].car == car))
            continue;
        Place place{car, at};
        Entity next;
        for (const Entity &c : cars)
            if (!(c == car) && (!next || distance(car, c) < distance(car, next)))
                next = c;
        if (has_cabin(car) && next) {  // a metro car looks the same whichever way it was put in the train
            const Vec3 out = coords(car) - coords(next), front = turned({0, 1, 0}, heading(car));
            if (out.x * front.x + out.y * front.y < 0)
                place = {car, {-at.x, -at.y, at.z}, 3.14159265f, true};
        }
        places.push_back(place);
    }
    return places;
}

Driver find_driver(Entity player, Entity lead, const std::vector<Entity> &cars) {
    Driver best;
    float best_distance = 150;
    std::vector<Entity> closed;
    auto offer = [&](Entity ped, Entity car) {
        const float d = distance(player, car);
        if (!(ped == player) && d < best_distance) {
            best = {ped, car, {}};
            best_distance = d;
        }
    };
    for (const Entity &car : cars) {
        if (!(lead_of(car) == lead))
            continue;
        const Entity ped = in_driver_seat(car);
        const bool held = exists(ped);
        logf("car: %016llx, first seat %s", static_cast<unsigned long long>(model_of(car)),
             held ? "taken" : "empty");
        if (held)
            offer(ped, car);
        if (!has_cabin(car))
            closed.push_back(car);
    }
    const bool stands = speed_of(lead) < .5f;
    // A metro that a locomotive pulls may still have its own driver. Next to the locomotive, the player wants that one.
    if (Vec3 at; best.ped && stands && has_cabin(best.car) &&
                 std::any_of(cars.begin(), cars.end(), [&](const Entity &c) {
                     return lead_of(c) == lead && !has_cabin(c) && cab_of(c, at) && distance(player, c) < best_distance; }))
        best = {};
    const std::vector<Place> places = !best.ped && stands ? cabs_of(lead, cars) : std::vector<Place>{};
    const bool two_ends = places.size() > 1;  // then the closest one, whichever was driven before
    if (!best.ped && !two_ends && is_train(last_cab.car) && lead_of(last_cab.car) == lead && distance(player, last_cab.car) < 150) {
        best.car = last_cab.car;
        for (const Place &p : places)
            if (p.car == last_cab.car)
                best.place = p;
        return best;
    }
    // The boxes of two cars overlap where they meet: someone there belongs to the car they are closest to.
    auto closest = [&](Entity ped, Entity car) {
        const float d = distance(ped, car);
        return std::none_of(cars.begin(), cars.end(), [&](const Entity &c) { return distance(ped, c) < d - .01f; });
    };
    if (!best.ped)
        for (const Entity &ped : nearby(GET_PED_NEARBY_PEDS, player))
            for (const Entity &car : closed)
                if (exists(ped) && inside(to_local(car, coords(ped))) && closest(ped, car))
                    offer(ped, car);
    if (!best.ped && stands) {  // nobody drives it, or it would move: the cab is free
        std::vector<Place> free = places;
        Vec3 at;
        for (const Entity &car : cars)  // an engine in the middle has one too
            if (lead_of(car) == lead && !has_cabin(car) && cab_of(car, at) &&
                std::none_of(free.begin(), free.end(), [&](const Place &p) { return p.car == car; }))
                free.push_back({car, at});
        float closest_cab = 1e9f;  // the player may have come to the middle of a long train
        const Vec3 here = coords(player);
        for (const Place &p : free) {
            const float d = length(to_world(p.car, p.at) - here);
            if (d < closest_cab) {
                closest_cab = d;
                best.car = p.car;
                best.place = p;
            }
        }
        if (best.car)
            logf("seat: nobody drives this train, its cab is free, %.0f m away, %s end of its car, %zu ends", closest_cab,
                 best.place.rear ? "back" : "front", places.size());
    }
    return best;
}

struct Seat {
    Entity player, car, driver, from;
    Vec3 hips;               // where the hips go, from the anchor, in the car's directions
    Vec3 body{0, 0, -.45f};  // the hips from the player's own middle, measured once they sit
    Vec3 origin;             // where the player was when the drive began, from the middle of `from`
    float turn = 0;          // the way the seat faces, radians from the car's front
    bool on_driver = false;  // the anchor is the driver, not the middle of the car
    bool aboard = false;     // the player was already inside a passenger car
    bool taken = false;
    bool in_cab = false;     // in the driver's place, not a passenger's
    bool in_seat = false;    // in the game's own seat, not held
    int chair = -1;          // which one, for a passenger
    bool rear = false;       // a cab where the game has no seat
    Vec3 stood;              // where the player was when the drive began, in the world
    Vec3 driver_at;          // from the middle of the car
    Vec3 anchor_was;
    bool moving = false;     // anchor_was is from the last frame
    float lift = 1;          // how far above the asked place the game puts a person
    float seated_for = 0;
    int astray = 0, fits = 0;

    float facing() const { return turn + (flag(cfg_turned) ? 3.14159265f : 0); }
    Vec3 anchor() {
        if (!on_driver)
            return coords(car);
        if (!exists(driver))  // gone: keep to where they sat
            return to_world(car, driver_at);
        const Vec3 at = coords(driver);
        driver_at = to_local(car, at);
        return at;
    }

    Vec3 place() const {
        return hips - turned(body, facing()) +
               Vec3{float(number(cfg_side)), float(number(cfg_forward)), float(number(cfg_height))};
    }

    void at_driver() {
        const Vec3 middle = coords(car), at = coords(driver);
        Vec3 pelvis;
        const bool boned = bone_at(driver, "SKEL_Pelvis", pelvis);
        turn = std::remainder(heading(driver) - heading(car), 6.2831853f);
        logf("seat: car at %.2f %.2f %.2f facing %.2f", middle.x, middle.y, middle.z, heading(car));
        logf("seat: driver at %.2f %.2f %.2f facing %.2f, hips %s %.2f %.2f %.2f", at.x, at.y, at.z,
             heading(driver), boned ? "at" : "unknown", pelvis.x, pelvis.y, pelvis.z);
        auto apart = [&](Vec3 p) { return length(p - middle) > 1.5f && length(p - middle) < 20; };
        if (apart(at)) {  // the seat goes wherever the driver goes
            on_driver = true;
            hips = boned && length(pelvis - at) < 1.2f ? turned(pelvis - at, -heading(car)) : Vec3{};
        } else if (boned && apart(pelvis)) {
            hips = turned(pelvis - middle, -heading(car));
        } else {
            // The game keeps this driver at the middle of the car. A cab is near the end, and the
            // player pressed the key next to it.
            const float end = origin.y < 0 ? -1.f : 1.f;
            hips = {.5f * end, 7.5f * end, .9f};
            turn = end < 0 ? 3.14159265f : 0;
            logf("seat: the driver has no place of their own, using the end of the car");
        }
    }

    // Someone on board sits where they are. Anyone else goes to the middle of the car: near its ends
    // the wheels are under the floor, and the ground beside the track is lower than the floor.
    void at_passenger_seat() {
        const Vec3 here = to_local(car, coords(player));
        hips = here;
        if (!inside(here)) {
            hips.x = std::copysign(.75f, here.x);
            hips.y = std::max(-3.f, std::min(3.f, here.y));
            hips.z = 2.15f;  // stands on the floor of a carriage, which is 1.1 to 1.2 above its middle
        }
        hips.z += body.z;
        logf("seat: passenger, player at %.2f %.2f %.2f", here.x, here.y, here.z);
    }

    void show_driver(bool visible) {
        if (exists(driver))
            call(SET_ENTITY_VISIBLE, {driver.a, driver.b, visible});
    }

    void put(Entity who, Vec3 at) {
        at.z -= lift;
        call(SET_ENTITY_COORDS, {who.a, who.b, xy(at), pengvin::cell(at.z), 0, 0, 0, 0, pengvin::cell(-1.f)});
    }

    // Puts the player on the seat for the frame about to be drawn.
    void hold() {
        const Vec3 now = anchor();
        // Scripts run before the train moves, so aim for where the seat will be.
        const Vec3 step = moving ? now - anchor_was : Vec3{};
        anchor_was = now;
        moving = true;
        const float front = heading(car);
        Vec3 want = now + turned(place(), front);
        if (length(step) < 5)
            want = want + step;
        put(player, want);
        call(SET_ENTITY_HEADING, {player.a, player.b, pengvin::cell(front + facing())});
        const Vec3 off = coords(player) - want;
        if (length(off) > 3) {
            ++astray;
            return;
        }
        astray = 0;
        if (std::fabs(lift + off.z) < 1.5f)
            lift += off.z;
    }

    // Waits until `done`, for at most a third of a second.
    template <class F> bool soon(F done) {
        for (int i = 0; i < 20; ++i) {
            if (done())
                return true;
            if (!next_frame() || !exists(player) || !exists(car))
                return false;
        }
        return done();
    }

    // Takes the driver out of their seat, or out of the world if they will not leave it.
    void remove_driver() {
        if (on_driver) {  // the place stays where it is when the driver goes
            hips = hips + to_local(car, coords(driver));
            on_driver = false;
        }
        auto gone = [&] { return !exists(driver) || !(vehicle_of(driver) || in_driver_seat(car) == driver); };
        logf("seat: taking the driver out");
        call(CLEAR_PED_TASKS_IMMEDIATELY, {driver.a, driver.b, 0, 0});
        next_frame();
        if (soon(gone))
            return;
        logf("seat: the driver stays put, removing them");
        call(SET_ENTITY_AS_MISSION_ENTITY, {driver.a, driver.b, 1, 1});
        alignas(16) uint64_t reference[2] = {driver.a, driver.b};  // the game clears it
        call(DELETE_PED, {reinterpret_cast<uint64_t>(reference)});
        next_frame();
        if (!soon(gone)) {
            logf("seat: the driver cannot be removed, hiding them");
            show_driver(false);
        }
    }

    // The driver swaps places with the player.
    void drop_driver() {
        if (exists(driver) && !vehicle_of(driver))
            put(driver, aboard ? to_world(from, origin) : stood);
    }

    bool sit_in_game_seat() {
        auto seated = [&] { return is_train(vehicle_of(player)); };
        for (const uint64_t native : {SET_PED_INTO_VEHICLE, TASK_WARP_PED_INTO_VEHICLE}) {
            if (!exists(player) || !exists(car))
                return false;
            logf("seat: asking the game for the driver's seat, %s",
                 native == SET_PED_INTO_VEHICLE ? "first way" : "second way");
            call(native, {player.a, player.b, car.a, car.b, driver_seat});
            if (soon(seated)) {
                const Vec3 at = to_local(car, coords(player));
                logf("seat: the game seated the player, %.2f %.2f %.2f from the middle of the car", at.x, at.y, at.z);
                return in_seat = true;
            }
        }
        logf("seat: the game has no seat for the player");
        return false;
    }

    // One of the game's own passenger seats, if it is really inside the car.
    bool sit_in_passenger_seat() {
        Cells out;
        const int seats = call(GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS, {car.a, car.b}, out) ? int32_t(out[0]) : 0;
        for (int seat = 0, tries = 0; seat < std::min(seats, 64) && tries < 6; ++seat) {
            if (!exists(player) || !exists(car))
                return false;
            if (!ask(IS_VEHICLE_SEAT_FREE, {car.a, car.b, uint64_t(seat)}))
                continue;
            ++tries;
            call(SET_PED_INTO_VEHICLE, {player.a, player.b, car.a, car.b, uint64_t(seat)});
            if (!soon([&] { return entity(GET_PED_IN_VEHICLE_SEAT, {car.a, car.b, uint64_t(seat)}) == player; }))
                continue;
            next_frame();
            Vec3 at;
            const bool known = body_at(player, at);
            if (known)
                at = to_local(car, at);
            const bool good = !known || (inside(at) && at.z > 0);
            logf("seat: passenger seat %d of %d, hips %s %.2f %.2f %.2f%s", seat, seats, known ? "at" : "unknown",
                 at.x, at.y, at.z, good ? "" : ", not in the carriage");
            if (good) {
                chair = seat;
                return in_seat = true;
            }
            leave_game_seat();
        }
        logf("seat: no passenger seat of the game's, %d in the car", seats);
        return false;
    }

    void start_holding() {
        moving = false;
        seated_for = 0;
        fits = astray = 0;
        logf("seat: holding the player");
        call(SET_ENTITY_COLLISION, {player.a, player.b, 0, 0, 0});
        call(FREEZE_ENTITY_POSITION, {player.a, player.b, 1});
        hold();
        next_frame();
        if (!exists(player) || !exists(car))
            return leave();
        hold();
        logf("seat: sitting down");
        constexpr uint64_t sit_chair = 0xCE2530B4;
        call(TASK_START_SCENARIO_IN_PLACE_HASH, {player.a, player.b, sit_chair, uint64_t(uint32_t(-1)), 0, 0,
                                                 pengvin::cell(-1.f), 0});
        const Vec3 at = place();
        logf("seat: sitting at %.2f %.2f %.2f from the car", at.x, at.y, at.z);
    }

    void stop_holding() {
        call(CLEAR_PED_TASKS, {player.a, player.b, 1, 0});
        call(SET_ENTITY_COLLISION, {player.a, player.b, 1, 1, 0});
        call(FREEZE_ENTITY_POSITION, {player.a, player.b, 0});
    }

    void leave_game_seat() {
        in_seat = false;
        call(CLEAR_PED_TASKS_IMMEDIATELY, {player.a, player.b, 0, 0});
        next_frame();
    }

    // The driver's place when there is a driver, else a passenger's in `cabin`. `found` is the car
    // the player was next to.
    void take(Entity who, const Driver &of, Entity cabin, Entity found) {
        player = who;
        driver = of.ped;
        in_cab = bool(of.car);
        rear = of.place.rear;
        car = in_cab ? of.car : cabin;
        from = found;
        stood = coords(player);
        origin = to_local(in_cab ? car : from, stood);
        if (driver)
            at_driver();
        else if (in_cab && last_cab.car == car && !of.place.car)
            hips = last_cab.hips, turn = last_cab.turn;
        else if (in_cab && of.place.car)
            hips = of.place.at + body, turn = of.place.turn;
        else
            at_passenger_seat();
        origin = to_local(from, stood);
        aboard = has_cabin(from) && inside(origin);
        if (in_cab && !aboard && !(from == car) && distance(from, car) > 30) {  // later they get out by the cab, not back there
            from = car;
            origin = {std::copysign(3.4f, origin.x), hips.y, 1};
        }
        taken = true;
        if (driver)
            remove_driver();
        if (in_cab)
            last_cab = {car, hips, turn, driver ? driver : last_cab.driver};
        if (!exists(player) || !exists(car))
            return leave();
        const bool seated = in_cab ? !rear && flag(cfg_game_seat) && sit_in_game_seat() : !aboard && sit_in_passenger_seat();
        if (!exists(player) || !exists(car))
            return leave();
        if (!seated)
            start_holding();
        drop_driver();
    }

    // To another cab of the same train.
    void change(const Place &to) {
        const float side = origin.x < 0 ? -1.f : 1.f;
        if (in_seat)
            leave_game_seat();
        else
            stop_holding();
        if (!exists(player) || !exists(to.car))
            return leave();
        car = from = to.car;
        in_cab = true;
        aboard = on_driver = false;
        chair = -1;
        rear = to.rear;
        hips = to.at + body;
        turn = to.turn;
        origin = {3.4f * side, to.at.y, 1};
        stood = to_world(car, origin);
        driver = rear ? Entity{} : in_driver_seat(car);
        if (driver == player || !exists(driver))
            driver = {};
        if (driver) {
            at_driver();
            remove_driver();
        }
        last_cab = {car, hips, turn, driver ? driver : last_cab.driver};
        logf("seat: to the other cab, at the %s of its car", rear ? "back" : "front");
        if (!exists(player) || !exists(car))
            return leave();
        const bool seated = !rear && flag(cfg_game_seat) && sit_in_game_seat();
        if (!exists(player) || !exists(car))
            return leave();
        if (!seated)
            start_holding();
        drop_driver();
    }

    // Between the game's own seat and the held one, for a cab where one of them looks wrong.
    void swap() {
        const auto &config = pengvin::host->config;
        if (in_seat) {
            leave_game_seat();
            if (in_cab)
                config.set_bool(config.ctx, cfg_game_seat, false);
        } else {
            stop_holding();
            if (in_cab ? !rear && sit_in_game_seat() : sit_in_passenger_seat()) {
                if (in_cab)
                    config.set_bool(config.ctx, cfg_game_seat, true);
                return;
            }
            pengvin::notify("Off The Rails: this train has no seat of its own for you");
        }
        if (!exists(player) || !exists(car))
            return leave();
        start_holding();
    }

    // Once the pose has settled, puts the player's real hips on the seat.
    void fit() {
        Vec3 at;
        if (!bone_at(player, "SKEL_Pelvis", at))
            return;
        at = to_local(player, at);
        logf("seat: hips are %.2f %.2f %.2f from the player's middle", at.x, at.y, at.z);
        if (std::fabs(at.x) < 1 && std::fabs(at.y) < 1 && at.z > -1.5f && at.z < .5f)
            body = at;
    }

    // What was chosen on the page "Your seat" of the train menu. The settings keep the result.
    void adjust() {
        const auto &in = pengvin::host->input;
        const auto &ext = pengvin::host->input_ext;
        const auto &config = pengvin::host->config;
        if (in.window_focused() && !ext.focus_held(ext.ctx))
            for (uint8_t key : {PENGVIN_VK_A, PENGVIN_VK_D, PENGVIN_VK_E, PENGVIN_VK_F})
                ext.block_key(ext.ctx, key);
        const float ahead = std::cos(facing()) < 0 ? -1.f : 1.f;  // by where the player looks
        depot::show_seat({!in_seat, flag(cfg_turned), flag(cfg_metric), float(number(cfg_height)), ahead * float(number(cfg_forward)), ahead * float(number(cfg_side))});
        const depot::SeatAsk ask = depot::seat_asked();
        if (ask.reset) {
            for (pengvin_config_id_t id : {cfg_height, cfg_forward, cfg_side})
                config.set_float(config.ctx, id, 0);
            config.set_bool(config.ctx, cfg_turned, false);
        }
        // The game's own seat cannot be moved, so whoever moves it gets the other one.
        const bool moves = ask.up || ask.ahead || ask.side || ask.turn;
        if (ask.swap || (moves && in_seat))
            swap();
        if (!taken || !moves || in_seat)
            return;
        const auto step = [&](int by, pengvin_config_id_t id, float size, float limit) {
            if (by)
                config.set_float(config.ctx, id, std::max<double>(-limit, std::min<double>(limit, number(id) + by * size)));
        };
        step(ask.up, cfg_height, .05f, 3);
        step(ask.ahead, cfg_forward, ahead * .1f, 15);
        step(ask.side, cfg_side, ahead * .05f, 2);
        if (ask.turn)
            config.set_bool(config.ctx, cfg_turned, !flag(cfg_turned));
    }

    void keep(float dt) {
        if (!taken)
            return;
        adjust();
        if (!taken)
            return;
        if (in_seat) {
            astray = vehicle_of(player) ? 0 : astray + 1;
            if (astray > 30) {
                logf("seat: the player left the game's seat");
                leave();
            }
            return;
        }
        seated_for += dt;
        if (fits < 2 && seated_for > 1.5f * float(fits + 1)) {
            ++fits;
            fit();
        }
        hold();
        if (astray > 30) {
            logf("seat: the game does not keep the player there");
            leave();
        }
    }

    // Lets go of the player. They go back on board where they were, out beside the train from the
    // cab, which has no way out, or to the aisle.
    void leave() {
        if (!taken)
            return;
        taken = false;
        show_driver(true);
        if (!exists(player))
            return;
        const Vec3 at = place();
        const bool was_held = !in_seat;
        if (in_seat)
            leave_game_seat();
        if (!exists(player))
            return;
        logf("seat: left from %.2f %.2f %.2f", at.x, at.y, at.z);
        if (was_held)
            call(CLEAR_PED_TASKS, {player.a, player.b, 1, 0});
        if (exists(car) && exists(from)) {
            if (aboard)
                put(player, to_world(from, origin));
            else if (in_cab || chair >= 0)  // a little high: a platform may be higher than where they got on
                put(player, to_world(from, {std::copysign(std::max(2.6f, std::min(6.f, std::fabs(origin.x))), origin.x),
                                    std::max(-12.f, std::min(12.f, origin.y)),
                                    std::max(-1.f, std::min(1.5f, origin.z)) + 1.2f}));
            else
                put(player, to_world(car, {0, at.y, at.z + .1f}));
        }
        call(SET_ENTITY_COLLISION, {player.a, player.b, 1, 1, 0});
        call(FREEZE_ENTITY_POSITION, {player.a, player.b, 0});
        call(SET_ENTITY_VELOCITY, {player.a, player.b, 0, 0});
    }
};

// ---- the job ------------------------------------------------------------------------------------
// Pay for the time the train moves, and a fare for each passenger who gets on or off. A stop is any
// place with people waiting beside the train, far enough from the last one.

// The same places as in scripts/off_the_rails_stations.luau.
enum Size { country, town, city, large };
constexpr bool outer(Size s) { return s == country || s == town; }  // outside the city
struct Station { const char *name; float x, y; Size size = city; };
constexpr Station stations[] = {
    {"Ambrosia", -2289, 3733, country},
    {"Capri", -6540, 534, country},
    {"Courthouse", -637, 358},
    {"Crosstown", -654, 995},
    {"Downtown", -864, -406},
    {"Downtown North", -530, -4},
    {"Draper Island", -7300, 4853, country},
    {"Grayson", -5490, 6759, country},
    {"Manatees Stadium", -1540, 1181, large},
    {"Millport", -754, 6198, country},
    {"Peacock Bay", -1276, -1500},
    {"Port Gellhorn", -6602, 3591, town},
    {"Shoreline Park", -413, -245},
    {"SND Data Center", -4372, -1902, country},
    {"Tequesta", -913, -1225},
    {"Tequesta North", -832, -815},
    {"Vice City Airport Central", -1579, -279, large},
    {"Vice City Airport Central", -1589, -171, large},
    {"Vice City Airport Terminal", -2152, -780, large},
    {"Vice City Airport Village", -2214, 135, large},
    {"Vice City Arts Center", -570, 739},
    {"Vice City Central", -1544, -193, large},
    {"Vice Civic Center", -830, 53},
    {"Vice Civic Center", -838, 93},
    {"Waning Sands", 1, 3952, country},
};

bool speeding = false;  // the train is well over the speed limit

// How the time of day changes who travels. In the morning people go from the towns to the city, in the afternoon back again.
struct Hours {
    float morning = 0, afternoon = 0;  // the rush hours, 0 to 1
    float busy = 1;                    // less at night

    static Hours at(float hour) {
        const auto hump = [&](float from, float full, float until, float over) {
            return std::clamp(std::min((hour - from) / (full - from), (over - hour) / (over - until)), 0.f, 1.f);
        };
        const float day = hour < 12 ? (hour - 4) / 2 : (24 - hour) / 2;  // from 4 to 6, and from 22 to midnight
        return {hump(5.5f, 7, 9, 10), hump(15, 16, 18.5f, 20), .3f + .7f * std::clamp(day, 0.f, 1.f)};
    }
    static Hours now() {
        Cells h, m;
        if (!flag(cfg_rush) || !call(GET_CLOCK_HOURS, {}, h) || !call(GET_CLOCK_MINUTES, {}, m) || int32_t(h[0]) < 0 || int32_t(h[0]) > 23)
            return {};
        return at(float(int32_t(h[0])) + float(std::clamp(int32_t(m[0]), 0, 59)) / 60);
    }
    // How many wait at a station, for the number that usually does.
    float crowd(Size s) const { return busy * (outer(s) ? 1 + 1.5f * morning + .2f * afternoon : 1 + .4f * morning + 1.5f * afternoon); }
    // How many of those who get on there want to go to the city; the others want to go to a town.
    float to_city(Size s) const { return outer(s) ? .6f + .3f * morning - .15f * afternoon : .7f + .2f * morning - .45f * afternoon; }
    bool rush(Size s) const { return (outer(s) ? morning : afternoon) > .3f; }
};

// The stop at a station with a passenger train: it lasts some time, and everyone has to be on board. The job runs it, the cab
// display and the stop marker show it.
struct StationStop {
    bool on = false;      // the train has to wait
    bool ready = false;   // it may go, and has not yet
    bool served = false;  // the last one is done, and the train is still close to it
    float left = 0;       // seconds
    Vec3 where;           // the middle of its passenger cars
    // Whether a place for the middle of the passenger cars belongs to the stop that is done. It has another spot for each
    // direction and track.
    bool over(Vec3 middle) const { return served && std::hypot(middle.x - where.x, middle.y - where.y) < 60; }
    bool clearing = false;  // out of service: everyone gets off
    std::string wait() const { return clearing ? "EVERYONE GETS OFF" : left > 0 ? "BOARDING, " + std::to_string(int(std::ceil(left))) + " S LEFT" : "PASSENGERS ARE GETTING ON"; }
} station_stop;

// How far the place to stop at is, from the stop marker.
struct StopNear {
    bool here = false, couple = false, there = false, past = false;
    float left = 0;
    bool station = false;
} stop_near;

struct Job {
    struct Rider {
        Entity ped, car;
        bool seated = false;  // in a seat of the game's, else standing on board
        int stops = 0;
        int seat = -1;
        Vec3 at;              // where they stand, in the car's directions
        float since = 0;      // seconds on board
        bool checked = false, held = false;
        int moved = 0;        // seats tried after the first
        float ridden = 0;     // metres
        bool to_city = false; // where they want to go, else to a town
        Vec3 car_was;
    };

    // What is known about a kind of car: seats that put a person outside it, and how high its floor is
    // above the middle the game gives it, which is down at the wheels.
    struct Inside {
        uint64_t model;
        std::vector<int> outside;
        float floor = 1.2f;
        bool measured = false;
    };
    static Inside &inside_of(Entity car) {
        static std::vector<Inside> known;
        const uint64_t model = model_of(car);
        for (Inside &one : known)
            if (one.model == model)
                return one;
        Inside one;
        one.model = model;
        known.push_back(one);
        return known.back();
    }
    // The lowest part of someone the game has put on board is their feet.
    static void measure_floor(const Rider &r) {
        Inside &car = inside_of(r.car);
        if (car.measured)
            return;
        float feet = 100;
        for (uint64_t bone = 0; bone < 60; ++bone) {
            Cells out;
            if (!call(GET_WORLD_POSITION_OF_ENTITY_BONE, {r.ped.a, r.ped.b, bone}, out))
                return;
            const Vec3 at = to_local(r.car, vec(out));
            if (std::fabs(at.x) < 5 && std::fabs(at.y) < 20)
                feet = std::min(feet, at.z);
        }
        if (feet > .5f && feet < 2.2f) {
            car.floor = feet;
            car.measured = true;
        }
        logf("job: the feet of the passenger in seat %d are at %.2f, the floor is taken to be at %.2f", r.seat, feet,
             car.floor);
    }
    // In that seat, and not on the way to it: the game also calls the car someone walks to theirs.
    static bool sits(Entity ped, Entity car, int seat) {
        return seat >= 0 && entity(GET_PED_IN_VEHICLE_SEAT, {car.a, car.b, uint64_t(seat)}) == ped;
    }

    struct Boarding {
        Entity ped, car;
        Vec3 at;            // where they waited, in the car's directions
        int seat = -1;      // below zero: the car has no seat left, they stand
        float waited = 0;
        bool warped = false;
        float extra = 0;    // seconds more to walk
    };

    Entity player, lead;
    std::vector<Entity> cars;   // those that take passengers
    std::vector<Entity> train;  // those and the engine
    std::vector<Boarding> boarding;
    double wages = 0;           // earned by the minute, not counted in `earned` yet
    int64_t earned = 0;         // on this drive; goes to the wallet when the player gets out
    float travelled = 0, since_stop = 1e9f, still_for = 0;
    int on = 0, off = 0;
    int64_t fares = 0;          // at this stop
    static constexpr int64_t mark_bonus = 25;  // for a stop right at the marker
    static constexpr float per_km = .2f;       // of the fare, on top of it, for each kilometre someone has ridden
    static constexpr float roll = 10;          // metres the train may still move up during a stop
    bool on_mark = false, coming = false;      // more people were asked for, and are not there yet
    float crept = 0, gone = 0;                 // metres moved during the stop, and since it was over
    bool open = false, looked = false, told = false, gathered = false;
    size_t room = 10;              // how many are to wait at this stop; more people are made up to that
    Hours hours;
    Size size = city;              // of this station
    bool at_station = false;       // else people beside the track somewhere
    static constexpr size_t most = 48, most_waiting = 20;  // on board, and made to wait at one station
    float look_in = 0;
    size_t met = 0;                // people looked at, at this stop
    std::vector<Boarding> beside;  // everyone level with a car at this stop, on its platform

    static std::vector<uint64_t> &faces() {  // models of people seen on foot, already loaded by the game
        static std::vector<uint64_t> known;
        return known;
    }
    static int pick(int low, int high) {
        static std::mt19937 dice{std::random_device{}()};
        return std::uniform_int_distribution<int>(low, high)(dice);
    }

    static std::vector<Rider> riders;  // stay on board between drives
    static std::vector<Rider> waiting_in_cars;  // of another train than the one that is driven

    static bool aboard(const Rider &r) {
        return exists(r.ped) && exists(r.car) && !ask(IS_ENTITY_DEAD, {r.ped.a, r.ped.b}) &&
               (r.seated ? sits(r.ped, r.car, r.seat) : inside(to_local(r.car, coords(r.ped))));
    }

    // What was earned on a shift that goes on: the player only got off to couple a locomotive that waits for them.
    static inline int64_t kept = 0;
    static inline int64_t extra = 0;   // earned by the freight job, not counted in `earned` yet
    static inline bool live = false;   // the player drives

    // Out of service, as the driver chose: everyone gets off at the next station, nobody gets on, and then the train runs
    // empty to the depot. It goes with the train, also when the player gets off to couple something.
    static inline bool out = false;
    static inline bool at_depot = false;           // got there, and was told so
    static inline std::vector<Entity> out_train;   // the cars it was chosen for
    static bool runs_empty() { return live && out && riders.empty() && !station_stop.on; }
    // The depot is the big yard north of the airport, Balsero Railyard. The game's own track goes round it, own track fills it.
    static bool in_depot(Vec3 at) { return at.x > -2320 && at.x < -2040 && at.y > 480 && at.y < 1010 && at.z > -5 && at.z < 15; }
    static std::vector<depot::Spot3> depot_places() { return {{-2301.6f, 637.9f, 2.4f}, {-2096.1f, 602.3f, 2.4f}}; }
    static void pay_out(int64_t amount) {
        if (amount <= 0)
            return;
        char line[96];
        snprintf(line, sizeof line, "Shift over. $%lld is going into your wallet.", static_cast<long long>(amount));
        vise_link::say(line);
        vise_link::owed += amount;
    }

    // Dollars from outside the drive: onto the shift if there is one, also one that waits for the player.
    static void add(int64_t amount) {
        if (live)
            extra += amount;
        else if (kept)
            kept += amount;
        else
            pay_out(amount);
    }

    void begin(Entity who, Entity of, const std::vector<Entity> &all) {
        live = true;
        earned += kept;
        kept = 0;
        player = who;
        lead = of;
        cars.clear();
        train.clear();
        for (const Entity &car : all)
            if (lead_of(car) == lead) {
                train.push_back(car);
                if (has_cabin(car))
                    cars.push_back(car);
            }
        if (out && std::none_of(train.begin(), train.end(), [](Entity e) { return std::find(out_train.begin(), out_train.end(), e) != out_train.end(); }))
            out = at_depot = false;  // this is another train
        out_train = train;
        // Those in cars that stand somewhere without their locomotive stay there until it is back.
        std::vector<Rider> all_riders = std::move(riders);
        all_riders.insert(all_riders.end(), waiting_in_cars.begin(), waiting_in_cars.end());
        riders.clear();
        waiting_in_cars.clear();
        for (const Rider &r : all_riders)
            if (aboard(r))
                (lead_of(r.car) == lead ? riders : waiting_in_cars).push_back(r);
    }

    void pay(int64_t amount) { earned += amount; }
    void hand_over_wages() {
        const int64_t whole = int64_t(wages);
        wages -= double(whole);
        pay(whole + std::exchange(extra, 0));
    }
    int64_t shown() const { return earned + int64_t(wages) + extra; }

    // Everyone on foot beside the train, level with it, whom no story mission is using. At a station that is the whole
    // platform: beside the engine too, and some way past both ends. They get on at the carriage closest to them.
    std::vector<Boarding> people_waiting(bool station) {
        std::vector<Entity> seen{player, last_cab.driver};
        std::vector<Boarding> found;
        auto look = [&](Entity from) {
            std::vector<Entity> fresh;
            for (const Entity &ped : nearby(GET_PED_NEARBY_PEDS, from))
                if (std::find(seen.begin(), seen.end(), ped) == seen.end() && exists(ped)) {
                    seen.push_back(ped);
                    fresh.push_back(ped);
                }
            return fresh;
        };
        // A list reaches only part of the train. The people in it have lists of their own: those closest to
        // a carriage nobody has looked from yet are asked first, so the search walks along the platform.
        beside.clear();
        std::vector<Entity> peds = look(player);
        for (const Rider &r : riders)
            if (exists(r.ped))
                peds.push_back(r.ped);
        for (const Entity &car : cars) {
            Cells out;
            const int seats = call(GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS, {car.a, car.b}, out) ? int32_t(out[0]) : 0;
            for (int seat = 0; seat < std::min(seats, 8); ++seat) {
                const Entity ped = entity(GET_PED_IN_VEHICLE_SEAT, {car.a, car.b, uint64_t(seat)});
                if (ped && exists(ped))
                    peds.push_back(ped);
            }
        }
        std::vector<Vec3> middle, asked;
        std::vector<Vec3> at;
        std::vector<bool> done;
        for (const Entity &car : train)
            middle.push_back(coords(car));
        for (int round = 0; round < 48; ++round) {
            for (size_t i = at.size(); i < peds.size(); ++i) {
                at.push_back(coords(peds[i]));
                done.push_back(false);
            }
            size_t next = peds.size();
            float best = 1e9f;
            for (size_t i = 0; i < peds.size(); ++i) {
                if (done[i])
                    continue;
                float worth = 1e9f;
                for (const Vec3 &m : middle) {
                    float from = 1e9f;  // how close to this carriage someone was asked already
                    for (const Vec3 &a : asked)
                        from = std::min(from, length(a - m));
                    worth = std::min(worth, length(at[i] - m) + (from < 12 ? 100 : 0));
                }
                if (worth < best) {
                    best = worth;
                    next = i;
                }
            }
            if (next == peds.size())
                break;
            done[next] = true;
            asked.push_back(at[next]);
            for (const Entity &ped : look(peds[next]))
                peds.push_back(ped);
        }
        met = peds.size();
        for (const Entity &ped : peds) {
            if (ask(IS_ENTITY_DEAD, {ped.a, ped.b}) || !ask(IS_PED_HUMAN, {ped.a, ped.b}) || vehicle_of(ped) ||
                ask(IS_ENTITY_A_MISSION_ENTITY, {ped.a, ped.b}))
                continue;
            const uint64_t face = faces().size() < 24 ? model_of(ped) : 0;
            if (face && std::find(faces().begin(), faces().end(), face) == faces().end())
                faces().push_back(face);
            const Vec3 stands = coords(ped);
            const auto beside_car = [&](const Entity &car, float past) {
                const Vec3 at = to_local(car, stands);
                const float side = std::fabs(at.x);
                return side > 1.6f && side < 25 && std::fabs(at.y) < 14 + past && at.z > -.5f && at.z < 3;
            };
            const auto level = [&](float past) {
                return std::any_of(train.begin(), train.end(), [&](const Entity &car) { return beside_car(car, past); });
            };
            if (cars.empty() || !(station ? level(25) : std::any_of(cars.begin(), cars.end(), [&](const Entity &car) {
                    return beside_car(car, 0); })))
                continue;
            const Entity car = *std::min_element(cars.begin(), cars.end(), [&](const Entity &x, const Entity &y) {
                return length(coords(x) - stands) < length(coords(y) - stands); });
            beside.push_back({ped, car, to_local(car, stands)});
            if (std::fabs(beside.back().at.x) < (station ? 18 : 14))
                found.push_back(beside.back());
        }
        std::sort(found.begin(), found.end(),
                  [](const Boarding &a, const Boarding &b) { return length(a.at) < length(b.at); });
        return found;
    }

    // Those who stand are kept in their place on the moving train, the way the player is.
    static void give_back(Rider &r) {
        if (!exists(r.ped))
            return;
        alignas(16) uint64_t reference[2] = {r.ped.a, r.ped.b};  // the game clears it
        call(SET_PED_AS_NO_LONGER_NEEDED, {reinterpret_cast<uint64_t>(reference)});
    }
    static void let_go(Rider &r) {
        if (!r.held)
            return;
        r.held = false;
        if (!exists(r.ped))
            return;
        call(SET_ENTITY_COLLISION, {r.ped.a, r.ped.b, 1, 1, 0});
        call(FREEZE_ENTITY_POSITION, {r.ped.a, r.ped.b, 0});
    }
    void carry(float dt) {
        int in_line = 0;
        for (Rider &r : riders) {
            ++in_line;
            r.since += dt;
            if (!exists(r.ped) || !exists(r.car))
                continue;
            if (r.seated && !r.checked && r.since > 1.5f) {  // is that seat really in the carriage?
                r.checked = true;
                Vec3 hips;
                const bool known = body_at(r.ped, hips);
                const Vec3 at = known ? to_local(r.car, hips) : Vec3{};
                const bool out = !sits(r.ped, r.car, r.seat) || (known && !inside(at));
                logf("job: passenger in seat %d, hips %s %.2f %.2f %.2f%s", r.seat, known ? "at" : "unknown", at.x, at.y,
                     at.z, out ? ", outside" : "");
                if (out) {
                    if (known && sits(r.ped, r.car, r.seat)) {
                        measure_floor(r);
                        inside_of(r.car).outside.push_back(r.seat);
                    }
                    const int next = ++r.moved < 8 ? free_seat(r.car) : -1;
                    call(CLEAR_PED_TASKS_IMMEDIATELY, {r.ped.a, r.ped.b, 0, 0});
                    if (next >= 0) {
                        call(SET_PED_INTO_VEHICLE, {r.ped.a, r.ped.b, r.car.a, r.car.b, uint64_t(next)});
                        r.seat = next;
                        r.checked = false;
                        r.since = 1;
                        continue;
                    }
                    logf("job: no seat inside for them, standing them in the aisle");
                    r.seated = false;
                }
            }
            if (r.seated)
                continue;
            const Vec3 now = coords(r.car);
            if (!r.held) {
                r.held = true;
                r.car_was = now;
                call(SET_ENTITY_COLLISION, {r.ped.a, r.ped.b, 0, 0, 0});
                call(FREEZE_ENTITY_POSITION, {r.ped.a, r.ped.b, 1});
            }
            Vec3 step = now - r.car_was;  // the train moves after this
            r.car_was = now;
            if (length(step) > 5)
                step = {};
            r.at.z = inside_of(r.car).floor + 1;  // a person's middle is a metre above their feet
            const Vec3 to = to_world(r.car, r.at) + step;
            call(SET_ENTITY_COORDS, {r.ped.a, r.ped.b, xy(to), pengvin::cell(to.z - 1), 0, 0, 0, 0, pengvin::cell(-1.f)});
            call(SET_ENTITY_HEADING, {r.ped.a, r.ped.b, pengvin::cell(heading(r.car) + float(in_line % 4) * 1.57f)});
        }
    }

    int free_seat(Entity car) {
        Cells out;
        const int seats = call(GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS, {car.a, car.b}, out) ? int32_t(out[0]) : 0;
        const std::vector<int> &outside = inside_of(car).outside;
        for (int seat = 0; seat < std::min(seats, 64); ++seat)
            if (std::find(outside.begin(), outside.end(), seat) == outside.end() &&
                ask(IS_VEHICLE_SEAT_FREE, {car.a, car.b, uint64_t(seat)}) &&
                std::none_of(boarding.begin(), boarding.end(),
                             [&](const Boarding &b) { return b.car == car && b.seat == seat; }) &&
                std::none_of(riders.begin(), riders.end(),
                             [&](const Rider &r) { return r.seated && r.car == car && r.seat == seat; }))
                return seat;
        return -1;
    }

    static void place(Entity ped, Entity car, Vec3 local) {
        const Vec3 at = to_world(car, local);
        call(SET_ENTITY_COORDS, {ped.a, ped.b, xy(at), pengvin::cell(at.z - 1), 0, 0, 0, 0, pengvin::cell(-1.f)});
    }

    void let_off(const std::vector<Boarding> &waiting, bool everyone = false) {
        size_t leaving = 0;
        for (Rider &r : riders)
            leaving += ++r.stops > 0;
        std::vector<std::pair<Entity, int>> placed;  // how many got off beside each car, when everyone does
        if (everyone) {
        } else if (!at_station) {
            leaving = (leaving + 1) / 2;  // those who have been on board longest
        } else {
            // Those who want to go to the city or to a town get off at one of the stations there. Nobody rides around for ever.
            const float share = size == large ? .5f : size == town ? .6f : size == city ? .35f : .4f;
            std::vector<Rider> out, stay;
            const Rider *first = nullptr;
            for (const Rider &r : riders) {
                const bool here = r.to_city != outer(size);
                if (here && !first)
                    first = &r;
                (r.stops > 5 || (here && (first == &r || float(pick(1, 100)) <= share * 100)) ? out : stay).push_back(r);
            }
            leaving = out.size();
            out.insert(out.end(), stay.begin(), stay.end());
            riders = std::move(out);
        }
        for (size_t i = 0; i < leaving; ++i) {
            Rider &r = riders[i];
            if (!aboard(r)) {
                logf("job: a passenger is no longer on board: %s, %s", !exists(r.ped) ? "gone" :
                     ask(IS_ENTITY_DEAD, {r.ped.a, r.ped.b}) ? "dead" : "elsewhere", r.seated ? "had a seat" : "stood");
                let_go(r);
                give_back(r);
                continue;
            }
            // Level with someone waiting, so on the platform.
            const Boarding *spot = &waiting[i % waiting.size()];
            for (const Boarding &w : waiting)
                if (w.car == r.car)
                    spot = &w;
            Vec3 at = spot->at;
            at.x = std::copysign(2.6f, at.x);
            at.y = std::max(-12.f, std::min(12.f, at.y)) + .8f * float(i % 5) - 1.6f;
            if (everyone) {  // up to a whole train of them: in rows along the car
                auto by = std::find_if(placed.begin(), placed.end(), [&](const auto &p) { return p.first == spot->car; });
                if (by == placed.end())
                    by = placed.insert(by, {spot->car, 0});
                const int n = by->second++;
                at.x = std::copysign(2.6f + 1.1f * float(n / 12 % 5), at.x);
                at.y = 2.f * float(n % 12) - 11;
            }
            if (r.seated)
                call(CLEAR_PED_TASKS_IMMEDIATELY, {r.ped.a, r.ped.b, 0, 0});
            let_go(r);
            place(r.ped, spot->car, at);
            give_back(r);
            ++off;
            fares += career::paid(number(cfg_fare) * (1 + per_km * r.ridden / 1000));
        }
        riders.erase(riders.begin(), riders.begin() + long(leaving));
    }

    // The station closest to any of the passenger cars.
    const Station &closest_station(float &metres) const {
        const Station *best = stations;
        metres = 1e9f;
        for (const Entity &car : cars) {
            const Vec3 at = coords(car);
            for (const Station &s : stations) {
                const float d = std::hypot(at.x - s.x, at.y - s.y);
                if (d < metres) {
                    metres = d;
                    best = &s;
                }
            }
        }
        return *best;
    }

    // A place on the platform of a station where nobody stands: beside the carriage closest to it, on its side.
    bool empty_platform(const Station &station, Boarding &spot) const {
        float closest = 1e9f;
        for (const Entity &car : cars) {
            const Vec3 middle = coords(car);
            const Vec3 at = to_local(car, {station.x, station.y, middle.z});
            if (std::fabs(at.x) > 2.5f && length(at) < closest) {
                closest = length(at);
                spot.car = car;
                spot.at = {std::copysign(3.4f, at.x), std::max(-6.f, std::min(6.f, at.y)), inside_of(car).floor + 1};
            }
        }
        return closest < 1e8f;
    }
    // Asks VISE for people beside those spots. They are there a moment later, and are found like anyone else.
    void gather(int people, const std::vector<Boarding> &spots) {
        vise_link::births.clear();
        vise_link::born = vise_link::not_born = 0;
        for (int i = 0; i < people; ++i) {
            const Boarding &by = spots[size_t(i) % spots.size()];
            const int turn = i / int(spots.size()), n = turn % 14;  // a second row behind the first
            Vec3 at = by.at;
            at.x = std::copysign(std::max(3.4f, std::min(9.f, std::fabs(at.x))) + .5f * float(i % 3) + 1.2f * float(turn / 14), at.x);
            at.y += (n % 2 ? 1.4f : -1.4f) * float(n / 2 + 1);
            at.y = std::max(-12.f, std::min(12.f, at.y));
            vise_link::births.push_back({faces()[size_t(pick(0, int(faces().size()) - 1))], to_world(by.car, at),
                                         heading(by.car) + (at.x > 0 ? 1.57f : -1.57f)});
        }
    }

    // The middle of the passenger cars.
    Vec3 middle() const {
        Vec3 sum;
        for (const Entity &car : cars)
            sum = sum + coords(car);
        const float n = float(std::max<size_t>(cars.size(), 1));
        return {sum.x / n, sum.y / n, sum.z / n};
    }
    void begin_stop(const Station &station) {
        station_stop = {true, false, false, float(number(cfg_dwell)), middle()};
        on_mark = stop_near.station && stop_near.there;
        crept = gone = 0;
        on = off = 0;
        fares = 0;
        logf("job: a stop at %s for at least %.0f s%s", station.name, double(station_stop.left), on_mark ? ", right at the marker" : "");
    }
    // Time is up and everyone is on board.
    void finish_stop() {
        station_stop.on = false;
        station_stop.ready = station_stop.served = true;
        gone = 0;
        const int64_t bonus = on_mark ? career::paid(mark_bonus) : 0;
        career::served(on_mark, on + off);
        hand_over_wages();
        pay(fares + bonus);
        char line[260];
        const bool anyone = on || off;
        int n = anyone ? snprintf(line, sizeof line, "Ready to depart. %d on, %d off. You earned $%lld at this stop", on, off,
                                  static_cast<long long>(fares + bonus))
                       : snprintf(line, sizeof line, bonus ? "Ready to depart. You earned $%lld at this stop" : "Ready to depart",
                                  static_cast<long long>(bonus));
        if (bonus)
            n += snprintf(line + n, sizeof line - size_t(n), ", $%lld of it for stopping right at the marker", static_cast<long long>(bonus));
        n += snprintf(line + n, sizeof line - size_t(n), fares + bonus > 0 ? ". Paid when your shift ends." : ".");
        if (out)
            snprintf(line + n, sizeof line - size_t(n), " Now take the empty train to the depot at Balsero Railyard.");
        logf("job: %s", line);
        vise_link::say(line);
        fares = 0;
    }
    // Off before that: this stop pays nothing, but coming back to it counts as a new one.
    void break_stop() {
        station_stop = {};
        depart();
        hand_over_wages();
        logf("job: left too early, $%lld not paid", static_cast<long long>(fares));
        fares = 0;
        since_stop = 1e9f;
        vise_link::say("You left too early, so this stop pays nothing. Wait until the marker goes away.");
    }

    // The driver's key, or the row in the train menu.
    void change_service(bool stopped) {
        if (out) {
            out = at_depot = station_stop.clearing = false;
            if (stopped && !station_stop.on && !station_stop.ready)
                looked = told = gathered = false;  // it may be at a platform
            logf("job: back in service");
            vise_link::say("Back in service. Passengers get on again at the next station.");
            return;
        }
        if (!flag(cfg_job) || cars.empty()) {
            vise_link::say(cars.empty() ? "This train has no passenger cars, so it is not in service anyway." : "Turn on Paid job in the settings first.");
            return;
        }
        out = true;
        at_depot = false;
        logf("job: out of service, %zu on board", riders.size());
        if (stopped && station_stop.ready && !riders.empty()) {  // it has not left yet, so the doors open once more
            station_stop.on = true;
            station_stop.ready = on_mark = false;
            station_stop.left = 5;
            crept = 0;
            on = off = 0;
            fares = 0;
        }
        if (!station_stop.on)
            vise_link::say(riders.empty() ? "Out of service. Nobody is on board, so you can drive straight to the depot at Balsero Railyard."
                                          : "Out of service. Everyone gets off at the next station, and nobody gets on.");
    }
    // At a station, with a train that is out of service.
    void clear_train() {
        coming = false;
        station_stop.clearing = true;
        looked = gathered = true;
        vise_link::births.clear();
        depart();  // those who were getting on stay behind
        since_stop = 0;
        if (riders.empty())
            return;
        float metres;
        const Station &station = closest_station(metres);
        std::vector<Boarding> spots = people_waiting(true);
        if (spots.empty())
            spots = beside;
        Boarding spot;
        if (spots.empty()) {
            if (!empty_platform(station, spot))
                spot.car = cars.front(), spot.at = {3.4f, 0, inside_of(cars.front()).floor + 1};
            spots.push_back(spot);
        }
        const int before = off;
        let_off(spots, true);
        logf("job: out of service, %d got off at %s", off - before, station.name);
        vise_link::say("This train is out of service. Everyone is getting off.");
    }

    void arrive() {
        float metres;
        const Station &station = closest_station(metres);
        const bool here = metres < 90;
        coming = false;
        at_station = here;
        if (here && !cars.empty() && !station_stop.on && !station_stop.served)
            begin_stop(station);
        if (out)  // clear_train() does the rest
            return;
        std::vector<Boarding> waiting = people_waiting(here);
        if (!gathered) {
            gathered = true;
            hours = Hours::now();
            size = here ? station.size : city;
            const int usual = size == large ? pick(9, 14) : size == city ? pick(6, 10) : size == town ? pick(6, 10) : pick(3, 6);
            room = !here ? 10 : std::clamp<size_t>(size_t(std::lround(float(usual) * hours.crowd(size))), 1, most_waiting);
            logf("job: rush hour %.1f in the morning, %.1f in the afternoon, %zu are to wait", double(hours.morning), double(hours.afternoon), room);
            std::vector<Boarding> spots = waiting.empty() ? beside : waiting;
            Boarding spot;
            if (spots.empty() && here && empty_platform(station, spot))
                spots.push_back(spot);
            if (here && flag(cfg_crowds) && vise_link::host && vise_link::create_ped && !faces().empty() && !spots.empty() &&
                waiting.size() < room && !cars.empty()) {
                logf("job: %s, %zu waiting of %zu, asking for more, first at %.1f %.1f %.1f from the car, %zu kinds of people",
                     station.name, waiting.size(), room, spots[0].at.x, spots[0].at.y, spots[0].at.z, faces().size());
                gather(int(room - waiting.size()), spots);
                looked = false;
                coming = true;
                look_in = std::max(3.f, .12f * float(room) + 1.2f);  // they are made one after another
                vise_link::say(std::string(station.name) + (hours.rush(size) ? ". It is rush hour, and many people" : ". Passengers") + " are coming to the train.");
                return;
            }
        } else if (vise_link::born + vise_link::not_born > 0) {
            logf("job: VISE made %d people, refused %d", vise_link::born, vise_link::not_born);
            vise_link::born = vise_link::not_born = 0;
        }
        Boarding empty;
        if (waiting.empty() && beside.empty() && !riders.empty() && here && empty_platform(station, empty))
            beside.push_back(empty);  // so that those on board can still get off
        const bool nobody = waiting.empty() && (beside.empty() || riders.empty());
        if (!nobody || !told)
            logf("job: stopped, %zu waiting, %zu beside the train, %zu people looked at, %zu on board, %zu passenger "
                 "cars, %s %.0f m away", waiting.size(), beside.size(), met, riders.size(), cars.size(), station.name,
                 metres);
        if (nobody && cars.empty()) {  // an engine alone, or freight
            told = true;
            return;
        }
        if (nobody) {
            looked = false;  // someone may still walk up while the train stands here
            look_in = 3;
            if (told)
                return;
            told = true;
            char line[160];
            if (metres < 90)
                snprintf(line, sizeof line, "%s. Nobody is waiting here right now.", station.name);
            else
                snprintf(line, sizeof line, "No platform here. The closest station is %s, %.0f m away.", station.name,
                         metres);
            vise_link::say(line);
            return;
        }
        open = true;
        on = off = 0;
        fares = 0;
        since_stop = 0;
        let_off(waiting.empty() ? beside : waiting);
        for (const Boarding &w : waiting) {
            if (riders.size() + boarding.size() >= most)
                break;
            Boarding b = w;
            b.seat = free_seat(b.car);
            for (size_t i = 0; b.seat < 0 && i < cars.size(); ++i)  // full: another carriage may have a seat
                if (const int seat = free_seat(cars[i]); seat >= 0) {
                    const Vec3 stands = to_world(b.car, b.at);
                    b.car = cars[i];
                    b.at = to_local(b.car, stands);
                    b.seat = seat;
                }
            // Those from the far end of the platform hurry, and get the time it takes.
            const float walk = length(b.at);
            const bool hurry = walk > 14;
            b.extra = hurry ? std::min(10.f, (walk - 14) / 3) : 0;
            if (b.seat >= 0)
                call(TASK_ENTER_VEHICLE, {b.ped.a, b.ped.b, b.car.a, b.car.b, uint64_t(8000 + int(b.extra * 1000)),
                                          uint64_t(b.seat), pengvin::cell(hurry ? 2.f : 1.f), 0});
            boarding.push_back(b);
        }
        logf("job: %d got off, %zu getting on, first seat %d", off, boarding.size(),
             boarding.empty() ? -1 : boarding[0].seat);
        if (boarding.empty()) {
            open = false;
            settle();
        } else {
            vise_link::say("Passengers are getting on. Wait until they are on board.");
        }
    }

    // One passenger walks to a seat, and is put there if the walk does not work out.
    bool boarded(Boarding &b, size_t place_in_line, float dt) {
        b.waited += dt;
        if (!exists(b.ped) || !exists(b.car))
            return true;
        if (sits(b.ped, b.car, b.seat)) {
            get_on(b, true);
            return true;
        }
        const float patience = 5 + b.extra + .4f * float(std::min<size_t>(place_in_line, 12));
        if (b.waited < patience)
            return false;
        if (b.seat >= 0 && !b.warped) {
            b.warped = true;
            call(CLEAR_PED_TASKS_IMMEDIATELY, {b.ped.a, b.ped.b, 0, 0});
            call(SET_PED_INTO_VEHICLE, {b.ped.a, b.ped.b, b.car.a, b.car.b, uint64_t(b.seat)});
            return false;
        }
        if (b.seat >= 0 && b.waited < patience + .5f)
            return false;
        if (b.seat >= 0)
            call(CLEAR_PED_TASKS_IMMEDIATELY, {b.ped.a, b.ped.b, 0, 0});
        get_on(b, false);
        return true;
    }
    void get_on(const Boarding &b, bool seated) {
        Rider r;
        r.ped = b.ped;
        r.car = b.car;
        r.seated = seated;
        r.seat = b.seat;
        r.to_city = float(pick(1, 100)) <= 100 * hours.to_city(size);
        // Along the aisle, for one who stands.
        const float spread = float(riders.size() % 9) * 2 - 8;
        r.at = {riders.size() % 2 ? .35f : -.35f, spread, inside_of(b.car).floor + 1};
        // Without this the game takes people away who are out of sight, as it does on a street.
        call(SET_ENTITY_AS_MISSION_ENTITY, {r.ped.a, r.ped.b, 1, 1});
        riders.push_back(r);
        ++on;
        fares += career::paid(number(cfg_fare));
    }

    void depart() {
        if (!open)
            return;
        open = false;
        for (const Boarding &b : boarding)  // left behind
            if (exists(b.ped) && exists(b.car)) {  // not halfway through a door, or they hang on to it
                if (sits(b.ped, b.car, b.seat)) {
                    get_on(b, true);
                    continue;
                }
                call(CLEAR_PED_TASKS_IMMEDIATELY, {b.ped.a, b.ped.b, 0, 0});
                Vec3 back = b.at;
                back.x = std::copysign(std::max(3.f, std::fabs(back.x)), back.x);
                place(b.ped, b.car, back);
            }
        boarding.clear();
        settle();
    }
    void settle() {
        if (station_stop.on)  // paid when that is over
            return;
        hand_over_wages();
        pay(fares);
        char line[128];
        snprintf(line, sizeof line, "%d on, %d off. You earned $%lld at this stop. Paid when your shift ends.", on, off,
                 static_cast<long long>(fares));
        logf("job: %s", line);
        vise_link::say(line);
        fares = 0;
    }

    void step(float dt, float speed, bool stopped) {
        carry(dt);
        if (!flag(cfg_job))
            return;
        if (!stopped) {
            const float moved = std::fabs(speed) * dt;
            for (Rider &r : riders)
                r.ridden += moved;
            station_stop.ready = false;
            if (station_stop.served && (gone += moved) > 250)
                station_stop.served = false;
            // Up to the marker, say. The clock stands, and nobody gets on meanwhile.
            if (station_stop.on && (crept += moved) < roll) {
                travelled += moved;
                return;
            }
            if (station_stop.on)
                break_stop();
            depart();
            looked = told = gathered = false;
            vise_link::births.clear();
            still_for = look_in = 0;
            if (std::fabs(speed) > 1 && !speeding)
                wages += number(cfg_minute) / 60 * dt * career::raise();
            travelled += std::fabs(speed) * dt;
            since_stop += std::fabs(speed) * dt;
            return;
        }
        still_for += dt;
        look_in -= dt;
        // Not yet at the marker, or a little too far: the doors stay closed.
        const float off_mark = std::fabs(stop_near.left);
        if (runs_empty() && !at_depot && still_for > 1 && in_depot(cars.empty() ? coords(lead) : middle())) {
            at_depot = true;
            logf("job: at the depot, empty");
            vise_link::say("You are at the depot, Balsero Railyard. Park on any free track and get out to end your shift.");
        }
        const bool short_of_it = !station_stop.on && !cars.empty() && stop_near.here && stop_near.station && off_mark > 15 && off_mark < 150;
        if (!looked && still_for > 1 && look_in <= 0 && since_stop > 250 && !short_of_it && !runs_empty()) {
            looked = true;
            arrive();
        }
        if (out && station_stop.on && (open || coming || !riders.empty()))
            clear_train();
        if (station_stop.on) {
            station_stop.left -= dt;
            on_mark |= stop_near.station && stop_near.there;
        }
        board(dt);
        if (station_stop.on && station_stop.left <= 0 && !open && !coming)
            finish_stop();
    }

    void board(float dt) {
        if (!open || boarding.empty())
            return;
        for (size_t i = 0; i < boarding.size();)
            if (boarded(boarding[i], i, dt))
                boarding.erase(boarding.begin() + long(i));
            else
                ++i;
        if (boarding.empty()) {
            open = false;
            settle();
        }
    }

    void end(bool goes_on) {
        live = false;
        if (at_depot && !goes_on)
            out = at_depot = false;
        station_stop = {};  // getting out ends the stop, and it is paid as far as it went
        if (flag(cfg_job))
            depart();
        hand_over_wages();
        pay(std::exchange(fares, 0));
        for (Rider &r : riders) {
            let_go(r);
            give_back(r);
        }
        if (!flag(cfg_job)) {
            pay_out(earned + std::exchange(extra, 0));
            earned = 0;
            return;
        }
        hand_over_wages();
        logf("job: done, %.0f m, $%lld earned, %zu still on board", travelled, static_cast<long long>(earned),
             riders.size());
        if (goes_on)
            kept = earned;
        else
            pay_out(earned);
        earned = 0;
    }
};
std::vector<Job::Rider> Job::riders;
std::vector<Job::Rider> Job::waiting_in_cars;

// What the train really does, from where it is: its speed, and how hard corners push sideways. The log
// keeps the corners, to learn how fast is too fast.
struct Track {
    Vec3 was;
    float facing = 0, over = 0, speed = 0, peak = 0, peak_speed = 0, peak_for = 0;
    Vec3 peak_at;
    Vec3 way, outside;           // where it goes, and the outer side of the corner, both flat and one long
    float last[3] = {};          // the latest sideways pushes, in g
    float held() const { return std::min({last[0], last[1], last[2]}); }  // one odd reading is not a corner
    bool started = false;
    int written = 0;

    void step(Entity car, float dt) {
        const Vec3 now = coords(car);
        if (!started) {
            started = true;
            was = now;
            facing = heading(car);
        }
        over += dt;
        if (over < .25f)
            return;
        const float faces = heading(car);
        speed = length(now - was) / over;
        const float turn = std::remainder(faces - facing, 6.2831853f);
        const float sideways = speed * std::fabs(turn) / over / 9.81f;
        last[0] = last[1];
        last[1] = last[2];
        last[2] = sideways;
        const float moved = std::hypot(now.x - was.x, now.y - was.y);
        if (moved > .1f) {
            way = {(now.x - was.x) / moved, (now.y - was.y) / moved, 0};
            outside = turn > 0 ? Vec3{way.y, -way.x, 0} : Vec3{-way.y, way.x, 0};
        }
        if (sideways > peak && sideways < 3) {
            peak = sideways;
            peak_speed = speed;
            peak_at = now;
        }
        peak_for += over;
        if (peak_for > 5) {
            if (peak > .05f && written < 300) {
                ++written;
                logf("corner: %.2f g at %.1f m/s, %.0f %.0f %.0f", peak, peak_speed, peak_at.x, peak_at.y, peak_at.z);
            }
            peak = peak_for = 0;
        }
        was = now;
        facing = faces;
        over = 0;
    }
};

// Sharp corners, from recorded drives: where they are and how tight, in metres.
struct Corner { float x, y, radius; };
constexpr Corner corners[] = {
    {-7448, 4698, 58}, {-1568, 558, 105}, {-3265, 5216, 72}, {-3193, 7471, 115}, {-1644, 92, 94},
    {-1963, 1418, 85}, {-3905, 7482, 123}, {-1536, 325, 91}, {-3701, 7286, 96}, {-6035, 5588, 163},
    {-4327, 7487, 116}, {-6778, 607, 90}, {-2468, 3712, 93}, {-6212, 5421, 142}, {-3216, 7173, 109},
    {-1942, 1006, 116}, {-6369, 508, 134}, {-7440, 2066, 131}, {-4180, 7471, 131}, {-4264, 7298, 149},
    {-5922, 5792, 140}, {-5431, 6496, 142}, {-3396, 7143, 146}, {-6286, 402, 151}, {-4086, 7288, 181},
    {-5544, 6407, 155}, {-6298, 5252, 160}, {-936, 2101, 163}, {-2620, 1886, 180}, {-4592, 7169, 185},
    {-1963, 1176, 187}, {-542, 6048, 192}, {-4822, 7112, 192}, {-1899, 3811, 207}, {-386, 5338, 207},
    {-5929, 5989, 213}, {-1908, -1788, 230}, {-1407, 6602, 228}, {-2888, 5274, 234}, {-6258, -539, 238},
    {-1445, -911, 237}, {-4599, -1546, 247}, {-1197, 6611, 256},
};
constexpr float warn_g = .6f, derail_g = 1.f;  // ordinary driving stays under .55

float corner_speed(float radius) { return std::sqrt(warn_g * 9.81f * radius); }

// The speed for the first corner ahead that the train is too fast for, or 0.
float slow_down_to(Vec3 at, const Track &track) {
    float to = 0, nearest = 600;
    for (const Corner &c : corners) {
        const float safe = corner_speed(c.radius);
        const Vec3 d{c.x - at.x, c.y - at.y, 0};
        const float far = length(d);
        // Time to notice it, then ordinary braking.
        const float needed = track.speed * 3 + std::max(0.f, track.speed * track.speed - safe * safe) / 4;
        if (track.speed > safe * 1.03f && far < needed && far < nearest && d.x * track.way.x + d.y * track.way.y > far * .7f) {
            nearest = far;
            to = safe;
        }
    }
    return to;
}

struct Crossings;

// The game takes a train off its rails when a hit changes the speed of a car by more than 3 m/s, or when the engine of the
// front car is wrecked. Too fast in a corner, this wrecks the engine and leaves the rest to the game.
struct Derail {
    bool on = false, came_off = false;
    float since = 0, look_in = 0, rest = 0;
    std::vector<Entity> front;  // the car the game calls the first, and the one that leads

    // The game's own word for it. Its name in the lists says the opposite.
    static bool derailed(Entity car) { return ask(HAS_DERAILED, {car.a, car.b}); }
    static float damage(Entity car) {
        Cells out;
        return call(GET_ENGINE_DAMAGE, {car.a, car.b}, out) ? real(out[0]) : -1;
    }
    void begin(const Crossings &line, const Track &track);
    void step(const Crossings &line, const Track &track, float dt);
    void finish() {
        if (on && !came_off)
            for (const Entity &car : front)
                if (exists(car))
                    call(SET_VEHICLE_ENGINE_HEALTH, {car.a, car.b, pengvin::cell(1.f)});  // still on the rails: repair it
        on = false;
        rest = 15;
        front.clear();
    }
    void end() {
        if (on)
            finish();
    }
};

// ---- crossings ----------------------------------------------------------------------------------
// Keeps traffic off the track ahead. The track is not known to mods, so where the train goes next is
// drawn from its cars and the curve it is in. Drivers who would reach it as the train passes are told to
// brake, and held until the last car is past.

struct Crossings {
    struct Seen {
        Entity vehicle, driver;
        Vec3 at, going;       // place and speed at the last look
        float speed = 0;
        bool held = false, fresh = true;
        float told = 0;       // seconds until the driver is told again
        int looks = 0;        // since it was last listed
        bool at_gate = false; // held for a gate, not only for the train
        float half = 0;       // from its middle to its front, once it is known
        float driver_in = 0;  // seconds until the driver is looked for again, when none was found
        bool stuck = false;   // held in its place at a gate, until that opens
        Vec3 pin, foot;       // that place, and the gate it waits at
        float lift = 0;       // how much higher than asked the game puts it
        bool lifted = false;  // that is known
        bool loose = false;   // the game does not let it be held
    };
    struct Spot {
        float aside = 1e9f;   // metres from the middle of the track
        float along = 0;      // metres ahead of the front of the train, below zero beside it
        float above = 0;
        Vec3 to;              // towards the track, level, one metre long
        bool on = false;      // level with a piece of the path, not past its ends
    };

    std::vector<Seen> seen;
    std::vector<Vec3> barriers;  // gates that are down or on their way
    // A gate as a driver meets it. It says for itself where its arm comes down, whatever the train's path ahead is taken
    // to be: that is an estimate, and hundreds of metres ahead it can be off by more than the few metres between a gate
    // and the track.
    struct Bar {
        Vec3 foot, across;   // where it stands, and the way its sign runs; zero if not known
        Vec3 in;             // the way to the track, level, one metre long; zero if not known
        bool down = false;   // the arm is down, or nearly
    };
    std::vector<Bar> bars;   // one for each of the barriers
    std::vector<Entity> cars;
    std::vector<Vec3> path;   // from the last car to the furthest place ahead
    size_t front = 0;         // the first car's place in it
    bool on_known = false;    // the part ahead is the track itself, the way the switches are set
    float behind = 0;         // length of the part taken up by the train and the space kept free after it
    float clear = 8;          // that space
    struct Other { Entity train; Vec3 at, going; float seen = 0; };
    std::vector<Other> others;  // the game's own trains close by; it runs the crossings for those
    Entity foremost;
    Vec3 was, way;
    float curve = 0, speed = 0, over = 0;
    bool moving = false;
    int written = 0, stopped = 0, at_gates = 0, on_track = 0, ran = 0, told_way = 0, put_backs = 0;

    static constexpr float period = .1f;

    // Far ahead the path is only an estimate, and in a bend it can miss a crossing by many metres, so that both gates
    // seem to be on one side of it. The middle between the gates is where the track really is.
    struct Middle { Vec3 at, off; };
    std::vector<Middle> middles;
    void find_middles() {
        middles.clear();
        if (on_known)
            return;  // nothing is estimated
        std::vector<bool> used(barriers.size());
        for (size_t i = 0; i < barriers.size(); ++i) {
            if (used[i])
                continue;
            Vec3 sum;
            int count = 0;
            float wide = 0;
            for (size_t j = i; j < barriers.size(); ++j)
                if (!used[j] && length(barriers[j] - barriers[i]) < 45) {
                    used[j] = true;
                    sum = sum + barriers[j];
                    ++count;
                    wide = std::max(wide, length(barriers[j] - barriers[i]));
                }
            if (count < 2 || wide < 8)
                continue;
            const Vec3 at{sum.x / float(count), sum.y / float(count), sum.z / float(count)};
            const Spot s = spot(at);
            if (s.on && s.along > 30 && s.aside < 60)
                middles.push_back({at, {s.to.x * s.aside, s.to.y * s.aside, 0}});
        }
    }
    // Where a place is, seen from the track through the crossing close to it.
    Spot aim(Vec3 p) const {
        for (const Middle &m : middles)
            if (length(p - m.at) < 100)
                return spot(p + m.off);
        return spot(p);
    }

    // Now and then a car gets stuck on the crossing ahead: one that is close to it when the gates start to come down.
    // Nobody passes a gate that is down. Only where the player can still stop.
    struct Trouble {
        enum { none, stuck } kind = none;
        Vec3 at;            // the crossing
        Entity who;
        bool there = false; // stands on the track
        float since = 0, told = 0, waited = 0;
    } trouble;
    std::vector<Vec3> passed;  // crossings where it was decided
    float brakes = 4;
    int64_t bonus = 0;         // for the job to pay

    void look_for_trouble(float since) {
        for (const Vec3 &b : barriers) {
            if (std::any_of(passed.begin(), passed.end(), [&](Vec3 p) { return length(p - b) < 80; }))
                continue;
            passed.push_back(b);
            if (trouble.kind != Trouble::none || Job::pick(1, 100) > int(number(cfg_events)))
                continue;
            trouble = {};
            trouble.kind = Trouble::stuck;
            trouble.at = b;
            logf("event: a stuck car at the crossing near %.0f %.0f, %.0f m ahead", b.x, b.y, aim(b).along);
        }
        if (passed.size() > 12)
            passed.erase(passed.begin());
        if (trouble.kind == Trouble::none)
            return;
        trouble.since += since;
        const bool gone = trouble.who && !exists(trouble.who);
        const bool nobody = !trouble.who && (trouble.since > 25 || spot(trouble.at).along < 40);
        if (gone || nobody || (!trouble.there && trouble.since > 45)) {
            logf("event: over, %s", gone ? "the car is gone" : "nobody came");
            trouble = {};
        }
    }
    // Whether this vehicle is the one in trouble, which is not made to wait.
    bool in_trouble(Seen &v, const Spot &s, const Bar *bar, float since) {
        if (trouble.kind == Trouble::none)
            return false;
        const float stop = speed * speed / (2 * brakes);
        if (!trouble.who) {
            const float closing = v.going.x * s.to.x + v.going.y * s.to.y;
            if (closing < 3 || !bar || bar->down || !v.driver || s.aside > 60 || length(v.at - trouble.at) > 100 ||
                ask(IS_ENTITY_A_MISSION_ENTITY, {v.vehicle.a, v.vehicle.b}))
                return false;
            const float takes = s.aside / closing + 1;
            if (s.along < stop + 90 + speed * takes)
                return false;
            trouble.who = v.vehicle;
            v.held = v.at_gate = false;
            logf("event: it is %016llx, %.0f m from the track, %.0f m ahead", static_cast<unsigned long long>(model_of(v.vehicle)),
                 s.aside, s.along);
        }
        if (!(v.vehicle == trouble.who))
            return false;
        if (!trouble.there) {
            if (s.aside > 2.2f)
                return true;
            if (s.along < stop + 50) {
                logf("event: over, too late for the train to stop");
                trouble = {};
                return true;
            }
            trouble.there = v.held = true;
            trouble.since = 0;
            logf("event: it stands on the track, %.0f m ahead of a train at %.0f m/s", s.along, speed);
            vise_link::say("A car has stopped on the crossing ahead. Brake!");
        }
        trouble.waited = speed < .5f && s.along < 200 ? trouble.waited + since : 0;
        const bool thanks = trouble.waited > 5;
        if (thanks || s.along < 4 || trouble.since > 90) {
            logf("event: over, %s", thanks ? "the train waited" : s.along < 4 ? "the train is there" : "it drives on");
            if (thanks) {
                bonus += 100;
                vise_link::say("You stopped in time. The driver is moving off.");
            }
            v.held = false;
            trouble = {};
            return true;
        }
        trouble.told -= since;
        if (trouble.told <= 0 && exists(v.driver)) {
            trouble.told = .8f;
            call(TASK_VEHICLE_TEMP_ACTION, {v.driver.a, v.driver.b, v.vehicle.a, v.vehicle.b, 27, 1500});
        }
        call(SET_ENTITY_VELOCITY, {v.vehicle.a, v.vehicle.b, 0, 0});
        return true;
    }

    void begin(Entity lead, const std::vector<Entity> &all, bool whole) {
        // With only the cars close by known, there may be as many again further back.
        clear = whole ? 8 : 130;
        for (const Entity &car : all)
            if (lead_of(car) == lead)
                cars.push_back(car);
    }

    float length_ahead() const { return float(path.size() - 1 - front) * 5; }
    static float flat(Vec3 v) { return std::sqrt(v.x * v.x + v.y * v.y); }

    // Where the train is and where it goes.
    void look_ahead(Entity cab, float train_speed, bool backwards) {
        cars.erase(std::remove_if(cars.begin(), cars.end(), [](const Entity &c) { return !exists(c); }), cars.end());
        path.clear();
        if (cars.empty())
            return;
        // Along the train, from the car furthest from the cab. Two passes find its ends on any curve.
        std::vector<std::pair<float, size_t>> order;
        std::vector<Vec3> at;
        for (const Entity &car : cars)
            at.push_back(coords(car));
        size_t end = 0;
        const Vec3 from = coords(cab);
        for (size_t i = 0; i < at.size(); ++i)
            if (length(at[i] - from) > length(at[end] - from))
                end = i;
        for (size_t i = 0; i < at.size(); ++i)
            order.push_back({length(at[i] - at[end]), i});
        std::sort(order.begin(), order.end());
        // Which end leads: the one the train moves towards.
        const Vec3 span = at[order.back().second] - at[order.front().second];
        const Entity tip = cars[order.back().second], tail = cars[order.front().second];
        const Vec3 facing = turned({0, backwards ? -1.f : 1.f, 0}, heading(cab));
        Vec3 moved;
        if (foremost)
            moved = coords(foremost) - was;
        const bool known = foremost && exists(foremost) && flat(moved) > .05f && flat(moved) < 20;
        const Vec3 course = known ? moved : moving ? way : facing;
        if (cars.size() > 1 && span.x * course.x + span.y * course.y < 0)
            std::reverse(order.begin(), order.end());
        const Entity first = cars.size() > 1 && span.x * course.x + span.y * course.y < 0 ? tail : tip;
        if (first == foremost && known) {
            const Vec3 now{moved.x / flat(moved), moved.y / flat(moved), 0};
            if (moving) {
                const float bend = std::remainder(std::atan2(now.y, now.x) - std::atan2(way.y, way.x), 6.2831853f);
                curve += .15f * (std::max(-.017f, std::min(.017f, bend / flat(moved))) - curve);
            }
            way = now;
            moving = true;
        } else if (!(first == foremost) || !moving) {
            way = known ? Vec3{moved.x / flat(moved), moved.y / flat(moved), 0} : facing;
            moving = false;
            curve = 0;
        }
        foremost = first;
        was = coords(first);
        speed = train_speed;

        const float half = 13;  // from the middle of a car to its end
        behind = 2 * half + clear;
        Vec3 back = at[order[0].second];
        for (const auto &o : order) {
            if (!path.empty())
                behind += length(at[o.second] - path.back());
            path.push_back(at[o.second]);
        }
        const Vec3 second = path.size() > 1 ? path[1] : back + way;
        const float gap = std::max(.1f, flat(second - back));
        path.insert(path.begin(), back - Vec3{(second.x - back.x) / gap * (half + clear), (second.y - back.y) / gap * (half + clear), 0});
        const float slope = path.size() > 2 && length(path.back() - path[path.size() - 2]) > 5
                                ? (path.back().z - path[path.size() - 2].z) / length(path.back() - path[path.size() - 2]) : 0;
        Vec3 p = path.back();
        float angle = std::atan2(way.y, way.x);
        p = p + Vec3{std::cos(angle) * half, std::sin(angle) * half, 0};
        path.push_back(p);
        front = path.size() - 1;
        const float reach = std::max(60.f, std::min(800.f, speed * 20));
        const Vec3 lead_at = coords(first);
        const std::vector<depot::Spot3> real = depot::route_ahead({lead_at.x, lead_at.y, lead_at.z, way.x, way.y}, half + reach);
        if (on_known != (real.size() > 1) && told_way++ < 20)
            logf("crossing: the way ahead is %s", on_known ? "only an estimate from here" : "known, as the switches are set");
        on_known = real.size() > 1;
        if (on_known) {  // in steps of 5 metres, from the front of the first car
            const float up = lead_at.z - real[0].z;
            float gone = 0, next = half;
            for (size_t i = 1; i < real.size(); ++i) {
                const Vec3 a{real[i - 1].x, real[i - 1].y, real[i - 1].z + up}, d = Vec3{real[i].x, real[i].y, real[i].z + up} - a;
                const float size = length(d);
                for (; size > .01f && next <= gone + size; next += 5) {
                    const float t = (next - gone) / size;
                    const Vec3 on{a.x + d.x * t, a.y + d.y * t, a.z + d.z * t};
                    if (next == half)
                        path.back() = on;
                    else
                        path.push_back(on);
                }
                gone += size;
            }
            return;
        }
        for (float s = 0; s < reach; s += 5) {
            angle += curve * 5;
            if (std::fabs(curve) * s > 2.4f)
                break;  // no track goes round in a circle: this is a corner that will end
            p = p + Vec3{std::cos(angle) * 5, std::sin(angle) * 5, slope * 5};
            path.push_back(p);
        }
    }

    // Whether the way of the train crosses the line between two places on the ground.
    bool crosses(Vec3 a, Vec3 b) const {
        const auto side = [](Vec3 p, Vec3 q, Vec3 r) { return (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x); };
        for (size_t i = 0; i + 1 < path.size(); ++i)
            if (std::fabs(path[i].z - a.z) < 6 && side(a, b, path[i]) * side(a, b, path[i + 1]) <= 0 &&
                side(path[i], path[i + 1], a) * side(path[i], path[i + 1], b) < 0)
                return true;
        return false;
    }

    Spot spot(Vec3 p) const {
        Spot best;
        float along = -behind;
        for (size_t i = 0; i + 1 < path.size(); ++i) {
            const Vec3 a = path[i], d = path[i + 1] - a;
            const float size = flat(d);
            if (size < .01f)
                continue;
            const float t = ((p.x - a.x) * d.x + (p.y - a.y) * d.y) / (size * size);
            const float in = std::max(0.f, std::min(1.f, t));
            const Vec3 near{a.x + d.x * in, a.y + d.y * in, a.z + d.z * in};
            const Vec3 off{near.x - p.x, near.y - p.y, 0};
            if (flat(off) < best.aside) {
                best.aside = flat(off);
                best.along = along + size * in;
                best.above = p.z - near.z;
                best.to = best.aside > .01f ? Vec3{off.x / best.aside, off.y / best.aside, 0} : Vec3{};
                best.on = (i > 0 || t >= 0) && (i + 2 < path.size() || t <= 1);
            }
            along += size;
        }
        return best;
    }

    // Which way the track is from each gate: where the gate on the other side of it stands. One that stands alone is
    // judged by the path.
    void face(Bar &b, const std::vector<Bar> &all) const {
        const Vec3 road{-b.across.y, b.across.x, 0};
        // The gate across from it stands the same way. Where roads meet at the track, any gate beyond it will do.
        for (const bool same : {true, false}) {
            if (flat(b.across) < .5f || flat(b.in) > .5f)
                break;
            float nearest = 45;
            for (const Bar &o : all) {
                const Vec3 to = o.foot - b.foot;
                const float deep = to.x * road.x + to.y * road.y, far = flat(to);
                const bool alike = std::fabs(o.across.x * b.across.x + o.across.y * b.across.y) > .85f;
                if (far < nearest && std::fabs(to.z) < 4 &&
                    std::fabs(deep) > (same ? 5 : 8) && (alike || !same)) {
                    nearest = far;
                    b.in = deep > 0 ? road : Vec3{-road.x, -road.y, 0};
                }
            }
        }
        if (flat(b.in) > .5f)
            return;
        const Spot s = aim(b.foot);
        if (!s.on || s.aside < .5f || s.aside > 40)
            return;
        const float deep = s.to.x * road.x + s.to.y * road.y;
        b.in = std::fabs(deep) < .3f ? s.to : deep > 0 ? road : Vec3{-road.x, -road.y, 0};
    }
    // How far it is from a place to the arm, straight on, and how far left of the post. Below zero is past it. A gate
    // stands on the right of the road and its arm reaches some 10 metres to the left.
    static float before(const Bar &b, Vec3 p) { return (b.foot.x - p.x) * b.in.x + (b.foot.y - p.y) * b.in.y; }
    static float left_of(const Bar &b, Vec3 p) { return (p.y - b.foot.y) * b.in.x - (p.x - b.foot.x) * b.in.y; }
    static constexpr float arm_left = 13, arm_right = -4;

    // The closest gate that a vehicle is coming to, or that it is held at.
    const Bar *bar_before(const Seen &v) const {
        const Bar *best = nullptr;
        float nearest = 90;
        for (const Bar &b : bars) {
            const float far = before(b, v.at);
            if (flat(b.in) < .5f || far < 0 || far >= nearest || std::fabs(b.foot.z - v.at.z) > 4 + .06f * far)
                continue;
            const float closing = v.going.x * b.in.x + v.going.y * b.in.y;
            float left = left_of(b, v.at);
            if (!v.held) {
                if (closing < .5f)
                    continue;
                left += (v.going.y * b.in.x - v.going.x * b.in.y) * far / closing;  // where it will be at the arm
            }
            if (left < arm_right || left > arm_left)
                continue;
            nearest = far;
            best = &b;
        }
        return best;
    }
    const Bar *bar_at(Vec3 foot) const {
        const auto b = std::find_if(bars.begin(), bars.end(), [&](const Bar &o) { return length(o.foot - foot) < .5f; });
        return b == bars.end() || flat(b->in) < .5f ? nullptr : &*b;
    }
    // The room a vehicle without a driver has: to the arm, or to the last one that is held there in its lane.
    float room_for(const Seen &v, const Bar &b) const {
        const float mine = before(b, v.at);
        float room = mine - v.half;
        for (const Seen &o : seen)
            if (o.stuck && !(o.vehicle == v.vehicle) && length(o.foot - b.foot) < .5f && before(b, o.pin) < mine + 1 &&
                std::fabs(left_of(b, o.pin) - left_of(b, v.at)) < 2.5f)
                room = std::min(room, mine - before(b, o.pin) - o.half - v.half - 1.5f);
        return room;
    }
    void put_back(Seen &v) const {
        call(SET_ENTITY_COORDS, {v.vehicle.a, v.vehicle.b, xy(v.pin), pengvin::cell(v.pin.z - v.lift), 0, 0, 0, 0, pengvin::cell(-1.f)});
    }
    // Far from the player the game drives on with a vehicle that is frozen. So each frame it is put back where it was.
    void keep_in_place() {
        for (Seen &v : seen) {
            if (!v.stuck || !exists(v.vehicle))
                continue;
            const float off = flat(coords(v.vehicle) - v.pin);
            if (off < .15f)
                continue;
            if (off > 20) {  // being put back does nothing, or the game has moved it elsewhere
                v.loose = true;
                v.held = v.at_gate = false;
                v.fresh = true;
                thaw(v);
                if (written++ < 150)
                    logf("crossing: %016llx cannot be held, it is %.0f m from its place", static_cast<unsigned long long>(model_of(v.vehicle)), off);
                continue;
            }
            put_back(v);
            ++put_backs;
            if (v.lifted)
                continue;
            const Vec3 there = coords(v.vehicle);
            if (flat(there - v.pin) > .5f)
                continue;
            v.lifted = true;
            const float up = there.z - v.pin.z;
            if (std::fabs(up) > .02f && std::fabs(up) < 4) {
                v.lift = up;
                put_back(v);
            }
        }
    }
    // Whether a vehicle is where the arm of this gate comes down.
    bool under(Vec3 gate) const {
        for (const Bar &b : bars)
            if (length(b.foot - gate) < .5f && flat(b.in) > .5f)
                for (const Seen &v : seen) {
                    const float left = left_of(b, v.at);
                    if (std::fabs(before(b, v.at)) < std::max(3.5f, v.half + .5f) && left > arm_right && left < arm_left &&
                        std::fabs(v.at.z - b.foot.z) < 4)
                        return true;
                }
        return false;
    }
    // From the middle of a vehicle to its front.
    static float half_of(Entity vehicle) {
        static std::vector<std::pair<uint64_t, float>> known;
        const uint64_t model = model_of(vehicle);
        for (const auto &[m, half] : known)
            if (m == model)
                return half;
        alignas(16) float low[4] = {}, high[4] = {};
        const bool good = model && call(GET_MODEL_DIMENSIONS, {model, reinterpret_cast<uint64_t>(low), reinterpret_cast<uint64_t>(high)}) &&
                          high[1] > .3f && high[1] < 20;
        if (!good)
            return 3.5f;
        known.push_back({model, high[1]});
        return high[1];
    }
    // Whether it is close behind another one at the same speed, as a trailer is. A trailer has no driver either, and must
    // not be stopped while its truck goes on.
    bool towed(const Seen &v) const {
        const Vec3 way{v.going.x / std::max(.1f, v.speed), v.going.y / std::max(.1f, v.speed), 0};
        return std::any_of(seen.begin(), seen.end(), [&](const Seen &o) {
            const Vec3 to = o.at - v.at, faster = o.going - v.going;
            const float ahead = to.x * way.x + to.y * way.y;
            return !(o.vehicle == v.vehicle) && ahead > 1 && flat(to) < v.half + o.half + 4 && length(faster) < 2;
        });
    }

    // Vehicles around the player, and around the drivers and people closest to the track ahead: a list
    // reaches some 60 metres from its owner.
    void search(Entity player, Entity lead) {
        for (Seen &v : seen)
            ++v.looks;
        std::vector<Entity> asked;
        auto add = [&](Entity v) {
            if (!v)
                return;
            const auto old = std::find_if(seen.begin(), seen.end(), [&](const Seen &s) { return s.vehicle == v; });
            if (old != seen.end()) {
                old->looks = 0;
                return;
            }
            if (std::find(cars.begin(), cars.end(), v) != cars.end() || !exists(v))
                return;
            if (is_train(v)) {
                if (lead_of(v) == lead) {
                    cars.push_back(v);
                } else {
                    const auto known = std::find_if(others.begin(), others.end(), [&](const Other &o) { return o.train == v; });
                    if (known == others.end())
                        others.push_back({v, coords(v), {}, 0});
                    else
                        known->seen = 0;
                }
                return;
            }
            Seen one;
            one.vehicle = v;
            seen.push_back(one);
        };
        auto look = [&](Entity from) {
            asked.push_back(from);
            for (const Entity &v : nearby(GET_PED_NEARBY_VEHICLES, from))
                add(v);
        };
        look(player);
        // Around the closed gates, however far ahead they are: the lists of people end some 60 metres from them,
        // and a gate closes when the train is hundreds of metres away.
        vise_link::watched.clear();
        for (const Vec3 &b : barriers)
            if (vise_link::watched.size() < 4 &&
                std::none_of(vise_link::watched.begin(), vise_link::watched.end(), [&](Vec3 w) { return length(w - b) < 40; }))
                vise_link::watched.push_back(b);
        if (!vise_link::watched.empty())
            vise_link::watch_for = 1;
        for (const Entity &v : vise_link::at_crossings)
            add(v);
        // Closing gates first: whoever is closest to one knows the traffic there.
        std::vector<std::pair<float, Entity>> far;
        auto worth = [&](Vec3 at) {
            float to_gate = 1e9f;
            for (const Vec3 &b : barriers)
                to_gate = std::min(to_gate, length(b - at));
            return to_gate < 60 ? 2000 - to_gate : spot(at).along;
        };
        for (const Seen &v : seen)
            if (v.driver && !v.fresh)
                far.push_back({worth(v.at), v.driver});
        for (const Entity &ped : nearby(GET_PED_NEARBY_PEDS, player))
            if (exists(ped))
                far.push_back({worth(coords(ped)), ped});
        std::sort(far.begin(), far.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
        // One for each gate, so that none is overlooked when there are many, then the rest in order.
        auto ask_one = [&](Entity from) {
            if (std::find(asked.begin(), asked.end(), from) == asked.end() && exists(from))
                look(from);
        };
        for (const Vec3 &b : barriers) {
            Entity best;
            float closest = 60;
            for (const Seen &v : seen)
                if (v.driver && !v.fresh && length(v.at - b) < closest) {
                    closest = length(v.at - b);
                    best = v.driver;
                }
            if (best && asked.size() < 12)
                ask_one(best);
        }
        const size_t most = asked.size() + 6;
        for (size_t i = 0; i < far.size() && asked.size() < most; ++i)
            ask_one(far[i].second);
        seen.erase(std::remove_if(seen.begin(), seen.end(), [](const Seen &v) {
            return (v.looks > 50 && !v.held && !v.stuck) || !exists(v.vehicle);
        }), seen.end());
    }

    // Whether this one has to stop before a closed gate. The game's drivers do not see a gate the mod has closed, and far
    // from the player it is not even solid.
    bool must_wait(const Seen &v, const Bar *bar) const {
        if (!bar)
            return false;
        const float room = before(*bar, v.at) - v.half;
        if (room < -1)
            return false;  // under it already: let it get out
        if (v.held && v.at_gate)
            return true;
        const float closing = v.going.x * bar->in.x + v.going.y * bar->in.y;
        if (closing < .5f)
            return false;
        // Whoever is too close when the arm starts to come down drives on. Once it is down nobody does.
        if ((v.driver || !bar->down) && closing * closing > 2 * (bar->down ? 40 : 9) * std::max(.3f, room))
            return false;
        return room - 2 < closing * closing / 10 + closing * .3f;
    }

    // Whether this one has to stop, now or still.
    bool must_hold(const Seen &v, const Spot &s) const {
        const float slack = s.along > 0 ? .02f * s.along : 0;
        if (!s.on || std::fabs(s.above) > 3 + slack || s.aside > 90)
            return false;
        // On the track already: let them get off it. One that stopped at its edge stays there.
        const bool alongside = s.along <= 0 && s.along > -behind;  // nobody beside the train is on its track
        if (!alongside && s.aside < (v.held && v.speed < 4 ? 3.2f : 5.f))
            return false;
        const float arrives = s.along <= 0 ? 0 : speed > .5f ? s.along / speed : 1e9f;
        if (v.held)
            return arrives < 12;
        const float closing = v.going.x * s.to.x + v.going.y * s.to.y;
        if (closing < .7f || arrives > 9)
            return false;
        const float reaches = (s.aside - 4) / closing;
        const float leaves = (std::max(0.f, s.along + behind)) / std::max(speed, .5f);
        if (reaches + 12 / closing < arrives - 1 || reaches > leaves + 2)
            return false;  // well across before the train, or there after it
        const float room = s.aside - 9 - .03f * std::max(0.f, s.along);
        return room < closing * closing / 7 + closing * .6f;
    }

    void step(Entity player, Entity lead, Entity cab, float train_speed, bool backwards, float dt) {
        keep_in_place();
        over += dt;
        if (over < period)
            return;
        const float since = over;
        over = 0;
        look_ahead(cab, train_speed, backwards);
        if (!flag(cfg_crossings))
            return let_go();
        if (path.empty())
            return let_go();
        search(player, lead);
        find_middles();
        look_for_trouble(since);
        others.erase(std::remove_if(others.begin(), others.end(), [](const Other &o) { return o.seen > 5 || !exists(o.train); }),
                     others.end());
        for (Other &o : others) {
            const Vec3 now = coords(o.train);
            o.going = {(now.x - o.at.x) / since, (now.y - o.at.y) / since, 0};
            o.at = now;
            o.seen += since;
        }
        const Entity own = vehicle_of(player);
        const Vec3 self = coords(player);
        for (Seen &v : seen) {
            const Vec3 now = v.stuck ? v.pin : coords(v.vehicle);
            const Vec3 step = now - v.at;
            v.at = now;
            if (v.fresh || length(step) > 12) {  // the first look, or moved by the game
                v.fresh = false;
                v.going = {};
                v.speed = 0;
                v.half = half_of(v.vehicle);
                v.driver = entity(GET_PED_IN_VEHICLE_SEAT, {v.vehicle.a, v.vehicle.b, driver_seat});
                continue;
            }
            v.going = {step.x / since, step.y / since, step.z / since};
            v.speed = length(v.going);
            // Far from the player the game moves traffic now and then, not every frame, and may not have made the driver yet.
            if (!bars.empty() && !v.stuck && (v.speed < .1f || v.speed > 40)) {
                const float real_speed = std::fabs(speed_of(v.vehicle));
                if (real_speed > 1 && real_speed < 60) {
                    v.going = turned({0, real_speed, 0}, heading(v.vehicle));
                    v.speed = real_speed;
                }
            }
            if (!v.driver && (v.driver_in -= since) <= 0) {
                v.driver_in = .5f;
                v.driver = entity(GET_PED_IN_VEHICLE_SEAT, {v.vehicle.a, v.vehicle.b, driver_seat});
            }
            if (v.vehicle == own || (v.driver && v.driver == player)) {
                thaw(v);
                continue;
            }
            const Spot s = aim(now);
            for (const Bar &b : bars) {
                const float left = left_of(b, now);
                if (b.down && flat(b.in) > .5f && before(b, now - step) > 0 && before(b, now) <= 0 && left > arm_right &&
                    left < arm_left && std::fabs(now.z - b.foot.z) < 4) {
                    ++ran;
                    if (written++ < 150)
                        logf("crossing: %016llx went past a gate that is down at %.0f m/s, driver %s, %s, near %.0f %.0f",
                             static_cast<unsigned long long>(model_of(v.vehicle)), v.speed, v.driver ? "known" : "not found",
                             v.held ? "told to stop" : "not told", now.x, now.y);
                }
            }
            const bool out_of_sight = flat(now - self) > 60;  // nobody sees it jump
            // Who waits keeps to that gate. One without a driver does so also when it got past the arm since the last look: then
            // it is put back.
            const Bar *mine = v.held && v.at_gate && !v.loose ? bar_at(v.foot) : nullptr;
            if (mine && v.driver && !v.stuck) {  // it may have turned off
                const float left = left_of(*mine, now), room = before(*mine, now) - v.half;
                if (room < -1 || room > 60 || left < arm_right - 4 || left > arm_left + 4)
                    mine = nullptr;
            }
            const Bar *const bar = mine ? mine : bar_before(v);
            if (in_trouble(v, s, bar, since))
                continue;
            const bool waits = mine ? v.stuck || before(*mine, now) - v.half > (out_of_sight && !v.driver ? -12 : -1) : must_wait(v, bar) && (v.driver || v.held || !towed(v));
            if (waits)
                v.foot = bar->foot;
            const bool hold = waits || (v.driver && must_hold(v, s));
            if (hold && !v.held) {
                v.driver = entity(GET_PED_IN_VEHICLE_SEAT, {v.vehicle.a, v.vehicle.b, driver_seat});
                // At a gate, one whose driver cannot be read is stopped too.
                if ((!waits && !exists(v.driver)) || (v.driver && v.driver == player) ||
                    (v.driver && ask(IS_ENTITY_DEAD, {v.driver.a, v.driver.b})) ||
                    ask(IS_ENTITY_A_MISSION_ENTITY, {v.vehicle.a, v.vehicle.b}))
                    continue;
                ++stopped;
                at_gates += waits;
                v.told = 0;
                if (written++ < 150)
                    logf("crossing: stopping %016llx%s, %.0f m from the track at %.0f m/s, %.0f m ahead of a train at %.0f m/s, "
                         "%.0f %.0f %.0f", static_cast<unsigned long long>(model_of(v.vehicle)),
                         !waits ? "" : v.driver ? " at a gate" : " at a gate, no driver found", s.aside, v.speed,
                         s.along, speed, now.x, now.y, now.z);
            }
            if (!hold && v.held && s.aside < 5 && s.on && s.along > -behind) {
                ++on_track;
                if (written++ < 150)
                    logf("crossing: one did not stop in time, on the track %.0f m ahead at %.0f m/s", s.along, v.speed);
            }
            v.held = hold;
            v.at_gate = waits;
            // Far from the player the game moves traffic without a driver, and that goes on whatever speed it is given. And a
            // driver who brakes still creeps on, a metre or so every few seconds, and is under the arm before the train has
            // passed. So both are held in their place at the gate until it opens, whether a driver turns up meanwhile or not.
            const bool stays = waits && !v.loose;
            if (stays && !v.stuck) {
                const float room = v.driver ? before(*bar, now) - v.half : room_for(v, *bar);
                if (v.driver ? room < .4f || (room < 3 && v.speed < 1.5f) : room < 1.5f + .3f * v.speed) {
                    v.stuck = true;
                    v.pin = now;
                    if (const float back = .5f - room; back > 0 && out_of_sight) {  // the way it came
                        const Vec3 way = v.speed > 1 ? Vec3{v.going.x / v.speed, v.going.y / v.speed, 0} : bar->in;
                        const float most = back / std::max(.5f, way.x * bar->in.x + way.y * bar->in.y);
                        v.pin = {now.x - way.x * most, now.y - way.y * most, now.z};
                    }
                    v.at = v.pin;
                    call(SET_ENTITY_VELOCITY, {v.vehicle.a, v.vehicle.b, 0, 0});  // or it goes on with it when it is let go
                    call(FREEZE_ENTITY_POSITION, {v.vehicle.a, v.vehicle.b, 1});
                    if (written++ < 150)
                        logf("crossing: %016llx %s and is held in its place, %.1f m from the arm, %.0f m from you",
                             static_cast<unsigned long long>(model_of(v.vehicle)), v.driver ? "has stopped" : "has no driver",
                             before(*bar, v.pin) - v.half, length(v.pin - self));
                }
            } else if (!stays) {
                thaw(v);
            }
            if (!hold)
                continue;
            v.told -= since;
            if (v.told <= 0 && exists(v.driver)) {
                v.told = .8f;
                call(TASK_VEHICLE_TEMP_ACTION, {v.driver.a, v.driver.b, v.vehicle.a, v.vehicle.b, 27, 1500});
            }
            // Brakes alone would not do: help them.
            const Vec3 to = waits ? bar->in : s.to;
            const float closing = v.going.x * to.x + v.going.y * to.y;
            const float room = waits ? before(*bar, now) - v.half - 1 : s.aside - 7;  // to the last place for it
            if (closing > .05f && ((s.aside < 9 && v.speed < 6 && s.along < std::max(15.f, speed * 4)) ||
                                   (waits && (room < .3f || (room < 2 && v.speed < 4))))) {
                // The game lets a braking driver roll on slowly, into the side of the train.
                call(SET_ENTITY_VELOCITY, {v.vehicle.a, v.vehicle.b, 0, 0});
            } else if (closing > 1 && closing * closing / (2 * std::max(.5f, room)) > 5) {
                const float brake = std::max(14.f, waits ? 1.2f * closing * closing / (2 * std::max(.5f, room)) : 0.f);
                const float keep = std::max(0.f, 1 - brake * since / v.speed);
                const Vec3 slower{v.going.x * keep, v.going.y * keep, v.going.z * keep};
                call(SET_ENTITY_VELOCITY, {v.vehicle.a, v.vehicle.b, xy(slower), pengvin::cell(slower.z)});
            }
        }
    }

    // Whether one of the game's trains is on this crossing or on its way there.
    bool other_at(Vec3 place) const {
        for (const Other &o : others) {
            const Vec3 to = place - o.at;
            const float far = flat(to);
            if (far < 60 || (far < 250 && to.x * o.going.x + to.y * o.going.y > far))
                return true;
        }
        return false;
    }

    // Vehicles touching the train or nearly so, for the log, and which car the closest is at.
    int against() const {
        int car = 0;
        float closest = 3.5f;
        for (const Seen &v : seen) {
            if (!exists(v.vehicle))
                continue;
            for (size_t i = 0; i < cars.size(); ++i) {
                if (!exists(cars[i]))
                    continue;
                const Vec3 at = to_local(cars[i], coords(v.vehicle));
                if (std::fabs(at.y) > 17 || std::fabs(at.x) > 8 || std::fabs(at.z) > 4)
                    continue;
                logf("blocked: vehicle %016llx at car %zu of %zu, %.1f aside, %.1f along, %.1f up",
                     static_cast<unsigned long long>(model_of(v.vehicle)), i + 1, cars.size(), at.x, at.y, at.z);
                const float gap = std::max(std::fabs(at.x) - 1.6f, std::fabs(at.y) - 13);
                if (gap < closest) {
                    closest = gap;
                    car = int(i) + 1;
                }
            }
        }
        return car;
    }

    // The brakes come off by themselves, 1.5 seconds after a driver was last told.
    static void thaw(Seen &v) {
        if (std::exchange(v.stuck, false) && exists(v.vehicle))
            call(FREEZE_ENTITY_POSITION, {v.vehicle.a, v.vehicle.b, 0});
    }
    void let_go() {
        for (Seen &v : seen)
            thaw(v);
        seen.clear();
        trouble = {};
    }

    // A derailed train: a car that leans, or two neighbours at an angle no track has.
    bool off_the_rails(float &worst_lean, float &worst_bend) const {
        worst_lean = 1;
        worst_bend = 0;
        std::vector<Entity> here;
        for (const Entity &car : cars)
            if (exists(car))
                here.push_back(car);
        for (size_t i = 0; i < here.size(); ++i) {
            Cells up;
            if (call(GET_ENTITY_UPRIGHT_VALUE, {here[i].a, here[i].b}, up) && std::isfinite(real(up[0])))
                worst_lean = std::min(worst_lean, real(up[0]));
            for (size_t j = i + 1; j < here.size(); ++j)
                if (distance(here[i], here[j]) < 32)  // neighbours; a car may be coupled either way round
                    worst_bend = std::max(worst_bend, std::fabs(std::remainder(heading(here[i]) - heading(here[j]), 3.1415927f)));
        }
        return worst_lean < .97f || worst_bend > .6f;
    }
    void end() {
        for (Seen &v : seen)
            thaw(v);
        logf("crossing: the train took up %.0f m with %zu cars", behind, cars.size());
        logf("crossing: %d vehicles stopped, %d of them at gates, %d too late, %d past a gate that was down, put back %d times", stopped,
             at_gates, on_track, ran, put_backs);
    }
};

void Derail::begin(const Crossings &line, const Track &track) {
    rest = 2;
    if (line.cars.empty())
        return;
    front = {lead_of(line.cars[0])};
    if (line.foremost && exists(line.foremost) && !(line.foremost == front[0]))
        front.push_back(line.foremost);
    logf("derail: %.2f %.2f %.2f g at %.1f m/s, asking for the state of %zu cars", track.last[0], track.last[1], track.last[2],
         track.speed, front.size());
    for (const Entity &car : front)
        logf("derail: %016llx, damage %.2f, derailed %d", static_cast<unsigned long long>(model_of(car)), damage(car), derailed(car));
    call(SET_TRAIN_DESTRUCTION_ENABLED, {front[0].a, front[0].b, 1});
    logf("derail: wrecking the engine");
    for (const Entity &car : front)
        call(SET_VEHICLE_ENGINE_HEALTH, {car.a, car.b, pengvin::cell(0.f)});
    logf("derail: done");
    on = true;
    came_off = false;
    since = 0;
    look_in = 0;
}

void Derail::step(const Crossings &line, const Track &track, float dt) {
    since += dt;
    if (!came_off)
        for (const Entity &car : front)
            if (exists(car) && derailed(car)) {
                came_off = true;
                logf("derail: the game says it is off the rails after %.2f s", since);
                // Out of the corner, the way it was going.
                const float out = 4;
                const Vec3 way{track.way.x * track.speed + track.outside.x * out, track.way.y * track.speed + track.outside.y * out, 0};
                call(SET_ENTITY_VELOCITY, {car.a, car.b, xy(way), pengvin::cell(0.f)});
                break;
            }
    if ((look_in -= dt) <= 0) {
        look_in = .5f;
        float lean, bend;
        const bool off = line.off_the_rails(lean, bend);
        // A sharp corner alone bends the train by up to .6.
        const bool now = off && (track.speed < 3 || bend > .8f || lean < .9f);
        if (now && !came_off)
            logf("derail: off the rails after %.1f s", since);
        came_off |= now;
        logf("derail: after %.1f s, damage %.2f, upright %.2f, bend %.2f, %.1f m/s", since,
             exists(front[0]) ? damage(front[0]) : -1.f, lean, bend, track.speed);
    }
    if ((!came_off && since > 4) || since > 30) {
        logf("derail: %s", came_off ? "still moving, leaving it" : "it stayed on the rails");
        finish();
    }
}

// ---- the gates ----------------------------------------------------------------------------------
// The game closes the gates of a crossing for its own trains and not for one whose speed a mod sets.
// To the game a gate is a door: ratio 1 is up, 0 is down. This finds the gates near the track ahead in
// the game's door list, asks each for 0 and locks it. The game keeps asking for 1, and a locked door does
// not listen to that, while it still comes down.
// Behind the train it is unlocked, and the game raises it, or this does if the game does not.
//
// The lists are read, not called, at their places in title 1.0.2.1. The launcher refuses a bad
// address, and a gate counts only when its id, its object and its model all fit.

struct Gates {
    struct Gate {
        uint64_t id = 0;
        uintptr_t record = 0;
        uint64_t model = 0;
        Vec3 at, across;                // where it stands, and the way its sign runs; zero if not known
        bool theirs = false;            // one of the game's trains is there too: its lamps and bell are on
        bool closing = false, reported = false, locked = false, skipped = false;
        bool want = false;
        float last_wish = 0;            // for the log: what the game asks of the door
        int asked = 0, tries = 0;
        float waited = 0;               // for a vehicle under it
        float unsure = 0;               // seconds since the train last seemed to be coming here
        float lowest = 1, highest = 0;  // while closing, and while the train is on the crossing
        float for_now = 0;              // seconds since it was asked to close, or locked
        float shut_for = 0;             // seconds since it had to open again and has not
        std::vector<Vec3> others;       // the gates on the other side of track that runs between them
        float others_in = 0;            // seconds until those are looked for again
        // The door as the game has it now.
        float ratio = 0, wish = 0;
        uint32_t flags = 0;
        bool broken() const { return (flags & 0x280000) == 0x80000; }
        bool look() {
            uint64_t is;
            uint16_t now, to;
            if (!read(record + 0x10, is) || is != id || !read(record + 0xEA, now) || !read(record + 0xEE, to) ||
                !read(record + 0x34, flags))
                return false;
            ratio = half(now);
            wish = half(to);
            return true;
        }
    };
    std::vector<Gate> gates;
    inline static std::vector<Vec3> known;  // where those stand, for whoever puts something on the track
    float search_in = 0;
    int closed = 0, written = 0;
    bool listed = false, refused = false;

    static constexpr uintptr_t doors_at = 0x7C22880, objects_at = 0xABBE2E8;

    template <class T> static bool read(uintptr_t at, T &to, size_t count = 1) {
        return at >= 0x10000 && pengvin::host->memory.read(at, reinterpret_cast<uint8_t *>(&to), sizeof(T) * count);
    }
    static float half(uint16_t h) {
        const int e = h >> 10 & 31, m = h & 1023;
        const float v = e == 31 ? NAN : e ? std::ldexp(1024.f + float(m), e - 25) : std::ldexp(float(m), -24);
        return h & 0x8000 ? -v : v;
    }
    // Where the object of a door is, if it is a crossing gate.
    static bool gate_at(uint32_t handle, uint64_t &model, Vec3 &at, Vec3 &across) {
        uintptr_t pool, items, flags, model_at;
        uint32_t size, capacity, mask, state, sector;
        const uint32_t index = handle & 0x1FFFF;
        if (!read(pengvin::host->title_base + objects_at, pool) || !read(pool, items) || !read(pool + 8, size) ||
            !read(pool + 12, capacity) || !read(pool + 40, flags) || !read(pool + 48, mask) || index >= capacity ||
            size < 0x80 || size > 0x1000 || !read(flags + index * 4ull, state) || (~state & mask) ||
            (state & 0x7FE0000) != (handle & 0xFFFE0000))
            return false;
        const uintptr_t object = items + uintptr_t(index) * size;
        if (!read(object + 0x20, model_at) || !read(model_at + 0x60, model) || !read(object + 0x70, at) ||
            !read(object + 0x7C, sector))
            return false;
        at.x += 32.f * int16_t(sector);
        at.y += 32.f * int16_t(sector >> 16);
        Vec3 ahead;  // of the object; its sign is at right angles to that
        if (read(object + 0x50, ahead) && std::fabs(length(ahead) - 1) < .02f && std::fabs(ahead.z) < .2f)
            across = {ahead.y, -ahead.x, 0};
        // prop_am_barrier_train_01a, b and c
        return model == 0xF4E2F709C3C8A837 || model == 0x542481A9CAEF9406 || model == 0xBDD70A07B5CBEAAF;
    }

    void search() {
        const uintptr_t base = pengvin::host->title_base;
        uint32_t groups;
        uintptr_t table;
        if (!base || !read(base + doors_at, groups) || !read(base + doors_at + 8, table) || !groups || groups > 4096)
            return;
        struct Group {
            uint8_t used[16];
            struct { uint64_t id; uintptr_t record; } door[16];
        } group;
        int loaded = 0;
        for (uint32_t g = 0; g < groups; ++g) {
            if (!read(table + g * sizeof group, group))
                continue;
            for (int i = 0; i < 16; ++i) {
                const auto &d = group.door[i];
                uint32_t handle;
                if (group.used[i] != (d.id & 0x7F) || !read(d.record + 0x2C, handle) || handle == 0x1FFFF)
                    continue;
                ++loaded;
                const auto old = std::find_if(gates.begin(), gates.end(), [&](const Gate &o) { return o.id == d.id; });
                Gate gate;
                if (old != gates.end()) {
                    old->record = d.record;
                } else if (gate_at(handle, gate.model, gate.at, gate.across)) {
                    gate.id = d.id;
                    gate.record = d.record;
                    gates.push_back(gate);
                }
            }
        }
        if (!listed) {
            listed = true;
            logf("gates: %d doors close by, %zu are crossing gates", loaded, gates.size());
        }
        known.clear();
        for (const Gate &g : gates)
            known.push_back(g.at);
    }

    // The gates across the track from this one: the closest that stand the same way, with nothing in between.
    void find_others(Gate &gate) const {
        gate.others.clear();
        gate.others_in = 10;
        const auto deep = [&](const Gate &o) {  // along the road
            const Vec3 to = o.at - gate.at;
            const bool alike = std::fabs(o.across.x * gate.across.x + o.across.y * gate.across.y) > .85f && std::fabs(to.z) < 4;
            return &o != &gate && alike && Crossings::flat(to) < 60 ? to.y * gate.across.x - to.x * gate.across.y : 0;
        };
        for (const Gate &o : gates) {
            const float far = deep(o);
            if (std::fabs(far) < 5 || length(o.at - gate.at) > 45)
                continue;
            const bool hidden = std::any_of(gates.begin(), gates.end(), [&](const Gate &m) {
                const float to = deep(m);
                return to * far > 0 && std::fabs(to) > 3 && std::fabs(to) < std::fabs(far) - 3;
            });
            if (!hidden && depot::track_between({gate.at.x, gate.at.y, gate.at.z}, {o.at.x, o.at.y, o.at.z}))
                gate.others.push_back(o.at);
        }
    }
    // Whether the way of the train, as the switches are set, goes over the crossing of this gate.
    static bool on_way(const Gate &gate, const Crossings::Spot &s, const Crossings &line) {
        if (!gate.others.empty())
            return std::any_of(gate.others.begin(), gate.others.end(), [&](Vec3 o) { return line.crosses(gate.at, o); });
        // One that stands alone: the way has to run close by, or over the road behind or before it.
        if (std::fabs(s.above) > 6 || s.aside > 25)
            return false;
        if (s.aside < (Crossings::flat(gate.across) < .5f ? 10 : 6))
            return true;
        const Vec3 road{-gate.across.y * 22, gate.across.x * 22, 0};
        for (const float side : {5.f, -5.f}) {
            const Vec3 lane = gate.at + Vec3{gate.across.x * side, gate.across.y * side, 0};
            if (Crossings::flat(gate.across) > .5f && line.crosses(lane - road, lane + road))
                return true;
        }
        return false;
    }

    // Whether the train is close enough to close a gate that is open.
    static bool wanted(const Gate &gate, const Crossings::Spot &s, const Crossings &line) {
        const float ahead = std::max(0.f, s.along);
        if (line.on_known && !on_way(gate, s, line))
            return false;
        if (!s.on || s.aside > 25 + .06f * ahead || std::fabs(s.above) > 6 + .03f * ahead)
            return false;
        if (s.along <= line.clear - line.behind)
            return false;  // the last car has passed it
        return s.along <= 0 || (line.speed > .5f && s.along < std::max(50.f, line.speed * 18)) || s.along < 15;
    }
    // Whether one that is closing stays so. The path ahead is an estimate and sways, and the speed changes,
    // so it opens before the train has passed only when the train has not seemed to come for a while.
    static bool still_wanted(Gate &gate, const Crossings::Spot &s, const Crossings &line, float dt) {
        // Behind the last car: the gates of one crossing can be some way apart along the track.
        if (s.along <= .5f - line.behind)
            return s.aside < 30;
        const float ahead = std::max(0.f, s.along);
        if (line.on_known && ahead > 0 && !on_way(gate, s, line)) {  // a switch was changed
            gate.unsure += dt;
            return gate.unsure < 1.5f;
        }
        const bool near = s.on && s.aside < 40 + .12f * ahead && std::fabs(s.above) < 8 + .05f * ahead &&
                          s.along < std::max(120.f, line.speed * 25);
        const bool waits = near && s.along > 15 && line.speed < .5f;  // stands at a platform before it
        gate.unsure = near && !waits ? 0 : gate.unsure + dt;
        return gate.unsure < (near ? 12 : 4);
    }

    bool set(Gate &gate, float to) {
        if (call(SET_DOOR_OPEN_RATIO, {gate.id, pengvin::cell(to), 0, 2}))
            return true;
        logf("gates: the game refused to move one, leaving them alone");
        return !(refused = true);
    }
    bool lock(Gate &gate, bool on) {
        gate.locked = on;
        if (call(REQUEST_DOOR_FLAGS, {gate.id, 1, 1, on, 0}))
            return true;
        logf("gates: the game refused to %s one, leaving them alone", on ? "lock" : "unlock");
        return !(refused = true);
    }
    template <class... T> void note(const char *format, T... values) {
        if (written++ < 600)
            logf(format, values...);
    }

    void step(Crossings &line, float dt) {
        line.barriers.clear();
        line.bars.clear();
        if (refused || line.path.empty())
            return;
        search_in -= dt;
        if (search_in <= 0) {
            search_in = 1;
            search();
        }
        const bool on = flag(cfg_gates);
        const std::vector<Crossings::Bar> known = all();
        std::vector<Vec3> kept;  // where a gate stays closed
        for (Gate &gate : gates)
            gate.others_in -= dt;
        if (const auto next = std::find_if(gates.begin(), gates.end(), [](const Gate &g) { return g.others_in <= 0; }); next != gates.end())
            find_others(*next);
        for (Gate &gate : gates) {
            const Crossings::Spot spot = line.spot(gate.at);
            gate.want = on && (gate.closing ? still_wanted(gate, spot, line, dt) : wanted(gate, spot, line));
            if (gate.want && gate.closing)
                kept.push_back(gate.at);
        }
        for (Gate &gate : gates) {
            if (refused)
                return;
            const Crossings::Spot spot = line.spot(gate.at);
            // The gates of one crossing stay down together: the path ahead may seem to miss one of them.
            const bool close = gate.want || (on && gate.closing && !line.on_known && std::any_of(kept.begin(), kept.end(), [&](Vec3 k) {
                                                 return length(k - gate.at) < 45; }));
            const auto name = static_cast<unsigned long long>(gate.id);
            if (!(close || gate.closing || gate.shut_for > 0) || !gate.look()) {
                gate.closing = false;
                gate.shut_for = 0;
                continue;
            }
            if (close) {
                const float along = spot.along;
                if (!gate.closing) {
                    gate.closing = true;
                    gate.reported = gate.skipped = false;
                    gate.last_wish = 0;
                    gate.asked = gate.tries = 0;
                    gate.unsure = gate.waited = 0;
                    gate.lowest = 1;
                    gate.highest = gate.shut_for = gate.for_now = 0;
                    ++closed;
                    note("gates: closing %016llx at %.0f %.0f, %.0f m ahead at %.0f m/s, now %.2f, flags %08x", name,
                         gate.at.x, gate.at.y, along, line.speed, gate.ratio, gate.flags);
                }
                gate.lowest = std::min(gate.lowest, gate.ratio);
                if (along < 5) {
                    gate.highest = std::max(gate.highest, gate.ratio);
                    if (!gate.reported)
                        note("gates: train at %016llx, the gate is at %.2f, 0 is down, flags %08x", name, gate.ratio,
                             gate.flags);
                    gate.reported = true;
                }
                gate.for_now += dt;
                if (gate.locked && gate.wish != gate.last_wish)
                    note("gates: the game now asks %016llx for %.2f, %.0f m ahead", name, gate.wish, along);
                gate.last_wish = gate.wish;
                const bool theirs = line.other_at(gate.at);
                if (theirs != gate.theirs)
                    note("gates: another train %s %016llx, ours is %.0f m from it", theirs ? "is near" : "has left", name, along);
                gate.theirs = theirs;
                if (gate.skipped)
                    continue;
                line.barriers.push_back(gate.at);
                line.bars.push_back({gate.at, gate.across, {}, gate.ratio < .3f});
                line.face(line.bars.back(), known);
                if (gate.broken() || (gate.locked && gate.ratio > .15f && gate.for_now > 3 && gate.tries >= 3)) {
                    // Knocked off by a vehicle, or it will not stay down. Only this one is left alone.
                    note("gates: %016llx %s, at %.2f, flags %08x, leaving it alone", name,
                         gate.broken() ? "is broken" : "does not stay down", gate.ratio, gate.flags);
                    gate.skipped = true;
                    if (gate.locked)
                        lock(gate, false);
                } else if (gate.locked && gate.ratio > .15f && gate.for_now > 3) {
                    note("gates: %016llx is at %.2f although locked, flags %08x, trying again", name, gate.ratio, gate.flags);
                    lock(gate, false);
                } else if (!gate.locked && gate.ratio > .3f && gate.waited < 8 && along > std::max(20.f, line.speed * 6) &&
                           line.under(gate.at)) {
                    if (gate.waited == 0)
                        note("gates: a vehicle is under %016llx, waiting", name);
                    gate.waited += dt;  // the arm would come down on it
                } else if (!gate.locked) {
                    // Asked once and locked at once: a locked gate still comes down, and the game cannot raise it.
                    ++gate.asked;
                    ++gate.tries;
                    gate.for_now = 0;
                    if (set(gate, 0))
                        lock(gate, true);
                }
                continue;
            }
            if (gate.closing) {
                note("gates: letting go of %016llx, asked %d times, lowest %.2f, highest %.2f with the train there", name,
                     gate.asked, gate.lowest, gate.highest);
                gate.closing = false;
                gate.shut_for = gate.broken() ? 0 : .001f;
                if (gate.locked)
                    lock(gate, false);
                continue;
            }
            gate.shut_for += dt;
            if (gate.wish > .5f) {
                gate.shut_for = 0;  // the game raises it
            } else if (gate.shut_for > 2) {
                note("gates: the game leaves %016llx down, raising it", name);
                gate.shut_for = 0;
                set(gate, 1);
            }
        }
    }

    // Every gate there is, for which way the track is from the closed ones.
    std::vector<Crossings::Bar> all() const {
        std::vector<Crossings::Bar> out;
        for (const Gate &gate : gates)
            out.push_back({gate.at, gate.across, {}, false});
        return out;
    }

    // None may stay down when the mod lets go of the train.
    void end() {
        for (Gate &gate : gates)
            if (!refused && gate.locked && gate.look())
                lock(gate, false);
        next_frame();
        for (Gate &gate : gates)
            if (!refused && (gate.closing || gate.shut_for > 0) && gate.look() && !gate.broken() &&
                gate.wish < .5f)
                set(gate, 1);
        logf("gates: %d closed", closed);
    }
};

// ---- driving ------------------------------------------------------------------------------------

struct Motion {
    float speed = 0;  // metres a second, below zero backwards
    bool held = false;  // stopped by the brake or power still held: let go before changing direction

    void step(const Controls &c, float dt, float top, float reverse_top, float power, float brakes) {
        reverse_top = std::min(top, reverse_top);
        if (c.power == 0 && c.brake == 0)
            held = false;
        if (c.emergency)
            return slow(brakes * 2.5f * dt);
        if (speed > 0 && c.brake > 0)
            return stop_with(c.brake * brakes * dt);
        if (speed < 0 && c.power > 0)
            return stop_with(c.power * brakes * dt);
        if (!held && c.power > 0 && speed >= 0)
            // Pulls hardest from a standstill and tails off towards the top speed.
            speed = std::min(top, speed + c.power * power * (1.15f - speed / top) * dt);
        else if (!held && c.brake > 0 && speed <= 0)
            speed = std::max(-reverse_top, speed - c.brake * power * .8f * (1.15f + speed / reverse_top) * dt);
        else
            slow(.12f * dt);  // rolling
        speed = std::max(-reverse_top, std::min(top, speed));
    }
    void slow(float by) {
        speed = speed > 0 ? std::max(0.f, speed - by) : std::min(0.f, speed + by);
    }
    void stop_with(float by) {
        slow(by);
        if (speed == 0)
            held = true;
    }
};

#include "crossing_bell.hpp"

// The bell and the red lights of a crossing, from the moment its gates start to close until they are let go. The game
// gives neither to this train. The bell is in crossing_bell.hpp.
// All that the mod draws over the game's picture comes from here.
void overlay(uintptr_t, const pengvin_overlay_t *surface) {
    if (world::behind)
        return;
    world::draw(surface);
    shapes::draw(surface);
    pengvin::draw(surface);
}

struct Signals {
    bool lit = false;
    float since = 0;
    CrossingBell bell;

    // Most gates are one object with a pole, a sign and four lamps, two for each side of the road: prop_am_barrier_train_01a and c, 5.7 m
    // high. Measured from pictures, in metres from the place the game gives for it, which is a little below the ground. 01b, 2.4 m high,
    // is only a low post with an arm.
    static constexpr float lamp_height = 3.35f, lamp_side = .36f, lamp_out = .55f;
    struct Post {
        uint64_t gate;
        Entity object;
        Vec3 across{0, 0, 0};    // along the sign, flat and one long
        bool told = false;
    };
    std::vector<Post> posts;
    float look_in = 0;

    // Whether a gate has the pole with the lamps, by how high it is.
    static bool has_lamps(uint64_t model) {
        static std::vector<std::pair<uint64_t, bool>> known;
        for (const auto &[m, has] : known)
            if (m == model)
                return has;
        alignas(16) float low[4] = {}, high[4] = {};
        const bool good = call(GET_MODEL_DIMENSIONS, {model, reinterpret_cast<uint64_t>(low), reinterpret_cast<uint64_t>(high)}) &&
                          high[2] - low[2] > .5f && high[2] - low[2] < 20;
        const bool has = good ? high[2] - low[2] > lamp_height + 1 : model == 0xF4E2F709C3C8A837;
        logf("signals: gates of model %016llx are %.1f m high, %s", static_cast<unsigned long long>(model), high[2] - low[2],
             has ? "with lamps" : "without lamps");
        known.push_back({model, has});
        return has;
    }

    // Which way the track runs at a place.
    static Vec3 track_at(const Crossings &line, Vec3 at) {
        Vec3 best = line.way;
        float nearest = 1e9f;
        for (size_t i = 0; i + 1 < line.path.size(); ++i) {
            const Vec3 d = line.path[i + 1] - line.path[i];
            const float size = Crossings::flat(d), off = Crossings::flat(line.path[i] - at);
            if (size > .01f && off < nearest) {
                nearest = off;
                best = {d.x / size, d.y / size, 0};
            }
        }
        return best;
    }

    void find_object(Post &post, const Gates::Gate &gate, float far) {
        auto &wanted = vise_link::wanted_objects;
        const auto old = std::find_if(wanted.begin(), wanted.end(), [&](const auto &w) { return w.gate == gate.id; });
        if (old == wanted.end()) {
            if (wanted.size() < 8)
                wanted.push_back({gate.id, gate.at, {}, false});
            return;
        }
        if (!old->done)
            return;
        for (const Entity &e : old->found) {
            const uint64_t model = exists(e) ? model_of(e) : 0;
            if (model != 0xF4E2F709C3C8A837 && model != 0x542481A9CAEF9406 && model != 0xBDD70A07B5CBEAAF)
                continue;
            post.object = e;
            const Vec3 x = turned({1, 0, 0}, heading(e));
            logf("signals: gate %016llx is object %016llx, %.1f m from it, the sign along %.2f %.2f, taken to be %.2f %.2f",
                 static_cast<unsigned long long>(gate.id), static_cast<unsigned long long>(model), length(coords(e) - gate.at),
                 x.x, x.y, post.across.x, post.across.y);
            post.across = x;
            break;
        }
        if (!post.object && far < 40 && !post.told) {
            post.told = true;
            logf("signals: %zu objects at gate %016llx, none is the gate", old->found.size(), static_cast<unsigned long long>(gate.id));
        }
        wanted.erase(old);
    }

    void put_out(uint64_t gate) {
        const auto of = [&](const auto &one) { return one.gate == gate || !gate; };
        auto &wanted = vise_link::wanted_objects;
        posts.erase(std::remove_if(posts.begin(), posts.end(), of), posts.end());
        wanted.erase(std::remove_if(wanted.begin(), wanted.end(), of), wanted.end());
    }

    // Where a place is in the picture. False outside it.
    static bool on_screen(Vec3 at, float &x, float &y) {
        alignas(16) float sx[4] = {}, sy[4] = {};
        const bool there = ask(GET_SCREEN_COORD_FROM_WORLD_COORD, {xy(at), pengvin::cell(at.z), reinterpret_cast<uint64_t>(sx),
                                                                   reinterpret_cast<uint64_t>(sy)});
        x = sx[0];
        y = sy[0];
        return there && std::isfinite(x) && std::isfinite(y);
    }

    // How bright each of the two lamps of a side is, 0 to 1. They take turns, and like any bulb they need a moment to light up and go out.
    static float bright(float since, bool first) {
        constexpr float warm = .1f, cool = .16f;
        const float t = std::fmod(since + (first ? 0 : .5f), 1.f);
        return t < .5f ? std::min(1.f, t / warm) : std::max(0.f, 1 - (t - .5f) / cool);
    }

    // By day it takes more light to see that a lamp is lit.
    float strength = 9, hour_in = 0;
    void look_at_clock(float dt) {
        if ((hour_in -= dt) > 0)
            return;
        hour_in = 5;
        Cells out;
        if (call(GET_CLOCK_HOURS, {}, out)) {
            const int hour = int32_t(out[0]);
            strength = hour >= 20 || hour < 6 ? 4 : hour >= 18 || hour < 8 ? 9 : 20;
        }
    }

    // A small light of the game right in front of each lens. It reaches the lens and its hood and no further, so the pole, the road and
    // the other lamp stay dark. It is in the world: it stays on the lamp however the camera moves, and what is in front of the lamp hides it.
    // Nothing is drawn over the picture for this. That was always a little behind the camera.
    static constexpr float light_ahead = .16f, light_reach = .34f;
    static void light(Vec3 foot, Vec3 across, float since, float strength) {
        const Vec3 middle = foot + Vec3{0, 0, lamp_height}, road{-across.y, across.x, 0};
        for (const float face : {1.f, -1.f})
            for (const float turn : {1.f, -1.f}) {
                const float power = bright(since, turn > 0), out = face * (lamp_out + light_ahead), side = turn * lamp_side;
                if (power <= 0)
                    continue;
                const Vec3 at = middle + Vec3{road.x * out + across.x * side, road.y * out + across.y * side, 0};
                call(DRAW_LIGHT_WITH_RANGE, {xy(at), pengvin::cell(at.z), 255, 18, 8, pengvin::cell(light_reach), pengvin::cell(strength * power)});
            }
    }

    void step(Entity player, const Gates &gates, const Crossings &line, float dt) {
        since += dt;
        const Vec3 here = coords(player);
        std::vector<Vec3> bells;
        const bool shine = flag(cfg_flashers);
        int lamps = 0;
        const bool search = (look_in -= dt) <= 0;
        if (search)
            look_in = .5f;
        if (shine)
            look_at_clock(dt);
        for (const Gates::Gate &gate : gates.gates) {
            auto post = std::find_if(posts.begin(), posts.end(), [&](const Post &p) { return p.gate == gate.id; });
            const bool known = post != posts.end();
            if (!gate.closing) {
                if (known)
                    put_out(gate.id);
                continue;
            }
            if (gate.theirs) {  // the game runs this crossing: no second bell, and its lamps are its own
                if (known)
                    put_out(gate.id);
                continue;
            }
            const float far = length(gate.at - here);
            bells.push_back(gate.at);
            if (!shine || far > 200 || !has_lamps(gate.model) || ++lamps > 12)
                continue;
            if (!known) {
                const bool stands = length(gate.across) > .5f;
                posts.push_back({gate.id, {}, stands ? gate.across : track_at(line, gate.at)});
                post = posts.end() - 1;
                logf("signals: gate %016llx, the sign along %.2f %.2f, %s", static_cast<unsigned long long>(gate.id),
                     post->across.x, post->across.y, stands ? "as the game has it" : "as the track runs");
            }
            if (search && !post->object && far < 150)
                find_object(*post, gate, far);
            if (!lit)
                logf("signals: the first warning light");
            const Vec3 across = post->across;
            light(gate.at, across, since, strength);
            if (!lit)
                logf("signals: it was drawn");
            lit = true;
        }
        bell.step(bells, player, float(number(cfg_bells)) / 100, dt);
    }
    void end() {
        put_out(0);
        bell.hush();
    }
};

// The metro has no whistle of the game's, so this is a horn of its own: three notes at once, for as long as the key is held.
struct Horn {
    static constexpr uint32_t rate = 44100, slot = 6;
    static constexpr float longest = 8;  // seconds
    bool sounding = false, silent = false;
    float fade = 0;  // seconds since the key was let go
    Pause pause;     // the launcher would play on in the pause menu

    static const std::vector<float> &sound() {
        static const std::vector<float> made = [] {
            // Whole numbers of waves in a second, so that second can be put after itself.
            std::vector<float> second(rate), out(size_t(rate * longest));
            constexpr int notes[] = {277, 349, 415};
            constexpr float parts[] = {.7f, 1, .8f, .55f, .4f, .28f, .18f, .1f};
            for (const int note : notes)
                for (size_t part = 0; part < std::size(parts); ++part) {
                    // Each wave from the two before it: much quicker than asking for every sine.
                    const double step = 6.283185307179586 * note * double(part + 1) / rate, twice = 2 * std::cos(step);
                    double before = -std::sin(step), now = 0;
                    for (float &v : second) {
                        v += float(now) * parts[part];
                        before = std::exchange(now, twice * now - before);
                    }
                }
            float loudest = 0;
            for (const float v : second)
                loudest = std::max(loudest, std::fabs(v));
            for (size_t i = 0; i < out.size(); ++i) {
                const float in = std::min(1.f, float(i) / rate / .07f), end = std::min(1.f, float(out.size() - i) / rate / .15f);
                out[i] = second[i % rate] / loudest * in * end;
            }
            return out;
        }();
        return made;
    }
    // Says whether it can be heard at all.
    bool step(bool held, bool pressed, float dt) {
        const auto &audio = pengvin::host->audio;
        const float gain = float(number(cfg_horn)) / 100;
        if (silent || !audio.clip_play_pcm || !audio.clip_set_volume || !audio.clip_stop)
            return false;
        if (pause.step(dt)) {  // a key still held afterwards has to be pressed again
            end();
            return true;
        }
        if (pressed && gain > 0) {
            if (!audio.clip_play_pcm(audio.ctx, slot, rate, 1, sound().data(), sound().size(), gain)) {
                logf("horn: the launcher does not play it");
                silent = true;
                return false;
            }
            sounding = true;
            fade = 0;
        } else if (sounding && !held) {  // it dies away, or it would end with a click
            if ((fade += dt) >= .15f)
                end();
            else
                audio.clip_set_volume(audio.ctx, slot, gain * (1 - fade / .15f));
        }
        return true;
    }
    void end() {
        if (std::exchange(sounding, false))
            pengvin::host->audio.clip_stop(pengvin::host->audio.ctx, slot);
    }
};

// The engine has four headlights. The game's light control works the lower two when the player drives, and all four
// for its own drivers. This keeps the upper two lit while the player drives. It does not follow the light control:
// asked for the lower lights, the game says off while they are on.
struct Headlights {
    bool lit = false;
    float again_in = 0;

    static void upper(Entity engine, bool on) {
        call(SET_VEHICLE_FULLBEAM, {engine.a, engine.b, on});
        for (uint32_t group : {0x3EDD8F5Cu, 0x82C20DEFu, 0x964DEABDu})
            call(SET_LIGHTS_STATE, {engine.a, engine.b, group, on, 0, 0});
    }
    void step(Entity engine, float dt) {
        if ((again_in -= dt) > 0)
            return;
        again_in = .5f;  // again and again: the game sets them too
        upper(engine, true);
        if (!lit)
            logf("lights: all four on");
        lit = true;
    }
    void end(Entity engine) {
        if (lit && exists(engine))
            upper(engine, false);
    }
};

// What the freight job tells the driver, from its own fiber.
struct Heading {
    std::string to;  // empty without a job
    std::vector<depot::Spot3> places;
} heading_to;
double seconds_since_hud = 1e9;  // since the driver last saw the cab display

const char *station_at(float x, float y);
void show_way(const depot::Guide &g);

struct Alarm {
    std::string state;      // instead of what the train does
    float corner = -1;      // the speed for the one ahead
    bool too_fast = false;  // in one
};

void hud(const Motion &motion, float real_speed, const Controls &c, float top, const Alarm &alarm, const Job &job) {
    depot::Guide g = depot::guide(heading_to.places, heading_to.to, station_at);
    if (Job::runs_empty() && heading_to.places.empty())  // in the depot: the way to the next station is of no use there
        g.marks.clear();
    show_way(g);
    // Over the limit by more than a little, the minute is not paid.
    const float brakes = std::max(float(number(cfg_brakes)), .3f);
    const speed_limits::Now limit = flag(cfg_limits) ? depot::speed_limit(flag(cfg_metric), real_speed, brakes) : speed_limits::Now{};
    speeding = limit.limit >= 0 && real_speed > limit.limit + 2.3f;
    if (!flag(cfg_hud))
        return;
    ui::Cab p;
    p.metric = flag(cfg_metric);
    p.speed = real_speed, p.top = top, p.limit = limit.limit >= 0 ? limit.limit : alarm.corner;
    p.next_limit = limit.next, p.next_limit_far = limit.next_far, p.slow_down = limit.slow_down;
    p.power = c.power, p.brake = c.emergency ? 1 : c.brake;
    p.state = !alarm.state.empty() ? alarm.state
              : c.emergency        ? "EMERGENCY BRAKE"
              : motion.speed < 0   ? "REVERSE"
              : motion.speed == 0  ? "STOPPED"
              : c.brake > 0        ? "BRAKING"
              : c.power > 0        ? "POWER"
                                   : "ROLLING";
    p.state_tone = !alarm.state.empty() ? ui::Tone::ALARM : c.emergency ? ui::Tone::WARN : ui::Tone::PLAIN;
    p.job = flag(cfg_job);
    p.pay = job.shown(), p.riders = Job::riders.size(), p.out_of_service = p.job && Job::out;

    if (!heading_to.to.empty())
        p.to = heading_to.to + (g.goal_behind ? " (behind you)" : Job::runs_empty() && !heading_to.places.empty() && g.goal_far < 0 ? " (no known way)" : ""),
        p.to_far = g.goal_far;
    else if (!g.station.empty())
        p.to = g.station, p.to_far = g.station_far;
    p.switch_far = g.switch_far;
    p.switch_set = g.switch_left ? "LEFT" : "RIGHT";
    p.switch_leads = g.switch_leads, p.switch_wrong = g.switch_wrong;
    if (g.switch_free)
        p.switch_key = "E";
    const bool to_couple = stop_near.here && stop_near.couple;
    const depot::NextSignal signal = to_couple ? depot::NextSignal{} : depot::next_signal(p.metric);
    p.signal_far = signal.far, p.signal = ui::Aspect(signal.aspect), p.signal_says = signal.says;

    p.boarding = station_stop.on, p.boarding_left = station_stop.left, p.may_leave = station_stop.ready && !signal.urgent;

    // The one thing that matters most now. Braking takes this far, with a moment to notice.
    const float stop_in = real_speed * 2 + real_speed * real_speed / (2 * brakes);
    const auto warn = [&](const std::string &text, float far, ui::Tone tone) { p.warning = text, p.warning_far = far, p.warning_tone = tone; };
    const bool end_near = g.end_far >= 0 && real_speed > .3f && g.end_far < std::max(60.f, stop_in * 1.6f);
    const auto slow = [&] {
        const int to = int(alarm.corner * (p.metric ? 3.6f : 2.23694f) / 5) * 5;
        return "CORNER AHEAD: " + std::to_string(to) + (p.metric ? " KM/H" : " MPH");
    };
    if (alarm.too_fast)
        warn("TOO FAST FOR THIS CORNER", -1, ui::Tone::ALARM);
    else if (signal.urgent && !signal.advice.empty() && !(g.train_far >= 0 && g.train_far < signal.far))
        warn(signal.advice, signal.far, real_speed > .3f && signal.far < stop_in * 1.6f ? ui::Tone::ALARM : ui::Tone::WARN);
    else if (g.train_far >= 0 && real_speed > .3f && !to_couple)
        warn("TRAIN AHEAD", g.train_far, ui::Tone::ALARM);
    else if (end_near && g.end_far < stop_in * 1.1f)
        warn("END OF TRACK", g.end_far, ui::Tone::ALARM);
    else if (speeding && p.job)  // the display itself shows the limits, and when to slow down
        warn("OVER THE LIMIT: NO PAY", -1, ui::Tone::WARN);
    else if (limit.limit < 0 && alarm.corner > 0)
        warn(slow(), -1, ui::Tone::WARN);
    else if (stop_near.here)
        stop_near.there  ? warn(stop_near.couple ? "COUPLE HERE" : "STOP HERE", -1, ui::Tone::GOOD)
        : stop_near.past ? warn("TOO FAR, BACK UP", -stop_near.left, ui::Tone::WARN)
                         : warn(stop_near.couple ? "CARS AHEAD" : "STOP AHEAD", stop_near.left, stop_near.left < stop_in ? ui::Tone::WARN : ui::Tone::PLAIN);
    else if (end_near)
        warn("END OF TRACK", g.end_far, ui::Tone::WARN);
    else if (!signal.advice.empty())
        warn(signal.advice, -1, signal.aspect ? ui::Tone::WARN : ui::Tone::PLAIN);
    seconds_since_hud = 0;
    ui::cab(p);
}

const char *station_at(float x, float y) {
    const Station *best = nullptr;
    float least = 160;
    for (const Station &s : stations)
        if (const float far = std::hypot(s.x - x, s.y - y); far < least)
            least = far, best = &s;
    return best ? best->name : nullptr;
}

// The way on the game's own map: a row of dots along the track, which the script of the station icons draws. The game's
// routes follow the roads, so they are no use to a train.
double way_seen = 1e9;  // since somebody drove
int way_shown = 0;      // the one the script was told about, 0 for none
void tell_way(const std::string &payload) {
    const auto &events = pengvin::host->events;
    events.emit(events.ctx, PENGVIN_UTF8_LIT("vise:emit_event"), pengvin::utf8(("{\"name\":\"off_the_rails:way\",\"payload\":{" + payload + "}}").c_str()),
                PENGVIN_EVENT_EXCLUDE_SELF);
}
void show_way(const depot::Guide &g) {
    static size_t passed = 0;
    static double again_in = 0;
    way_seen = 0;
    if (!flag(cfg_way) || g.marks.empty()) {
        if (way_shown)
            way_shown = 0, tell_way("\"id\":0");
        return;
    }
    again_in -= frame_time;
    if (g.way == way_shown && g.passed == passed && again_in > 0)
        return;
    std::string text = "\"id\":" + std::to_string(g.way) + ",\"from\":" + std::to_string(g.passed);
    if (g.way != way_shown || again_in <= 0) {  // now and then all of it, the script may have started later
        again_in = 10;
        text += ",\"points\":\"";
        for (const depot::Spot3 &p : g.marks)
            text += std::to_string(int(p.x)) + "," + std::to_string(int(p.y)) + ";";
        text += "\"";
    }
    way_shown = g.way, passed = g.passed;
    tell_way(text);
}
// Every frame, also when nobody drives.
void end_way() {
    if ((way_seen += frame_time) > 1 && way_shown)
        way_shown = 0, tell_way("\"id\":0");
}

// Which way the train goes when the game is asked for a speed above zero. That is not always the way the driver looks: the
// cab of a metro may be at the rear. So this compares where the car goes with where the driver looks, and the drive turns the
// speed round if they differ. Without a cab, forwards is what the game calls forwards.
struct Way {
    bool known = false;
    float sign = 1;     // from the driver's speed to the game's
    float went = 0;     // the way the driver looks, in metres, since the last change
    float asked = 0;    // the speed the game was last asked for
    Vec3 was;
    bool started = false;
    static inline Entity last;  // the cab driven before, for a start without a jolt
    static inline float last_sign = 1;

    void begin(Entity cab, float moving) {
        if (cab == last)
            sign = last_sign;
        if (std::fabs(moving) > .5f)
            sign = 1;  // the game drives it, above zero
        asked = moving;
    }
    // The driver has gone to another cab.
    void change(Entity cab, bool looks_back) {
        sign = last_sign = looks_back ? -sign : sign;
        last = cab;
        known = started = false;
        asked = went = 0;
    }
    // The game has swapped the train's ends.
    void turn() {
        sign = last_sign = -sign;
        known = started = false;
        asked = went = 0;
    }
    // Says whether it turned round.
    bool step(Entity cab, float looks) {
        const Vec3 now = coords(cab), front = turned({0, 1, 0}, looks);
        const Vec3 moved = now - was;
        was = now;
        if (!started || std::fabs(asked) < .1f || length(moved) > 20) {
            started = true;
            went = 0;
            return false;
        }
        const float ahead = moved.x * front.x + moved.y * front.y;
        went = ahead * went < 0 ? ahead : went + ahead;
        // Someone may push a train a little, but not far.
        if (std::fabs(went) < (known ? 3.f : .05f))
            return false;
        const float is = (went > 0) == (asked > 0) ? 1.f : -1.f;
        const bool round = is != sign;
        if (round || !known)
            logf("way: forwards for the driver is %s for the game", is > 0 ? "forwards" : "backwards");
        known = true;
        sign = last_sign = is;
        last = cab;
        went = 0;
        return round;
    }
    float ask(float speed) {
        const float next = speed * sign;
        if (next * asked <= 0)
            went = 0;  // it takes a frame to turn
        return asked = next;
    }
};

// ---- uncoupling and coupling ----------------------------------------------------------------------
// The game does both by itself when it is asked to. This finds the locomotive and the cars close to the player, asks the
// game to split or join the chain, and checks what became of it.
//
// The addresses are those of game 1.0.2.1. In any other version, and after any call that fails inside the game, only this part
// stays off; driving does not need it.

namespace coupling {

// The game's functions, and how each starts in 1.0.2.1.
struct Function {
    uint32_t at;
    uint8_t code[16];
    const char *what;
};
constexpr Function
    find_vehicle{0xD35050, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x76, 0x22, 0x70, 0xFF, 0x48, 0x85, 0xC0, 0x74, 0x1E, 0x48}, "find the car"},
    forward_of{0xA06B20, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCF, 0x89, 0xD1, 0x4C, 0x89, 0xC6, 0xE8, 0xED}, "which way is forwards"},
    uncouple{0x38329B0, {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCF, 0x8B, 0x89, 0x9C}, "uncouple"},
    couple{0x3D0FEC0, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0x48, 0x8B, 0x09, 0x48, 0x8B, 0x56, 0x08, 0xE8}, "couple"},
    join{0x3832EC0, {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x50, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x40}, "join"},
    turn_round{0x3832BC0, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x44, 0xDE, 0xFF, 0xFC, 0x48, 0x89, 0xC6, 0x8A}, "swap forwards and backwards"},
    forget{0x3D0FBB0, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x01, 0x8B, 0x88, 0x9C, 0, 0, 0, 0xE8}, "forget the last uncoupling"},
    close_up{0x1BEF250, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0xC8}, "close the gap"};
// Where the records of all things are, and how they are found from a thing's number.
constexpr uint32_t record_stride = 0xABBDFE4, record_slots = 0xABBDFF0, record_tables = 0xABBE000;

constexpr float reach = 8;       // how close to the coupling the player has to stand, metres
constexpr float widest_gap = 3;  // the furthest the game's own spacing is asked to pull cars together
constexpr float standing = .3f;  // slower than this counts as standing still, m/s
constexpr size_t longest = 20;   // cars in one train; the game refuses more
constexpr float touching = .3f;  // this close counts as touching, metres
constexpr float gentle = 2.8f;   // cars couple by themselves up to this speed, m/s; from 3 on the game derails them
constexpr float apart = 1;       // cars that were uncoupled have to be this far from each other before they do so again

bool on = false;      // this is the right version, and nothing has failed
bool broken = false;  // a call failed inside the game: nothing more is asked of it
std::atomic<bool> pressed{false};
double quiet = 0;     // seconds until the key counts again
pengvin_action_id_t action = 0;

Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y; }  // flat
float cross(Vec3 a, Vec3 b) { return a.x * b.y - a.y * b.x; }

std::string metres(float m) {
    char text[24];
    flag(cfg_metric) ? snprintf(text, sizeof text, "%.1f m", double(m)) : snprintf(text, sizeof text, "%.0f ft", double(m * 3.28084f));
    return text;
}
std::string count(size_t n) { return std::to_string(n) + (n == 1 ? " car" : " cars"); }
bool muted = false;  // while cars are put back that the player left somewhere
void say(const std::string &text) {
    if (muted)
        return logf("coupling: not said \"%s\"", text.c_str());
    logf("coupling: said \"%s\"", text.c_str());
    vise_link::say(text);
}

bool peek(uintptr_t at, void *to, size_t size) {
    return at >= 0x10000 && pengvin::host->memory.read(at, static_cast<uint8_t *>(to), size);
}
template <class T> T peek(uintptr_t at, T otherwise = {}) {
    T value;
    return peek(at, &value, sizeof value) ? value : otherwise;
}
uintptr_t place(uint32_t rva) { return pengvin::host->title_base + rva; }

bool run_game(const Function &f, std::initializer_list<uint64_t> args, uint64_t *result = nullptr) {
    if (!on)
        return false;
    uint64_t out = 0;
    uint32_t signal = 0;
    const bool ok = pengvin::host->memory.call_win64(place(f.at), args.begin(), args.size(), &out, &signal);
    if (!ok || signal) {
        on = false;
        broken = true;
        logf("coupling: FAILED, %s came back %d with signal %u", f.what, ok, signal);
        say("A step failed inside the game, so coupling is off. Restart the game without saving");
        return false;
    }
    if (result)
        *result = out;
    return true;
}
// The same, for those that change something: into the log first, so that a freeze shows which it was.
bool change(const Function &f, std::initializer_list<uint64_t> args) {
    if (!on)
        return false;
    logf("coupling: asking the game to %s ...", f.what);
    const bool ok = run_game(f, args);
    if (ok)
        logf("coupling: %s, done", f.what);
    return ok;
}

void begin() {
    on = true;
    for (const Function *f : {&find_vehicle, &forward_of, &uncouple, &couple, &join, &turn_round, &forget, &close_up}) {
        uint8_t found[16];
        if (!peek(place(f->at), found, sizeof found) || memcmp(found, f->code, sizeof found)) {
            logf("coupling: \"%s\" is not where it is in 1.0.2.1", f->what);
            on = false;
        }
    }
    logf("coupling: %s", on ? "ready" : "off, this is another version of the game");
}

// ---- the chain of cars

using Car = uintptr_t;  // the game's own vehicle
uint32_t number_of(Car car) { return peek<uint32_t>(car + 0x9C); }
uint8_t type_of(Car car) { return peek<uint8_t>(car + 0xFA); }
bool has_engine(Car car) { return type_of(car) == 13 || type_of(car) == 14; }
bool no_engine(Car car) { return type_of(car) == 12; }

// Record 2 of a thing is its place in a train, and record 4 the train it leads.
uintptr_t record(Car car, uint32_t which, uint32_t table) {
    const uint32_t id = number_of(car);
    if (!car || (id & 0x3E0000) != 0x40000)
        return 0;
    const uint64_t index = uint64_t(id & 0x1FFFF) * peek<uint32_t>(place(record_stride)) + which;
    const uint16_t slot = peek<uint16_t>(peek<uintptr_t>(place(record_slots)) + index * 2, 0xFFFF);
    const uintptr_t tables = peek<uintptr_t>(place(record_tables));
    if (slot == 0xFFFF || !tables)
        return 0;
    const uintptr_t first = peek<uintptr_t>(tables + table);
    return first ? first + slot * peek<uint64_t>(tables + table + 8) : 0;
}
uintptr_t car_record(Car car) { return record(car, 2, 0x20); }
uintptr_t train_record(Car lead) { return record(lead, 4, 0x40); }
Car neighbour(Car car, bool after) {
    const uintptr_t r = car_record(car);
    return r ? peek<Car>(r + (after ? 0x28 : 0x20)) : 0;
}

using Chain = std::vector<Car>;
// Every car of the train, from the one that leads it. Empty if the records do not add up.
Chain chain_of(Car car) {
    if (!car_record(car))
        return {};
    Car first = car;
    for (size_t i = 0; const Car before = neighbour(first, false); first = before)
        if (++i > 64)
            return {};
    Chain chain;
    for (Car c = first, before = 0; c; before = c, c = neighbour(c, true)) {
        if (chain.size() > 64 || neighbour(c, false) != before || !(has_engine(c) || no_engine(c)))
            return {};
        chain.push_back(c);
    }
    return std::find(chain.begin(), chain.end(), car) != chain.end() ? chain : Chain{};
}
// A metro car. Each has an engine, and still a locomotive can pull them.
bool hash_moved = false;  // the model was not where it should be: no locomotive for the metro then
bool metro(Car car) {
    return !hash_moved && has_engine(car) && peek<uint64_t>(peek<uintptr_t>(car + 0x20) + 0x60) == metro_model;
}
bool pulled(Car car) { return no_engine(car) || metro(car); }
bool is_loco(Car car) { return has_engine(car) && !metro(car); }
bool holds_car(const Chain &chain, Car car) { return std::find(chain.begin(), chain.end(), car) != chain.end(); }
bool is_cars(const Chain &chain) { return !chain.empty() && std::all_of(chain.begin(), chain.end(), no_engine); }
bool is_led(const Chain &chain) {
    return chain.size() > 1 && is_loco(chain[0]) && std::all_of(chain.begin() + 1, chain.end(), pulled);
}
// Cars that a locomotive can be coupled to: without one of their own.
bool is_loose(const Chain &chain) { return !chain.empty() && std::all_of(chain.begin(), chain.end(), pulled); }
bool has_metro(const Chain &chain) { return std::any_of(chain.begin(), chain.end(), metro); }
bool all_metro(const Chain &chain) { return !chain.empty() && std::all_of(chain.begin(), chain.end(), metro); }
void log_chain(const char *when, const Chain &chain) {
    std::string text;
    for (Car c : chain) {
        char one[48];
        snprintf(one, sizeof one, " %x:%u%s", number_of(c), type_of(c), peek<uint32_t>(car_record(c) + 0x14) & 0x40 ? "r" : "");
        text += one;
    }
    logf("coupling: %s, %zu cars,%s", when, chain.size(), text.c_str());
}

Car car_of(Entity e) {
    if (!on || !exists(e))
        return 0;
    alignas(16) uint64_t handle[2] = {e.a, e.b};
    uint64_t found = 0;
    return run_game(find_vehicle, {reinterpret_cast<uint64_t>(handle)}, &found) ? Car(found) : 0;
}

// What T should take when `car` is the closest: cars that stand alone cannot be driven, but their locomotive may be near.
// Nothing if there is none.
Entity with_engine(Entity player, Entity car, float within, const std::vector<Entity> &cars) {
    if (!is_cars(chain_of(car_of(car))))
        return car;
    Entity best;
    for (const Entity &c : cars) {
        const float d = distance(player, c);
        const Chain chain = d <= within ? chain_of(car_of(c)) : Chain{};
        if (std::any_of(chain.begin(), chain.end(), has_engine)) {
            within = d;
            best = c;
        }
    }
    return best;
}
// The game lists the cars of a train only from one that has an engine.
bool can_list(Entity car) { return has_engine(car_of(car)); }

// ---- what is close by

struct Near {
    Entity handle;
    Car car = 0;
    Vec3 at, ahead;            // its middle and where its nose points
    float nose = 0, back = 0;  // metres from there to its ends
    float speed = 0;
    Vec3 end(bool front) const { return at + ahead * (front ? nose : -back); }
};
bool look_at(Entity e, Near &n) {
    const uint64_t model = model_of(e);
    alignas(16) float low[4] = {}, high[4] = {};
    if (!model || !ask(IS_THIS_MODEL_A_TRAIN, {model}) ||
        !call(GET_MODEL_DIMENSIONS, {model, reinterpret_cast<uint64_t>(low), reinterpret_cast<uint64_t>(high)}) ||
        !(high[1] > 1 && high[1] < 40 && low[1] < -1 && low[1] > -40))
        return false;
    n = {e, car_of(e), coords(e), turned({0, 1, 0}, heading(e)), high[1], -low[1], std::fabs(speed_of(e))};
    if (n.car && model == metro_model && !hash_moved && !metro(n.car)) {
        logf("coupling: a metro car does not look like one in the game's memory, type %u, so it stays without a locomotive", type_of(n.car));
        hash_moved = true;
    }
    return n.car && car_record(n.car);
}
std::vector<Near> around;
const Near *near_one(Car car) {
    for (const Near &n : around)
        if (n.car == car)
            return &n;
    return nullptr;
}

// How two cars stand to each other: the ends that are closest, and whether both are on one line of track.
struct Between {
    float gap = 1e9;
    Vec3 middle;
    bool nose = false;     // the locomotive's nose is the end that is closest
    bool in_line = false;
    float closing = 0;     // how far the gap runs ahead of the locomotive's end; below 0 they overlap
};
Between between(const Near &loco, const Near &car) {
    Between b;
    for (bool front : {true, false})
        for (bool other : {true, false}) {
            const Vec3 from = loco.end(front), d = car.end(other) - from;
            if (length(d) >= b.gap)
                continue;
            const Vec3 out = loco.ahead * (front ? 1.f : -1.f);
            b = {length(d), from + d * .5f, front, false, dot(d, out)};
            b.in_line = std::fabs(cross(loco.ahead, car.ahead)) < .35f && std::fabs(d.z) < 1.5f &&
                        std::fabs(cross(out, d)) < 1.2f + .05f * b.gap && dot(car.at - loco.at, out) > 0;
        }
    return b;
}

struct Chance {
    enum What { NOTHING, UNCOUPLE, COUPLE } what = NOTHING;
    Near loco, car;      // the two cars at the coupling; the first is the locomotive, or the car on its side
    Between b;
    size_t cars = 0;     // how many are beyond the coupling, seen from the locomotive
    size_t before = 0;   // and how many are on this side of it, with the locomotive
    bool led = false;    // the train on this side has a locomotive
    bool close = false;  // the player can do it from here
    bool stands = false;
};
// Two cars of one train, between which it can be split. Metro cars all have an engine and stay together.
void look_at_joints(Vec3 here, float &least, Chance &best) {
    for (const Near &front : around) {
        const Near *rest = near_one(neighbour(front.car, true));
        if (!rest)
            continue;
        const Chain chain = chain_of(front.car);
        if ((!is_led(chain) && !is_loose(chain)) || (metro(front.car) && metro(rest->car)))
            continue;
        const Between b = between(front, *rest);
        const float away = length(b.middle - here);
        if (away >= least)
            continue;
        least = away;
        const size_t before = size_t(std::find(chain.begin(), chain.end(), front.car) - chain.begin()) + 1;
        best = {Chance::UNCOUPLE, front, *rest, b, chain.size() - before, before, is_loco(chain[0]), away < reach, false};
    }
}
// On foot, the coupling closest to the player. While driving, the cars in line with that car: a lone locomotive, or the
// last car of a train. The game couples cars only behind the last one, never in front of a locomotive that has cars.
bool parked(const Chain &chain);
Chance look_for(Vec3 here, Car driven) {
    Chance best;
    float least = driven ? 40 : 25;
    if (!driven)
        look_at_joints(here, least, best);
    for (const Near &end : around) {
        if (driven && end.car != driven)
            continue;
        const Chain chain = chain_of(end.car);
        const bool alone = chain.size() == 1 && is_loco(end.car);
        if (!alone && !(is_led(chain) && chain.back() == end.car))
            continue;
        const Near *inner = alone ? nullptr : near_one(chain[chain.size() - 2]);
        for (const Near &car : around) {
            if (!pulled(car.car))
                continue;
            const Chain cars = chain_of(car.car);
            // Of the metro trains only one that the player has parked, not one that the game drives.
            if (!is_loose(cars) || (has_metro(cars) && !parked(cars)) || (car.car != cars.front() && car.car != cars.back()))
                continue;
            const Between b = between(end, car);
            const float away = driven ? b.gap : length(b.middle - here);
            if (!b.in_line || away >= least || (!driven && b.gap > widest_gap * 3) ||
                (inner && dot(inner->at - end.at, car.at - end.at) > 0))  // that is where its own train is
                continue;
            least = away;
            best = {Chance::COUPLE, end, car, b, cars.size(), chain.size(), true, b.gap < widest_gap && (driven || away < reach), false};
        }
    }
    best.stands = best.what && best.loco.speed < standing && best.car.speed < standing;
    return best;
}
void add_near(Entity e) {
    if (Near n; on && std::none_of(around.begin(), around.end(), [&](const Near &o) { return o.handle == e; }) && look_at(e, n))
        around.push_back(n);
}
void look_around(Entity player) {
    around.clear();
    for (const Entity &e : nearby(GET_PED_NEARBY_VEHICLES, player))
        add_near(e);
}
// The player at the front is too far from the last car for the game's own list, so VISE looks around it.
std::vector<Entity> by_tail;
double asked = 0;
void look_around_tail(Entity last) {
    auto &list = vise_link::around;
    asked -= .25;
    if (list.done && !list.wanted) {
        by_tail.clear();
        for (const Entity &e : list.found)
            if (exists(e) && is_train(e))
                by_tail.push_back(e);
        list.done = false;
    }
    if (vise_link::host && asked <= 0 && !list.wanted) {
        list = {coords(last), true, false, {}};
        asked = 1;
    }
    add_near(last);
    for (const Entity &e : by_tail)
        if (exists(e) && distance(last, e) < 90)
            add_near(e);
}

// ---- keeping trains where they are
// A train that is handed back drives away. A train the player is about to work on waits while they are close to it, and
// a lone locomotive and its cars wait until they are together again.

struct Hold {
    Entity handle;
    bool cars = false;    // cars without a locomotive
    bool alone = false;   // a locomotive without cars
    bool driven = false;  // the player drives it now
    Chain train;  // the cars it had when last looked at
    Vec3 at;
};
std::vector<Hold> holds;
void hold(Entity handle, bool cars, bool alone) {
    for (Hold &h : holds)
        if (h.handle == handle) {
            h.cars = cars, h.alone = alone;
            return;
        }
    holds.push_back({handle, cars, alone, false, {}, {}});
    logf("coupling: holding %s", cars ? "the cars" : alone ? "the locomotive" : "the train");
}
template <class Which> void drop(Which which) { holds.erase(std::remove_if(holds.begin(), holds.end(), which), holds.end()); }

// Whether something else has taken the train apart or away, such as another mod's menu that deletes or moves things.
bool meddled(Hold &h) {
    const Vec3 at = coords(h.handle), was = h.at;
    const Chain before = std::move(h.train);
    h.at = at, h.train = chain_of(car_of(h.handle));
    if (before.empty() || h.driven)
        return false;
    if (length(at - was) > 3 || h.train.empty())
        return true;
    // Uncoupling changes it too, but then every car is still part of some train.
    return h.train != before && std::any_of(before.begin(), before.end(), [](Car c) { return chain_of(c).empty(); });
}
// Whether the player is that close to a waiting train. It may be known by any of its cars, so its length counts too.
bool within(const Hold &h, Vec3 here, float metres) {
    return length(coords(h.handle) - here) < metres + 20 * float(std::max<size_t>(h.train.size(), 1) - 1);
}
// The player has changed this train, or is about to: from here on it is known by this car.
void hold_anew(Entity handle) {
    const Chain chain = chain_of(car_of(handle));
    drop([&](const Hold &h) { return holds_car(chain, car_of(h.handle)); });
    hold(handle, is_loose(chain), chain.size() == 1 && is_loco(chain[0]));
}
// Whether the train of this car stays where the player leaves it, with own track on: one they spawned, or that has such cars.
bool stays(Entity car) {
    if (!on || !flag(cfg_keep) || !depot::own_track())
        return false;
    const std::vector<depot::Id> train = depot::train_of({car.a, car.b});
    return std::any_of(train.begin(), train.end(), depot::spawned);
}
// Whether these cars wait until a locomotive comes for them.
bool parked(const Chain &chain) {
    return std::any_of(holds.begin(), holds.end(), [&](const Hold &h) { return h.cars && holds_car(chain, car_of(h.handle)); });
}
void keep_still(Vec3 here) {
    for (size_t i = 0; i < holds.size();) {
        if (!exists(holds[i].handle) || !meddled(holds[i])) {
            ++i;
            continue;
        }
        logf("coupling: something else moved the train or took cars from it, so it is let go");
        holds.erase(holds.begin() + long(i));
        quiet = 10;
    }
    drop([&](const Hold &h) {
        if (!exists(h.handle)) {
            logf("coupling: %s is gone", h.cars ? "one of the cars" : "the train");
            return true;
        }
        if (h.driven || h.cars || h.alone || within(h, here, 60) || stays(h.handle))
            return false;
        logf("coupling: the game drives the train again");
        call(SET_TRAIN_CRUISE_SPEED, {h.handle.a, h.handle.b, pengvin::cell(10.f)});
        return true;
    });
    for (const Hold &h : holds) {
        if (h.driven)
            continue;
        if (!h.cars || std::any_of(h.train.begin(), h.train.end(), has_engine))  // metro cars would drive off
            call(SET_TRAIN_CRUISE_SPEED, {h.handle.a, h.handle.b, pengvin::cell(0.f)});
        call(SET_TRAIN_SPEED, {h.handle.a, h.handle.b, pengvin::cell(0.f)});
    }
}
// Whether the train of this car waits here.
bool waits(Entity car) {
    if (!on || holds.empty())
        return false;
    const Chain chain = chain_of(car_of(car));
    return std::any_of(holds.begin(), holds.end(), [&](const Hold &h) { return holds_car(chain, car_of(h.handle)); });
}
// Cars that got a locomotive some other way: the game couples by itself when they touch gently.
// Says whether it was to the car the player drives.
bool joined_by_itself(Car driven_car = 0) {
    for (const Hold &h : holds) {
        if (!h.cars)
            continue;
        const Chain chain = chain_of(car_of(h.handle));
        if (std::none_of(chain.begin(), chain.end(), is_loco))
            continue;
        log_chain("coupled by the game itself", chain);
        bool driven = driven_car && holds_car(chain, driven_car);
        drop([&](const Hold &one) {
            if (!holds_car(chain, car_of(one.handle)))
                return false;
            driven |= one.driven;
            return true;
        });
        say("The cars are coupled. The train has " + count(chain.size() - 1) + " now");
        return driven;
    }
    return false;
}

// Pairs of cars that touch and still do not couple by themselves: they were uncoupled there, or it did not work just now.
std::vector<std::pair<Entity, Entity>> barred;
bool is_pair(const std::pair<Entity, Entity> &p, Entity a, Entity b) { return (p.first == a && p.second == b) || (p.first == b && p.second == a); }
void allow(Entity a, Entity b) {
    barred.erase(std::remove_if(barred.begin(), barred.end(), [&](const auto &p) { return is_pair(p, a, b); }), barred.end());
}
void bar(Entity a, Entity b) {
    allow(a, b);
    barred.push_back({a, b});
}
bool is_barred(Entity a, Entity b) {
    return std::any_of(barred.begin(), barred.end(), [&](const auto &p) { return is_pair(p, a, b); });
}

// ---- the two things this is for

bool forwards(Car car, Vec3 &way) {
    alignas(16) float in[4] = {}, out[4] = {};
    if (!peek(car + 0x50, in, sizeof in) ||
        !run_game(forward_of, {reinterpret_cast<uint64_t>(in), number_of(car), reinterpret_cast<uint64_t>(out)}))
        return false;
    way = {out[0], out[1], out[2]};
    return std::isfinite(length(way)) && length(way) > .5f;
}

void stop(Entity e) {
    call(SET_TRAIN_CRUISE_SPEED, {e.a, e.b, pengvin::cell(0.f)});
    call(SET_TRAIN_SPEED, {e.a, e.b, pengvin::cell(0.f)});
}

void do_uncouple(const Chance &c) {
    const Chain before = chain_of(c.loco.car);
    if (before.size() != c.before + c.cars || !(is_led(before) || is_loose(before)) || before[c.before - 1] != c.loco.car ||
        before[c.before] != c.car.car)
        return say("The train changed just now. Try again");
    log_chain("before uncoupling", before);
    logf("coupling: splitting behind car %zu, their ends are %.2f m apart", c.before, double(c.b.closing));
    stop(c.loco.handle);
    if (!change(uncouple, {c.loco.car, 0}))
        return;
    Way::last = {};  // each half is another train now
    const Chain front = chain_of(c.loco.car), rest = chain_of(c.car.car);
    if (has_metro(rest))  // by its own engines it would drive off
        stop(c.car.handle);
    log_chain("the first half", front);
    log_chain("the cars", rest);
    if (!train_record(c.car.car))
        logf("coupling: the cars have no record of a train of their own");
    if (front.size() != c.before || rest.size() != c.cars || front.back() != c.loco.car || !is_loose(rest))
        return say("The game did not split the train as expected. The log says more");
    // The train may have been held by a car of either half.
    drop([&](const Hold &h) { return holds_car(before, car_of(h.handle)); });
    hold_anew(c.loco.handle);
    hold_anew(c.car.handle);
    bar(c.loco.handle, c.car.handle);
    quiet = 3;
    if (!c.led)
        say("Uncoupled into " + count(front.size()) + " and " + count(rest.size()));
    else if (front.size() == 1)
        say("Uncoupled. " + count(rest.size()) + " wait here. Press T by the locomotive to drive it");
    else
        say("Uncoupled. " + count(rest.size()) + (rest.size() == 1 ? " waits here, " : " wait here, ") + std::to_string(front.size() - 1) +
            (front.size() == 2 ? " stays" : " stay") + " with the locomotive");
}

// The game couples only cars without an engine behind a train. It asks each car for its kind once more as it does so, and
// nowhere keeps the answer. So while it couples metro cars they pass for cars without one, and are themselves again right after.
struct Disguise {
    std::vector<std::pair<Car, uint8_t>> was;
    bool good = true;
    static bool set(Car car, uint8_t type) { return pengvin::host->memory.write(car + 0xFA, &type, 1) && type_of(car) == type; }
    explicit Disguise(const Chain &cars) {
        for (Car c : cars)
            if (good && metro(c)) {
                was.push_back({c, type_of(c)});
                good = set(c, 12);
            }
    }
    bool end() {
        bool back = true;
        for (const auto &[car, type] : was)
            back &= set(car, type);
        was.clear();
        return back;
    }
    ~Disguise() { end(); }
    Disguise(const Disguise &) = delete;
    Disguise &operator=(const Disguise &) = delete;
};

bool swapped = false;  // the locomotive's ends were swapped while the player drives it: speeds above zero go the other way now

// From the cab the train stays in the player's hands, otherwise it waits for them. Says whether they are coupled.
bool do_couple(const Chance &c, bool from_cab) {
    const auto no = [](const std::string &why) {
        if (on)  // after a failed step the player has been told already
            say(why);
        return false;
    };
    const Car last = c.loco.car, end = c.car.car;
    const Chain ours = chain_of(last), cars = chain_of(end);
    const bool alone = ours.size() == 1 && is_loco(last);
    if (!(alone || (is_led(ours) && ours.back() == last)) || !is_loose(cars) || (end != cars.front() && end != cars.back()))
        return no("The train or the cars changed just now. Try again");
    if (ours.size() + cars.size() > longest)
        return no("A train can have no more than " + std::to_string(longest) + " cars");
    log_chain(alone ? "the locomotive before coupling" : "the train before coupling", ours);
    log_chain("the cars before coupling", cars);
    logf("coupling: the %s of the %s is at the cars, gap %.2f m", c.b.nose ? "nose" : "back", alone ? "locomotive" : "last car",
         double(c.b.closing));
    for (const Entity &e : {c.loco.handle, c.car.handle})
        call(SET_TRAIN_SPEED, {e.a, e.b, pengvin::cell(0.f)});
    // The game couples cars only behind what it calls the back of the train.
    Vec3 way;
    if (!forwards(last, way))
        return no("The direction of the train could not be read. The log says more");
    if (dot(c.car.at - c.loco.at, way) >= 0) {
        if (!alone)  // the game turns only a locomotive without cars
            return no("The cars are not behind the train. The log says more");
        Way::last = {};
        if (!change(turn_round, {last}))
            return false;
        swapped = from_cab;
        if (!forwards(last, way) || dot(c.car.at - c.loco.at, way) >= 0)
            return no("The game would not swap the locomotive's ends. The log says more");
    }
    // It also refuses the cars this train was uncoupled from last, for as long as it remembers them. The first car knows.
    alignas(16) uint64_t pair[2] = {ours[0], 0};
    if (const uintptr_t train = train_record(ours[0]); train && peek<uint64_t>(train + 0xC0))
        if (!change(forget, {reinterpret_cast<uint64_t>(pair)}))
            return false;
    pair[0] = end, pair[1] = last;
    if (has_metro(cars)) {
        const uint8_t mine = peek<uint8_t>(train_record(ours[0]) + 0x28), theirs = peek<uint8_t>(train_record(cars[0]) + 0x28);
        logf("coupling: metro cars, the trains say %02x and %02x", mine, theirs);
        if (!(mine & 1) || !(theirs & 1))  // the game would refuse
            return no("The game does not let this metro be coupled. The log says more");
        call(SET_TRAIN_CRUISE_SPEED, {c.car.handle.a, c.car.handle.b, pengvin::cell(0.f)});
    }
    {
        Disguise disguise(cars);
        const bool ok = disguise.good && change(couple, {reinterpret_cast<uint64_t>(pair)});
        if (!disguise.end()) {
            logf("coupling: FAILED, a metro car did not get its engine back");
            on = false, broken = true;
            say("A step failed inside the game, so coupling is off. Restart the game without saving");
            return false;
        }
        if (!ok)
            return has_metro(cars) && no("The metro could not be coupled. The log says more");
    }
    const Chain whole = chain_of(last);
    log_chain("after coupling", whole);
    if (whole.size() != ours.size() + cars.size() || !std::equal(ours.begin(), ours.end(), whole.begin()) || whole[ours.size()] != end)
        return no("The game would not couple them. The log says more");
    allow(c.loco.handle, c.car.handle);
    // Both were held, each perhaps by a car at its far end.
    drop([&](const Hold &h) { return holds_car(whole, car_of(h.handle)); });
    if (!from_cab)
        hold(c.loco.handle, false, false);
    quiet = 3;
    // Each new car takes its place behind the one before it, as the game does for a new train.
    logf("coupling: closing a gap of %.2f m", double(c.b.closing));
    for (size_t i = ours.size(); i < whole.size(); ++i)
        if (!(i == ours.size() ? change(close_up, {whole[i], whole[i - 1], 1}) : run_game(close_up, {whole[i], whole[i - 1], 1})))
            return true;
    say((alone ? "Coupled to " + count(cars.size()) : "Coupled. The train has " + count(whole.size() - 1) + " now") +
        (from_cab ? "" : ". Press T to drive"));
    return true;
}

// ---- for the cars that are put back where the player left them

void let_go(Entity car) {
    const Chain chain = chain_of(car_of(car));
    drop([&](const Hold &h) { return holds_car(chain, car_of(h.handle)); });
}
bool split_behind(Entity car) {
    const Chain before = chain_of(car_of(car));
    const auto at = std::find(before.begin(), before.end(), car_of(car));
    if (before.empty() || at == before.end() || at + 1 == before.end())
        return false;
    const Car next = *(at + 1);
    let_go(car);
    stop(car);
    return change(uncouple, {*at, 0}) && neighbour(car_of(car), true) == 0 && neighbour(next, false) == 0;
}
bool join_behind(Entity last, Entity first) {
    Chance c;
    c.what = Chance::COUPLE;
    if (!look_at(last, c.loco) || !look_at(first, c.car))
        return false;
    c.b = between(c.loco, c.car);
    if (!c.b.in_line || c.b.gap > widest_gap * 1.5f) {
        logf("coupling: no, the gap is %.2f m, %s", double(c.b.gap), c.b.in_line ? "in line" : "not in line");
        return false;
    }
    muted = true;
    const bool good = do_couple(c, false);
    muted = false;
    return good;
}
// They stand still from now on, until someone comes for them.
void park(Entity car) {
    const Chain chain = chain_of(car_of(car));
    if (chain.empty())
        return;
    let_go(car);
    stop(car);
    hold(car, is_loose(chain), chain.size() == 1 && is_loco(chain[0]));
}
bool left_by_player(Entity car) {
    if (!on)
        return false;
    const Chain chain = chain_of(car_of(car));
    return std::any_of(holds.begin(), holds.end(), [&](const Hold &h) { return (h.cars || h.alone) && holds_car(chain, car_of(h.handle)); });
}

// ---- every frame

void show(const std::string &text, bool key) {
    if (text.empty())
        return;
    ui::prompt(key ? depot::key_text(action, "U") : "", text, true);
}

double since = 1;  // seconds since the last look
Entity mine;       // a car of the train that was driven last
// The metro that the player drove here, if they stand beside it. It can be parked, for a locomotive to be coupled to it.
Entity metro_beside(Vec3 here) {
    if (!exists(mine) || !is_metro(mine))
        return {};
    const Chain chain = chain_of(car_of(mine));
    if (!all_metro(chain))
        return {};
    for (const Near &n : around)
        if (holds_car(chain, n.car) && n.speed < standing && (length(n.end(true) - here) < 12 || length(n.end(false) - here) < 12))
            return n.handle;
    return {};
}
std::string prompt, note;     // with the key in front, and without
float gap_was = 0;            // while driving towards cars
bool closing_in = false;
float beside = 0;             // the cars are within reach of the driven locomotive's nose (1) or back (-1)
Chance watched;               // the cars it is about to touch, looked at every frame

// Model ends overlap a little when two cars are coupled.
float space(const Between &b) { return std::max(0.f, b.closing + .24f); }

// The shift goes on while the player is near a train that waits for them.
void settle(Vec3 here) {
    if (!Job::kept || std::any_of(holds.begin(), holds.end(), [&](const Hold &h) { return !h.cars && within(h, here, 100); }))
        return;
    Job::pay_out(Job::kept);
    Job::kept = 0;
}

std::string split_text(const Chance &c) {
    if (!c.led)
        return "Uncouple " + count(c.before) + " from " + count(c.cars);
    if (c.before == 1)
        return "Uncouple the locomotive from " + count(c.cars);
    return c.cars == 1 ? "Uncouple the last car" : "Uncouple the last " + count(c.cars);
}
std::string couple_text(const Chance &c) { return (c.before == 1 ? "Couple the locomotive to " : "Couple the train to ") + count(c.cars); }

// While the player drives nothing.
void on_foot(Entity player) {
    bool press = pressed.exchange(false);
    quiet -= frame_time;
    if (!on) {
        holds.clear();
        settle({});
        const Entity in = press ? vehicle_of(player) : Entity{};
        if (press && (!in || is_train(in)))
            pengvin::notify(broken ? "Off The Rails: coupling is off. Restart the game" : "Off The Rails: no coupling in this game version");
        return;
    }
    if (!exists(player))
        return;
    const Vec3 here = coords(player);
    keep_still(here);
    settle(here);
    if (quiet > 0)  // a second press would undo what was just done
        return;
    since += frame_time;
    if (since < .25 && !press)
        return show(prompt.empty() ? note : prompt, !prompt.empty());
    since = 0;
    prompt.clear();
    note.clear();
    joined_by_itself();
    if (const Entity in = vehicle_of(player)) {
        if (press && is_train(in))  // it means nothing in a road vehicle
            say("Get out first and walk to the coupling");
        return;
    }
    look_around(player);
    const Chance now = look_for(here, 0);
    if (!on)
        return;
    if (now.what == Chance::UNCOUPLE && now.close)
        now.stands ? prompt = split_text(now) : note = "Stop the train to uncouple it";
    else if (now.what == Chance::COUPLE && now.close && now.stands)
        prompt = couple_text(now);
    else if (now.what == Chance::COUPLE && now.b.gap >= widest_gap)
        note = metres(space(now.b)) + " between them. Bring the " + (now.before == 1 ? "locomotive" : "train") + " within " + metres(widest_gap);
    if (!prompt.empty() && !waits(now.loco.handle))
        hold_anew(now.loco.handle);
    if (const Entity here_is = prompt.empty() ? metro_beside(here) : Entity{}) {
        const Chain chain = chain_of(car_of(here_is));
        if (parked(chain)) {
            if (note.empty())
                note = "Parked. Bring a locomotive to couple to it, or press T to drive it";
        } else {
            if (!waits(here_is))  // it does not leave while the player is beside it
                hold(here_is, false, false);
            if (press) {
                drop([&](const Hold &h) { return holds_car(chain, car_of(h.handle)); });
                hold(here_is, true, false);
                quiet = 1;
                since = 1;
                return say("The metro is parked and waits here. A locomotive can be coupled to it now");
            }
            note.clear();
            prompt = "Park the metro, to couple a locomotive to it";
        }
    }
    if (!press)
        return;
    if (prompt.empty()) {
        logf("coupling: pressed, %zu train cars close by, found %d, gap %.1f, standing %d", around.size(), int(now.what),
             double(now.what ? now.b.gap : -1), now.stands);
        return say(now.what && !now.stands ? "Stop the train first"
                   : now.what == Chance::COUPLE && now.b.gap >= widest_gap
                       ? "The train is still too far from the cars"
                       : "Stand between two cars to uncouple. New cars go behind the last car. Metro trains stay together");
    }
    prompt.clear();
    now.what == Chance::UNCOUPLE ? do_uncouple(now) : void(do_couple(now, false));
    since = 1;
}

// The player takes over the train of this car. Only a lone locomotive or cars that wait stay on the list.
void board(Entity car) {
    prompt.clear();
    note.clear();
    pressed = false;
    closing_in = false;
    gap_was = beside = 0;
    quiet = asked = 0;
    by_tail.clear();
    watched = {};
    swapped = false;
    if (!on)
        return;
    mine = car;
    const Chain chain = chain_of(car_of(car));
    // A metro is not parked any more once it is driven.
    drop([&](const Hold &h) { return ((!h.cars && !h.alone) || all_metro(chain)) && holds_car(chain, car_of(h.handle)); });
    for (Hold &h : holds)
        h.driven = holds_car(chain, car_of(h.handle));
}
// Whether the cars that are watched touch by now, gently enough to couple.
bool touch() {
    if (!watched.what || !flag(cfg_touch) || !exists(watched.loco.handle) || !exists(watched.car.handle) ||
        is_barred(watched.loco.handle, watched.car.handle) || !look_at(watched.loco.handle, watched.loco) || !look_at(watched.car.handle, watched.car))
        return false;
    watched.b = between(watched.loco, watched.car);
    const float speed = std::max(watched.loco.speed, watched.car.speed);
    return watched.b.in_line && speed <= gentle && space(watched.b) <= touching + speed * .05f;  // before the next frame has them collide
}
// Pairs that have come apart may couple by themselves again.
void part() {
    barred.erase(std::remove_if(barred.begin(), barred.end(), [](const auto &p) {
        Near a, b;
        return !exists(p.first) || !exists(p.second) || (look_at(p.first, a) && look_at(p.second, b) && between(a, b).closing > apart);
    }), barred.end());
}
// Loose cars right in front of a locomotive that has cars.
bool cars_in_front(const Chain &chain) {
    const Near *loco = near_one(chain[0]), *inner = near_one(chain[1]);
    return loco && inner && std::any_of(around.begin(), around.end(), [&](const Near &car) {
        const Between b = between(*loco, car);
        return b.in_line && b.gap < widest_gap && dot(inner->at - loco->at, car.at - loco->at) < 0 && is_loose(chain_of(car.car));
    });
}

// While the player drives this car. Says whether cars were coupled to its train.
// Cars that the train touches gently are coupled at once. With the key, cars can be picked up from the cab too: the player would
// have to walk the whole train to its last car and back. A lone locomotive is coupled on foot then.
bool aboard(Entity player, Entity car, const std::vector<Entity> &cars) {
    const bool press = pressed.exchange(false);
    quiet -= frame_time;
    if (!on)
        return false;
    if (holds.empty()) {
        if (press)
            say("Get out first and walk to the coupling");
        return false;
    }
    const Vec3 here = coords(player);
    keep_still(here);
    since += frame_time;
    if (touch()) {
        const Chance now = std::exchange(watched, {});
        logf("coupling: they touch at %.1f m/s", double(std::max(now.loco.speed, now.car.speed)));
        prompt.clear();
        note.clear();
        bar(now.loco.handle, now.car.handle);  // if it does not work, not again in the next frame
        if (do_couple(now, true))
            return true;
        if (!on)
            return false;
    }
    if (since >= .25 || press) {
        since = 0;
        prompt.clear();
        note.clear();
        beside = 0;
        watched = {};
        part();
        const Car driven = car_of(car);
        if (joined_by_itself(driven))
            return true;
        const Chain chain = chain_of(driven);
        const bool alone = chain.size() == 1 && is_loco(driven);
        Entity last;
        if (is_led(chain))
            for (const Entity &c : cars)
                if (exists(c) && car_of(c) == chain.back())
                    last = c;
        Chance now;
        if (alone || last) {
            look_around(player);
            if (last)
                look_around_tail(last);
            now = look_for(here, alone ? driven : chain.back());
        }
        if (!on)
            return false;
        if (now.what == Chance::COUPLE) {
            const float gap = space(now.b);
            if (alone && gap < widest_gap)
                beside = now.b.nose ? 1 : -1;
            if (gap < 10)
                watched = now;
            const bool by_touch = flag(cfg_touch) && !is_barred(now.loco.handle, now.car.handle);
            // Not while it drives away from them.
            if (std::fabs(gap - gap_was) > .02f)
                closing_in = gap < gap_was;
            gap_was = gap;
            if (closing_in) {
                const char *then = alone ? ". Stop here, then get out to couple" : ". Stop here to couple";
                note = by_touch && gap < 10 ? "Cars " + metres(gap) + " away, " +
                                      (now.loco.speed > gentle ? "slow down to couple" : "touch them gently to couple")
                       : gap < .05f       ? std::string("Touching") + then
                       : gap < widest_gap ? "Cars " + metres(gap) + " away" + then
                                        : "Cars " + metres(gap) + " away, go slowly";
            }
            if (!alone && now.close && now.stands && quiet <= 0)
                prompt = couple_text(now);
        } else if (last && cars_in_front(chain)) {
            note = "Cars couple behind the last car, not in front of the locomotive";
        }
        if (press) {
            if (prompt.empty()) {
                if (quiet <= 0)
                    say(!alone && now.what == Chance::COUPLE && now.close ? "Stop the train first" : "Get out first and walk to the coupling");
            } else {
                prompt.clear();
                note.clear();
                if (do_couple(now, true))
                    return true;
            }
        }
    }
    show(prompt.empty() ? note : prompt, !prompt.empty());
    return false;
}
void get_off() {
    prompt.clear();
    note.clear();
    beside = 0;
    for (Hold &h : holds)
        h.driven = false;
}

}  // namespace coupling

// ---- where to stop ------------------------------------------------------------------------------
// An arch over the track, seen from the cab, where the front of the train has to stop: for each step of the freight job, at
// the cars to couple to, and at the next station with a passenger train. Amber, green on the spot, red when past it.

namespace stop_marker {

using coupling::operator*;

struct Goal {
    Vec3 at, way;  // the place on the track, and the direction towards the train, flat
    bool couple = false;
    Vec3 front{};  // where the end of the train that comes first has to be, if the marker is for the other end
    bool rear = false;
    bool station = false;
    Vec3 middle{};  // at a station, where the middle of the passenger cars has to be
};
// One end of the player's train.
struct End {
    Vec3 at, out;
};
constexpr float seen_from = 400, on_the_spot = 4, wide = 1.6f, high = 5.2f;
std::string told;  // for the line at the top

// How far a place is ahead of the end of the train that comes to it first. Below 0 it is past it. False without an end.
bool metres_left(const std::vector<End> &ends, const Goal &goal, float &left) {
    const End *first = nullptr;
    float best = 1e9f;
    for (const End &e : ends) {
        const Vec3 d = (goal.rear ? goal.front : goal.at) - e.at;
        const float far = Crossings::flat(d), ahead = -(d.x * goal.way.x + d.y * goal.way.y);
        const bool towards = e.out.x * goal.way.x + e.out.y * goal.way.y < 0;
        // Close by the track is straight enough to tell which end leads. Further away it is the closer one.
        const float rank = far + (far < 150 && !towards ? 1000.f : 0.f);
        if (rank < best)
            best = rank, first = &e, left = far < 60 || ahead > 0 ? (far < 60 ? ahead : far) : -far;
    }
    return first;
}

float length_of(Entity car, bool front) {  // from its middle to that end
    static std::vector<std::pair<uint64_t, std::array<float, 2>>> known;
    const uint64_t model = model_of(car);
    for (const auto &[m, ends] : known)
        if (m == model)
            return ends[front];
    alignas(16) float low[4] = {}, up[4] = {};
    const bool good = model && call(GET_MODEL_DIMENSIONS, {model, reinterpret_cast<uint64_t>(low), reinterpret_cast<uint64_t>(up)}) &&
                      up[1] > 1 && up[1] < 40 && low[1] < -1 && low[1] > -40;
    if (!good)
        return 10;
    known.push_back({model, {-low[1], up[1]}});
    return known.back().second[front];
}
std::vector<End> ends_of(const std::vector<Entity> &cars) {
    std::vector<End> ends;
    for (const bool first : {true, false}) {
        const Entity car = first ? cars.front() : cars.back();
        const Vec3 at = coords(car), ahead = turned({0, 1, 0}, heading(car));
        bool front = first;
        if (cars.size() > 1) {
            const Vec3 in = coords(first ? cars[1] : cars[cars.size() - 2]) - at;
            front = in.x * ahead.x + in.y * ahead.y < 0;
        }
        const Vec3 out = ahead * (front ? 1.f : -1.f);
        ends.push_back({at + out * length_of(car, front), out});
    }
    return ends;
}

// A line from a to b in the world. A place outside the picture has no spot in it, so it is left out then.
void line(std::vector<world::Quad> &out, Vec3 a, Vec3 b, float wide_, uint32_t rgb, float strength) {
    float ax, ay, bx, by;
    if (strength > 0 && Signals::on_screen(a, ax, ay) && Signals::on_screen(b, bx, by))
        out.push_back(world::stroke(ax, ay, bx, by, wide_, world::aspect, rgb << 8 | uint32_t(215 * std::min(strength, 1.f))));
}

// A round sign at the top of a pole that stands on the track, and a line across the rails at its foot. The pieces have the same
// numbers every frame: 0 the sign with its label, 1 to 5 the pole from the bottom, 6 to 11 the line from left to right.
void draw(const Goal &goal, float far, uint32_t rgb, const std::string &name, const std::string &left) {
    constexpr int POLE = 5, LINE = 6;
    constexpr float reach = .023f;  // of the sign, by the height of the view
    const Vec3 across{-goal.way.y, goal.way.x, 0}, up{0, 0, 1}, foot = goal.at, top = foot + up * high;
    std::vector<world::Quad> shapes;
    const float head = sight::at(0, top);
    float x, y;
    if (Signals::on_screen(top, x, y))
        ui::stop_sign(x, y, name, left, goal.couple, rgb, head);
    for (int i = 0; i < POLE; ++i) {
        const Vec3 a = foot + up * (high * float(i) / POLE);
        Vec3 b = foot + up * (high * float(i + 1) / POLE);
        const float seen = sight::at(1 + i, (a + b) * .5f);
        float ax, ay, bx, by;
        if (!seen || !Signals::on_screen(a, ax, ay) || !Signals::on_screen(b, bx, by))
            continue;
        // Not behind the sign, which has the same size however far it is.
        if (head > 0 && Signals::on_screen(top, x, y)) {
            const float from = y + reach;
            if (ay <= from)
                continue;
            if (by < from)
                bx = ax + (bx - ax) * (from - ay) / (by - ay), by = from;
        }
        shapes.push_back(world::stroke(ax, ay, bx, by, .003f, world::aspect, rgb << 8 | uint32_t(215 * std::min(seen, 1.f))));
    }
    for (int i = 0; i < LINE; ++i) {
        const auto place = [&](int k) { return foot + across * (wide * (2 * float(k) / LINE - 1)); };
        line(shapes, place(i), place(i + 1), far < 30 ? .006f : .004f, rgb, sight::at(1 + POLE + i, (place(i) + place(i + 1)) * .5f + up * .15f));
    }
    world::show(world::STOP_HERE, std::move(shapes));
    if (far < 150) {
        const Vec3 lamp = foot + up * 3;
        call(DRAW_LIGHT_WITH_RANGE, {xy(lamp), pengvin::cell(lamp.z), rgb >> 16, rgb >> 8 & 255, rgb & 255, pengvin::cell(8.f), pengvin::cell(6.f)});
    }
}

std::optional<Goal> goal;
double since = 0;
Vec3 last_at;
float went = 0;  // which way the car the player is in moved last, along its own front
Entity last_in;

// From one end of the train to the other.
float length_of(const std::vector<Entity> &cars, const std::vector<End> &ends) {
    float train = length(ends[0].at - coords(cars.front())) + length(ends[1].at - coords(cars.back()));
    for (size_t i = 1; i < cars.size(); ++i)
        train += length(coords(cars[i]) - coords(cars[i - 1]));
    return train;
}

// The next station, with a train that has seats for passengers. Its passenger cars go to the middle of the platform, whatever
// else is in the train.
std::optional<Goal> station(std::vector<Entity> cars, Entity in) {
    if (!went || std::none_of(cars.begin(), cars.end(), has_cabin))
        return {};
    const Vec3 way = turned({0, 1, 0}, heading(in)) * went;
    const auto me_at = std::find(cars.begin(), cars.end(), in);
    if (me_at == cars.end())
        return {};
    // Which of the first and last car is the one furthest back. The order of the cars tells it, also in a bend.
    if (cars.size() > 1) {
        const size_t me_ = size_t(me_at - cars.begin());
        const Vec3 d = me_ ? coords(cars[me_ - 1]) - coords(in) : coords(in) - coords(cars[1]);
        if (d.x * way.x + d.y * way.y < 0)
            std::reverse(cars.begin(), cars.end());
    }
    // From here on the first car leads.
    const auto first = std::find_if(cars.begin(), cars.end(), has_cabin);
    const auto last = std::find_if(cars.rbegin(), cars.rend(), has_cabin).base();
    const std::vector<Entity> part(first, last), rest(cars.begin(), last);
    const auto ends = [&](const std::vector<Entity> &some) {  // the one that leads, then the rear
        std::vector<End> e = ends_of(some);
        if (some.size() == 1 && e[0].out.x * way.x + e[0].out.y * way.y < 0)
            std::swap(e[0], e[1]);
        return e;
    };
    const std::vector<End> part_ends = ends(part);
    const float seats = length_of(part, part_ends), ahead = length_of(rest, ends(rest)) - seats;
    const End rear = part_ends[1];
    depot::OnTrack p{rear.at.x, rear.at.y, rear.at.z, -rear.out.x, -rear.out.y};
    // The height of the rails, not of the middle of the car.
    if (const float left = depot::next_stop(p, seats); left > seen_from)
        return {};
    Goal to;
    to.station = true;
    to.middle = Vec3{p.x, p.y, p.z} - Vec3{p.way_x, p.way_y, 0} * (seats / 2);
    if (ahead > .5f && !depot::along(p, ahead))
        return {};
    to.at = {p.x, p.y, p.z}, to.way = {-p.way_x, -p.way_y, 0};
    return to;
}

// Every frame. `wanted` says where the freight job wants the train, if it does.
template <class Wanted> void frame(Entity player, double dt, Wanted wanted) {
    told.clear(), stop_near = {};
    const auto stop = [&] {
        goal.reset();
        world::show(world::STOP_HERE, {});
    };
    const Entity in = flag(cfg_marker) ? vehicle_of(player) : Entity{};
    if (!in || !is_train(in)) {
        last_in = {}, went = 0;
        if (goal)
            stop();
        return;
    }
    const Vec3 at = coords(in);
    if (!(last_in == in))
        last_in = in, last_at = at, went = 0;
    if (const Vec3 d = at - last_at; length(d) > .25f) {
        const Vec3 ahead = turned({0, 1, 0}, heading(in));
        if (length(d) < 50)
            went = d.x * ahead.x + d.y * ahead.y > 0 ? 1.f : -1.f;
        last_at = at;
    }
    static std::vector<Entity> cars;
    if ((since += dt) >= .25) {
        since = 0;
        cars.clear();
        for (const depot::Id &i : depot::train_of({in.a, in.b}))
            cars.push_back({i.a, i.b});
        goal.reset();
        if (freight::StopAt s; wanted(s)) {
            depot::OnTrack p{s.at.x, s.at.y, s.at.z, s.way_x, s.way_y}, front = p;
            const bool rear = s.rear && !cars.empty();
            if (depot::along(p, rear ? length_of(cars, ends_of(cars)) : s.ahead))
                goal = Goal{{p.x, p.y, p.z}, {p.way_x, p.way_y, 0}, s.couple, {front.x, front.y, front.z}, rear};
        } else {
            goal = station(cars, in);
            if (goal && (station_stop.over(goal->middle) || Job::runs_empty()))  // done there, or no stop is wanted
                goal.reset();
        }
    }
    float left = 0;
    if (!goal || cars.empty() || !exists(cars.front()) || !exists(cars.back()) || !metres_left(ends_of(cars), *goal, left) ||
        left > seen_from || left < -60)
        return;
    Cells seen;
    const Vec3 eye = call(GET_FINAL_RENDERED_CAM_COORD, {}, seen) ? vec(seen) : at;
    sight::look_from(eye, in);
    const float good = goal->couple ? coupling::widest_gap : on_the_spot;
    const bool there = std::fabs(left) <= good, past = left < -good;
    stop_near = {true, goal->couple, there, past, left, goal->station};
    const std::string name = goal->couple ? "COUPLE HERE" : goal->rear ? "STOP REAR HERE"
                             : there && goal->station && station_stop.on ? ui::calm(station_stop.wait()) : "STOP HERE", far = coupling::metres(std::fabs(left));
    draw(*goal, length(eye - goal->at), there ? 0x4CD07D : past ? 0xFF5A4A : 0xFFB52E, past && !there ? "BACK UP" : name, there ? "" : far);
    told = there ? "stop here" : past ? "too far, back up " + far : (goal->couple ? "cars in " : "stop in ") + far;
}

}  // namespace stop_marker

// ---- the freight job ------------------------------------------------------------------------------
// freight.h knows the job. This shows it the trains close by, makes and takes away its cars, and pays. It runs on a fiber of
// its own, because making cars takes seconds and the player may be driving.

namespace freight_job {

std::atomic<bool> pressed{false};
std::vector<std::string> words;  // messages to come, one at a time
pengvin_action_id_t key = 0;
double said_ago = 60, asked_ago = 60;
bool marked = false;
freight::P goal_at;

void say(const std::string &text) {
    logf("freight: said \"%s\"", text.c_str());
    words.push_back(text);
}
depot::Id out(freight::Id i) { return {i.a, i.b}; }

std::vector<freight::Id> spawn(const freight::Place &p, uint32_t kind) {
    const std::vector<depot::Id> made = depot::make(kind, p.at.x, p.at.y, p.at.z, p.way_x, p.way_y);
    if (made.size() < 2)
        return {};
    const auto give_up = [&](const char *why) {
        logf("freight: %s", why);
        depot::remove(made);
        return std::vector<freight::Id>{};
    };
    const Entity front{made[0].a, made[0].b}, second{made[1].a, made[1].b};
    const coupling::Chain before = coupling::chain_of(coupling::car_of(front));
    if (!coupling::is_led(before) || before.size() != made.size() || before[0] != coupling::car_of(front))
        return give_up("the cars that came are not one locomotive with cars");
    coupling::log_chain("the job's train", before);
    if (!coupling::change(coupling::uncouple, {before[0], 0}))
        return give_up("the locomotive could not be uncoupled");
    coupling::bar(front, second);
    const coupling::Chain cars = coupling::chain_of(before[1]);
    if (coupling::chain_of(before[0]).size() != 1 || cars.size() != before.size() - 1 || !coupling::is_cars(cars))
        return give_up("the game did not split the job's train as expected");
    coupling::hold(second, true, false);
    if (!depot::remove({made[0]}))
        return give_up("the locomotive would not go away");
    std::vector<freight::Id> ids;
    for (size_t i = 1; i < made.size(); ++i)
        ids.push_back({made[i].a, made[i].b});
    logf("freight: %zu cars stand ready", ids.size());
    return ids;
}

void remove(const std::vector<freight::Id> &cars) {
    std::vector<depot::Id> gone;
    for (const freight::Id &c : cars) {
        const Entity e{c.a, c.b};
        if (!exists(e))
            continue;
        const coupling::Chain chain = coupling::chain_of(coupling::car_of(e));
        if (std::none_of(chain.begin(), chain.end(), coupling::has_engine))
            gone.push_back(out(c));
    }
    if (!gone.empty())
        logf("freight: %zu cars taken away, %s", gone.size(), depot::remove(gone) ? "all gone" : "NOT all gone");
}

void mark(const freight::P *at, const char *name) {
    char payload[160];
    marked = at != nullptr;
    if (at)
        goal_at = *at;
    snprintf(payload, sizeof payload, "{\"name\":\"off_the_rails:freight\",\"payload\":{\"show\":%s,\"x\":%.1f,\"y\":%.1f,\"name\":\"%s\"}}",
             at ? "true" : "false", at ? double(at->x) : 0., at ? double(at->y) : 0., name);
    const auto &events = pengvin::host->events;
    events.emit(events.ctx, PENGVIN_UTF8_LIT("vise:emit_event"), pengvin::utf8(payload), PENGVIN_EVENT_EXCLUDE_SELF);
}

freight::View look(Entity player, double dt) {
    freight::View v;
    v.dt = dt;
    const Vec3 here = coords(player);
    v.player = {here.x, here.y, here.z};
    std::vector<Entity> seen = nearby(GET_PED_NEARBY_VEHICLES, player);
    if (const Entity in = vehicle_of(player))  // may not be in that list
        seen.push_back(in);
    std::vector<Entity> done;
    for (const Entity &e : seen) {
        if (!exists(e) || !is_train(e) || std::find(done.begin(), done.end(), e) != done.end())
            continue;
        freight::Chain chain;
        for (const depot::Id &i : depot::train_of({e.a, e.b})) {
            const Entity c{i.a, i.b};
            done.push_back(c);
            const Vec3 at = coords(c);
            chain.push_back({{i.a, i.b}, coupling::has_engine(coupling::car_of(c)), {at.x, at.y, at.z}, speed_of(c)});
        }
        v.trains.push_back(std::move(chain));
    }
    return v;
}

// Sections of track, as the train menu keeps them: marked by hand, or found.
std::string sections_in(const char *name) {
    const auto &dir = pengvin::host->data_dir;
    std::ifstream file(std::string(reinterpret_cast<const char *>(dir.data), dir.len) + name);
    return {std::istreambuf_iterator<char>(file), {}};
}

// The trains and cars that stay where the player left them, and the saves: kept_trains.hpp with the game behind it.
struct Kept {
    keep::Keeper keeper;
    bool away = false;  // the world may be another one: a save was loaded, or the game is starting
    static std::vector<keep::State> now;  // for keep::occupied()

    Kept(freight::Job &job_, freight::SideJob &side_, freight::JobLoco &loco_, freight::Waiting &waiting_)
        : keeper(host()), job(job_), side(side_), loco(loco_), waiting(waiting_) {}

    void tick(const freight::View &v) {
        since += v.dt;
        if (!begun && !(begun = begin()))
            return;
        if (std::exchange(away, false))
            keeper.lost();
        const bool wanted = flag(cfg_keep);
        depot::keeping(wanted);
        if (wanted && depot::own_track() && !depot::put_away() && since >= .9) {
            freight::View all = v;
            all.dt = since;
            since = 0;
            untouched.clear();
            for (const freight::Chain &t : v.trains)
                if (waiting.claims(t))
                    for (const freight::Car &c : t)
                        untouched.push_back(c.id);
            keeper.tick(all);
            now = keeper.all();
        }
        if ((unsaved += v.dt) > 5)
            save_now();
    }
    // Every frame: what was chosen on the page with the saves, and own track that is about to go.
    void menu(Entity player, double dt) {
        sure_for -= dt;
        if (!begun)
            return;
        if (depot::put_away()) {
            waiting.take_all();
            const depot::Id in = depot::driven();
            loco.take_all({in.a, in.b});
            keeper.put_away([](freight::P p) { return depot::on_own(p.x, p.y, p.z); });
            now = keeper.all();
            save_now();
            depot::put_away_done();
        }
        const int slot = depot::save_slot();
        const depot::Saves what = depot::saves_pressed();
        if (slot != shown)
            sure_for = 0;
        if (what == depot::Saves::SAVE)
            save(slot);
        else if (what == depot::Saves::LOAD)
            load(slot, player);
        else if (what == depot::Saves::CLEAR)
            clear();
        if (slot == shown && what == depot::Saves::NOTHING)
            return;
        shown = slot;
        std::string when;
        const std::vector<keep::State> states = read(name(slot), &when);
        depot::show_save(contents(states), when);
    }

private:
    freight::Job &job;
    freight::SideJob &side;
    freight::JobLoco &loco;
    freight::Waiting &waiting;
    std::vector<freight::Id> untouched;
    std::map<uint64_t, float> lengths;
    std::string written;
    double since = 0, unsaved = 0, sure_for = 0;
    depot::Saves sure = depot::Saves::NOTHING;
    int shown = -1;
    bool begun = false;

    static std::string folder() {
        const auto &dir = pengvin::host->data_dir;
        return std::string(reinterpret_cast<const char *>(dir.data), dir.len) + "/trains";
    }
    static std::string name(int slot) { return slot ? "save-" + std::to_string(slot) + ".txt" : "before-the-last-load.txt"; }
    static std::vector<keep::State> read(const std::string &file, std::string *when = nullptr) {
        namespace fs = std::filesystem;
        const std::string path = folder() + "/" + file;
        std::ifstream in(path);
        if (!in)
            return {};
        const std::string text{std::istreambuf_iterator<char>(in), {}};
        std::error_code bad;
        if (const auto written_at = fs::last_write_time(path, bad); when && !bad) {
            const auto ago = std::chrono::duration_cast<std::chrono::seconds>(fs::file_time_type::clock::now() - written_at);
            const time_t at = std::time(nullptr) - time_t(ago.count());
            char day[32];
            if (tm local; localtime_r(&at, &local) && strftime(day, sizeof day, "%b %e, %H:%M", &local))
                *when = day;
        }
        return keep::from_text(text);
    }
    // Whole or not at all: a file that was cut off would lose what it had before.
    static bool write(const std::string &file, const std::string &text) {
        namespace fs = std::filesystem;
        std::error_code bad;
        fs::create_directories(folder(), bad);
        const std::string path = folder() + "/" + file, part = path + ".part";
        {
            std::ofstream out(part, std::ios::trunc);
            out << text;
            if (!out.flush()) {
                logf("kept: cannot write %s", part.c_str());
                return false;
            }
        }
        fs::rename(part, path, bad);
        if (bad)
            logf("kept: cannot write %s", path.c_str());
        return !bad;
    }
    std::string contents(const std::vector<keep::State> &s) const {
        return keep::about(s, [&](uint64_t model) { return keeper.is_engine(model); });
    }
    bool begin() {
        std::vector<keep::Kind> kinds;
        for (depot::TrainKind &k : depot::train_kinds())
            kinds.push_back({k.name, std::move(k.cars)});
        if (kinds.empty())
            return false;
        keeper.know(std::move(kinds));
        const std::vector<keep::State> states = read("now.txt");
        keeper.start(states);
        now = keeper.all();
        written = keep::to_text(now);
        logf("kept: %s from the last time", contents(states).c_str());
        return true;
    }
    void save_now() {
        unsaved = 0;
        if (std::string text = keep::to_text(keeper.all()); text != written && write("now.txt", text))
            written = std::move(text);
    }
    bool certain(depot::Saves what) {
        if (sure == what && sure_for > 0) {
            sure_for = 0;
            return true;
        }
        sure = what, sure_for = 6;
        return false;
    }
    void save(int slot) {
        if (!slot)
            return depot::tell("this one is kept by itself. Choose a save from 1 to " + std::to_string(depot::save_slots));
        const std::vector<keep::State> states = keeper.all();
        if (states.empty())
            return depot::tell("there is nothing to save. Trains you spawned count, and cars you uncoupled or moved, with own track on");
        if (!read(name(slot)).empty() && !certain(depot::Saves::SAVE))
            return depot::tell("save " + std::to_string(slot) + " has trains in it. Press Enter again to write over it");
        depot::tell(write(name(slot), keep::to_text(states)) ? "saved: " + contents(states)
                                                             : "the save could not be written. OffTheRails.log says more");
    }
    void load(int slot, Entity player) {
        if (!flag(cfg_keep))
            return depot::tell("turn on Remember trains and cars in the settings first");
        if (!depot::own_track())
            return depot::tell("turn on Own track first");
        if (job.on() || side.on())
            return depot::tell("end your freight run first");
        const std::vector<keep::State> states = read(name(slot));
        if (states.empty())
            return depot::tell("this save is empty");
        const std::string before = keep::to_text(keeper.all());
        if (!keeper.load(states))
            return;
        now = keeper.all();
        write(name(0), before);
        save_now();
        const Vec3 here = coords(player);
        const keep::State *closest = nullptr;
        float least = 1e9f;
        for (const keep::State &s : states)
            if (const float d = std::hypot(s.x - here.x, s.y - here.y) + (keeper.is_engine(s.cars[0].model) ? 0 : 1e6f); d < least)
                least = d, closest = &s;
        const float east = closest->x - here.x, north = closest->y - here.y;
        static constexpr const char *ways[] = {"east", "north-east", "north", "north-west", "west", "south-west", "south", "south-east"};
        const int way = int(std::lround(std::atan2(north, east) / 0.785398f)) & 7;
        const float far = std::hypot(east, north);
        depot::tell("loaded: " + contents(states) + ". The closest is " + (far < 40 ? "right here" : ui::far_text(far, flag(cfg_metric)) + " " + ways[way]) +
                    ". They come once you are next to them");
    }
    void clear() {
        const std::vector<keep::State> states = keeper.all();
        if (states.empty())
            return depot::tell("there is nothing to take away");
        if (!certain(depot::Saves::CLEAR))
            return depot::tell("this takes away " + contents(states) + ". Press Enter again if you are sure");
        const std::string before = keep::to_text(states);
        if (!keeper.load({}))
            return;
        now.clear();
        write(name(0), before);
        save_now();
        depot::tell("all gone. The save before 1 still has them");
    }

    static std::vector<depot::Id> out_of(const std::vector<freight::Id> &ids) {
        std::vector<depot::Id> all;
        for (freight::Id i : ids)
            all.push_back(out(i));
        return all;
    }
    static Entity entity_of(freight::Id i) { return {i.a, i.b}; }
    keep::Host host() {
        keep::Host h;
        h.make = [](uint32_t kind, const keep::Spot &s, float length) {
            std::vector<freight::Id> ids;
            for (depot::Id i : depot::make(kind, s.at.x, s.at.y, s.at.z, s.way_x, s.way_y, length))
                ids.push_back({i.a, i.b});
            return ids;
        };
        h.split = [](freight::Id i) { return coupling::split_behind(entity_of(i)); };
        h.join = [](freight::Id last, freight::Id first) { return coupling::join_behind(entity_of(last), entity_of(first)); };
        h.remove = [](const std::vector<freight::Id> &ids) {
            for (freight::Id i : ids)
                coupling::let_go(entity_of(i));
            return depot::take_away(out_of(ids));
        };
        h.exists = [](freight::Id i) { return exists(entity_of(i)); };
        h.car = [](freight::Id i) {
            const Entity e = entity_of(i);
            const Vec3 at = coords(e), way = turned({0, 1, 0}, heading(e));
            return keep::Seen{model_of(e), {at.x, at.y, at.z}, way.x, way.y, speed_of(e), coupling::has_engine(coupling::car_of(e))};
        };
        h.chain = [](freight::Id i) {
            std::vector<freight::Id> ids;
            for (depot::Id c : depot::train_of(out(i)))
                ids.push_back({c.a, c.b});
            return ids;
        };
        h.ours = [](freight::Id i) {
            const depot::Id driven = depot::driven();
            return depot::spawned(out(i)) || (driven.a == i.a && driven.b == i.b && (i.a || i.b)) || coupling::left_by_player(entity_of(i));
        };
        h.taken = [this](freight::Id i) { return job.has(i) || side.has(i) || loco.has(i) || std::find(untouched.begin(), untouched.end(), i) != untouched.end(); };
        h.deleted = [](freight::Id i) { return depot::deleted(out(i)); };
        h.settle = [](const std::vector<freight::Id> &ids, bool) { coupling::park(entity_of(ids.front())); };
        h.along = [](keep::Spot &s, float ahead) {
            depot::OnTrack p{s.at.x, s.at.y, s.at.z, s.way_x, s.way_y};
            if (!depot::along(p, ahead))
                return false;
            s = {{p.x, p.y, p.z}, p.way_x, p.way_y};
            return true;
        };
        h.on_track = [](freight::P p) { return depot::on_track(p.x, p.y, p.z); };
        h.length = [this](uint64_t model) {
            const auto known = lengths.find(model);
            if (known != lengths.end())
                return known->second;
            alignas(16) float low[4] = {}, high[4] = {};
            if (!call(GET_MODEL_DIMENSIONS, {model, reinterpret_cast<uint64_t>(low), reinterpret_cast<uint64_t>(high)}) ||
                !(high[1] - low[1] > 5 && high[1] - low[1] < 40))
                return 20.f;  // not loaded yet
            return lengths[model] = high[1] - low[1];
        };
        h.say = [](const std::string &text) { say(text); };
        h.log = [](const std::string &text) { logf("%s", text.c_str()); };
        return h;
    }
};
std::vector<keep::State> Kept::now;

// The driver has the rest in the cab.
void show(const std::string &goal, const std::string &late, Vec3 here, bool driving) {
    ui::Task t;
    t.text = goal, t.left = late;
    if (!driving) {
        if (marked)
            t.note = ui::far_text(std::hypot(goal_at.x - here.x, goal_at.y - here.y), flag(cfg_metric));
        if (!stop_marker::told.empty())
            t.note += (t.note.empty() ? "" : "   ") + stop_marker::told;
    }
    ui::task(t);
}

// Other cars for a train of the timetable, which stands still meanwhile. Nobody holds any of it afterwards.
bool shape(const depot::Shape &s) {
    const auto of = [](depot::Id i) { return Entity{i.a, i.b}; };
    const auto gone = [&](const std::vector<depot::Id> &cars) {
        for (depot::Id i : cars)
            coupling::let_go(of(i));
        return depot::take_away(cars);
    };
    if (s.engine.a || s.engine.b) {
        const bool good = exists(of(s.engine)) && exists(of(s.first)) && coupling::join_behind(of(s.engine), of(s.first));
        coupling::let_go(of(s.engine));
        return good;
    }
    if (s.keep < 2 || s.keep > s.cars.size() || !std::all_of(s.cars.begin(), s.cars.end(), [&](depot::Id i) { return exists(of(i)); }))
        return false;
    if (s.keep < s.cars.size() && (!coupling::split_behind(of(s.cars[s.keep - 1])) || !gone({s.cars.begin() + long(s.keep), s.cars.end()})))
        return false;
    return !s.drop_engine || (coupling::split_behind(of(s.cars[0])) && gone({s.cars[0]}));
}

// The closest place with a name, for where a side track is.
std::string near_what(freight::P p) {
    std::string name = "Balsero Railyard";
    float least = std::hypot(p.x + 2150, p.y - 700);
    for (const Station &s : stations)
        if (const float far = std::hypot(s.x - p.x, s.y - p.y); far < least)
            least = far, name = s.name;
    return name;
}
// A locomotive has just taken cars that waited on a side track.
void take(freight::SideJob &side, const freight::Waiting::Taken &t, const freight::Waiting &waiting, const freight::View &v) {
    if (!flag(cfg_side_jobs) || !flag(cfg_job) || (duty::current && !duty::current().empty()))
        return;
    if (const int needs = career::rank_to_drive(career::freight); !career::allowed(needs))
        return say(std::string("Freight jobs for these cars are for ranks from ") + career::name_of(needs) + ". You are " + career::standing());
    side.start(t, waiting.sections(), v);
}

// A train that stays whole and waits for the player: for stock moves.
std::vector<freight::Id> whole_train(const freight::Place &p, uint32_t kind) {
    const std::vector<depot::Id> made = depot::make(kind, p.at.x, p.at.y, p.at.z, p.way_x, p.way_y);
    if (made.empty())
        return {};
    const Entity front{made[0].a, made[0].b};
    const coupling::Chain chain = coupling::chain_of(coupling::car_of(front));
    if (chain.size() != made.size() || (!coupling::is_led(chain) && !coupling::all_metro(chain) && !(chain.size() == 1 && coupling::is_loco(chain[0])))) {
        logf("freight: the new train did not come as expected, %zu of %zu cars", chain.size(), made.size());
        depot::remove(made);
        return {};
    }
    coupling::log_chain("the new train", chain);
    coupling::let_go(front);
    coupling::stop(front);
    // A metro waits as one that the player parked, so a locomotive can take it. The others wait as a locomotive does.
    coupling::hold(front, coupling::is_loose(chain), !coupling::is_loose(chain));
    std::vector<freight::Id> ids;
    for (depot::Id i : made)
        ids.push_back({i.a, i.b});
    return ids;
}
void scrap(const std::vector<freight::Id> &cars) {
    std::vector<depot::Id> gone;
    for (freight::Id c : cars)
        if (exists(Entity{c.a, c.b}))
            gone.push_back(out(c));
    if (!gone.empty())
        logf("freight: the new train is taken away, %s", depot::remove(gone) ? "all gone" : "NOT all gone");
}
// The locomotive for a job, when it is not needed any more. What is coupled to it stays.
void scrap_loco(const std::vector<freight::Id> &locos) {
    for (freight::Id l : locos) {
        const std::vector<depot::Id> chain = depot::train_of(out(l));
        const auto entity = [](depot::Id i) { return Entity{i.a, i.b}; };
        bool free = true;
        for (size_t i = 0; i + 1 < chain.size(); ++i)  // in front of it, and behind it
            if ((chain[i].a == l.a && chain[i].b == l.b) || (chain[i + 1].a == l.a && chain[i + 1].b == l.b))
                free = coupling::split_behind(entity(chain[i])) && free;
        coupling::let_go(entity(out(l)));
        logf("freight: the job's locomotive is %s", !free ? "left, it could not be uncoupled" : depot::take_away({out(l)}) ? "taken away" : "NOT gone");
    }
}
// Why no freight job can start now, or empty.
std::string why_no_job() {
    if (!coupling::on)
        return "Freight runs need coupling, which is off in this game version or after a failed step";
    if (!flag(cfg_job))
        return "Turn on Paid job in the settings first";
    if (const int needs = career::rank_to_drive(career::freight); !career::allowed(needs))
        return std::string("Freight runs are for ranks from ") + career::name_of(needs) + ". You are " + career::standing();
    if (!depot::own_track())
        return "Turn on Own track in the train menu first. Balsero Railyard and the dock are on it";
    if (duty::current && !duty::current().empty())
        return "Give back your timetable first";
    return {};
}
// What the driver's office shows.
void tell_office(const freight::SideJob &side, bool busy) {
    duty::FreightOffer o;
    if (const freight::SideJob::Service *s = busy ? nullptr : side.next()) {
        o.type = freight::SideJob::name_of(s->type);
        if (s->type == freight::SideJob::Type::RUN) {
            const freight::Pay pay;
            const auto worth = [](int dollars) { return std::to_string(int64_t(std::floor(dollars * career::raise() + .5))); };
            o.load = "cars both ways", o.from = "Balsero Railyard", o.to = "the cargo dock and back";
            o.pays = "$" + worth(pay.car) + " a car, and $" + worth(pay.on_time) + " more within " + std::to_string(int(pay.minutes)) + " min";
        } else {
            o.load = s->load, o.from = s->from, o.to = s->to.name, o.pays = side.pays(*s);
        }
        o.rank = career::rank_to_drive(career::freight);
        o.why_not = why_no_job();
    }
    duty::freight = std::move(o);
}

void script(uintptr_t) try {
    freight::Host h;
    h.spawn = spawn;
    h.remove = remove;
    h.exists = [](freight::Id i) { return exists(Entity{i.a, i.b}); };
    h.earn = [](int64_t dollars) {
        Job::add(dollars);
        career::earn(double(dollars) / career::raise() * career::per_dollar);
    };
    h.raise = career::raise;
    h.say = say;
    h.mark = mark;
    h.log = [](const char *text) { logf("%s", text); };
    h.pick = [](int below) { return Job::pick(0, std::max(below, 1) - 1); };
    h.roads = [](const std::vector<freight::P> &line) {
        std::vector<std::array<float, 3>> points;
        for (freight::P p : line)
            points.push_back({p.x, p.y, p.z});
        std::vector<freight::P> all;
        for (const auto &r : depot::roads_across(points))
            all.push_back({r[0], r[1], r[2]});
        const size_t roads = all.size();
        for (const Vec3 &g : Gates::known)  // a crossing gate stands beside the road
            for (freight::P p : line)
                if (freight::apart(p, {g.x, g.y, g.z}) < 9) {
                    all.push_back(p);
                    break;
                }
        static freight::P told;
        if (!all.empty() && freight::apart(told, all[0]) > 1 && (told = all[0], true))
            logf("waiting cars: a road crosses the track at %.0f %.0f, %zu by the roads and %zu by the gates, so none stand there", double(all[0].x), double(all[0].y),
                 roads, all.size() - roads);
        return all;
    };
    freight::JobLoco loco(h, {near_what, [](float metres) { return ui::far_text(metres, flag(cfg_metric)); },
                              [](const freight::Place &p) { return whole_train(p, 0x98E510B0); }, scrap_loco,
                              [](freight::Id i) { return depot::spawned(out(i)) || coupling::left_by_player({i.a, i.b}); }});
    freight::JobLoco::Tracks loco_tracks;
    h.mark = [&](const freight::P *at, const char *name) { loco.mark(at, name); };  // the locomotive comes first
    h.hold = [&] { return loco.fetching(); };
    freight::Job job(h);
    freight::Waiting waiting(h);
    freight::SideJob side(h, {near_what, [](float metres) { return ui::far_text(metres, flag(cfg_metric)); }, whole_train, scrap});
    double read_in = 0;
    freight::View seen;
    Kept kept(job, side, loco, waiting);
    double since = 0;
    Pause paused;
    paused.who = "marker";
    do {
        const double dt = std::min(frame_time, .1);
        seconds_since_hud += dt;
        since += dt, said_ago += dt, asked_ago += dt;
        if (!player_ready)
            kept.away = true;
        // Every frame, whoever drives. The marker and the lamps are not part of the game's menus, and nor is all the rest. That
        // goes by the clock, so that the driver keeps the display if the game plays on with the phone out.
        sight::covered = paused.step(float(dt));
        if (world::behind.exchange(paused.stands) != paused.stands)
            logf("the display is %s", paused.stands ? "hidden, the game's clock stands" : "back");
        if (!player_ready)
            continue;
        const Entity player = me();
        if (!exists(player))
            continue;
        for (const depot::HandedOver &h : depot::handed_over()) {
            if (coupling::on && exists({h.car.a, h.car.b}))
                coupling::let_go({h.car.a, h.car.b});
            kept.keeper.let_go({h.car.a, h.car.b}, {h.x, h.y, h.z});
            Kept::now = kept.keeper.all();
        }
        depot::let_shape(coupling::on);
        if (depot::Shape s; depot::shape_asked(s))
            depot::shape_done(coupling::on && shape(s));
        if (!words.empty() && said_ago > 6) {
            vise_link::say(words.front());
            words.erase(words.begin());
            said_ago = 0;
        }
        std::vector<freight::P> places;
        heading_to.to = loco.fetching() ? loco.heading(places) : side.on() ? side.heading(places) : job.heading(places);
        heading_to.places.clear();
        for (freight::P p : places)
            heading_to.places.push_back({p.x, p.y, p.z});
        if (heading_to.to.empty() && Job::runs_empty() && flag(cfg_job)) {
            heading_to.to = "Balsero Railyard";
            if (const Entity in = vehicle_of(player); in && !Job::in_depot(coords(in)))
                heading_to.places = Job::depot_places();
        }
        if (const bool key = pressed.exchange(false), office = duty::take_freight.exchange(false); key || office) {
            if (job.on() || side.on()) {
                if (!key) {
                    say("You have a freight job already");
                } else if (asked_ago < 5) {
                    words.clear();
                    job.stop("you ended it");
                    side.stop("you ended it");
                } else {
                    asked_ago = 0;
                    say("Press the key again to end the freight job");
                }
            } else if (const std::string why = why_no_job(); !why.empty()) {
                say(why);
            } else {
                side.keep_offer(seen, waiting.sections());  // there may be none yet
                if (side.begin())
                    job.start(freight::read_sections(sections_in("/marked-tracks.csv")));
            }
        }
        if (job.on() && !depot::own_track())
            job.stop("own track is off");
        if (side.on() && (!depot::own_track() || depot::put_away()))
            side.stop("own track is off");
        if (job.on() && !coupling::on)
            job.stop("coupling is off");
        if (side.on() && !coupling::on)
            side.stop("coupling is off");
        if (const bool needed = job.on() || (side.on() && !side.by_itself()); needed != loco.on()) {
            if (needed)
                loco.start(job.on() ? job.origin() : side.origin());
            else
                loco.stop();
        }
        if (since >= (job.on() || side.on() ? .25 : 1) && coupling::on) {  // without a job, only to take delivered cars away
            seen = look(player, since);
            job.tick(seen);
            side.tick(seen);
            if ((read_in -= since) <= 0) {  // the menu changes them
                read_in = 10;
                std::vector<freight::Section> all = freight::read_sections(sections_in("/marked-tracks.csv"));
                for (freight::Section &s : freight::read_sections(sections_in("/found-tracks.csv")))
                    all.push_back(std::move(s));
                waiting.know(all);
                loco_tracks = {{}, waiting.sections()};
                for (const auto &[number, points] : depot::locomotive_tracks()) {
                    freight::Section s{number, {}};
                    for (const auto &p : points)
                        s.line.push_back({p[0], p[1], p[2]});
                    loco_tracks.stands.push_back(std::move(s));
                }
            }
            kept.tick(seen);
            freight::View with_kept = seen;
            for (freight::Chain &t : kept.keeper.remembered())  // their place is not free
                with_kept.trains.push_back(std::move(t));
            waiting.tick(with_kept, flag(cfg_waiting) && depot::own_track(), job.on() || side.on());
            for (const freight::Waiting::Taken &t : waiting.taken())
                if (!job.on() && !side.on())
                    take(side, t, waiting, with_kept);
            with_kept.dt = since;
            const depot::Id in = depot::driven();
            loco.tick(with_kept, {in.a, in.b}, loco_tracks);
            side.keep_offer(with_kept, waiting.sections());
            tell_office(side, job.on() || side.on());
            since = 0;
        }
        duty::freight_on = job.on() || side.on();
        kept.menu(player, dt);
        stop_marker::frame(player, dt, [&](freight::StopAt &s) { return !loco.fetching() && (side.on() ? side.stop_at(s) : job.on() && job.stop_at(seen, s)); });
        if (job.on() || side.on())
            show(loco.fetching() ? loco.goal() : side.on() ? side.goal() : job.goal(), side.on() ? side.late() : job.late(), coords(player), seconds_since_hud < .5);
    } while (next_frame());
} catch (...) {
    world::behind = false;  // nobody is left to say when the menu closes
    pengvin::log("freight: the script ended with an uncaught C++ exception");
}

void on_key(uintptr_t, pengvin_action_id_t) { pressed = true; }

}  // namespace freight_job
}  // namespace
void keep::occupied(std::vector<State> &all) { all = freight_job::Kept::now; }
namespace {

void drive(Entity lead, Entity car, std::vector<Entity> cars, bool whole) {
    const Entity player = me();
    const float found_speed = speed_of(lead);
    const Driver driver = find_driver(player, lead, cars);
    Entity cab = driver.car;  // the one driven from, if any
    const Entity cabin = cabin_near(player, lead, car, cars);
    logf("driving: lead %016llx, found %016llx, driver %s, cabin %s, speed %.1f m/s",
         static_cast<unsigned long long>(model_of(lead)), static_cast<unsigned long long>(model_of(car)),
         driver.ped ? "yes" : driver.car ? "already out" : "no", cabin ? "yes" : "no", found_speed);
    const bool can_seat = flag(cfg_seat) && !vehicle_of(player);
    call(SET_TRAIN_STOPS_FOR_STATIONS, {lead.a, lead.b, 0});
    Seat seat;
    if ((driver.car || cabin) && can_seat) {  // a passenger already has a seat
        seat.take(player, driver, cabin, car);
        car = seat.car;
    }
    if (seat.taken && !driver.car)
        pengvin::notify("Off The Rails: no driver close by, so you have a passenger seat. For the cab, press "
                        "T next to the front of the train", 10000);
    pengvin::notify(seat.taken ? "Off The Rails: W power, S brake, Space emergency brake, G whistle, T when "
                                 "done, X for the cab at the other end. To move your seat: F12, Your seat"
                               : "Off The Rails: stay on board. W power, S brake, Space emergency brake, "
                                 "G whistle, T when done", 10000);

    coupling::board(car);
    Job job;
    job.begin(player, lead, cars);
    Track track;
    Crossings crossings;
    crossings.begin(lead, cars, whole);
    Gates gates;
    Headlights headlights;
    Signals signals;
    Horn horn;
    Motion motion;
    motion.speed = found_speed;
    Way way;
    bool at_controls = seat.taken ? seat.in_cab : in_driver_seat(car) == player;
    const auto looks = [&] { return heading(car) + (!seat.taken ? 0 : seat.in_seat ? seat.turn : seat.facing()); };
    if (at_controls)
        way.begin(car, found_speed);
    float slow_was = 0;
    Derail derail;
    bool derailed = false;
    const auto off_the_rails = [&] {
        derailed = true;
        motion.speed = 0;
        crossings.let_go();
        for (Job::Rider &r : Job::riders)
            Job::let_go(r);
        derail.finish();
        pengvin::notify("Off The Rails: the train is off the rails. Press T to get out", 10000);
    };
    float suspect_for = 0, check_in = 0;  // after a hit, the train may come off the rails a little later
    bool changing = false;  // the key is still held
    bool stopping = false, stuck = false, hold_for_exit = false, whistling = false, warned = false;
    float ignored_for = 0;
    toggle_pressed = service_pressed = false;
    const char *why = "stopped";
    for (;;) {
        const float dt = float(std::min(frame_time, .1));
        const float top = float(number(cfg_top)) / 3.6f;
        if (!exists(lead)) { why = "the train is gone"; break; }
        const Entity now = me();
        if (!(now == player) || ask(IS_ENTITY_DEAD, {now.a, now.b})) { why = "player changed"; break; }
        if (distance(player, car) > 120) { why = "player is too far away"; break; }
        if (toggle_pressed.exchange(false))
            stopping = !stopping;

        if (at_controls && way.step(car, looks()) && std::fabs(motion.speed) > 2)
            motion.speed = -motion.speed;  // already under way: it keeps going where it goes
        Controls c = read_controls();
        // On foot these keys would walk the player off the train.
        const auto &ext = pengvin::host->input_ext;
        for (uint8_t key : {PENGVIN_VK_W, PENGVIN_VK_S, PENGVIN_VK_SPACE, PENGVIN_VK_G, PENGVIN_VK_X})
            ext.block_key(ext.ctx, key);
        if (stopping) {
            c = Controls{};
            c.brake = motion.speed > 0;
            c.power = motion.speed < 0;
        }
        if (c.other_end && !changing && seat.taken && !derailed && !stopping) {
            const std::vector<Place> places = cabs_of(lead, cars);
            const auto to = std::find_if(places.begin(), places.end(), [&](const Place &p) { return !(p.car == seat.car); });
            horn.end();
            if (motion.speed != 0 || track.speed > .5f) {
                pengvin::notify("Off The Rails: stop the train before you change ends");
            } else if (to == places.end()) {
                pengvin::notify("Off The Rails: this train has no other cab");
            } else {
                const float looked = looks();
                headlights.end(cab);
                headlights = {};
                seat.change(*to);
                if (seat.taken) {
                    const bool was_driving = at_controls;
                    cab = car = seat.car;
                    at_controls = true;
                    way.change(car, was_driving && std::cos(looks() - looked) < 0);
                    track = {};
                    crossings.foremost = {};  // the train now goes the other way
                    crossings.moving = false;
                }
                changing = true;
                next_frame();
                continue;
            }
        }
        changing = c.other_end;
        seat.keep(dt);
        if (coupling::aboard(player, car, cars)) {  // it is a longer train from here on
            lead = lead_of(car);
            cars = {car};
            whole = add_cars(car, cars);
            if (std::find(cars.begin(), cars.end(), lead) == cars.end())
                cars.push_back(lead);
            job.begin(player, lead, cars);
            crossings.cars.clear();
            crossings.begin(lead, cars, whole);
            crossings.foremost = {};
            motion.speed = 0;  // the cars stood still; the key has to be let go before it pulls or pushes them
            motion.held = true;
        }
        if (std::exchange(coupling::swapped, false))
            way.turn();
        if (derailed) {
            horn.end();
            signals.end();
            if (stopping) { why = "derailed"; break; }
            hud(motion, speed_of(lead), c, top, {"DERAILED"}, job);
            next_frame();
            continue;
        }
        motion.step(c, dt, top, float(number(cfg_reverse)) / 3.6f, float(number(cfg_power)), float(number(cfg_brakes)));
        if (stopping && motion.speed == 0) {
            hold_for_exit = true;
            break;
        }

        track.step(car, dt);
        crossings.brakes = float(number(cfg_brakes));
        // Where it will go, in the directions of the car.
        crossings.step(player, lead, car, track.speed, (motion.speed < 0) != (at_controls && std::cos(looks() - heading(car)) < 0), dt);
        if (crossings.bonus > 0 && flag(cfg_job))
            job.pay(crossings.bonus), career::earn(career::per_rescue);
        crossings.bonus = 0;
        gates.step(crossings, dt);
        signals.step(player, gates, crossings, dt);
        if (cab)  // not from a passenger seat
            headlights.step(cab, dt);
        derail.rest -= dt;
        if (flag(cfg_derail)) {
            if (!derail.on && derail.rest <= 0 && track.held() > derail_g && track.speed > 15)
                derail.begin(crossings, track);
        }
        if (derail.on)
            derail.step(crossings, track, dt);
        if (derail.on && derail.came_off) {  // no speed from here on, it slides
            horn.end();
            if (track.speed < 3)
                off_the_rails();
            hud(motion, speed_of(lead), c, top, {"DERAILING"}, job);
            next_frame();
            continue;
        }
        // Something on the track, or a derailment: follow what the train really does.
        const float actual = speed_of(lead);
        ignored_for = std::fabs(motion.speed) > 4 && actual < std::fabs(motion.speed) * .3f
                          ? ignored_for + dt : 0;
        const bool blocked = ignored_for > 2;
        suspect_for = blocked ? 20 : std::max(0.f, suspect_for - dt);
        check_in -= dt;
        if (blocked || (suspect_for > 0 && check_in <= 0)) {
            check_in = 1;
            float lean, bend;
            const bool off = crossings.off_the_rails(lean, bend);
            if (blocked || off)
                logf("asked for %.1f m/s, the train does %.1f (moved %.1f), upright %.2f, bend %.2f", motion.speed,
                     actual, track.speed, lean, bend);
            if (off && track.speed < 3) {
                off_the_rails();
                continue;
            }
        }
        if (blocked) {
            motion.speed = std::copysign(actual, motion.speed);
            ignored_for = 0;
            stuck = true;
            const int at = crossings.against();
            char line[128];
            snprintf(line, sizeof line, at ? "Off The Rails: a vehicle is stuck against car %d of the train"
                                           : "Off The Rails: the train is blocked or not responding", at);
            if (!warned)
                pengvin::notify(line);
            warned = true;
        }
        if (track.speed > 3 && !blocked)
            stuck = warned = false;
        const bool by_menu = depot::service_row(job.cars.empty() ? "Out of service: no passenger cars" : Job::out ? "Out of service: ON" : "Out of service: OFF");
        if (service_pressed.exchange(false) || by_menu)
            job.change_service(motion.speed == 0 && !stuck);
        // A train that something has stopped is not at a stop.
        job.step(dt, std::min(std::fabs(motion.speed), track.speed), motion.speed == 0 && !stuck);
        if (motion.speed != 0 && !stuck)
            career::drove(double(std::min(std::fabs(motion.speed), track.speed)) * double(dt), speeding);

        depot::driving({lead.a, lead.b});
        const uint64_t speed = pengvin::cell(way.ask(motion.speed));
        call(SET_TRAIN_CRUISE_SPEED, {lead.a, lead.b, speed});
        if (!call(SET_TRAIN_SPEED, {lead.a, lead.b, speed})) { why = "the game refused the speed"; break; }
        // The horn sounds where the player sits. A locomotive in front of metro cars whistles itself, not the last car.
        const Entity whistler = is_metro(lead) ? car : lead;
        if (is_metro(car))
            horn.step(c.whistle, c.whistle && !whistling, dt);
        if ((!is_metro(car) || horn.silent) && c.whistle && !whistling)
            call(TRIGGER_TRAIN_WHISTLE, {whistler.a, whistler.b, 0, 1, 0});
        whistling = c.whistle;
        const float slow_to = slow_down_to(coords(car), track);
        if (slow_to > 0 && slow_to != slow_was)
            logf("corner: a warning at %.1f m/s to slow down to %.1f", track.speed, slow_to);
        slow_was = slow_to;
        hud(motion, actual, c, top, {ignored_for > .5f || stuck ? "BLOCKED" : stopping ? "STOPPING" : "", slow_to > 0 ? slow_to : -1,
                                     track.held() > warn_g && track.speed > 12}, job);
        next_frame();
    }

    headlights.end(cab);
    horn.end();
    if (coupling::beside && seat.from == car)  // out by the coupling, not at the far end of the locomotive
        seat.origin.y = std::copysign(12.f, coupling::beside);
    seat.leave();
    coupling::get_off();
    depot::driving({0, 0});
    bool waits = hold_for_exit && coupling::waits(lead);  // a lone locomotive does not leave
    job.end(waits);  // paid once the player is out, however the drive ended, unless the shift goes on
    if (const std::string xp = waits ? std::string() : career::shift_over(); !xp.empty())
        pengvin::notify(("Off The Rails: " + xp).c_str(), 9000);
    crossings.end();
    gates.end();
    signals.end();
    derail.end();
    toggle_pressed = false;
    if (waits) {
        pengvin::notify("Off The Rails: stopped. The locomotive waits here", 8000);
    } else if (hold_for_exit && !derailed && coupling::stays(lead)) {
        waits = true;
        coupling::park(lead);
        pengvin::notify("Off The Rails: stopped. Your train waits here", 8000);
    } else if (hold_for_exit) {  // time to step off; T again takes the train back
        pengvin::notify("Off The Rails: stopped. It leaves again in 10 seconds", 8000);
        for (double left = 10; left > 0 && !toggle_pressed && exists(lead); left -= std::min(frame_time, .1)) {
            call(SET_TRAIN_CRUISE_SPEED, {lead.a, lead.b, 0});
            call(SET_TRAIN_SPEED, {lead.a, lead.b, 0});
            coupling::on_foot(me());
            if ((waits = coupling::waits(lead)))
                break;  // the player is at the coupling
            next_frame();
        }
    }
    logf("released: %s", why);
    if (exists(lead) && !derailed) {  // the game drives again
        call(SET_TRAIN_STOPS_FOR_STATIONS, {lead.a, lead.b, 1});
        if (!waits)
            call(SET_TRAIN_CRUISE_SPEED, {lead.a, lead.b, pengvin::cell(std::max(found_speed, 10.f))});
    }
}

// Another mod that would get in the way: this one under its old name, and the one coupling was tried with.
bool runs(const char *library) {
    return dl_iterate_phdr([](dl_phdr_info *info, size_t, void *of) -> int {
        const std::string name = info->dlpi_name ? info->dlpi_name : "", other = static_cast<const char *>(of);
        return name.size() >= other.size() && name.compare(name.size() - other.size(), other.size(), other) == 0;
    }, const_cast<char *>(library)) != 0;
}

void script(uintptr_t) try {
    logf("Leonida: Off The Rails %s ready", version);
    if (runs("/CouplingTest.so")) {
        logf("coupling: left to CouplingTest");
        pengvin::notify("Off The Rails: delete the CouplingTest folder, coupling is built in now", 10000);
    } else {
        coupling::begin();
    }
    do {
        if (player_ready)
            coupling::on_foot(me());
        if (!toggle_pressed.exchange(false) || !player_ready)
            continue;
        if (runs("/TrainDriver.so")) {
            logf("the old TrainDriver mod is running too");
            pengvin::notify("Off The Rails: the old TrainDriver mod is still on. Delete its folder from your mods folder "
                            "and restart the game", 10000);
            continue;
        }
        const Entity player = me();
        if (!exists(player))
            continue;
        if (const Entity in = vehicle_of(player); in && !is_train(in)) {
            pengvin::notify("Off The Rails: get out of your vehicle first");
            continue;
        }
        std::vector<Entity> cars;
        Entity car = find_train(player, float(number(cfg_reach)), cars);
        if (!car) {
            pengvin::notify("Off The Rails: no train close enough. Stand next to one and try again");
            continue;
        }
        car = coupling::with_engine(player, car, float(number(cfg_reach)), cars);
        if (!car) {
            pengvin::notify("Off The Rails: these cars have no locomotive. Bring one and couple it");
            continue;
        }
        const Entity lead = lead_of(car);
        if (const int needs = career::rank_to_drive(model_of(lead)); !career::allowed(needs)) {
            logf("career: %s is not enough for %016llx", career::name_of(career::rank()), static_cast<unsigned long long>(model_of(lead)));
            pengvin::notify(("Off The Rails: " + career::why_not(needs)).c_str(), 9000);
            continue;
        }
        for (const Entity &c : {car, lead})
            if (std::find(cars.begin(), cars.end(), c) == cars.end())
                cars.push_back(c);
        bool whole = add_cars(lead, cars);
        for (const bool cabin : {false, true})  // a locomotive knows all of them, a metro car only those behind it
            for (const Entity c : whole ? std::vector<Entity>{} : std::vector<Entity>(cars))
                if (!(c == lead) && has_cabin(c) == cabin && lead_of(c) == lead && coupling::can_list(c)) {
                    whole = add_cars(c, cars);
                    break;
                }
        add_far_cars(player, lead, cars);
        if (!exists(player) || !exists(lead) || !exists(car))
            continue;
        drive(lead, car, cars, whole);
    } while (next_frame());
} catch (...) {
    pengvin::log("the script ended with an uncaught C++ exception");
}

// Runs every frame; starts the script on the first.
uint32_t start() {
    static bool started = false;
    const auto &fibers = pengvin::host->fibers;
    if (!started && !(started = fibers.spawn(fibers.ctx, script, 0) != 0)) {
        pengvin::log("the launcher refused to start the script, trying again");
        return 5000;
    }
    return 0;
}

// 0.7 comes with more lines, in Balsero Railyard. Whoever still has the lines of an earlier version gets the new ones once, under
// free numbers, and the one line that had to give way to them. Lines that the player changed or placed stay as they are.
void new_lines(const std::filesystem::path &here, const std::filesystem::path &shipped) {
    namespace fs = std::filesystem;
    constexpr int first = 62, last = 79, changed = 4;
    constexpr uint64_t changed_was = 0x4adb9bddce321ab8ull;
    const fs::path mark = here / "lines-of-0.7.txt";
    std::error_code bad;
    if (fs::exists(mark, bad))
        return;
    const auto read = [](const fs::path &p) {
        std::ifstream f(p, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f), {});
    };
    const auto name = [](int n) { return "my-track-" + std::to_string(n) + ".csv"; };
    const auto put = [&](int n, const std::string &text) {
        const fs::path part = here / "carrying.new";
        std::error_code failed;
        std::ofstream f(part, std::ios::binary);
        f << text;
        f.close();
        if (!f)
            return false;
        fs::rename(part, here / name(n), failed);
        return !failed;
    };
    std::vector<std::string> theirs;
    for (int n = 1; n < 200; ++n)
        if (fs::exists(here / name(n), bad))
            theirs.push_back(read(here / name(n)));
    const auto has = [&](const std::string &text) { return std::find(theirs.begin(), theirs.end(), text) != theirs.end(); };
    uint64_t sum = 0xcbf29ce484222325ull;
    for (const char c : read(here / name(changed)))
        sum = (sum ^ uint8_t(c)) * 0x100000001b3ull;
    int added = 0;
    bool good = true;
    if (const std::string text = read(shipped / name(changed)); sum == changed_was && !text.empty()) {
        for (int n = first; good && n <= last; ++n)
            if (const std::string line = read(shipped / name(n)); !line.empty() && !has(line)) {
                int free_ = n;
                for (int k = 1; fs::exists(here / name(free_), bad) && k < 200; ++k)
                    free_ = k;
                good = !fs::exists(here / name(free_), bad) && put(free_, line);
                added += good;
            }
        good = good && put(changed, text);  // last: while it is the old one, an update that was cut short goes on next time
        logf("track: %d new lines that come with the mod were added%s", added, good ? "" : ", but NOT all");
    }
    if (good)
        std::ofstream(mark) << "The lines that came with 0.7 were looked at.\n";
}

// Own track, the menu and hi-rail were mods of their own while they were being tested. What was saved then is copied once;
// the old files stay as they are. False if that failed.
bool carry_over() {
    namespace fs = std::filesystem;
    const auto &dir = pengvin::host->data_dir;
    std::string own(reinterpret_cast<const char *>(dir.data), dir.len);
    while (own.size() > 1 && own.back() == '/')
        own.pop_back();
    const fs::path here = own, mark = here / "carried-over.txt";
    std::error_code bad;
    if (own.empty())
        return false;
    if (const fs::path from = here.parent_path() / "DepotTest/marked-tracks.csv", to = here / "marked-tracks.csv"; fs::exists(from, bad) && !fs::exists(to, bad)) {
        fs::create_directories(here, bad);
        fs::copy_file(from, to, bad);
    }
    if (fs::exists(mark, bad)) {
        const auto &mod = pengvin::host->mod_dir;
        new_lines(here, fs::path(std::string(reinterpret_cast<const char *>(mod.data), mod.len)) / "track");
        return true;
    }
    fs::create_directories(here, bad);
    int copied = 0;
    const auto copy = [&](const fs::path &from, const fs::path &to) {
        std::error_code failed;
        if (fs::exists(to, failed))
            return true;
        const fs::path part = here / "carrying.new";  // a file is there whole or not at all
        if (!fs::copy_file(from, part, fs::copy_options::overwrite_existing, failed) || failed)
            return false;
        fs::rename(part, to, failed);
        copied += !failed;
        return !failed;
    };
    const auto files_of = [&](const char *mod) {
        std::vector<fs::path> files;
        std::error_code none;
        for (fs::directory_iterator i(here.parent_path() / mod, none), end; !none && i != end; i.increment(none))
            files.push_back(i->path());
        std::sort(files.begin(), files.end());
        return files;
    };
    const auto is_line = [](const std::string &name) { return name.rfind("my-track-", 0) == 0 && name.size() > 4 && name.compare(name.size() - 4, 4, ".csv") == 0; };
    bool good = true;
    int lines = 0;
    for (const fs::path &f : files_of("DepotTest")) {
        const std::string name = f.filename().string();
        if (is_line(name) || name == "removed-cars.csv" || name == "far-cars.csv" || name == "hidden-cars.csv" || name == "track.csv")
            good &= copy(f, here / name);
        lines += is_line(name);
    }
    // A new player starts with the track that comes with the mod. Whoever has placed some keeps to their own.
    if (!lines) {
        const auto &from = pengvin::host->mod_dir;
        std::error_code none;
        for (fs::directory_iterator i(fs::path(std::string(reinterpret_cast<const char *>(from.data), from.len)) / "track", none), end; !none && i != end; i.increment(none)) {
            const std::string name = i->path().filename().string();
            if (is_line(name))
                good &= copy(i->path(), here / name);
        }
    }
    for (const fs::path &f : files_of("HiRail")) {
        const std::string name = f.filename().string();
        if (name == "rails-without-nodes.csv") {
            good &= copy(f, here / name);
        } else if (is_line(name)) {  // saved there when the other mod was missing: under the first free number
            int number = 1;
            while (number < 200 && fs::exists(here / ("my-track-" + std::to_string(number) + ".csv"), bad))
                ++number;
            good &= copy(f, here / ("my-track-" + std::to_string(number) + ".csv"));
        }
    }
    logf("carried over: %d files of track%s", copied, good ? "" : ", but NOT all");
    if (good)
        std::ofstream(mark) << "The files of track were copied here. Delete this file to have missing ones copied again.\n";
    return good;
}

// Whether own track, the menu and hi-rail can run: not next to the test mods, which would do the same work twice.
bool parts_can_run() {
    if (runs("/DepotTest.so") || runs("/HiRail.so")) {
        logf("a test mod is running too, so own track, the train menu and hi-rail are off");
        pengvin::notify("Off The Rails: delete the DepotTest and HiRail folders, they are built in now", 12000);
        return false;
    }
    if (!carry_over()) {
        pengvin::notify("Off The Rails: your saved track could not be copied, so own track is off", 12000);
        return false;
    }
    return true;
}

// What the mod is and its keys, on the left while the train menu is open. Keys that can be changed show as they are set now.
pengvin_action_id_t toggle_key = 0, service_key = 0;
std::string bound(pengvin_action_id_t id, const char *otherwise) { return depot::key_text(id, otherwise); }
void show_controls() {
    const bool pad = depot::on_a_pad();
    const auto fixed = [&](const char *key, const char *buttons) { return pad ? depot::pad_text(buttons) : std::string(key); };
    const std::string menu = bound(depot::key(), "F12");
    ui::controls(std::string("Leonida: Off The Rails ") + version + " beta",
                 {},
                 {{bound(toggle_key, "T"), "Drive a train / hand it back"},
                  {pad ? depot::pad_text("RT") + ", " + depot::pad_text("LT") : "W, S", "Power / brake, then reverse"},
                  {fixed("Space", "RB"), "Emergency brake"},
                  {fixed("G", "LS"), "Whistle or horn"},
                  {"E", pad ? "Next switch, or do it in this menu" : "Change the next switch, or the one next to you"},
                  {fixed("X", "Y+DPadRight"), "Cab at the other end, when stopped"},
                  {bound(coupling::action, "U"), "Uncouple or couple cars"},
                  {bound(hirail::key(), "I"), "Car or truck on / off the rails"},
                  {pad ? "Left stick" : "A, D", "Choose the way on scenery rails"},
                  {bound(freight_job::key, "J"), "Start a freight job, twice to end it"},
                  {pad ? "This menu" : bound(service_key, "O"), "Passenger train out of / in service"},
                  {menu, "Open / close this menu, also to move your seat"}},
                 {"Created by Amelia", "Made with AI assistance"});
}

// A script of its own: the game's calls only work from one, and this runs with and without a train.
void follow_florida(uintptr_t) try {
    do
        florida::follow.tick(flag(cfg_florida), std::min(frame_time, .1), player_ready);
    while (next_frame());
} catch (...) {
    pengvin::log("florida: the script ended with an uncaught C++ exception");
}

// The ranks: read once the folder is there, saved every now and then.
void follow_career() {
    static bool read = false, told = false;
    if (!read) {
        read = true;
        const auto &dir = pengvin::host->data_dir;
        if (dir.len && !career::load(std::string(reinterpret_cast<const char *>(dir.data), dir.len) + "/driver.txt")) {
            logf("career: driver.txt could not be read. It is kept as driver.txt.unreadable");
            pengvin::notify("Off The Rails: your rank could not be read, so you start again. The old file is kept", 12000);
        }
        logf("career: %s", career::standing().c_str());
    }
    const bool on = office::enabled = flag(cfg_career);
    career::pay_by_rank(on);
    if (!career::tick(frame_time, on && flag(cfg_unlocks) && !flag(cfg_sandbox), on ? number(cfg_xp) / 100 : 0) && !std::exchange(told, true))
        logf("career: driver.txt could not be saved");
    if (const std::string text = career::promotion(); !text.empty()) {
        logf("career: %s", text.c_str());
        pengvin::notify(("Off The Rails: " + text).c_str(), 12000);
    }
}

void on_tick(uintptr_t user, uint32_t frame, double dt, bool ready) {
    frame_time = std::isfinite(dt) && dt > 0 ? dt : 0;
    player_ready = ready;
    // Said again every few seconds: the script may start later than this.
    static double say_in = 0;
    static bool said = true;
    end_way();
    const bool stations = flag(cfg_stations);
    if ((say_in -= frame_time) <= 0 || stations != said) {
        say_in = 5;
        said = stations;
        office::show_on_map(stations && flag(cfg_career));
        vise_link::show_stations(stations);
    }
    static bool following = false;
    if (ready && !following)
        following = pengvin::host->fibers.spawn(pengvin::host->fibers.ctx, follow_florida, 0) != 0;
    static std::optional<bool> parts;
    if (ready && !parts)
        parts = parts_can_run();
    if (parts)
        follow_career();
    if (parts && *parts) {
        static bool freight_runs = false;
        const auto &fibers = pengvin::host->fibers;
        if (ready && !freight_runs)
            freight_runs = fibers.spawn(fibers.ctx, freight_job::script, 0) != 0;
        depot::use_signals(flag(cfg_signals));
        depot::play_mode(flag(cfg_sandbox));
        if (const int asked = depot::mode_asked(); asked >= 0)
            pengvin::host->config.set_bool(pengvin::host->config.ctx, cfg_sandbox, asked == 1);
        depot::tick(dt, ready);
        hirail::tick(dt, ready);
        placer::tick(dt, ready);
        static bool told = false;
        if (ready && !told) {
            told = true;
            pengvin::notify(("Off The Rails: " + bound(depot::key(), "F12") + " opens the menu, with the controls").c_str(), 8000);
        }
        if (depot::controls_open())
            show_controls();
    }
    shapes::frame();
    sdk_tick(user, frame, dt, ready);
}

void on_toggle(uintptr_t, pengvin_action_id_t) {
    if (!placer::on())
        toggle_pressed = true;
}
void on_couple(uintptr_t, pengvin_action_id_t) {
    if (!placer::on())
        coupling::pressed = true;
}
void on_service(uintptr_t, pengvin_action_id_t) {
    if (!placer::on())
        service_pressed = true;
}

}  // namespace

// Settings are kept per mod name, as `key = value` lines. What was saved under the old name, for as long as
// nothing has been saved under the new one.
std::vector<std::pair<std::string, std::string>> old_settings() {
    std::vector<std::pair<std::string, std::string>> found;
    const auto &dir = pengvin::host->mod_dir;
    std::string mods(reinterpret_cast<const char *>(dir.data), dir.len);
    while (!mods.empty() && mods.back() == '/')
        mods.pop_back();
    mods.erase(mods.find_last_of('/') + 1);
    if (mods.empty() || std::ifstream(mods + ".pengvin/config/OffTheRails.toml"))
        return found;
    std::ifstream file(mods + ".pengvin/config/TrainDriver.toml");
    for (std::string line; std::getline(file, line);) {
        const size_t is = line.find(" = ");
        if (is != std::string::npos)
            found.push_back({line.substr(0, is), line.substr(is + 3)});
    }
    return found;
}

// ---- a crash of the game's own ----------------------------------------------------------------
// For 1.0.2.1 only. When the game plans the way of a train, it asks at every junction for the way that comes from the point
// before, and uses the answer without checking that there is one. When there is none it crashes, as it did once with 0.6.0.
// This stands in for the missing answer with one that makes the game leave that junction as it is, which it does for others too.

namespace route_guard {

constexpr uint32_t site = 0x3124F45, target = 0x5D7E90;
// From there: the call, then set ^ 1, then the two reasons to leave the junction alone.
constexpr uint8_t expected[] = {0xE8, 0x46, 0x2F, 0x4B, 0xFD, 0x0F, 0xB6, 0x48, 0x12, 0x83, 0xF1, 0x01, 0x8B, 0x4C, 0x88, 0x08,
                                0x41, 0x3B, 0x4C, 0xAF, 0x04, 0x74, 0x06, 0x80, 0x78, 0x13, 0x00, 0x74, 0x1B};
alignas(16) uint8_t no_way[0x18] = {};  // a way that is not to be changed: byte 0x13 is 1
std::atomic<int> caught{0};
std::atomic<uint32_t> route[4];  // the points around the first one: two before it, the junction, and the next
int told = 0;

void after(uintptr_t, pengvin_regs_t *r) {  // on a thread of the game's
    if (r->rax)
        return;
    r->rax = reinterpret_cast<uint64_t>(no_way);
    if (caught.fetch_add(1) == 0) {
        const auto *at = reinterpret_cast<const uint32_t *>(r->r15) + int64_t(r->rbp);  // the game has just read these
        const bool more = int64_t(r->rbp) > 1;
        route[0] = more ? at[-2] : 0, route[1] = at[-1], route[2] = at[0], route[3] = at[1];
    }
}
// Only possible before the game starts.
void begin(const pengvin_host_api_t *host) {
    uint8_t found[sizeof expected];
    no_way[0x13] = 1;
    const uintptr_t at = host->title_base + site;
    if (host->size < offsetof(pengvin_host_api_t, hooks) + sizeof host->hooks || !host->hooks.stage_call || !host->title_base ||
        !host->memory.read(at, found, sizeof found) || memcmp(found, expected, sizeof expected))
        return logf("guard: off, this is another version of the game or launcher");
    const bool ok = host->hooks.stage_call(host->hooks.ctx, at, host->title_base + target, nullptr, after, 0, nullptr, false);
    logf("guard: %s", ok ? "ready" : "the launcher would not take it");
}
void frame() {
    if (const int n = caught; n != told) {
        if (!told)
            logf("guard: the game found no way at junction %08x from %08x (before that %08x, then %08x). It would have crashed here", route[2].load(),
                 route[1].load(), route[0].load(), route[3].load());
        else if (n / 100 != told / 100)
            logf("guard: %d times now", n);
        told = n;
    }
}

}  // namespace route_guard

extern "C" PENGVIN_MOD_EXPORT bool pengvin_mod_entry(const pengvin_host_api_t *host,
                                                     pengvin_mod_callbacks_t *callbacks) {
    if (callbacks && callbacks->size >= sizeof *callbacks)
        callbacks->overlay = overlay;
    if (!pengvin::start_tick(host, callbacks, start))
        return false;
    sdk_tick = callbacks->tick;
    callbacks->tick = [](uintptr_t user, uint32_t frame, double dt, bool player_ready) {
        route_guard::frame();
        on_tick(user, frame, dt, player_ready);
    };
    route_guard::begin(host);

    const auto &config = host->config;
    const auto saved = old_settings();  // read before the first setting is made
    int carried = 0;
    auto old_value = [&](const char *key) {
        for (const auto &[name, value] : saved)
            if (name == key)
                return &value;
        return static_cast<const std::string *>(nullptr);
    };
    auto real_setting = [&](const char *key, const char *label, const char *about, double value,
                            double low, double high, double step) {
        const pengvin_config_id_t id = config.register_float(
            config.ctx, pengvin::utf8(key), pengvin::utf8(label), pengvin::utf8(about), value, low, high, step, nullptr, 0);
        if (const std::string *old = old_value(key)) {
            char *end;
            const double was = strtod(old->c_str(), &end);
            if (end != old->c_str() && was >= low && was <= high && was != value)
                carried += config.set_float(config.ctx, id, was);
        }
        return id;
    };
    auto switch_setting = [&](const char *key, const char *label, const char *about, bool value) {
        const pengvin_config_id_t id = config.register_bool(config.ctx, pengvin::utf8(key), pengvin::utf8(label),
                                                            pengvin::utf8(about), value, nullptr, 0);
        const std::string *old = old_value(key);
        if (old && (*old == "true" || *old == "false") && (*old == "true") != value)
            carried += config.set_bool(config.ctx, id, *old == "true");
        return id;
    };
    cfg_top = real_setting("top_speed", "Top speed (km/h)", "The fastest the train goes.", 160, 40,
                           320, 10);
    cfg_power = real_setting("power", "Power", "How quickly the train picks up speed.", 2, .5, 8, .5);
    cfg_brakes = real_setting("brakes", "Brakes", "How quickly the train slows down.", 4, 1, 12, .5);
    cfg_reach = real_setting("reach", "Reach (metres)", "How close a train must be to take it over.",
                             40, 10, 100, 5);
    cfg_seat = switch_setting("seat", "Sit in the train", "Takes the driver's place, or a passenger seat when no driver is close. Off lets you ride wherever you stand.", true);
    cfg_side = real_setting("seat_side", "Seat: left / right (metres)", "Also in the train menu, on the page Your "
                            "seat.", 0, -2, 2, .05);
    cfg_forward = real_setting("seat_forward", "Seat: back / forward (metres)", "Also in the train menu, on the page "
                               "Your seat.", 0, -15, 15, .1);
    cfg_height = real_setting("seat_height", "Seat: height (metres)", "Also in the train menu, on the page Your "
                              "seat.", 0, -3, 3, .05);
    cfg_turned = switch_setting("seat_turned", "Seat: face the other way", "Also in the train menu, on the page Your seat.", false);
    cfg_job = switch_setting("job", "Paid job", "Pays you for driving and for passengers who get on or off.", true);
    cfg_minute = real_setting("pay_minute", "Pay per minute ($)", "While the train is moving.", 60, 0, 1000, 10);
    cfg_fare = real_setting("pay_passenger", "Pay per passenger ($)", "For each one who gets on, and again when "
                            "they get off.", 15, 0, 500, 5);
    cfg_metric = switch_setting("metric", "Speed in km/h", "Off shows mph.", false);
    cfg_game_seat = switch_setting("game_seat", "Use the game's own driver seat", "Off holds you at the end of the "
                                   "train instead. Also in the train menu, on the page Your seat.", true);
    cfg_hud = switch_setting("hud", "Show speed", "The speed panel while you drive.", true);
    cfg_crossings = switch_setting("crossings", "Stop traffic for the train", "Drivers brake before the track while "
                                   "your train passes.", true);
    cfg_stations = switch_setting("stations", "Show stations on the map", "A train icon at every station.", true);
    cfg_gates = switch_setting("gates", "Close the crossing gates", "The gates of a level crossing come down before your "
                               "train gets there.", true);

    cfg_crowds = switch_setting("crowds", "Busy platforms", "Brings more passengers to a station: many in the city and at "
                                "the airport, a few in the country. Off leaves only the people the game has there.", true);
    cfg_derail = switch_setting("derail", "Derail in fast corners (being tested)", "Takes the train off the rails when it goes "
                                "far too fast through a corner. New, and may freeze the game.", false);
    cfg_bells = real_setting("bells", "Crossing bells (volume)", "How loud the bell of a crossing is. 0 turns it off.", 60, 0, 100, 5);
    cfg_flashers = switch_setting("flashers", "Crossing warning lights", "Two red lights take turns at each closed gate.", true);
    cfg_events = real_setting("events", "Trouble at crossings (%)", "How often a car gets stuck on the track as the "
                              "gates come down at a crossing ahead. 0 turns it off.", 20, 0, 100, 5);
    cfg_reverse = real_setting("reverse_speed", "Top speed in reverse (km/h)", "The fastest the train goes backwards.", 60, 10, 320, 5);
    cfg_marker = switch_setting("marker", "Show where to stop", "An arch over the track where the front of your train should stop: at "
                                "stations, and on a freight run.", true);
    cfg_waiting = switch_setting("waiting_cars", "Cars on side tracks", "Stop near a track for cars, on your own track, and a few cars wait there "
                                 "for you to pick up.", true);
    cfg_way = switch_setting("way", "Show your way on the map", "A row of dots along the track to where your train is heading.", true);
    cfg_signals = switch_setting("signals", "Signals", "Shows the next signal while you drive, and holds the game's trains at the signal bridges "
                                 "and at the ends of your loops while the track ahead is taken.", true);
    cfg_touch = switch_setting("touch", "Couple by touching", "Cars couple by themselves when your train touches them at walking pace. Off "
                               "leaves it to the key.", true);
    cfg_limits = switch_setting("limits", "Speed limits", "Shows the speed limit while you drive, and warns you before a lower one. Well over it, the "
                                "paid job does not pay for the time.", true);
    cfg_dwell = real_setting("station_time", "Time at a station (seconds)", "How long a passenger train has to stand at a station before it may "
                             "leave. It also waits until everyone is on board.", 20, 0, 120, 5);
    cfg_horn = real_setting("horn", "Metro horn (volume)", "How loud the horn of the metro is. 0 turns it off.", 60, 0, 100, 5);
    cfg_rush = switch_setting("rush_hour", "Rush hours", "In the morning many people go from the towns to the city, and in the afternoon back again. Few travel at "
                              "night. Off is the same all day.", true);
    cfg_florida = switch_setting("florida", "Florida time and weather", "The game follows the time and weather in Miami right now, also when you are not on "
                                 "a train. A day then lasts 24 hours. Missions keep their own. Asks aviationweather.gov for the weather, and sends nothing "
                                 "about you.", false);
    cfg_keep = switch_setting("remember_trains", "Remember trains and cars", "With own track on, the trains you spawned and the cars you left somewhere stay "
                              "there, also the next time you play.", true);
    cfg_sandbox = switch_setting("sandbox", "Sandbox mode", "Spawn any train yourself, from the train menu. Off is career mode: trains come with timetables and "
                                 "freight jobs, and trains on a timetable run from the start.", false);
    cfg_career = switch_setting("ranks", "Ranks and driver's office", "XP and ranks for driving, and the office with its icon on the map and the uniforms.", true);
    cfg_unlocks = switch_setting("unlocks", "Unlock trains by rank", "You start with the metro and unlock more trains as you are promoted. Off gives you "
                                 "every train at once. You still earn XP.", true);
    cfg_xp = real_setting("xp_speed", "XP speed (%)", "How fast you earn XP. 200 is twice as fast.", 100, 0, 500, 25);
    cfg_side_jobs = switch_setting("side_jobs", "Jobs for cars on side tracks", "Coupling to cars that wait on a side track gives you a random freight "
                                   "job for them.", true);
    if (carried)
        logf("settings: %d carried over from TrainDriver", carried);

    pengvin_action_desc_t action{};
    action.size = sizeof action;
    action.id = PENGVIN_UTF8_LIT("toggle");
    action.label = PENGVIN_UTF8_LIT("Drive / release train");
    action.description = PENGVIN_UTF8_LIT("Takes over the closest train, or stops it and hands it back.");
    action.default_key = {PENGVIN_VK_T, 0};
    action.consume = true;
    action.default_pad = {PENGVIN_PAD_DPAD_LEFT | PENGVIN_PAD_Y};
    action.callback = on_toggle;
    toggle_key = host->actions.register_action(host->actions.ctx, &action);
    pengvin_action_desc_t couple{};
    couple.size = sizeof couple;
    couple.id = PENGVIN_UTF8_LIT("couple");
    couple.label = PENGVIN_UTF8_LIT("Uncouple / couple locomotive");
    couple.description = PENGVIN_UTF8_LIT("On foot between two cars, or in the cab when the last car is at the cars to pick up.");
    couple.default_key = {'U', 0};
    couple.default_pad = {PENGVIN_PAD_RIGHT_THUMB | PENGVIN_PAD_DPAD_DOWN};
    couple.consume = true;
    couple.callback = on_couple;
    coupling::action = host->actions.register_action(host->actions.ctx, &couple);
    pengvin_action_desc_t freight{};
    freight.size = sizeof freight;
    freight.id = PENGVIN_UTF8_LIT("freight");
    freight.label = PENGVIN_UTF8_LIT("Start / end a freight job");
    freight.description = PENGVIN_UTF8_LIT("The freight service that is offered now, another one each time. Press twice to end it.");
    freight.default_key = {'J', 0};
    freight.default_pad = {PENGVIN_PAD_RIGHT_THUMB | PENGVIN_PAD_DPAD_RIGHT};
    freight.consume = true;
    freight.callback = [](uintptr_t user, pengvin_action_id_t id) {
        if (!placer::on())
            freight_job::on_key(user, id);
    };
    freight_job::key = host->actions.register_action(host->actions.ctx, &freight);
    pengvin_action_desc_t service{};
    service.size = sizeof service;
    service.id = PENGVIN_UTF8_LIT("service");
    service.label = PENGVIN_UTF8_LIT("Out of service");
    service.description = PENGVIN_UTF8_LIT("While you drive a passenger train: everyone gets off at the next station, and you take the train to the depot at Balsero Railyard. Press again to undo.");
    service.default_key = {'O', 0};
    service.consume = true;
    service.callback = on_service;
    service_key = host->actions.register_action(host->actions.ctx, &service);
    depot::attach(host, callbacks);
    hirail::attach(host, callbacks, cfg_metric);
    placer::attach(host, callbacks);
    static void (*sdk_shutdown)(uintptr_t) = callbacks->shutdown;
    callbacks->shutdown = [](uintptr_t user) {
        depot::shutdown();
        placer::shutdown();
        career::save();
        if (sdk_shutdown)
            sdk_shutdown(user);
    };
    vise_link::connect();
    return true;
}
