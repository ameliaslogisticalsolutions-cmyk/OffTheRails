// The bell of the crossings whose gates this train closes. The game gives them none for it, so it is made here. Each stroke
// is a sound of its own in the launcher's stereo mixer, placed as the camera hears it: to its left or right, softer behind
// it and with distance. Strokes ring out by themselves, so nothing goes on sounding if the game stops calling the mod.

// Whether the game is paused. The launcher goes on calling the mod in the pause menu, so this has to be asked.
struct Pause {
    // 0 in play, 1 in the pause menu or on the phone, 2 while loading. For title 1.0.2.1.
    static constexpr uint32_t state_at = 0x7446278;
    static constexpr uint64_t GET_GAME_TIMER = 0x582C0998B0981713;

    bool on = false;
    bool stands = false;       // on, by the clock alone: true in the menus, not for a state that the game plays on in, as it may with the phone
    const char *who = "bell";  // for the log

    bool step(float dt) {
        uint8_t state = 0;
        const bool known = pengvin::host->memory.read(pengvin::host->title_base + state_at, &state, 1) && state <= 2;
        in_play |= known && state == 0;  // in another version this may be anything: only a place that said 0 counts
        Cells out;
        if (call(GET_GAME_TIMER, {}, out)) {
            const uint32_t now = uint32_t(out[0]);
            still = now == timer ? still + dt : 0;
            runs |= timer && now != timer;
            timer = now;
        }
        const bool by_state = in_play && known && state, by_timer = runs && still > .1f;
        stands = runs ? by_timer : by_state;  // a clock that was never seen to run says nothing
        const bool was = std::exchange(on, by_state || by_timer);
        if (on != was)
            logf("%s: the game is %s (state %d, its clock %s)", who, on ? "paused" : "in play again", state, by_timer ? "stands" : "runs");
        return on;
    }

private:
    bool in_play = false, runs = false;
    uint32_t timer = 0;
    float still = 0;
};

struct CrossingBell {
    static constexpr uint64_t GET_FINAL_RENDERED_CAM_ROT = 0x7A22D9359FD97A42;
    static constexpr uint32_t rate = 44100;
    static constexpr float reach = 120;      // how far it carries, in metres
    static constexpr float every = 1.f / 3;  // seconds between two strokes
    static constexpr float same = 30;        // gates this close to each other are one crossing, with one bell
    static constexpr size_t most = 3;        // crossings that are heard at once

    struct Ear { Vec3 at; float heading; };
    struct Heard { float x, y, z, gain; };  // a place one away from the ear (right, forward, up), and how loud

    // The mixer silences the far ear for a sound right beside the listener. In the open both ears hear it, so the place is
    // lifted: to one side the far ear still gets about a quarter. It comes to the middle as the crossing passes the camera.
    static Heard hear(const Ear &ear, Vec3 at) {
        const Vec3 d = turned(at - ear.at, -ear.heading);
        const float far = length(d), flat = std::max(.01f, std::hypot(d.x, d.y));
        const float aside = .75f * std::min(1.f, flat / 12);
        return {d.x / flat * aside, d.y / flat * aside, std::sqrt(1 - aside * aside),
                far < reach ? 20 / (20 + far) * (1 - far / reach) : 0};
    }

    static const std::vector<float> &stroke() {
        static const std::vector<float> sound = [] {
            std::vector<float> out(rate);
            constexpr struct { float pitch, loud, fade; } parts[] = {
                {880, .30f, 5}, {1396, .24f, 7}, {2093, .20f, 9}, {2790, .12f, 13}, {4310, .08f, 22}};
            for (size_t i = 0; i < out.size(); ++i) {
                const float t = float(i) / rate;
                float v = 0;
                for (const auto &part : parts)
                    v += part.loud * std::exp(-part.fade * t) * std::sin(6.2831853f * part.pitch * t);
                out[i] = v * std::min(1.f, t * 1000) * std::min(1.f, (1 - t) * 20) * .85f;
            }
            return out;
        }();
        return sound;
    }

    // `gates` are the places of the closing gates, `volume` is 0 to 1.
    void step(const std::vector<Vec3> &gates, Entity player, float volume, float dt) {
        const auto &audio = pengvin::host->audio;
        if (silent || !audio.spatial_set_listener || !audio.spatial_play_at || !audio.spatial_move_voice ||
            !audio.spatial_set_volume || !audio.spatial_stop_voice)
            return;
        if (pause.step(dt) || gates.empty() || volume <= 0)
            return hush();
        Cells at, turn;
        const bool camera = call(GET_FINAL_RENDERED_CAM_COORD, {}, at) && call(GET_FINAL_RENDERED_CAM_ROT, {2}, turn) &&
                            std::isfinite(real(turn[1]));
        const Ear ear = camera ? Ear{vec(at), real(turn[1])} : Ear{coords(player), heading(player)};

        // What still sounds, from where the camera is now.
        for (size_t i = 0; i < strokes.size();) {
            Stroke &s = strokes[i];
            const Heard h = hear(ear, s.at);
            if ((s.left -= dt) <= 0 || !audio.spatial_move_voice(audio.ctx, s.voice, h.x, h.y, h.z)) {
                s = strokes.back();
                strokes.pop_back();
                continue;
            }
            audio.spatial_set_volume(audio.ctx, s.voice, h.gain * volume);
            ++i;
        }

        if ((due -= dt) > 0)
            return;
        due = std::max(0.f, due + every);
        std::vector<Vec3> crossings = middles(gates);
        std::sort(crossings.begin(), crossings.end(), [&](Vec3 a, Vec3 b) { return length(a - ear.at) < length(b - ear.at); });
        if (crossings.size() > most)
            crossings.resize(most);
        for (const Vec3 &where : crossings) {
            const Heard h = hear(ear, where);
            if (h.gain <= 0)
                continue;
            if (!ringing) {
                audio.spatial_set_listener(audio.ctx, 0, 0, 0, 0);  // the places given are already the camera's
                logf("bell: it rings, %.0f m away, %s", length(where - ear.at), camera ? "heard from the camera" : "heard from the player");
            }
            const uint32_t voice = audio.spatial_play_at(audio.ctx, stroke().data(), stroke().size(), rate, 1, h.x, h.y, h.z,
                                                         2, 3, h.gain * volume);
            if (!voice) {
                if (!ringing) {
                    logf("bell: the launcher does not play it");
                    silent = true;
                }
                return;
            }
            ringing = true;
            strokes.push_back({voice, where, 1});
        }
    }

    void hush() {
        const auto &audio = pengvin::host->audio;
        for (const Stroke &s : strokes)
            audio.spatial_stop_voice(audio.ctx, s.voice);
        strokes.clear();
        ringing = false;
        due = 0;
    }

private:
    struct Stroke { uint32_t voice; Vec3 at; float left; };
    std::vector<Stroke> strokes;
    Pause pause;
    float due = 0;
    bool ringing = false, silent = false;

    // The middle of the gates of each crossing.
    static std::vector<Vec3> middles(const std::vector<Vec3> &gates) {
        struct Group { Vec3 first, sum; float count; };
        std::vector<Group> groups;
        for (const Vec3 &gate : gates) {
            const auto near = std::find_if(groups.begin(), groups.end(), [&](const Group &g) { return length(g.first - gate) < same; });
            if (near == groups.end()) {
                groups.push_back({gate, gate, 1});
            } else {
                near->sum = near->sum + gate;
                ++near->count;
            }
        }
        std::vector<Vec3> out;
        for (const Group &g : groups)
            out.push_back({g.sum.x / g.count, g.sum.y / g.count, g.sum.z / g.count + 3});  // it hangs on the pole
        return out;
    }
};
