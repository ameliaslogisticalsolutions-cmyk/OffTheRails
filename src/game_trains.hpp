// The game's own trains, off while ours run on the timetable. Included by timetable_game.hpp, inside namespace scheduled.
//
// The game makes its trains some 350 m from the player, on the same track as ours and without a look at them. So a line had twice
// its trains, often in pairs, and some came up behind the player at any speed. The game has a switch for all of its trains. Nobody has
// tried here what it does to trains that a mod made, so this watches those: if one goes, the game's trains come back on, and stay on from
// then on. That is remembered in game-trains.txt, also if the game does not survive the switch.
struct GameTrains {
    enum Known { untried, trying, good, bad } known = untried;
    bool read = false, off = false;
    double since = 0, asked = -1e9;
    std::vector<Entity> watched;  // the first car of each of ours, and of the player's
    int lost = 0;
} games;

void write_known(GameTrains::Known k) {
    games.known = k;
    if (FILE *f = fopen(file("game-trains.txt").c_str(), "w")) {
        fputs(k == GameTrains::good ? "good\n" : k == GameTrains::bad ? "bad\n" : k == GameTrains::trying ? "trying\n" : "untried\n", f);
        fclose(f);
    }
}
void switch_games(bool on, const char *why) {
    const bool done = call(SET_RANDOM_TRAINS, {uint64_t(on)});
    logf("game trains: %s, %s%s", on ? "on" : "off", why, done ? "" : ". The call failed");
    games.off = !on, games.since = games.asked = seconds;
}
void games_are_bad(const char *why) {
    switch_games(true, why);
    write_known(GameTrains::bad);
    say("the game's own trains stay on, because switching them off takes ours away too", 9000);
}
// One of ours is gone that the game took.
void game_took_one() {
    if (games.off && games.known == GameTrains::trying && ++games.lost >= 2)
        games_are_bad("two of our new trains went");
}
void mind_game_trains(bool run) {
    if (!games.read) {
        games.read = true;
        char word[16] = {};
        if (FILE *f = fopen(file("game-trains.txt").c_str(), "r")) {
            if (fscanf(f, "%15s", word) != 1)
                word[0] = 0;
            fclose(f);
        }
        // "trying" is from a game that ended within a minute and a half of the switch.
        games.known = !strcmp(word, "good") ? GameTrains::good : !strcmp(word, "bad") || !strcmp(word, "trying") ? GameTrains::bad : GameTrains::untried;
        if (games.known == GameTrains::bad)
            logf("game trains: not switched off, since that went wrong before (%s). Delete game-trains.txt to try again", word);
    }
    if (!run) {
        if (games.off)
            switch_games(true, "the timetable does not run");
        if (games.known == GameTrains::trying)
            write_known(GameTrains::untried);
        return;
    }
    if (games.known == GameTrains::bad)
        return;
    if (!games.off) {
        games.watched.clear(), games.lost = 0;
        for (const Real &r : reals)
            if (!r.going && !r.cars.empty() && exists(r.cars[0]))
                games.watched.push_back(r.cars[0]);
        for (Entity e : used_cars)
            if (exists(e))
                games.watched.push_back(e);
        // The first time not with the player in a train.
        if (games.known != GameTrains::good) {
            if (entity(GET_VEHICLE_PED_IS_USING, {player.a, player.b, 0}))
                return;
            write_known(GameTrains::trying);
        }
        logf("game trains: %zu trains near, %zu cars of ours", rail_signals::trains.size(), games.watched.size());
        return switch_games(false, "ours run on the timetable");
    }
    if (games.known == GameTrains::trying) {
        if (seconds - games.since < 6 && std::any_of(games.watched.begin(), games.watched.end(), [](Entity e) { return !exists(e); }))
            return games_are_bad("a train of ours went with them");
        if (seconds - games.since > 90) {
            write_known(GameTrains::good);
            logf("game trains: they are off and ours are still there. %zu trains near, %zu of them ours", rail_signals::trains.size(), reals.size());
        }
    }
    if (seconds - games.asked > 20)  // a mission or a load may have switched them on
        call(SET_RANDOM_TRAINS, {0}), games.asked = seconds;
}
