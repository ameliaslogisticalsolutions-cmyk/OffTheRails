// Checks ui.hpp outside the game: what it asks the launcher to draw stays in its place, for ordinary and for odd values.
// c++ -std=c++17 -I.. -I<sdk>/pengvin-mod/include -I<sdk>/sdk/include ui_test.cpp -o ui_test && ./ui_test
#include "ui.hpp"

#include <chrono>
#include <map>

static int failed = 0, checks = 0;
#define CHECK(what) (++checks, (what) ? void() : (++failed, void(printf("line %d: %s\n", __LINE__, #what))))
using Shapes = std::vector<pengvin::detail::shape>;
static Shapes take() {  // the rectangles, the text, and the smooth shapes as the box they fill
    Shapes s;
    s.swap(pengvin::detail::pending);
    for (const auto &p : shapes::pending)
        s.push_back({p.x, p.y, p.w, p.h, p.rgba, 0, false, {}});
    shapes::pending.clear();
    return s;
}
static bool clear_of(const Shapes &all, float l, float t, float r, float b);
struct Box { float l, t, r, b; };
static Box box(const pengvin::detail::shape &s) {
    if (!s.is_text)
        return {s.x, s.y, s.x + s.w, s.y + s.h};
    const float w = ui::width(s.text, s.h), l = s.x - w * float(s.align) / 2;
    return {l, s.y, l + w, s.y + s.h};
}
static bool inside(const Shapes &all, Box o) {
    for (const auto &s : all) {
        const Box b = box(s);
        if (!(b.l >= o.l - 1e-4f && b.t >= o.t - 1e-4f && b.r <= o.r + 1e-4f && b.b <= o.b + 1e-4f)) {
            printf("  outside: '%s' %.4f %.4f %.4f %.4f\n", s.text.c_str(), double(b.l), double(b.t), double(b.r), double(b.b));
            return false;
        }
    }
    return true;
}
static bool apart(const Shapes &all) {  // no text on another
    for (size_t i = 0; i < all.size(); ++i)
        for (size_t j = i + 1; j < all.size(); ++j)
            if (all[i].is_text && all[j].is_text) {
                const Box a = box(all[i]), b = box(all[j]);
                if (std::min(a.r, b.r) - std::max(a.l, b.l) > .0005f && std::min(a.b, b.b) - std::max(a.t, b.t) > .006f) {
                    printf("  '%s' is on '%s'\n", all[i].text.c_str(), all[j].text.c_str());
                    return false;
                }
            }
    return true;
}
static bool clear_of(const Shapes &all, float l, float t, float r, float b) {
    for (const auto &s : all) {
        const Box o = box(s);
        if (o.r > l && o.l < r && o.b > t && o.t < b) {
            printf("  in the way: '%s' %.4f %.4f %.4f %.4f\n", s.text.c_str(), double(o.l), double(o.t), double(o.r), double(o.b));
            return false;
        }
    }
    return true;
}
static bool says(const Shapes &all, const std::string &text) {
    return std::any_of(all.begin(), all.end(), [&](const auto &s) { return s.is_text && s.text == text; });
}
static float at(const Shapes &all, const std::string &text) {
    for (const auto &s : all)
        if (s.is_text && s.text == text)
            return s.y;
    return -1;
}

int main() {
    // every mix of what can be there, short and long, slow and fast, on an ordinary, a wide and a squarer screen
    for (const float shape : {16.f / 9, 21.f / 9, 16.f / 10})
        for (int mix = 0; mix < 1024; ++mix) {
            shapes::aspect = shape;
            ui::Cab c;
            const bool lengthy = mix & 64;
            c.metric = mix & 32;
            c.speed = mix & 128 ? 60 : 0, c.top = 60;
            c.job = mix & 256, c.pay = lengthy ? 1234567 : 12, c.riders = lengthy ? 120 : 0;
            c.state = lengthy ? "TOO FAST FOR THIS CORNER" : "STOPPED", c.power = 9, c.brake = mix & 1 ? 9.f : 0.f;
            if (mix & 1) c.to = lengthy ? "The very long name of a cargo terminal in the port" : "Dock", c.to_far = lengthy ? 12345 : -1;
            if (mix & 2) c.signal_far = 700, c.signal = ui::Aspect(mix % 3), c.signal_says = lengthy ? "Caution, be ready to stop at the next one" : "";
            if (mix & 4) c.switch_far = 300, c.switch_set = mix & 1 ? "LEFT" : "OWN TRACK", c.switch_leads = lengthy ? "the end of track in the old yard" : "", c.switch_key = mix & 2 ? "Backspace" : "E", c.switch_wrong = lengthy;
            if (mix & 8) c.warning = lengthy ? "Another train is ahead of you on this track, and it is standing still" : "End of track", c.warning_far = 90, c.warning_tone = ui::Tone(mix % 4);
            if (mix & 16) c.limit = 36, c.next_limit = 5, c.next_limit_far = 500, c.slow_down = mix & 1;
            if (mix & 512) c.boarding = true, c.boarding_left = mix & 1 ? 14.2f : -1;
            ui::cab(c);
            const Shapes s = take();
            CHECK(inside(s, {.0115f, .054f, .9905f, .99f}) && apart(s));
            CHECK(clear_of(s, 1 - .184f / shape, .81f, 1, 1));  // the game's speedometer
            CHECK(clear_of(s, 0, .80f, .18f, 1));                // its radar
            CHECK(clear_of(s, .33f, .12f, .55f, .77f));          // the view ahead
            if (failed) return printf("mix %d, view %.2f\n", mix, double(shape)), 1;
        }
    shapes::aspect = 16.f / 9;
    // the nearest is at the bottom
    ui::Cab c;
    c.signal_far = 300, c.switch_far = 500, c.switch_set = "LEFT", c.next_limit = 13.4f, c.next_limit_far = 900;
    ui::cab(c);
    Shapes s = take();
    CHECK(at(s, "Signal clear") > at(s, "Left") && at(s, "Left") > at(s, "Speed limit") && says(s, "30"));
    c.signal_far = 1000, c.slow_down = true;
    ui::cab(c), s = take();
    CHECK(at(s, "Left") > at(s, "Slow down") && at(s, "Slow down") > at(s, "Signal clear"));
    // without signals and limits nothing speaks of them
    c = {}, c.to = "Dock", c.to_far = 700, c.switch_far = 500, c.switch_set = "LEFT";
    ui::cab(c), s = take();
    for (const auto &x : s) CHECK(x.text.find("ignal") == std::string::npos && x.text.find("imit") == std::string::npos);
    // a warning moves nothing else
    const float before = at(s, "Left");
    c.warning = "END OF TRACK";
    ui::cab(c), s = take();
    CHECK(at(s, "Left") == before && says(s, "End of track") && says(s, "Dock"));
    // where to stop is said once, at the top left
    c.warning = "STOP AHEAD", c.warning_far = 210, c.warning_tone = ui::Tone::PLAIN;
    ui::cab(c), s = take();
    CHECK(says(s, "Stop ahead, Dock") && !says(s, "Stop ahead") && says(s, "700 ft") && at(s, "Stop ahead, Dock") < .1f);
    // at a station
    c.warning.clear(), c.boarding = true, c.boarding_left = 13.2f;
    ui::cab(c), s = take();
    CHECK(says(s, "Passengers are boarding") && says(s, "14 s") && !says(s, "Dock"));
    c.boarding_left = -1;
    ui::cab(c), s = take();
    CHECK(says(s, "Waiting for the last passengers"));
    c.may_leave = true, c.boarding = false;
    ui::cab(c), s = take();
    CHECK(says(s, "Ready to depart"));
    // too fast: the number is red. At the limit it is not
    for (const float speed : {20.f, 20.4f, 22.f}) {
        c = {}, c.speed = speed, c.top = 60, c.limit = 20.1168f;
        ui::cab(c), s = take();
        bool red = false;
        for (const auto &x : s) red |= x.is_text && x.rgba == ui::RED;
        CHECK(red == (speed > 21) && says(s, "45"));
    }
    // next to a long menu the rows go to its left
    c.signal_far = 100;
    ui::lowest = .8f, ui::cab(c), s = take();
    for (const auto &x : s) CHECK(x.text != "Signal clear" || x.x < .785f);
    ui::lowest = .4f, ui::cab(c), s = take();
    for (const auto &x : s) CHECK(x.text != "Signal clear" || x.x > .785f);
    ui::lowest = 0;

    // the sign in the world
    ui::stop_sign(.5f, .5f, "STOP HERE", "710 ft", false, 0xFFB52E, 1), s = take();
    CHECK(says(s, "Stop here") && says(s, "710 ft") && apart(s) && inside(s, {.48f, .47f, .65f, .53f}));
    ui::stop_sign(.5f, .5f, "STOP HERE", "", true, 0xFFB52E, .5f), s = take();
    for (const auto &x : s) CHECK((x.rgba & 255) <= 128);
    ui::stop_sign(.5f, .5f, "STOP HERE", "", false, 0xFFB52E, 0);
    CHECK(take().empty());

    // the pictures behind the smooth shapes
    {   // the shapes are triangles: they ask for no canvas, stay near their box and are sound
        static int rects = 0, meshes = 0, wrong = 0, canvases = 0;
        static size_t points = 0;
        pengvin_overlay_t o{};
        o.size = sizeof o, o.width = 2560, o.height = 1440;
        o.rect = [](uintptr_t, float x, float y, float w, float h, float, float, float, float, float) { ++rects, wrong += x != std::floor(x) || y != std::floor(y) || !(w > 0 && h > 0); };
        o.canvas_create = [](uintptr_t, uint32_t, uint32_t) -> uint32_t { ++canvases; return 0; };
        ui::cab(c), shapes::frame();
        shapes::draw(&o);
        CHECK(rects > 0);  // a launcher without meshes still gets the panels
        o.draw_mesh = [](uintptr_t, uint32_t canvas, const pengvin_mesh_vertex_t *v, size_t n, const uint32_t *i, size_t m) {
            ++meshes, points += n, wrong += canvas != 0 || !n || !m || m % 3 || n > 65536 || m > 262144;
            for (size_t k = 0; k < m; ++k) wrong += i[k] >= n;
            for (size_t k = 0; k < n; ++k) wrong += !(v[k].x >= -2 && v[k].x <= 2562 && v[k].y >= -2 && v[k].y <= 1442 && v[k].a >= 0 && v[k].a <= 1);
        };
        const auto from = std::chrono::steady_clock::now();
        constexpr int frames = 1200;
        for (int i = 0; i < frames; ++i) {  // a drive with everything changing
            c.speed = 30 + 30 * std::sin(float(i) / 80), c.top = 60, c.limit = 20, c.next_limit = 10, c.next_limit_far = float(2000 - i), c.switch_far = float(1500 - i), c.switch_set = i / 100 % 2 ? "LEFT" : "RIGHT";
            c.to = "Port Gellhorn", c.to_far = float(9000 - 7 * i), c.state = i / 150 % 2 ? "POWER" : "EMERGENCY BRAKE", c.may_leave = false;
            ui::cab(c), ui::stop_sign(.5f, .4f, "STOP HERE", std::to_string(i) + " ft", false, 0xFFB52E, 1);
            pengvin::detail::pending.clear();
            shapes::frame(), shapes::draw(&o);
        }
        const double each = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() / frames;
        printf("%.0f meshes and %.0f points a frame, %.3f ms a frame at 1440p\n", double(meshes) / frames, double(points) / frames, each);
        CHECK(!wrong && !canvases && meshes > frames * 20);
        // odd shapes: tiny, thin, no length, a whole turn
        for (const float size : {0.f, .0003f, .001f, .01f, .5f})
            for (const float thick : {0.f, .0002f, .002f, .3f}) {
                shapes::round(.3f, .3f, size, size / 2, thick, ~0u), shapes::ring(.5f, .5f, size, thick, ~0u), shapes::arc(.5f, .5f, size, thick, 10, 10.01f, ~0u);
                shapes::arc(.5f, .5f, size, thick, 0, 400, ~0u), shapes::stroke(.5f, .5f, size, thick, .5f, .5f, .5f, .5f, ~0u);
            }
        for (const float height : {1440.f, 1.f, 300.f}) {
            o.width = height * 16 / 9, o.height = height;
            shapes::frame(), shapes::draw(&o);
        }
    }
    take();

    // distances
    CHECK(ui::far_text(996, true) == "1.0 km" && ui::far_text(994, true) == "990 m" && ui::far_text(-5, false) == "0 ft" && ui::far_text(1609, false) == "1.0 mi");
    // text that is cut keeps whole letters
    CHECK(ui::fit("abc", .02f, 1) == "abc" && ui::fit("", .02f, 0).empty());
    CHECK(ui::fit("caf\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9", .02f, ui::width("cafe...", .02f)).find("\xC3.") == std::string::npos);

    // rows of the menu
    ui::Row r = ui::row_of("Switch < ahead > 659 m: MAIN LINE");
    CHECK(r.name == "Switch" && r.value == "Ahead, 659 m: Main line" && r.turns);
    r = ui::row_of("Train: < freight, 1 car >");
    CHECK(r.name == "Train" && r.value == "Freight, 1 car" && r.turns);
    r = ui::row_of("Own track: ON, 57 of 58 loaded");
    CHECK(r.name == "Own track" && r.value == "On, 57 of 58 loaded" && r.on);
    r = ui::row_of("One line: < my-track-58 > ON, far off");
    CHECK(r.value == "My-track-58, on, far off" && r.on);
    r = ui::row_of("Map: OFF");
    CHECK(r.value == "Off" && !r.on);
    r = ui::row_of("Trains  >");
    CHECK(r.page && r.name == "Trains" && r.value.empty());
    CHECK(ui::row_of("Back").name == "Back" && ui::row_of("").name.empty());

    // the menu stays off the speedometer, also with many rows, the map and a message
    for (int rows : {0, 1, 7, 14, 20})
        for (bool map : {false, true})
            for (bool open : {false, true})
                for (int said : {0, 2, 5}) {
                    ui::Menu m;
                    m.open = open, m.map = map, m.title = "Own track and nodes", m.chosen = rows / 2;
                    if (map && rows > 14) continue;
                    for (int i = 0; i < rows; ++i)
                        m.rows.push_back(i % 5 ? "Place a node (12)" : "Show track nodes in the world: < my-track-58 > ON, far off");
                    m.notes = {"closest switch: 0.7 km south-east", "Arrows, Enter. F12 closes"};
                    m.dots = {{-.99f, -.99f, 1, ~0u}, {.98f, .98f, 3, ~0u}};
                    m.said.assign(size_t(said), "the switch 25 m ahead now goes");
                    ui::menu(m);
                    s = take();
                    CHECK(inside(s, {.58f, .055f, .991f, .815f}) && apart(s));
                    CHECK(open || map || said || s.empty());
                }

    // the rest
    ui::prompt("U", "Uncouple the locomotive from 3 cars", true), s = take();
    CHECK(inside(s, {.3f, .72f, .7f, .765f}) && apart(s));  // above the warning
    ui::prompt("", "Touching. Stop", true), s = take();
    CHECK(says(s, "Touching. Stop") && s.size() == 2);
    ui::prompt("U", "", false);
    CHECK(take().empty());
    ui::bottom("I", "Go on the rails"), s = take();
    CHECK(inside(s, {.3f, .92f, .7f, .96f}) && apart(s));
    ui::task({"Push the cars onto the west dock track and uncouple", "late", "stop in 40 m"}), s = take();
    CHECK(inside(s, {.0115f, .097f, .5f, .14f}) && apart(s));
    ui::label(.5f, .01f, "Stop here", 0x4CD07D), s = take();
    CHECK(inside(s, {.4f, .07f, .6f, .11f}));
    ui::list("Track editor", {"my-track-4, node 617", "Insert: add a node here"}), s = take();
    CHECK(inside(s, {.01f, .141f, .25f, .3f}) && apart(s));
    ui::ask("Name: Dock siding", "Enter: go on    Esc: stop"), s = take();
    CHECK(inside(s, {.34f, .44f, .66f, .52f}) && apart(s));
    ui::controls("Leonida: Off The Rails 0.6.0 beta", {"Drive the trains of Leonida! Take over a passing"}, {{"Page Up, Page Down", "Move your seat up and down"}, {"T", "Drive a train / hand it back"}}, {"Created by Amelia"}), s = take();
    CHECK(inside(s, {.0119f, .141f, .3021f, .45f}) && apart(s));

    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
