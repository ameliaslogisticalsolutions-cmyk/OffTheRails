// The object placer: a free camera, and objects that stay in the world and are saved with the mod.
#pragma once

#include <pengvin_mod.h>
#include <vise.h>

namespace placer {
void attach(const pengvin_host_api_t *host, pengvin_mod_callbacks_t *callbacks);  // the last one: it goes before what the others do with the mouse and controller
void tick(double dt, bool player_ready);                                          // every frame, before the drawing is handed over
void shutdown();
bool on();                    // while it is, no other key of the mod does anything
void open(const char *why_not);  // asks for it. Or null: it says that, a text that stays, and does not open
void leave();
bool key(uint8_t vk, bool down, uint8_t modifiers);  // before the other parts look at a key
void vise_start(const vise_host_api_v1 *api);        // from the plugin's own start, tick and stop; null: it is gone
void vise_tick();
}  // namespace placer
