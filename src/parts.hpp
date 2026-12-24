// The parts of Off The Rails that live in files of their own. Each runs on a fiber of its own and needs game 1.0.2.1; in
// another version, only that part does nothing.
#pragma once

#include <pengvin_mod.h>

#include <functional>
#include <string>
#include <string>
#include <vector>

// Own track, switches, the train menu and the removed rail cars. Its files are in the mod's data folder.
namespace depot {
void attach(const pengvin_host_api_t *host, pengvin_mod_callbacks_t *callbacks);  // from the entry point
void tick(double dt, bool player_ready);                                          // every frame, before the drawing is handed over
void shutdown();
bool menu_open();
bool controls_open();  // its page with the keys
pengvin_action_id_t key();  // of the menu

// For the freight job, from its own fiber.
struct Id {
    uint64_t a, b;
};
bool own_track();                       // all of the player's lines are on
std::vector<Id> train_of(Id car);       // every car of its train, in order
// A train of that kind on the track at a place, its locomotive facing the way given. Stands still. Empty if that did not
// work; nothing is left of it then. Takes some seconds.
std::vector<Id> make(uint32_t kind, float x, float y, float z, float way_x, float way_y);
bool remove(const std::vector<Id> &cars);  // with whoever is in them. False if some are still there

// For the marker that shows where to stop. A place on the track, and a direction along it.
struct OnTrack {
    float x, y, z, way_x, way_y;
};
// From a place on the track that is known now, `ahead` metres further the way given. False if there is no track.
bool along(OnTrack &p, float ahead);
// Where the front of a train of that length has to be for its middle to be at a stopping place of the game: the next one
// within reach ahead. `p` is the train's rear end and the way it goes, and becomes the place. Gives the metres left to it,
// a little below 0 when just past it, or a very large number if there is none.
float next_stop(OnTrack &p, float train);

// What someone who drives a train wants to know of the track before it.
struct Spot3 {
    float x, y, z;
};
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
bool look_for_signals(Spot3 &from);                  // from VISE's tick: whether to look for bridges, and around where
void driving(Id lead);                              // every frame while the player drives, and {0, 0} once at the end
void objects_seen(const std::vector<Id> &some);     // from VISE's tick, to look for signal bridges in
}  // namespace depot

// Road vehicles on rails.
namespace hirail {
void attach(const pengvin_host_api_t *host, pengvin_mod_callbacks_t *callbacks, pengvin_config_id_t metric);
void tick(double dt, bool player_ready);
pengvin_action_id_t key();  // to go on and off the rails
}  // namespace hirail
