// Checks ui.hpp outside the game: what it asks the launcher to draw stays in its place, for ordinary and for odd values.
#include "ui.hpp"

static int failed = 0, checks = 0;
#define CHECK(what) (++checks, (what) ? void() : (++failed, void(printf("line %d: %s\n", __LINE__, #what))))
using Shapes = std::vector<pengvin::detail::shape>;
static Shapes take() {
    Shapes s;
    s.swap(pengvin::detail::pending);
    return s;
}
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
    const Box panel{.309f, .69f, .691f, .8395f};
    // every mix of what can be there, short and long, slow and fast
    for (int mix = 0; mix < 512; ++mix) {
        ui::Cab c;
        const bool lengthy = mix & 64;
        c.metric = mix & 32;
        c.speed = mix & 128 ? 60 : 0, c.top = 60;
        c.job = mix & 256, c.pay = lengthy ? 1234567 : 12, c.riders = lengthy ? 120 : 0;
        c.state = lengthy ? "TOO FAST FOR THIS CORNER" : "STOPPED", c.power = 9, c.brake = mix & 1 ? 9.f : 0.f;
        if (mix & 1) c.to = lengthy ? "The very long name of a cargo terminal in the port" : "Dock", c.to_far = lengthy ? 12345 : -1;
        if (mix & 2) c.signal_far = 700, c.signal = ui::Aspect(mix % 3), c.signal_says = lengthy ? "Caution, be ready to stop at the next one" : "";
        if (mix & 4) c.switch_far = 300, c.switch_set = mix & 1 ? "LEFT" : "OWN TRACK", c.switch_leads = lengthy ? "the end of track in the old yard" : "", c.switch_key = mix & 2 ? "Backspace" : "N", c.switch_wrong = lengthy;
        if (mix & 8) c.warning = lengthy ? "Another train is ahead of you on this track, and it is standing still" : "End of track", c.warning_far = 90;
        if (mix & 16) c.limit = 44;
        ui::cab(c);
        const Shapes s = take();
        CHECK(inside(s, panel) && apart(s));
        if (failed) return printf("mix %d\n", mix), 1;
    }
    // the nearest is at the bottom
    ui::Cab c;
    c.to = "Dock", c.to_far = 2000, c.signal_far = 300, c.switch_far = 500, c.switch_set = "LEFT";
    ui::cab(c);
    Shapes s = take();
    CHECK(at(s, "Signal clear") > at(s, "Left") && at(s, "Left") > at(s, "Dock"));
    c.signal_far = 900;
    ui::cab(c), s = take();
    CHECK(at(s, "Left") > at(s, "Signal clear") && at(s, "Signal clear") > at(s, "Dock"));
    // without signals nothing speaks of them
    c.signal_far = -1;
    ui::cab(c), s = take();
    for (const auto &x : s) CHECK(x.text.find("ignal") == std::string::npos);
    // a warning moves nothing else
    const float before = at(s, "Dock");
    c.warning = "END OF TRACK";
    ui::cab(c), s = take();
    CHECK(at(s, "Dock") == before && says(s, "End of track"));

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
    CHECK(inside(s, {.3f, .65f, .7f, .69f}) && apart(s));  // above the warning
    ui::prompt("", "Touching. Stop", true), s = take();
    CHECK(says(s, "Touching. Stop") && s.size() == 2);
    ui::prompt("U", "", false);
    CHECK(take().empty());
    ui::bottom("I", "Go on the rails"), s = take();
    CHECK(inside(s, {.3f, .92f, .7f, .96f}) && apart(s));
    ui::task({"Push the cars onto the west dock track and uncouple", "late", "stop in 40 m"}), s = take();
    CHECK(inside(s, {.2f, .03f, .8f, .07f}) && apart(s));
    ui::label(.5f, .01f, "Stop here", 0x4CD07D), s = take();
    CHECK(inside(s, {.4f, .07f, .6f, .11f}));
    ui::list("Track editor", {"my-track-4, node 617", "Insert: add a node here"}), s = take();
    CHECK(inside(s, {.01f, .1f, .25f, .25f}) && apart(s));
    ui::ask("Name: Dock siding", "Enter: go on    Esc: stop"), s = take();
    CHECK(inside(s, {.34f, .44f, .66f, .52f}) && apart(s));
    ui::controls("Leonida: Off The Rails 0.6.0 beta", {"Drive the trains of Leonida! Take over a passing"}, {{"Page Up, Page Down", "Move your seat up and down"}, {"T", "Drive a train / hand it back"}}, {"Created by Amelia"}), s = take();
    CHECK(inside(s, {.012f, .1f, .302f, .4f}) && apart(s));

    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
