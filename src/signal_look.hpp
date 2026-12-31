// Looks for the game's signal bridges, close to track only: everything a search finds takes one of the game's handles (handles.hpp). Included by
// main.cpp inside vise_link, before tick(), because only VISE's tick is sure to run in a game script that may keep a list. depot.cpp says
// where to look, each place once or twice, and gets what is there. A list is always closed in the tick that opened it, so it is never in
// the way of the other searches here.
void look_for_bridges(double dt) {
    constexpr uint64_t create_set = 0xCCDFF9A55E50E9F7, destroy_set = 0xEFAB646D8ED43960, item_at = 0xF05489EDD8A5D1D3,
                       entities_near = 0xF9ACE1E1A64A83B4, object_of_item = 0xAFE31A23E7FECC6D, objects = 3;
    static double in = 2, log_in = 0;
    static int looks = 0, seen = 0;
    static bool full = false;
    log_in -= dt;
    if (log_in <= 0) {
        log_in = 60;
        if (const handles::Room r = handles::room(); r.known)
            logf("handles: %u of %u taken, %d searches for signals in the last minute found %d objects", r.used, r.size, looks, seen);
        looks = seen = 0;
    }
    if ((in -= dt) > 0)
        return;
    in = .2;
    if (const bool was = std::exchange(full, !handles::enough()); full) {
        const handles::Room r = handles::room();
        if (!was)
            logf("handles: %u of %u taken, so no search for signals now", r.used, r.size);
        in = 5;
        return;
    }
    depot::Spot3 at;
    float reach = 0;
    if (!depot::look_for_signals(at, reach))
        return;
    uint64_t set = 0, result = 0;
    if (!invoke(create_set, {1}, set) || int32_t(set) <= 0) {
        in = 30;
        return;
    }
    set = uint32_t(set);
    int count = 0;
    if (invoke(entities_near, {xy({at.x, at.y, at.z}), pengvin::cell(at.z), pengvin::cell(reach), set, objects}, result))
        count = std::clamp(int32_t(result), 0, 256);
    ++looks, seen += count;
    std::vector<depot::Id> found;
    for (int i = 0; i < count; ++i) {
        uint64_t item = 0;
        vise_native_ctx_v1 call{};
        call.size = sizeof call;
        call.arg_count = 1;
        if (!invoke(item_at, {uint64_t(i), set}, item) || int32_t(item) == 0)
            continue;
        call.args[0] = uint32_t(item);
        if (host->invoke_native(host->ctx, object_of_item, &call) != VISE_OK || call.return_count < 2)
            continue;
        const depot::Id one{call.returns[0], call.returns[1]};
        if (one.a != ~0ull && one.b != ~0ull && (one.a || one.b))
            found.push_back(one);
    }
    invoke(destroy_set, {set}, result);
    depot::objects_seen(found);
}
