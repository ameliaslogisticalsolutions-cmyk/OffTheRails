// Looks for the game's signal bridges. Included by main.cpp inside vise_link, before tick(), because only VISE's tick is sure to run in
// a game script that may keep a list. What it finds goes to depot.cpp. A list is always closed in the tick that opened it, so it is never
// in the way of the other searches here, and only a part of it is read each time.
void look_for_bridges(double dt) {
    constexpr uint64_t create_set = 0xCCDFF9A55E50E9F7, destroy_set = 0xEFAB646D8ED43960, item_at = 0xF05489EDD8A5D1D3,
                       entities_near = 0xF9ACE1E1A64A83B4, object_of_item = 0xAFE31A23E7FECC6D, objects = 3;
    constexpr int at_once = 150;
    static double in = 2;
    static int from = 0;
    static bool told = false;
    depot::Spot3 at;
    if ((in -= dt) > 0 || !depot::look_for_signals(at))
        return;
    in = .25;
    uint64_t set = 0, result = 0;
    if (!invoke(create_set, {1}, set) || int32_t(set) <= 0) {
        in = 30;
        return;
    }
    set = uint32_t(set);
    int count = 0;
    if (invoke(entities_near, {xy({at.x, at.y, at.z}), pengvin::cell(at.z), pengvin::cell(150.f), set, objects}, result))
        count = std::clamp(int32_t(result), 0, 6000);
    if (!told)
        logf("rail signals: %d objects within 150 m", count);
    told = true;
    std::vector<depot::Id> found;
    const int to = std::min(count, from + at_once);
    for (int i = from; i < to; ++i) {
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
    from = to;
    if (from >= count)
        from = 0, in = 2;  // all seen: around once more in a moment
    depot::objects_seen(found);
}
