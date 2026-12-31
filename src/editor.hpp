// The track editor in the game: aim at a node, pick it or a group, drag, nudge, delete, add, undo, redo, and track packs.
// depot.cpp includes this inside its own namespace, right before run(), and track_edit.hpp at its top.
//
// What it calls of depot.cpp: call, say, logf, coords, exists, file, is_train, in_use, with_branches, remove_line, find_saved,
// line_is_on, line_is_wanted, own_line, held_points, saved, tape, all_on, seconds, menu, ready.
//
//   frame()  every frame, on the fiber. True: lines were taken out to be made anew, so what was known of the track is old
//   key()    first thing in on_key, any thread. True: the key is the editor's
//   draw()   with the rest of the picture
//   rows(), press(), turn()  the page in the train menu, on the fiber
//   nodes()  what to draw in the world, on the fiber
namespace editor {

constexpr uint64_t GET_SCREEN_COORD_FROM_WORLD_COORD = 0x3374F13934AF2850, GET_FINAL_RENDERED_CAM_COORD = 0x13D4BE90ACAD1FDA;
constexpr float aim_reach = 120, drag_reach = 90;

struct Shown {
    Vec3 at;
    uint32_t colour;
    float size;   // 1 is a plain node
    bool joined;  // to the one before it in the list
};
enum Row { EDIT, UNDO_, REDO_, NEAR, SAVE_PACK, PACK, ROWS };

track_edit::Store store;
bool opened = false;
std::atomic<bool> enabled{false}, listens{false}, naming{false};
std::mutex key_lock;
struct Key {
    uint8_t vk;
    bool shift, ctrl;
};
std::vector<Key> pressed_keys;

track_edit::Ref aimed;  // line 0: none
bool dragging = false, help = true;
track_edit::Ref anchor;
float hold_x = .5f, hold_y = .5f;
track_edit::Pos carry;       // how far the selection is moved and not saved yet
double nudged = 0;           // when an arrow moved it last, 0: nothing waits
std::set<int> dirty;         // lines whose track is not what their file says
double dirty_since = 0, told_waiting = 0;
float near_reach = 25;
std::vector<track_edit::Pack> packs;
double packs_at = -1;
size_t pack = 0;
int asks = 0;  // 1: the name of a pack, 2: its author
std::string typed, pack_name;
std::vector<std::string> panel;
float aim_x = -1, aim_y = -1;
std::string typing_line;

bool on() { return enabled; }
Vec3 vec(const track_edit::Pos &p) { return {float(p.x), float(p.y), float(p.z)}; }
track_edit::Pos pos(Vec3 v) { return {v.x, v.y, v.z}; }
// How long the line is that nodes are being placed on, for the row "Place a node".
std::string placed_length() {
    double all = 0;
    for (size_t i = 1; i < tape.points.size(); ++i)
        all += track_edit::step_length(pos(tape.points[i - 1]), pos(tape.points[i]));
    return std::to_string(std::lround(all)) + " m";
}
bool waiting() { return length(vec(carry)) > .0005f; }

void open() {
    if (opened)
        return;
    std::string folder = file("");
    while (folder.size() > 1 && folder.back() == '/')
        folder.pop_back();
    store.open(folder);
    opened = true;
}
void look_at_files() {
    static double next = -1;
    open();
    if (seconds >= next)
        next = seconds + 1, store.reload();
}

// Where a place is in the picture. False outside it.
bool on_screen(Vec3 at, float &x, float &y) {
    alignas(16) float sx[4] = {}, sy[4] = {};
    Cells out;
    if (!call(GET_SCREEN_COORD_FROM_WORLD_COORD, {uint64_t(pengvin::cell(at.x)) | uint64_t(pengvin::cell(at.y)) << 32, pengvin::cell(at.z),
                                                  reinterpret_cast<uint64_t>(sx), reinterpret_cast<uint64_t>(sy)}, out) || !(out[0] & 0xFF))
        return false;
    x = sx[0], y = sy[0];
    return std::isfinite(x) && std::isfinite(y);
}
Vec3 camera(Vec3 otherwise) {
    Cells out;
    if (!call(GET_FINAL_RENDERED_CAM_COORD, {}, out))
        return otherwise;
    const Vec3 at{real(out[0]), real(out[0] >> 32), real(out[1])};
    return length(at - otherwise) < 1000 ? at : otherwise;
}
Vec3 place_of(const track_edit::Ref &r) {
    const track_edit::Node *n = store.node(r);
    return !n ? Vec3{} : vec(store.selected.count(r) ? n->at + carry : n->at);
}

// The node closest to the middle of the picture. Of two that are about as close there, the one closer by.
void aim(Vec3 here) {
    aimed = {}, aim_x = -1;
    const Vec3 eye = camera(here);
    std::vector<std::pair<float, track_edit::Ref>> around;
    for (const auto &[number, l] : store.lines)
        for (size_t i = 0; i < l.nodes.size(); ++i) {
            const track_edit::Pos &p = l.nodes[i].at;
            if (std::fabs(p.x - eye.x) < aim_reach && std::fabs(p.y - eye.y) < aim_reach)
                around.push_back({length(vec(p) - eye), {number, i}});
        }
    const size_t most = std::min<size_t>(around.size(), 300);
    std::partial_sort(around.begin(), around.begin() + long(most), around.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    around.resize(most);
    float best = .06f;
    for (const auto &[far, r] : around) {
        float x, y;
        if (far > aim_reach || !on_screen(place_of(r), x, y))
            continue;
        if (const float off = std::hypot((x - .5f) * 16 / 9, y - .5f) + far * .0001f; off < best)
            best = off, aimed = r, aim_x = x, aim_y = y;
    }
}

bool save_moves() {
    nudged = 0;
    if (!waiting())
        return carry = {}, true;
    const track_edit::Pos by = carry;
    carry = {};
    if (store.move(by))
        return true;
    say(store.error);
    return false;
}

// The selection follows the middle of the picture, at its own height: how the picture of the node held moves with a metre east
// and a metre north says how far it has to go.
void drag(Vec3 here) {
    if (!store.node(anchor) || !store.selected.count(anchor)) {
        dragging = false, carry = {};
        return;
    }
    for (int i = 0; i < 3; ++i) {
        const Vec3 at = place_of(anchor);
        float x, y, ex, ey, nx, ny;
        if (!on_screen(at, x, y) || !on_screen({at.x + .5f, at.y, at.z}, ex, ey) || !on_screen({at.x, at.y + .5f, at.z}, nx, ny))
            return;
        const float a = (ex - x) * 2, b = (nx - x) * 2, c = (ey - y) * 2, d = (ny - y) * 2, all = a * d - b * c;
        if (std::fabs(all) < 1e-7f)
            return;
        const float to_x = hold_x - x, to_y = hold_y - y;
        float east = (d * to_x - b * to_y) / all, north = (a * to_y - c * to_x) / all;
        if (const float far = std::hypot(east, north); far > 2)
            east *= 2 / far, north *= 2 / far;
        if (flat(Vec3{at.x + east, at.y + north, 0} - Vec3{here.x, here.y, 0}) > std::max(drag_reach, flat(at - here)))
            return;
        carry.x += east, carry.y += north;
    }
}

// Up is along the track or straight across it, whichever is more the way one looks.
void nudge(Vec3 here, int right, int up, float by) {
    track_edit::Ref r = store.selected.count(anchor) ? anchor : *store.selected.begin();
    const auto &nodes = store.lines.at(r.line).nodes;
    Vec3 along{0, 1, 0};
    if (nodes.size() > 1) {
        const Vec3 d = vec(nodes[std::min(r.node + 1, nodes.size() - 1)].at) - vec(nodes[r.node ? r.node - 1 : 0].at);
        if (flat(d) > .1f)
            along = {d.x / flat(d), d.y / flat(d), 0};
    }
    const Vec3 look = place_of(r) - camera(here);
    Vec3 ahead = along;
    for (Vec3 way : {Vec3{-along.x, -along.y, 0}, Vec3{along.y, -along.x, 0}, Vec3{-along.y, along.x, 0}})
        if (dot(way, look) > dot(ahead, look))
            ahead = way;
    carry.x += double((ahead.x * float(up) + ahead.y * float(right)) * by);
    carry.y += double((ahead.y * float(up) - ahead.x * float(right)) * by);
    nudged = seconds;
}

void after(bool good, const std::string &what) { say(good ? what : store.error, good ? 3000 : 7000); }
void step_back(bool back) {
    const std::string what = back ? store.can_undo() : store.can_redo();
    const bool good = back ? store.undo() : store.redo();
    after(good, (back ? "undone: " : "done again: ") + what);
}

void type(const Key &k) {
    if (k.vk == PENGVIN_VK_ESCAPE) {
        asks = 0, naming = false;
        return say("no pack was saved", 3000);
    }
    if (k.vk == PENGVIN_VK_BACK && !typed.empty())
        typed.pop_back();
    char c = 0;
    if ((k.vk >= 'A' && k.vk <= 'Z') || (k.vk >= '0' && k.vk <= '9' && !k.shift))
        c = char(k.vk >= 'A' && !k.shift ? k.vk + 32 : k.vk);
    else if (k.vk == PENGVIN_VK_SPACE)
        c = ' ';
    else if (k.vk == PENGVIN_VK_OEM_MINUS)
        c = '-';
    if (c && typed.size() < 40)
        typed += c;
    if (k.vk != PENGVIN_VK_RETURN)
        return;
    if (asks == 1) {
        if (typed.find_first_not_of(" -") == std::string::npos)
            return say("type a name for the pack first", 4000);
        pack_name = typed, asks = 2, typed.clear();
        if (FILE *f = fopen(file("pack-author.txt").c_str(), "r")) {
            char text[48];
            if (fgets(text, sizeof text, f))
                typed = text;
            typed.erase(std::min(typed.find('\n'), typed.size()));
            fclose(f);
        }
        return;
    }
    asks = 0, naming = false;
    std::string saved_as;
    const size_t n = store.selected_lines().size();
    if (!store.save_pack(pack_name, typed, store.selected_lines(), &saved_as))
        return say(store.error);
    if (FILE *f = fopen(file("pack-author.txt").c_str(), "w"))
        fputs(typed.c_str(), f), fclose(f);
    packs_at = -1;
    say(track_edit::count_of(n, "line") + " saved as packs/" + saved_as + " in the mod's data folder. Give that file to others", 15000);
}

void act(const Key &k, Vec3 here, Vec3 rail) {
    const float by = k.shift ? 1 : k.ctrl ? .02f : .1f;
    int right = 0, up = 0, high = 0;
    switch (k.vk) {
    case PENGVIN_VK_LEFT: right = -1; break;
    case PENGVIN_VK_RIGHT: right = 1; break;
    case PENGVIN_VK_UP: up = 1; break;
    case PENGVIN_VK_DOWN: up = -1; break;
    case PENGVIN_VK_PRIOR: high = 1; break;
    case PENGVIN_VK_NEXT: high = -1; break;
    default: break;
    }
    if (right || up || high) {
        if (store.selected.empty())
            return say("pick a node first: aim at it and press Enter", 4000);
        if (high)
            carry.z += double(by) * high, nudged = dragging ? nudged : seconds;
        else if (!dragging)
            nudge(here, right, up, by);
        return;
    }
    if (k.vk == 'H') {
        help = !help;
        return;
    }
    if (dragging) {
        if (k.vk == 'G' || k.vk == PENGVIN_VK_RETURN) {
            dragging = false;
            if (waiting() && save_moves())
                say("moved. Z undoes it", 3000);
        } else if (k.vk == PENGVIN_VK_BACK || k.vk == 'Z') {
            dragging = false, carry = {}, nudged = 0;
            say("back where it was", 3000);
        }
        return;
    }
    if (!save_moves())
        return;
    switch (k.vk) {
    case PENGVIN_VK_RETURN:
        if (!aimed.line)
            return say("no node in the middle of the picture. Look at one, or go closer", 4000);
        store.toggle(aimed);
        if (store.selected.count(aimed))
            anchor = aimed;
        break;
    case PENGVIN_VK_BACK: store.selected.clear(); break;
    case 'B':
        if (!aimed.line || !store.selected.count(anchor))
            return say("pick one node with Enter, then aim at another on the same line and press B", 5000);
        if (!store.select_between(anchor, aimed))
            say(store.error);
        break;
    case 'L':
        if (!aimed.line)
            return say("aim at a node of the line first", 4000);
        store.select_line(aimed.line);
        anchor = aimed;
        break;
    case 'G': {
        float least = 1e9f;
        for (const track_edit::Ref &r : store.selected) {
            float x, y;
            if (length(place_of(r) - here) < drag_reach && on_screen(place_of(r), x, y))
                if (const float off = std::hypot(x - .5f, y - .5f); off < least)
                    least = off, anchor = r, hold_x = x, hold_y = y;
        }
        if (least > 1)
            return say(store.selected.empty() ? "pick a node first: aim at it and press Enter" : "look at one of the picked nodes first", 4000);
        dragging = true;
        break;
    }
    case PENGVIN_VK_DELETE: {
        const size_t n = store.selected.size();
        after(store.erase(), track_edit::count_of(n, "node") + " deleted. Z undoes it");
        break;
    }
    case PENGVIN_VK_INSERT: {
        const bool good = store.add(pos(rail));
        after(good, "done: " + store.can_undo());
        if (good)
            anchor = *store.selected.begin();
        break;
    }
    case 'Z': step_back(true); break;
    case 'Y': step_back(false); break;
    default: break;
    }
}

// A train or a car of the player's stands on it, or on a line that starts from it.
bool blocked(int number, Entity on_track) {
    if (!line_is_on(number))
        return false;
    if (in_use(number, on_track))
        return true;
    const std::vector<int> all = with_branches(number);
    const auto of_it = [&](uint32_t p) {
        const OwnLine *l = p == none ? nullptr : own_line(p);
        return l && std::find(all.begin(), all.end(), l->number) != all.end();
    };
    if (std::any_of(held_points.begin(), held_points.end(), of_it))
        return true;
    // A train of the game's may have come onto it too.
    for (Entity v : vehicles_near())
        if (is_train(v))
            if (const Spot s = closest(coords(v), facing(v)); s.aside < 6 && (of_it(s.back) || of_it(s.front)))
                return true;
    return false;
}
bool rebuild(Entity on_track) {
    for (int n : store.changed)
        dirty.insert(n), dirty_since = seconds;
    store.changed.clear();
    if (dirty.empty() || dragging || waiting() || seconds < dirty_since + 2)
        return false;
    std::vector<int> now;
    for (int n : dirty)
        if (!blocked(n, on_track))
            now.push_back(n);
    if (now.size() < dirty.size()) {
        dirty_since = seconds;
        if (seconds > told_waiting)
            told_waiting = seconds + 60, say("a train is on the track you changed. The change is saved, and the track follows once the train is off it", 9000);
    }
    for (int n : now) {
        dirty.erase(n);
        if (line_is_on(n))
            remove_line(n);
        if (tape.number == n && !tape.points.empty())  // the line that nodes are being placed on
            tape.points = read_nodes(n);
        logf("editor: my-track-%d was changed, %s", n, store.lines.count(n) ? "making its track anew" : "it is gone");
    }
    if (!now.empty())
        find_saved();
    return !now.empty();
}

std::string state_of(int number) {
    if (dirty.count(number))
        return "changed, not track yet";
    if (line_is_on(number))
        return "is track";
    if (!line_is_wanted(number))
        return "own track is off";
    for (const Saved &l : saved)
        if (l.number == number)
            return l.twice ? "lies on other track" : l.reason.empty() ? "joins when you are near" : "not track: " + l.reason;
    return "needs 4 nodes or more";
}
void write_panel() {
    panel.clear();
    if (!enabled)
        return;
    panel.push_back("TRACK EDITOR");
    if (!listens) {
        panel.push_back(menu ? "Close the menu to edit" : "Get out of the train to edit");
        return;
    }
    const auto l = store.lines.find(aimed.line);
    if (l != store.lines.end() && !dragging) {
        panel.push_back("my-track-" + std::to_string(aimed.line) + ", node " + std::to_string(aimed.node + 1) + " of " + std::to_string(l->second.nodes.size()) + ", line " +
                        std::to_string(std::lround(track_edit::length_of(l->second.nodes))) + " m");
        panel.push_back(state_of(aimed.line).substr(0, 60));
    } else {
        panel.push_back(dragging ? "Look around to move the nodes" : "Aim at a node");
        panel.push_back("");
    }
    char text[80];
    const size_t n = store.selected.size();
    if (waiting())
        snprintf(text, sizeof text, "%zu picked, moved %.2f m, height %+.2f m", n, double(std::hypot(carry.x, carry.y)), double(carry.z));
    else
        snprintf(text, sizeof text, "%zu picked on %s, %.0f m", n, track_edit::count_of(store.selected_lines().size(), "line").c_str(), store.selected_length());
    panel.push_back(text);
    if (!help) {
        panel.push_back("H  show the keys");
        return;
    }
    static const char *const keys[] = {"Enter  pick or unpick the node", "B  pick all up to this node", "L  pick the whole line", "Backspace  pick none",
                                       "G  drag, G again to drop", "Arrows  move 0.1 m, Shift 1 m, Ctrl 0.02 m", "Page Up, Page Down  height",
                                       "Delete  delete the picked nodes", "Insert  add a node where you stand", "   with two picked: fill the gap",
                                       "Z  undo     Y  redo", "H  hide this list"};
    static const char *const drag_keys[] = {"G or Enter  drop here", "Backspace  put it back", "Page Up, Page Down  height"};
    if (dragging)
        panel.insert(panel.end(), std::begin(drag_keys), std::end(drag_keys));
    else
        panel.insert(panel.end(), std::begin(keys), std::end(keys));
}

// here: where the player is. rail: where a node goes, the player or what they are in.
bool frame(Vec3 here, Vec3 rail, Entity riding, Entity on_track) {
    if (opened || enabled)
        look_at_files();
    listens = enabled && !menu && !(riding && is_train(riding));
    std::vector<Key> keys;
    {
        std::lock_guard<std::mutex> lock(key_lock);
        keys.swap(pressed_keys);
    }
    if (!keys.empty())  // making track anew takes a moment, so not in the middle of the work
        dirty_since = seconds;
    for (const Key &k : keys)
        if (naming)
            type(k);
        else if (listens)
            act(k, here, rail);
    if (dragging && !listens)
        dragging = false, carry = {}, nudged = 0, say("the nodes are back where they were", 3000);
    if (dragging)
        drag(here);
    else if (waiting() && (!listens || seconds > nudged + .7))
        save_moves();
    if (listens && !dragging) {
        static double next = -1;
        if (seconds >= next)
            next = seconds + .1, aim(here);
    } else {
        aimed = {}, aim_x = -1;
    }
    static double next_text = -1;
    if (seconds >= next_text || !keys.empty())
        next_text = seconds + .2, write_panel();
    typing_line = asks == 1 ? "Name of the pack: " + typed + "_" : asks == 2 ? "Made by (may be empty): " + typed + "_" : std::string();
    return rebuild(on_track);
}

bool key(uint8_t vk, bool down, uint8_t modifiers) {
    static std::mutex own;
    static std::set<uint8_t> took;  // the end of a key goes where its start went
    std::lock_guard<std::mutex> lock(own);
    if (!down)
        return took.erase(vk) > 0;
    if (world::behind)
        return false;
    const bool words = naming && ready;
    if (words ? vk >= PENGVIN_VK_F1 && vk <= PENGVIN_VK_F12 : !(listens && enabled && !menu && ready) || (modifiers & PENGVIN_MOD_ALT))
        return false;
    if (!words) {
        static constexpr uint8_t mine[] = {PENGVIN_VK_RETURN, PENGVIN_VK_BACK, PENGVIN_VK_LEFT, PENGVIN_VK_RIGHT, PENGVIN_VK_UP, PENGVIN_VK_DOWN, PENGVIN_VK_PRIOR,
                                           PENGVIN_VK_NEXT, PENGVIN_VK_DELETE, PENGVIN_VK_INSERT, 'B', 'L', 'G', 'Z', 'Y', 'H'};
        if (!memchr(mine, vk, sizeof mine))
            return false;
    }
    const bool again = !took.insert(vk).second;
    const bool repeats = words ? vk == PENGVIN_VK_BACK : (vk >= PENGVIN_VK_LEFT && vk <= PENGVIN_VK_DOWN) || vk == PENGVIN_VK_PRIOR || vk == PENGVIN_VK_NEXT;
    if (!again || repeats) {
        std::lock_guard<std::mutex> more(key_lock);
        if (pressed_keys.size() < 64)
            pressed_keys.push_back({vk, (modifiers & PENGVIN_MOD_SHIFT) != 0, (modifiers & PENGVIN_MOD_CTRL) != 0});
    }
    return true;
}

void draw() {
    if (naming && !typing_line.empty()) {
        ui::ask(typing_line, "Enter: go on    Esc: stop");
    }
    if (!enabled || menu || panel.empty())
        return;
    ui::list(panel[0], {panel.begin() + 1, panel.end()});
    if (!listens)
        return;
    pengvin::rect(.5f - .006f, .5f - .001f, .012f, .002f, 0xFFFFFFC0);
    pengvin::rect(.5f - .0006f, .5f - .0107f, .0012f, .0214f, 0xFFFFFFC0);
    if (aim_x >= 0)  // a frame around the node that Enter would pick
        for (int side : {-1, 1}) {
            const float a = .009f, b = .016f;
            pengvin::rect(aim_x + float(side) * a - .0007f, aim_y - b, .0014f, 2 * b, 0x40E0FFFF);
            pengvin::rect(aim_x - a, aim_y + float(side) * b - .0012f, 2 * a, .0024f, 0x40E0FFFF);
        }
}

// One file can hold several pieces of track: whether the next one starts here, somewhere else or the other way.
bool jumps(const std::vector<track_edit::Node> &nodes, size_t i) {
    const auto step = [&](size_t k) { return std::array<float, 2>{float(nodes[k].at.x - nodes[k - 1].at.x), float(nodes[k].at.y - nodes[k - 1].at.y)}; };
    const auto d = step(i);
    if (std::hypot(d[0], d[1]) < 12)
        return false;
    const auto turns = [&](std::array<float, 2> o) { return d[0] * o[0] + d[1] * o[1] < .8f * std::hypot(d[0], d[1]) * std::hypot(o[0], o[1]); };
    return (i > 1 && turns(step(i - 1))) || (i + 1 < nodes.size() && turns(step(i + 1)));
}
std::vector<Shown> nodes(Vec3 close_to, float reach) {
    look_at_files();
    std::vector<Shown> all;
    for (const auto &[number, l] : store.lines) {
        bool last = false;
        for (size_t i = 0; i < l.nodes.size(); ++i) {
            const track_edit::Ref r{number, i};
            const Vec3 at = place_of(r);
            const bool in = std::fabs(at.x - close_to.x) < reach && std::fabs(at.y - close_to.y) < reach && length(at - close_to) < reach;
            const bool picked = enabled && store.selected.count(r);
            if (in)
                all.push_back({at, picked ? 0xFF9020FF : enabled && aimed == r ? 0x40E0FFFF : 0xE060E0FF, picked ? 1.5f : 1.f,
                               last && length(at - all.back().at) < 100 && !jumps(l.nodes, i)});
            last = in;
        }
    }
    return all;
}

void look_for_packs() {
    if (seconds >= packs_at)
        open(), packs_at = seconds + 3, packs = store.packs();
    pack = packs.empty() ? 0 : std::min(pack, packs.size() - 1);
}
std::vector<std::string> rows() {
    look_for_packs();
    std::vector<std::string> all(ROWS);
    all[EDIT] = std::string("Edit track: ") + (enabled ? "ON" : "OFF");
    all[UNDO_] = "Undo: " + (store.can_undo().empty() ? "nothing" : store.can_undo());
    all[REDO_] = "Redo: " + (store.can_redo().empty() ? "nothing" : store.can_redo());
    all[NEAR] = "Pick all within < " + std::to_string(int(near_reach)) + " m >";
    all[SAVE_PACK] = "Save the picked lines as a pack (" + std::to_string(store.selected_lines().size()) + ")";
    if (packs.empty())
        all[PACK] = "Track pack: none in the packs folder";
    else {
        const track_edit::Pack &p = packs[pack];
        all[PACK] = "Pack: < " + p.name.substr(0, 22) + " > " + (!p.wrong.empty() ? "cannot be used" : p.on ? "ON" : "OFF");
    }
    return all;
}
void turn(int row, int by) {
    if (row == NEAR)
        near_reach = std::clamp(near_reach * (by > 0 ? 2.f : .5f), 6.25f, 400.f);
    if (row == PACK && !packs.empty())
        pack = size_t((int(pack) + by % int(packs.size()) + int(packs.size())) % int(packs.size()));
}
void press(int row, Vec3 here, Entity on_track) {
    open();
    if (!save_moves())
        return;
    switch (row) {
    case EDIT:
        enabled = !enabled;
        if (enabled)
            store.reload();
        else
            store.selected.clear(), aimed = {};
        say(enabled ? "close this menu and aim at a node. The keys are on the left. Each line is copied to track-backups before its first change" : "track editor off", 9000);
        break;
    case UNDO_: step_back(true); break;
    case REDO_: step_back(false); break;
    case NEAR:
        enabled = true;
        say(track_edit::count_of(store.select_near(pos(here), double(near_reach)), "more node") + " picked", 4000);
        if (!store.selected.empty())
            anchor = *store.selected.begin();
        break;
    case SAVE_PACK:
        if (store.selected.empty())
            return say("pick a node of each line that belongs in the pack first", 7000);
        typed.clear(), asks = 1, naming = true;
        break;
    case PACK: {
        packs_at = -1, look_for_packs();
        if (packs.empty())
            return say("put packs, files that end in .track, in the packs folder of the mod's data folder", 9000);
        const track_edit::Pack p = packs[pack];
        packs_at = -1;
        size_t n = 0;
        if (p.on) {
            for (int number : store.lines_of_pack(p.file))
                if (blocked(number, on_track))
                    return say("a train is on the track of this pack. Drive it off first");
            const bool good = store.pack_off(p.file, &n);
            after(good, p.name + " is off" + (n ? ". You changed " + track_edit::count_of(n, "line") + " of it, so that stays, as your own" : ""));
        } else if (!store.pack_on(p.file, &n)) {
            say(store.error);
        } else {
            say(p.name + (p.author.empty() ? "" : " by " + p.author) + " is on, " + track_edit::count_of(n, "line") +
                    (all_on ? ". They join as you come near" : ". Turn Own track on to use it"), 10000);
        }
        break;
    }
    default: break;
    }
}

}  // namespace editor
