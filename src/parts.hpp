// The parts of Off The Rails that live in files of their own. Each runs on a fiber of its own and needs game 1.0.2.1; in
// another version, only that part does nothing.
#pragma once

#include "speed_limits.hpp"

#include <pengvin_mod.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

// Own track, switches, the train menu and the removed rail cars. Its files are in the mod's data folder.
namespace depot {
void attach(const pengvin_host_api_t *host, pengvin_mod_callbacks_t *callbacks);  // from the entry point
void tick(double dt, bool player_ready);                                          // every frame, before the drawing is handed over
void shutdown();
bool menu_open();
// Where a road crosses this line of points (x, y, z each), as far as the game has the roads there loaded.
std::vector<std::array<float, 3>> roads_across(const std::vector<std::array<float, 3>> &line);

// The page "Your seat". The one who holds the player in the seat shows how it is, each frame, and takes what was chosen.
struct SeatView {
    bool own = false;     // the one that can be moved, not the game's
    bool turned = false, metric = false;
    float up = 0, ahead = 0, side = 0;  // metres
};
struct SeatAsk {
    bool swap = false, turn = false, reset = false;
    int up = 0, ahead = 0, side = 0;  // steps
};
void show_seat(const SeatView &);
SeatAsk seat_asked();
// Career or sandbox: the setting, every frame, and what the menu's row asks for: -1 nothing, 0 career, 1 sandbox. Trains can be spawned from
// the menu in sandbox only.
void play_mode(bool sandbox);
int mode_asked();
bool sandbox();
// The sections marked as locomotive track: their number and their points, at the height of the rails.
std::vector<std::pair<int, std::vector<std::array<float, 3>>>> locomotive_tracks();
bool controls_open();  // its page with the keys
pengvin_action_id_t key();  // of the menu
// The menu's row for a passenger train that is out of service. Every frame while the player drives, with what it says; true once
// it is chosen.
bool service_row(const std::string &says);
bool on_a_pad();            // the player last pressed something on a controller, not on the keyboard
// What to press for an action, as it is set now: its buttons for a player on a controller, otherwise its key.
std::string key_text(pengvin_action_id_t id, const char *otherwise);
std::string pad_text(const std::string &buttons);  // the launcher's name for them, such as RS+DPadLeft, as this controller has them

// For the freight job, from its own fiber.
struct Id {
    uint64_t a, b;
};
bool own_track();                       // all of the player's lines are on
std::vector<Id> train_of(Id car);       // every car of its train, in order
// A train of that kind on the track at a place, its locomotive facing the way given. Stands still. Empty if that did not
// work; nothing is left of it then. Takes some seconds.
// With a length, which goes from the middle of the locomotive to the rear end of the train, cars may stand right behind it.
std::vector<Id> make(uint32_t kind, float x, float y, float z, float way_x, float way_y, float length = 0);
bool remove(const std::vector<Id> &cars);  // with whoever is in them. False if some are still there

// For the trains and cars that are kept, from the same fiber.
struct TrainKind {
    uint32_t name = 0;
    std::vector<uint64_t> cars;  // their models
};
std::vector<TrainKind> train_kinds();       // empty until they are known
bool spawned(Id car);                       // from the menu, or made as above
bool deleted(Id car);                       // with the menu
bool take_away(const std::vector<Id> &cars);  // as remove(), and nothing is said about it
bool on_track(float x, float y, float z);   // on track that is there now
bool on_own(float x, float y, float z);     // and it is the player's
Id driven();
// Trains that a driver of the timetable took back from the player: nobody keeps or holds them any more. Each is told once, by its
// first car and where that was, since the car itself may be gone.
struct HandedOver {
    Id car;
    float x, y, z;
};
void hand_over(Id car, float x, float y, float z);
std::vector<HandedOver> handed_over();
// Trains of the timetable with other cars than the game has: main.cpp takes some off, or couples a freight locomotive to them.
// One at a time, and only while coupling works.
struct Shape {
    std::vector<Id> cars;      // of the whole train, from its locomotive
    size_t keep = 0;           // so many of them stay
    bool drop_engine = false;  // and its locomotive goes
    Id engine{0, 0}, first{0, 0};  // instead of all that: this one is coupled to these cars
};
enum class Shaped { nothing, asked, good, bad };
void let_shape(bool yes);            // from main.cpp, whether it can
bool shape_asked(Shape &what);       // true once for each, and then it says how it went
void shape_done(bool good);
bool can_shape();
bool ask_to_shape(const Shape &what);  // false: not now
Shaped shaped();
void shape_seen();
void tell(const std::string &text);         // under the menu too
// The page with the saves. Slot 0 is what was there before the last load.
constexpr int save_slots = 8;
enum class Saves { NOTHING, SAVE, LOAD, CLEAR };
Saves saves_pressed();
int save_slot();
void show_save(const std::string &holds, const std::string &when);  // of that slot
void keeping(bool yes);                     // whether trains are kept: then own track asks for them to be put away first
bool put_away();                            // own track is about to go out. Say so when it is done
void put_away_done();

// For the marker that shows where to stop. A place on the track, and a direction along it.
struct OnTrack {
    float x, y, z, way_x, way_y;
};
// From a place on the track that is known now, `ahead` metres further the way given. False if there is no track.
bool along(OnTrack &p, float ahead);
struct Spot3 {
    float x, y, z;
};
// Where a train at that place goes from there, as the switches are set now. Asked again and again for the one train that is
// driven. Empty if it is on no track that is known.
std::vector<Spot3> route_ahead(const OnTrack &p, float reach);
// Whether track that is known crosses the straight line between two places on the ground.
bool track_between(Spot3 a, Spot3 b);
// Where the front of a train of that length has to be for its middle to be at a stopping place of the game: the next one
// within reach ahead. `p` is the train's rear end and the way it goes, and becomes the place. Gives the metres left to it,
// a little below 0 when just past it, or a very large number if there is none.
float next_stop(OnTrack &p, float train);

// What someone who drives a train wants to know of the track before it.
struct Guide {
    float goal_far = -1;       // metres along the track to the closest of the goals, or -1: no way there is known
    bool goal_behind = false;  // the way there starts the other way
    std::string station;       // the next one on the way as the switches are set, or empty
    float station_far = -1;
    float switch_far = -1;     // the next one that can be changed, or -1
    bool switch_left = false;
    std::string switch_leads;  // where that goes, or empty
    bool switch_wrong = false, switch_free = false;  // not the way to the goal; can be changed now
    float end_far = -1;        // where the track ends, or -1
    float train_far = -1;      // another train that is close ahead, or -1
    int way = 0;               // another number each time the line below is a new one
    std::vector<Spot3> marks;  // places along the way there, for the map
    size_t passed = 0;         // how many of them lie behind
};
// For the train the player is in. Without goals, the way is the one to the next station. `station` names the one at a place, or
// gives null; `goal` is what to call the place of the goals. While this is asked for, E changes that switch.
Guide guide(const std::vector<Spot3> &goals, const std::string &goal, const std::function<const char *(float x, float y)> &station);

// The speed limit for the train the player is in, and a lower one ahead. Call it after guide(), which looks at the track.
speed_limits::Now speed_limit(bool metric, float speed, float brakes);

// Signals. The next one for the train that main.cpp says is driven.
struct NextSignal {
    float far = -1;      // metres to where to stop, or -1 for none
    int aspect = 0;      // 0 clear, 1 caution, 2 stop
    std::string says;    // instead of the usual words, or empty
    std::string advice;  // for the warning line, or empty
    bool urgent = false; // the advice is about a stop
};
NextSignal next_signal(bool metric);
void use_signals(bool yes);                         // the setting. Without them no train is held and there is no next signal
bool look_for_signals(Spot3 &from, float &reach);    // from VISE's tick: the next place by the track to look for bridges, if there is one
void driving(Id lead);                              // every frame while the player drives, and {0, 0} once at the end
void objects_seen(const std::vector<Id> &some);     // from VISE's tick, to look for signal bridges in
bool look_for_vehicles(Spot3 &at, float &reach);    // the same for a locomotive that was made far from the player. vehicles_seen() always follows
void vehicles_seen(const std::vector<Id> &some);
}  // namespace depot

// Road vehicles on rails.
namespace hirail {
void attach(const pengvin_host_api_t *host, pengvin_mod_callbacks_t *callbacks, pengvin_config_id_t metric);
void tick(double dt, bool player_ready);
pengvin_action_id_t key();  // to go on and off the rails
}  // namespace hirail
