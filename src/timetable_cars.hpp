// The cars of the timetable's trains: which ones a train gets, and how it is put together if the game has none like it. Then the
// closest longer one of the game is made, its last cars are taken off, and if a freight locomotive is to pull it, the two
// locomotives change places. Included by timetable_game.hpp, inside namespace scheduled. Never waits either: uncoupling and
// coupling are done by main.cpp on another fiber, and asked for here.

constexpr uint64_t freight_engine = 0x9C1EF98E53D915CF;
bool shaping_broken = false;  // a step did not work, so all trains are as the game has them from now on
bool engines_broken = false;  // the same, but only for freight locomotives: trains still get more or fewer cars

const Kind *kind_named(uint32_t name) {
    const auto k = std::find_if(kinds.begin(), kinds.end(), [&](const Kind &o) { return o.name == name; });
    return k == kinds.end() ? nullptr : &*k;
}
// The game's shortest train of a line's own locomotive and cars that has at least so many of them.
const Kind *longer_kind(const timetable::Line &l, int cars) {
    const Kind *const usual = kind_named(l.kind.name), *best = nullptr;
    if (!usual || int(usual->cars.size()) == cars || usual->cars.size() < 2)
        return usual;
    for (const Kind &k : kinds)
        if (int(k.cars.size()) >= cars && (!best || k.cars.size() < best->cars.size()) && k.cars[0] == usual->cars[0] &&
            std::all_of(k.cars.begin() + 1, k.cars.end(), [&](uint64_t m) { return m == usual->cars[1]; }))
            best = &k;
    return best;
}
const Kind *engine_kind() {
    const auto k = std::find_if(kinds.begin(), kinds.end(), [](const Kind &o) { return o.cars.size() == 1 && o.cars[0] == freight_engine; });
    return k == kinds.end() ? nullptr : &*k;
}
uint32_t made_of(const timetable::Train &t) {
    const timetable::Line &l = fleet.line_of(t);
    const Kind *const k = longer_kind(l, l.kind.cars);
    return k ? k->name : l.kind.name;
}
// Metres of cars that come with it and are taken off again.
float extra(const timetable::Train &t) {
    const timetable::Line &l = fleet.line_of(t);
    const Kind *const k = longer_kind(l, l.kind.cars);
    return k ? float(int(k->cars.size()) - l.kind.cars) * l.kind.car : 0;
}
void usual_cars(timetable::Train &t) { fleet.give_cars(t, 0, false); }
// On a depot track those cars must not reach past a switch, or the end of the track.
bool room_for_extra(const timetable::Train &t) {
    const float more = extra(t);
    if (t.mode != timetable::Mode::waits || more <= 0)
        return true;
    const timetable::Line &l = fleet.line_of(t);
    if (l.backs)
        return false;
    const float tail = t.spot.s - l.train();
    for (float s = tail - more - 10; s < tail + 5; s += 1.5f) {
        if (s < 0)
            return false;
        const timetable::Place p = l.place(t.spot.leg, s);
        if (junctions.count(p.back) || junctions.count(p.front) || join_at(p.back) || join_at(p.front))
            return false;
    }
    return true;
}

// Which cars a train gets. More than half are the usual ones, a locomotive with three cars. The others have what the player may
// drive at their rank, long ones less often.
std::pair<int, bool> deal(const timetable::Train &t) {
#if __has_include("duty.hpp")
    static uint64_t state = uint64_t(std::chrono::steady_clock::now().time_since_epoch().count()) | 1;
    const auto roll = [] {  // from 0 up to 1
        state ^= state << 13, state ^= state >> 7, state ^= state << 17;
        return float(state >> 40) / float(1 << 24);
    };
    const timetable::Line &l = fleet.lines[size_t(t.line)];
    const Kind *const usual = kind_named(l.kind.name);
    if (!usual || usual->cars.size() < 2 || !depot::can_shape() || shaping_broken || roll() < .55f)
        return {0, false};
    const bool freight = !engines_broken && engine_kind() && career::allowed(career::rank_to_get(0, freight_engine, 3)) && roll() < .4f;
    std::vector<std::pair<int, float>> choices;
    float all = 0;
    // The first two of a line are never too long for the receiving track.
    for (int cars = 3; cars <= (t.number < 2 ? 7 : 14); ++cars)
        if ((cars != l.kind.cars || freight) && longer_kind(l, cars) && career::allowed(career::rank_to_get(0, freight ? freight_engine : usual->cars[0], size_t(cars))))
            choices.push_back({cars, 1.f / float(cars)}), all += choices.back().second;
    float at = roll() * all;
    for (const auto &[cars, weight] : choices)
        if ((at -= weight) <= 0)
            return {cars, freight};
    return {0, false};
#else
    (void)t;
    return {0, false};
#endif
}
// "AMLOCO locomotive, 3 cars"
std::string cars_text(const timetable::Line &l, int cars, bool freight) {
    const int all = cars ? cars : l.kind.cars;
    if (l.type != timetable::Type::main)
        return std::string(l.type == timetable::Type::metro ? "Metro" : "Metro Mover") + ", " + std::to_string(all) + " cars";
    return std::string(freight ? "Freight locomotive, " : "AMLOCO locomotive, ") + std::to_string(all - 1) + (freight ? " passenger cars" : " cars");
}

// ---- putting one together

// All trains are the game's own from now on. The one that it did not work with goes, and comes again with the usual cars.
void send_away(Real &r, const char *why);
void shaping_failed(const char *why) {
    logf("timetable: the cars could not be changed: %s. All trains get the usual ones from now on", why);
    shaping_broken = true;
    for (Real &r : reals)
        if (r.train >= 0 && !r.going && r.shaping != Real::ready)
            send_away(r, "it is not complete");
    for (timetable::Train &t : fleet.trains)
        if ((t.cars || t.freight) && !t.real && t.mode != timetable::Mode::player)
            usual_cars(t);
}
// It did not work with a freight locomotive. Trains with more or fewer cars go on.
void engines_failed(const char *why) {
    logf("timetable: no freight locomotive for a train: %s. All trains get an AMLOCO from now on", why);
    engines_broken = true;
    for (Real &r : reals)
        if (r.train >= 0 && !r.going && r.shaping != Real::ready && fleet.trains[size_t(r.train)].freight)
            send_away(r, "it is not complete");
    for (timetable::Train &t : fleet.trains)
        if (t.freight && !t.real && t.mode != timetable::Mode::player)
            fleet.give_cars(t, t.cars, false);
}
uint64_t model_here(Entity e) {
    Cells model;
    return call(GET_ENTITY_MODEL, {e.a, e.b}, model) ? model[0] : 0;
}
float model_length(uint64_t model) {
    alignas(16) float low[4] = {}, high[4] = {};
    if (!call(GET_MODEL_DIMENSIONS, {model, reinterpret_cast<uint64_t>(low), reinterpret_cast<uint64_t>(high)}) || !(high[1] - low[1] > 5 && high[1] - low[1] < 40))
        return 0;
    return high[1] - low[1];
}
void stand(Entity e) {
    if (!exists(e))
        return;
    call(SET_TRAIN_CRUISE_SPEED, {e.a, e.b, 0});
    call(SET_TRAIN_SPEED, {e.a, e.b, 0});
}
void next_step(Real &r, Real::Shaping to) { r.shaping = to, r.shaped_since = seconds; }
void shape(Real &r, timetable::Train &t) {
    const timetable::Line &l = fleet.line_of(t);
    r.asked = 0;
    if (r.cars.size() < 2 || !exists(r.cars[1]))
        return send_away(r, "the game took it away");
    for (size_t i = 0; i < std::min<size_t>(2, r.cars.size()); ++i)  // the locomotive, and its cars once they are on their own
        stand(r.cars[i]);
    stand(r.engine);
    // The timetable waits for it.
    const Vec3 at = coords(r.cars[1]);
    if (float s = 0; l.find(t.spot.leg, {at.x, at.y, at.z}, t.spot.s - l.train() / 2, 400, s))
        r.s = r.was = s + (r.turned ? l.train() - l.kind.car * 1.5f : l.kind.car * 1.5f), fleet.follow(t, r.s);
    const auto id = [](Entity e) { return depot::Id{e.a, e.b}; };
    if (r.shaping == Real::cut) {
        const size_t keep = size_t(l.kind.cars);
        if (!r.shaped_since) {
            if (seconds - r.since < 1)
                return;  // it has just come
            depot::Shape s;
            for (Entity e : r.cars)
                s.cars.push_back(id(e));
            s.keep = keep, s.drop_engine = t.freight;
            if (depot::ask_to_shape(s))
                r.shaped_since = seconds;
            else if (seconds - r.since > 30)
                shaping_failed("nobody uncouples cars");
            return;
        }
        const depot::Shaped now = depot::shaped();
        if (now == depot::Shaped::bad || seconds - r.shaped_since > 25)
            return shaping_failed("taking cars off did not work");
        if (now != depot::Shaped::good)
            return;
        depot::shape_seen();
        r.cars.resize(std::min(keep, r.cars.size()));
        if (t.freight)
            return next_step(r, Real::wants_engine);
        next_step(r, Real::ready);
        r.sign = 0;
        return logf("timetable: %s has %zu cars now", t.id.c_str(), r.cars.size());
    }
    if (r.shaping != Real::coupling && seconds - r.shaped_since > 40)
        return engines_failed("no freight locomotive came");
    if (r.shaping == Real::wants_engine) {
        const Kind *const k = engine_kind();
        if (making.step != Making::nothing || !k)
            return;
        making = {}, making.step = Making::models, making.engine = true, making.train = r.train, making.since = seconds;
        making.need = k->cars;
        call(REQUEST_MODEL, {freight_engine});
        return next_step(r, Real::engine_comes);
    }
    if (r.shaping == Real::engine_comes && r.engine && !r.engine_to_own) {
        depot::Shape s;
        s.engine = id(r.engine), s.first = id(r.cars[1]);
        if (depot::ask_to_shape(s))
            next_step(r, Real::coupling);
        return;
    }
    if (r.shaping != Real::coupling) {
        if (r.engine_to_own && seconds > r.engine_to_own) {  // made on the game's own track, as the train was
            Spot to;
            const timetable::Place &p = r.place;
            to.back = r.turned ? p.front : p.back, to.front = r.turned ? p.back : p.front;
            to.at = {p.at.x, p.at.y, p.at.z}, to.way = r.turned ? Vec3{-p.way_x, -p.way_y, 0} : Vec3{p.way_x, p.way_y, 0}, to.aside = 0;
            r.engine_to_own = 0;
            if (!to_own_track(r.engine, to))
                engines_failed("the freight locomotive could not be put on your own track");
        }
        return;
    }
    const depot::Shaped now = depot::shaped();
    if (now == depot::Shaped::bad || seconds - r.shaped_since > 25)
        return engines_failed("the freight locomotive could not be coupled");
    if (now != depot::Shaped::good)
        return;
    depot::shape_seen();
    r.cars[0] = r.engine, r.engine = {};
    next_step(r, Real::ready);
    r.sign = 0;
    logf("timetable: %s has a freight locomotive and %zu cars now", t.id.c_str(), r.cars.size() - 1);
}
// Its model is there now. Right before the first car, with half a metre between them.
void ask_game(const train_state::State &st, const timetable::Place &first, bool turned);
void give_up(const char *why);
bool looked(std::vector<Entity> &engines) {
    if (!look.take(engines))
        return false;
    engines.erase(std::remove_if(engines.begin(), engines.end(), [](Entity e) { return !exists(e) || model_here(e) != freight_engine; }), engines.end());
    return true;
}
// On own track the game puts it on the closest track that it knows itself, which can be further away.
float engine_reach(const timetable::Place &to) { return is_own(to.back) || is_own(to.front) ? 300.f : 60.f; }
void engine_came(Entity e);
void look_for_engine() {
    if (std::vector<Entity> engines; looked(engines))
        for (Entity e : engines)
            if (!among(making.engines_before, e) && !is_ours(e) && !among(used_cars, e) && consist_of(e).cars.size() < 2)
                return engine_came(e);
    if (seconds - making.since > 15)
        return give_up("no locomotive came");
    if (!look.open() && seconds > making.look_in)
        making.look_in = seconds + .5, look.ask(making.at, making.own ? 300.f : 60.f);
}
void ask_for_engine() {
    const auto r = std::find_if(reals.begin(), reals.end(), [](const Real &o) { return o.train == making.train && !o.going; });
    if (r == reals.end() || r->shaping != Real::engine_comes || r->cars.size() < 2 || !exists(r->cars[1]))
        return void(making = {});
    const timetable::Train &t = fleet.trains[size_t(r->train)];
    const timetable::Line &l = fleet.line_of(t);
    timetable::Place &to = r->place;
    const float engine = model_length(freight_engine), car = model_length(model_here(r->cars[1]));
    const Vec3 at = coords(r->cars[1]);
    float s = 0;
    if (!engine || !car || !l.find(t.spot.leg, {at.x, at.y, at.z}, t.spot.s - l.train() / 2, 400, s))
        return give_up("its place is not known");
    const float gap = (engine + car) / 2 + .5f;
    s += r->turned ? -gap : gap;
    if (!l.ring && (s < engine / 2 || s > l.legs[size_t(t.spot.leg)].length()))
        return give_up("there is no track for it");
    to = l.place(t.spot.leg, s);
    // First what stands there already, to know the new one from it.
    if (!making.look_in)
        return making.look_in = making.since = seconds, look.ask({to.at.x, to.at.y, to.at.z}, engine_reach(to));
    if (!looked(making.engines_before)) {
        if (seconds - making.since > 10)
            give_up("its place could not be looked at");
        return;
    }
    owner = find_owner();
    if (!owner.at)
        return give_up("none of the game's scripts can own a train");
    train_state::State st;
    st.kind = engine_kind()->name, st.x = to.at.x, st.y = to.at.y, st.z = to.at.z;
    st.way_x = r->turned ? -to.way_x : to.way_x, st.way_y = r->turned ? -to.way_y : to.way_y;
    logf("timetable: a freight locomotive for %s, %.1f m before its first car at %.1f %.1f. Asking the game ...", t.id.c_str(), double(gap), double(st.x), double(st.y));
    ask_game(st, to, r->turned);
}
void engine_came(Entity e) {
    const bool own = making.own;
    const int train = making.train;
    making = {}, tried_at = seconds;
    for (Real &r : reals)
        if (r.train == train && !r.going) {
            r.engine = e, r.engine_to_own = own ? seconds + .4 : 0;
            call(SET_TRAIN_STOPS_FOR_STATIONS, {e.a, e.b, 0});
            return stand(e);
        }
    // Its train went meanwhile.
    alignas(16) uint64_t reference[2] = {e.a, e.b};
    call(DELETE_VEHICLE, {reinterpret_cast<uint64_t>(reference)});
}
