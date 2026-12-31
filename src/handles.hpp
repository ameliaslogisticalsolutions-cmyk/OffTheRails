// The handles that the game gives scripts for objects, people and vehicles. Its list of them has a fixed size, all mods share it, and the game
// stops itself when it is full. A search for what is near a place takes one for everything it finds, so there has to be room for that first.
#pragma once

#include <pengvin_mod.hpp>

#include <cstdint>
#include <cstring>

namespace handles {

struct Room {
    bool known = false;
    uint32_t size = 0, used = 0;
};
inline Room room() {
    constexpr uint8_t code[] = {0x48, 0x8B, 0x0D, 0x67, 0xC9, 0xBB, 0x08};  // where 1.0.2.1 reads the list's address
    static int same = -1;
    const auto read = [](uintptr_t at, void *to, size_t n) { return at >= 0x10000 && pengvin::host->memory.read(at, static_cast<uint8_t *>(to), n); };
    const uintptr_t base = pengvin::host->title_base;
    if (same < 0) {
        uint8_t found[sizeof code];
        same = read(base + 0xD3BB32, found, sizeof found) && !memcmp(found, code, sizeof code);
    }
    Room r;
    uint64_t list = 0;
    uint32_t head[5]{};  // +8: the size of a record, +0xC: how many there are, +0x10: how many are taken
    if (same == 1 && read(base + 0x98F84A0, &list, 8) && read(list, head, sizeof head) && head[2] == 0x20 && head[3] && head[4] <= head[3])
        r.known = true, r.size = head[3], r.used = head[4];
    return r;
}
// One search takes up to 256, and the game and other mods go on taking theirs. Where the list cannot be read, only `small` searches are made.
inline bool enough(bool small = true) {
    const Room r = room();
    if (!r.known)
        return small;
    const uint32_t left = r.size - r.used;
    return left > 600 && left > r.size / 8;
}

}  // namespace handles
