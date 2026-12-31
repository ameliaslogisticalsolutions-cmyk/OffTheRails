// How Off The Rails looks on the screen. The other files say what there is to show, in plain values; everything here only draws.
// All of it is drawn anew every frame. Places and sizes are fractions of the view, colours are 0xRRGGBBAA.
//
// The look: dark glass, white for what is so, grey for what only explains it, and a colour only where a signal would have one:
// green for go, amber for take care, red for stop. No capitals, no frames. The driving display is laid out as in a train simulator:
// where to go at the top left, what comes next at the right, and a dial at the bottom right.
#pragma once

#include "shapes.hpp"

#include <pengvin_mod.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace ui {

enum class Tone { PLAIN, GOOD, WARN, ALARM };

// ---- what everything below is made of

constexpr uint32_t SHADE = 0x0C1013C0, WHITE = 0xF4F6F7FF, GREY = 0xB4BDC3FF, FAINT = 0xFFFFFF38, GREEN = 0x4CD07DFF, AMBER = 0xFFB52EFF,
                   RED = 0xFF5A4AFF, INK = 0x14181BFF;
constexpr float SHAPE = 16.f / 9;  // of an ordinary view, for the map
constexpr float CORNER = .0065f;   // of panels, by the height of the view
using shapes::wide;                // a width by the height of the view

inline uint32_t colour_of(Tone t) { return t == Tone::GOOD ? GREEN : t == Tone::WARN ? AMBER : t == Tone::ALARM ? RED : GREY; }

// How wide a text comes out. The mod can't measure one, so this has the widths of the launcher's letters (Inter), for size 1000.
inline float width(const std::string &text, float size) {
    static constexpr short letters[] = {
        242, 309, 503, 619, 625, 966, 637, 313, 359, 359, 519, 647, 307, 447, 307, 364, 634, 407, 599,
        612, 640, 605, 615, 554, 615, 615, 307, 316, 647, 647, 647, 523, 961, 699, 634, 708, 694, 582,
        565, 720, 717, 266, 557, 676, 544, 887, 730, 739, 620, 743, 627, 625, 635, 707, 699, 981, 692,
        686, 627, 359, 364, 359, 463, 451, 338, 552, 600, 560, 600, 569, 374, 601, 589, 252, 252, 547,
        252, 866, 588, 585, 600, 600, 382, 528, 339, 589, 564, 807, 547, 566, 544, 437, 345, 437, 647,
    };
    int sum = 0;
    for (unsigned char c : text)
        sum += c >= 32 && c < 127 ? letters[c - 32] : (c & 0xC0) == 0x80 ? 0 : 700;  // the later bytes of a letter have no width
    return wide(float(sum) / 1000 * size);
}
// As much of the text as there is room for.
inline std::string fit(std::string text, float size, float room) {
    if (width(text, size) <= room)
        return text;
    while (!text.empty() && width(text + "...", size) > room) {
        while (text.size() > 1 && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80)
            text.pop_back();
        text.pop_back();
    }
    while (!text.empty() && (text.back() == ' ' || text.back() == ','))
        text.pop_back();
    return text + "...";
}
// A line of text in the middle of a row from y to y + high, by the height of its capitals.
inline void put(const std::string &text, float x, float y, float high, float size, uint32_t colour, int align = 0) {
    if (!text.empty())
        pengvin::text(text.c_str(), x, y + (high - .757f * size) / 2 - .055f * size, size, colour, align);
}
// "MAIN LINE" to "Main line". A text that is not all capitals stays as it is.
inline std::string calm(std::string text) {
    if (std::any_of(text.begin(), text.end(), [](char c) { return c >= 'a' && c <= 'z'; }))
        return text;
    for (size_t i = 1; i < text.size(); ++i)
        if (text[i] >= 'A' && text[i] <= 'Z')
            text[i] = char(text[i] + 32);
    return text;
}
// The first letter as a capital.
inline std::string begin(std::string text) {
    if (!text.empty() && text[0] >= 'a' && text[0] <= 'z')
        text[0] = char(text[0] - 32);
    return text;
}
// The dark glass that everything stands on.
inline void panel(float x, float y, float w, float h, uint32_t colour = SHADE) { shapes::round(x, y, w, h, CORNER, colour); }
// A key, as it is on the keyboard. Returns how wide it is.
inline float key_wide(const std::string &key, float size) { return std::max(width(key, size) + .008f, .0165f); }
inline float cap(const std::string &key, float x, float y, float high, float size) {
    const float w = key_wide(key, size);
    shapes::round(x, y, w, high, .004f, WHITE);
    put(key, x + w / 2, y, high, size, INK, 1);
    return w;
}

// A distance as the player likes to read it.
inline std::string far_text(float metres, bool metric) {
    char text[24];
    metres = std::max(metres, 0.f);
    if (metric)
        metres < 995 ? snprintf(text, sizeof text, "%d m", int(metres / 10 + .5f) * 10) : snprintf(text, sizeof text, "%.1f km", double(metres) / 1000);
    else
        metres < 304.8f ? snprintf(text, sizeof text, "%d ft", int(metres * 3.28084f / 50 + .5f) * 50) : snprintf(text, sizeof text, "%.1f mi", double(metres) / 1609.34);
    return text;
}

// ---- while driving

enum class Aspect { CLEAR, CAUTION, STOP };

struct Cab {
    bool metric = false;
    float speed = 0, top = 1;       // m/s: what the train does, and the most it can do
    float limit = -1;               // m/s, in force now or for the corner that is close, or -1
    float next_limit = -1, next_limit_far = -1;  // m/s and metres, or -1
    bool slow_down = false;         // it is time to brake for the next limit
    float power = 0, brake = 0;     // 0 to 1, what the driver asks for
    std::string state;              // POWER, ROLLING, BRAKING, STOPPED, REVERSE, ...
    Tone state_tone = Tone::PLAIN;  // ALARM for DERAILED, BLOCKED and the like

    bool job = false;  // pay and passengers are on
    long long pay = 0;
    size_t riders = 0;
    bool out_of_service = false;  // they all get off at the next station, and nobody gets on

    // At a station: people get on, for that many seconds more or below 0 until they are done, and then it may leave.
    bool boarding = false;
    float boarding_left = -1;
    bool may_leave = false;

    // Where it is heading. Empty: not known.
    std::string to;
    float to_far = -1;  // metres, or -1

    // The next signal. signal_far is -1 when there is none.
    float signal_far = -1;
    Aspect signal = Aspect::CLEAR;
    std::string signal_says;  // instead of the usual words, or empty

    // The next switch. switch_far is -1 when there is none.
    float switch_far = -1;
    std::string switch_set;    // LEFT, RIGHT, MAIN LINE or OWN TRACK
    std::string switch_leads;  // where that goes: "Capri", "end of track", or empty
    bool switch_wrong = false;  // not the way to where it is heading
    std::string switch_key;    // changes it from the cab, or empty if it can't be changed now

    // The most urgent thing to know. Empty most of the time. A PLAIN one with a distance is where to stop, and goes to the top left.
    std::string warning;
    float warning_far = -1;  // metres, or -1
    Tone warning_tone = Tone::WARN;
};

inline std::atomic<float> lowest{0};  // how far down the menu reaches, or 0 without one

// A sign for a speed, as beside the track.
inline void board(float speed, const Cab &c, float x, float y, float high, uint32_t colour) {
    char line[16];
    snprintf(line, sizeof line, "%.0f", double(speed * (c.metric ? 3.6f : 2.23694f)));
    const float w = wide(high * 1.3f);
    shapes::round(x - w / 2, y - high / 2, w, high, .0035f, colour);
    put(line, x, y - high / 2, high, high * .66f, INK, 1);
}

inline void cab_heading(const Cab &c) {
    constexpr float x = .012f, y = .055f, high = .038f, size = .0195f;
    const bool stop = !c.warning.empty() && c.warning_tone == Tone::PLAIN && c.warning_far >= 0;
    std::string text = c.to, far = c.to_far >= 0 ? far_text(c.to_far, c.metric) : "";
    uint32_t sign = WHITE;
    if (c.may_leave) {
        text = "Ready to depart", far.clear(), sign = GREEN;
    } else if (c.boarding) {
        text = c.out_of_service ? "Everyone is getting off" : c.boarding_left >= 0 ? "Passengers are boarding" : "Waiting for the last passengers", far.clear(), sign = AMBER;
        if (c.boarding_left >= 0)
            far = std::to_string(int(std::ceil(c.boarding_left))) + " s";
    } else if (stop) {
        text = calm(c.warning) + (c.to.empty() ? "" : ", " + c.to), far = far_text(c.warning_far, c.metric);
    }
    if (text.empty())
        return;
    text = fit(text, size, .3f);
    const float icon = wide(.034f), gap = wide(.014f), w = icon + gap / 2 + width(text, size) + (far.empty() ? 0 : gap + width(far, size)) + gap;
    panel(x, y, w, high);
    const float mx = x + icon * .55f, my = y + high / 2;
    shapes::ring(mx, my, .0105f, .0026f, sign);
    shapes::round(mx - wide(.0042f), my - .0042f, 2 * wide(.0042f), .0084f, .001f, sign);
    put(text, x + icon + gap / 2, y, high, size, WHITE);
    put(far, x + w - gap, y, high, size, GREY, 2);
}

// What comes along the track, at the right: the nearest at the bottom, the farthest at the top.
inline void cab_next(const Cab &c) {
    enum What { SIGNAL, SWITCH, LIMIT };
    struct Next {
        What what;
        float far;
    };
    std::vector<Next> next;
    if (c.signal_far >= 0)
        next.push_back({SIGNAL, c.signal_far});
    if (c.switch_far >= 0)
        next.push_back({SWITCH, c.switch_far});
    if (c.next_limit >= 0 && c.next_limit_far >= 0)
        next.push_back({LIMIT, c.next_limit_far});
    std::stable_sort(next.begin(), next.end(), [](const Next &a, const Next &b) { return a.far < b.far; });

    const float w = wide(.345f), high = .041f, step = high + .004f, bottom = .782f, size = .0185f, gap = wide(.012f);
    float x = .99f - w;
    if (lowest > bottom - step * float(next.size()))  // the menu is there
        x = .785f - w;
    for (size_t i = 0; i < next.size(); ++i) {
        const float y = bottom - step * float(i + 1), my = y + high / 2, mx = x + wide(.026f), words = x + wide(.052f);
        std::string text, far = far_text(next[i].far, c.metric);
        uint32_t colour = WHITE;
        float right = x + w - gap;
        panel(x, y, w, high);
        if (next[i].what == SIGNAL) {
            text = !c.signal_says.empty()         ? c.signal_says
                   : c.signal == Aspect::CLEAR    ? "Signal clear"
                   : c.signal == Aspect::CAUTION ? "Signal at caution"
                                                  : "Stop at signal";
            // A head with three lamps, the lit one as beside the track: green at the top, red at the bottom.
            const float r = .0046f, apart = .0108f;
            shapes::round(mx - wide(.0072f), my - .0172f, 2 * wide(.0072f), .0344f, .0072f, 0x000000FF);
            for (int k = 0; k < 3; ++k) {
                const bool lit = k == int(c.signal);
                shapes::disc(mx, my + apart * float(k - 1), r, !lit ? 0x3A4147FF : k == 0 ? GREEN : k == 1 ? AMBER : RED);
            }
            colour = c.signal == Aspect::CLEAR ? WHITE : c.signal == Aspect::CAUTION ? AMBER : RED;
        } else if (next[i].what == LIMIT) {
            text = c.slow_down ? "Slow down" : "Speed limit";
            colour = c.slow_down ? AMBER : WHITE;
            board(c.next_limit, c, mx, my, .0255f, colour);
        } else {
            const std::string set = calm(c.switch_set);
            text = set + (c.switch_leads.empty() ? "" : ", to " + c.switch_leads);
            if (c.switch_wrong)
                colour = AMBER;
            // Both ways, the one that is set bright and on top. The leg goes to the left only if the train does.
            const bool to_left = set == "Left", aside = to_left || set == "Right" || set == "Own track";
            const float leg = to_left ? .14f : .86f, box = .03f, thick = .0036f;
            const uint32_t dim = 0x69737AFF;
            if (aside)
                shapes::stroke(mx, my, box, thick, .5f, .6f, .5f, .08f, dim);
            else
                shapes::stroke(mx, my, box, thick, .5f, .6f, leg, .1f, dim);
            shapes::stroke(mx, my, box, thick, .5f, .92f, .5f, .6f, colour);
            shapes::stroke(mx, my, box, thick, .5f, .6f, aside ? leg : .5f, aside ? .1f : .08f, colour);
            if (!c.switch_key.empty()) {
                right -= key_wide(c.switch_key, .0165f);
                cap(c.switch_key, right, my - .0125f, .025f, .0165f);
                right -= gap * .7f;
            }
        }
        put(far, right, y, high, size, colour == WHITE ? GREY : colour, 2);
        put(fit(text, size, right - words - width(far, size) - gap / 2), words, y, high, size, colour);
    }
}

// The speed on a dial, with the limit marked on it, and beside it the lever and what the train does.
inline void cab_dial(const Cab &c) {
    constexpr float from = 135, sweep = 270, r = .087f, thick = .0085f;
    const float x = 1 - wide(.285f), y = .885f, unit = c.metric ? 3.6f : 2.23694f, speed = std::fabs(c.speed) * unit;
    char line[48];

    // ---- the lever: power up from its middle, brake down. Left of it the words
    const float lever = x - wide(.112f), long_ = .088f, bar = wide(.0075f), words = lever - wide(.016f), size = .0175f;
    const std::string state = fit(calm(c.state), size, wide(.25f));
    std::string people;
    if (c.job && (c.riders || c.out_of_service))
        people = !c.riders ? "Out of service" : std::to_string(c.riders) + (c.out_of_service ? " to get off" : " aboard");
    const float room = std::max({wide(.095f), width(state, size), c.out_of_service ? width(people, size) : 0.f}), left = words - room - wide(.014f);
    panel(left, y - .059f, x - left, .118f);
    shapes::round(lever - bar / 2, y - long_ / 2, bar, long_, .0037f, FAINT);
    const float power = std::clamp(c.power, 0.f, 1.f) * long_ / 2, brake = std::clamp(c.brake, 0.f, 1.f) * long_ / 2;
    if (brake > 0)
        pengvin::rect(lever - bar / 2, y, bar, brake, AMBER);
    else if (power > 0)
        pengvin::rect(lever - bar / 2, y - power, bar, power, GREEN);
    pengvin::rect(lever - bar, y - .001f, 2 * bar, .002f, WHITE);
    const float row = .029f, top = y - row * (c.job ? people.empty() ? 1.f : 1.5f : .5f);
    put(state, words, top, row, size, c.state_tone == Tone::PLAIN ? WHITE : colour_of(c.state_tone), 2);
    if (c.job) {
        snprintf(line, sizeof line, "$%lld", c.pay);
        put(fit(line, size, room), words, top + row, row, size, GREY, 2);
        if (!people.empty())
            put(fit(people, size, room), words, top + 2 * row, row, size, c.out_of_service ? AMBER : GREY, 2);
    }

    // ---- the dial
    const float step = c.metric ? 20.f : 10.f, most = std::max(std::ceil(c.top * unit / (2 * step) - .01f), 1.f) * 2 * step;
    const auto turn = [&](float v) { return from + sweep * std::clamp(v / most, 0.f, 1.f); };
    const float limit = c.limit >= 0 ? c.limit * unit : -1;
    const bool over = limit >= 0 && speed > limit + 1;
    shapes::disc(x, y, .1f, 0x0C1013E8);
    shapes::arc(x, y, r, thick, from, from + sweep, 0xFFFFFF2E);
    if (limit >= 0)
        shapes::arc(x, y, r, thick, turn(limit), from + sweep, 0xFF5A4A48);
    // In steps of a degree, so that the same picture serves for a while.
    const float at = std::round(turn(speed)), safe = limit >= 0 ? std::min(at, std::round(turn(limit))) : at;
    shapes::arc(x, y, r, thick, from, safe, WHITE);
    if (over)
        shapes::arc(x, y, r, thick, safe, std::max(at, safe + 1), RED);
    const int marks = int(most / step + .5f);
    for (int i = 0; i <= marks; ++i) {
        const float a = turn(step * float(i));
        shapes::arc(x, y, r - thick - .003f, i % 2 ? .0045f : .0075f, a - .8f, a + .8f, i % 2 ? 0xFFFFFF70 : 0xFFFFFFC0);
    }
    if (limit >= 0)
        shapes::arc(x, y, r + .005f, thick + .011f, turn(limit) - 1.2f, turn(limit) + 1.2f, over ? RED : AMBER);
    snprintf(line, sizeof line, "%.0f", double(speed));
    put(line, x, y - .044f, .06f, .053f, over ? RED : WHITE, 1);
    put(c.metric ? "km/h" : "mph", x, y + .016f, .02f, .016f, GREY, 1);
    if (limit >= 0)
        board(c.limit, c, x, y + .061f, .031f, over ? AMBER : WHITE);
}

inline void cab(const Cab &c) {
    cab_heading(c);
    cab_next(c);
    cab_dial(c);
    if (c.warning.empty() || (c.warning_tone == Tone::PLAIN && c.warning_far >= 0))
        return;
    // In the middle, above the game's subtitles, and only as wide as it has to be.
    const std::string far = c.warning_far >= 0 ? far_text(c.warning_far, c.metric) : "", text = fit(calm(c.warning), .0205f, .32f);
    constexpr float size = .0205f, high = .04f, y = .775f;
    const float gap = wide(.02f), w = 2 * gap + width(text, size) + (far.empty() ? 0 : gap + width(far, size)), x = .5f - w / 2;
    const bool plain = c.warning_tone == Tone::PLAIN;
    panel(x, y, w, high, plain ? SHADE : colour_of(c.warning_tone));
    put(text, x + gap, y, high, size, plain ? WHITE : INK);
    put(far, x + w - gap, y, high, size, plain ? GREY : INK, 2);
}

// ---- in the world

// Where to stop: a round sign at the top of a pole, with a label at its right. It faces the player and stays the same size, so it can
// be read from far away. `strength` is how much of it shows, 0 to 1. The pole and the line on the rails are drawn by the caller.
inline void stop_sign(float x, float y, const std::string &what, const std::string &far, bool couple, uint32_t rgb, float strength) {
    if (strength <= 0)
        return;
    const auto faded = [&](uint32_t colour) { return (colour & ~0xFFu) | uint32_t(float(colour & 255) * std::min(strength, 1.f)); };
    const uint32_t tone = faded(rgb << 8 | 0xFF);
    constexpr float r = .023f, size = .0195f, high = .034f;
    const std::string text = calm(what);
    const float gap = wide(.012f), start = x + wide(r) + gap * .7f, w = start - x + width(text, size) + (far.empty() ? 0 : gap + width(far, size)) + gap;
    shapes::round(x, y - high / 2, w, high, high / 2, faded(SHADE));
    shapes::disc(x, y, r, faded(0x0C1013F0));
    shapes::ring(x, y, r, .0042f, tone);
    if (couple) {  // two buffers that meet
        shapes::round(x - wide(.0105f), y - .0055f, wide(.0092f), .011f, .002f, tone);
        shapes::round(x + wide(.0013f), y - .0055f, wide(.0092f), .011f, .002f, tone);
    } else {
        shapes::round(x - wide(.0085f), y - .0085f, 2 * wide(.0085f), .017f, .002f, tone);
    }
    put(text, start, y - high / 2, high, size, faded(WHITE));
    put(far, x + w - gap, y - high / 2, high, size, faded(GREY), 2);
}

// What the freight job asks for now, on foot as well.
struct Task {
    std::string text;       // "Push the cars onto the west dock track and uncouple"
    std::string left;       // "22 min left", "late" or empty
    std::string note;       // where to stop: "stop in 40 m", or empty
};
inline void task(const Task &t) {
    constexpr float size = .0185f, y = .098f, high = .036f, gap = .011f, x0 = .012f;  // under where the train is heading
    const std::string parts[] = {t.text, t.note, t.left};
    float w = gap;
    for (const std::string &part : parts)
        w += part.empty() ? 0 : width(part, size) + gap;
    float x = x0;
    panel(x, y, w, high);
    x += gap;
    for (const std::string &part : parts) {
        if (part.empty())
            continue;
        put(part, x, y, high, size, &part == parts ? WHITE : &part == parts + 2 && t.left == "late" ? AMBER : GREY);
        x += width(part, size) + gap;
    }
}

// ---- on foot

// A key and what it does, or without a key a short note. `raised` keeps it clear of a warning.
inline void prompt(const std::string &key, const std::string &what, bool raised) {
    if (what.empty())
        return;
    constexpr float size = .0195f, high = .036f, edge = .01f;
    const float key_w = key.empty() ? 0 : key_wide(key, size) + .008f, w = 2 * edge + key_w + width(what, size), x = .5f - w / 2, y = raised ? .722f : .8f;
    panel(x, y, w, high);
    if (!key.empty())
        cap(key, x + edge, y + .0045f, high - .009f, size);
    put(what, x + edge + key_w, y, high, size, WHITE);
}
// The same at the bottom edge, for a car on the rails: its state, or with a key what that does. `up` is a row above it.
inline void bottom(const std::string &key, const std::string &text, bool up = false) {
    if (text.empty())
        return;
    constexpr float size = .0185f, high = .034f, edge = .01f;
    const float key_w = key.empty() ? 0 : key_wide(key, size) + .008f, w = 2 * edge + key_w + width(text, size), x = .5f - w / 2, y = up ? .885f : .925f;
    panel(x, y, w, high);
    if (!key.empty())
        cap(key, x + edge, y + .004f, high - .008f, size);
    put(text, x + edge + key_w, y, high, size, WHITE);
}

// A line for a place in the world, such as over the arch that shows where to stop. The point is just above that place.
inline void label(float x, float y, const std::string &text, uint32_t rgb) {
    constexpr float size = .0195f, high = .032f;
    const float w = width(text, size) + .016f;
    y = std::max(y - .035f, .075f);
    panel(x - w / 2, y, w, high);
    pengvin::rect(x - w / 2 + wide(CORNER), y + high - .003f, w - 2 * wide(CORNER), .003f, rgb << 8 | 0xFF);
    put(text, x, y, high - .003f, size, WHITE, 1);
}

// ---- the menu, its map and the messages, at the right

struct Dot {
    float x, y;  // -1 to 1 from the middle of the map, right and up
    float size;
    uint32_t colour;
};
struct Menu {
    bool open = false;
    const char *title = "";
    std::vector<std::string> rows;  // "Name: value", "Name: < value >", or "Name  >" for one that opens a page
    int chosen = 0;
    std::vector<std::string> notes;  // below the rows; the last one names the keys
    bool map = false;                // shown with the menu closed too
    std::vector<Dot> dots;
    std::vector<std::string> said;   // a message, one string for each line, or empty
};

// A row of the menu in its parts.
struct Row {
    std::string name, value;
    bool page = false, turns = false;  // opens a page; left and right change it
    bool on = false;
};
inline Row row_of(std::string text) {
    Row r;
    if (text.size() > 3 && text.compare(text.size() - 3, 3, "  >") == 0) {
        r.page = true;
        r.name = text.substr(0, text.size() - 3);
        return r;
    }
    const size_t colon = text.find(": "), turn = text.find(" < "), at = std::min(colon, turn);
    if (at == std::string::npos) {
        r.name = text;
        return r;
    }
    r.name = text.substr(0, at);
    r.value = text.substr(at + (at == colon ? 2 : 1));
    if (r.value.compare(0, 2, "< ") == 0) {
        if (const size_t close = r.value.find(" >"); close != std::string::npos) {
            r.turns = true;
            const std::string rest = r.value.substr(close + 2);
            r.value = r.value.substr(2, close - 2) + (rest.empty() ? "" : "," + rest);
        }
    }
    for (const char *loud : {"MAIN LINE", "OWN TRACK", "LEFT", "RIGHT", "OFF", "ON"})  // whole words only
        for (size_t i = 0, n = std::string(loud).size(); (i = r.value.find(loud, i)) != std::string::npos; i += n) {
            const auto letter = [&](size_t k) { return k < r.value.size() && ((r.value[k] | 32) >= 'a' && (r.value[k] | 32) <= 'z'); };
            if ((i && letter(i - 1)) || letter(i + n))
                continue;
            const std::string soft = calm(loud);
            r.on = r.on || soft == "On";
            r.value.replace(i, n, soft);
            if (i > 1 && r.value[i - 2] == ',')
                r.value[i] = char(r.value[i] | 32);
        }
    r.value = begin(r.value);
    return r;
}

inline void menu(const Menu &m) {
    lowest = 0;
    constexpr float wide = .2f, left = .79f, right = left + wide, top = .06f, edge = .009f, size = .0175f, head = .036f, note = .0225f, floor_ = .805f;  // the speedometer is below
    constexpr float room = wide - 2 * edge;
    const float high = m.map ? wide * SHAPE : 0;
    std::vector<Row> rows;
    float lines = 0;
    const auto two = [&](const Row &r) { return width(r.name, size) + width(r.value, size) + .008f + (r.turns ? .018f : 0) > room; };
    if (m.open)
        for (const std::string &text : m.rows) {
            rows.push_back(row_of(text));
            lines += two(rows.back()) ? 1.8f : 1;
        }
    const float notes = m.notes.empty() ? 0 : note * float(m.notes.size()) + .008f;
    const float tall = lines > 0 ? std::clamp((floor_ - top - high - head - notes) / lines, .018f, .0265f) : 0;  // closer together on a long page
    const float end = top + high + (m.open ? head + tall * lines : 0) + notes;
    if (!m.said.empty()) {
        // Under the menu, or beside it if that would be on the speedometer.
        const float box = note * float(m.said.size()) + .012f;
        const bool shown = m.map || m.open, below = !shown || end + .008f + box <= floor_;
        const float x = below ? left : left - wide - .005f, y = shown && below ? end + .008f : top;
        panel(x, y, wide, box);
        pengvin::rect(x, y + CORNER, .0018f, box - 2 * CORNER, WHITE);
        if (below)
            lowest = y + box;
        for (size_t i = 0; i < m.said.size(); ++i)
            put(i ? m.said[i] : begin(m.said[i]), x + edge, y + .006f + note * float(i), note, .017f, WHITE);
    }
    if (!m.map && !m.open)
        return;
    lowest = std::max(float(lowest), end);
    panel(left, top, wide, end - top);
    if (m.map) {
        for (const Dot &d : m.dots) {
            const float w = .0011f * d.size, h = w * SHAPE;
            pengvin::rect(left + wide * (.5f + d.x / 2) - w / 2, top + high * (.5f - d.y / 2) - h / 2, w, h, d.colour);
        }
        const float dot = .0032f;
        pengvin::rect(left + wide / 2 - dot / 2, top + high / 2 - dot * SHAPE / 2, dot, dot * SHAPE, WHITE);
    }
    float y = top + high;
    if (m.open) {
        put(m.title, left + edge, y, head, .0215f, WHITE);
        y += head;
        for (size_t i = 0; i < rows.size(); ++i) {
            const Row &r = rows[i];
            const bool chosen = int(i) == m.chosen, split = two(r);
            const float h = tall * (split ? 1.8f : 1), each = split ? h / 2 : h;
            if (chosen) {
                pengvin::rect(left, y, wide, h, 0xFFFFFF24);
                pengvin::rect(left, y, .0022f, h, AMBER);
            }
            put(fit(r.name, size, room), left + edge, y, each, size, chosen ? WHITE : 0xDCE1E4FF);
            float x = right - edge;
            const float at = split ? y + each - .002f : y;
            if (r.page) {
                put(">", x, at, each, size, GREY, 2);
            } else if (!r.value.empty()) {
                const std::string value = fit(r.value, size, room - (r.turns ? .018f : 0));
                if (r.turns) {
                    if (chosen)
                        put(">", x, at, each, size, AMBER, 2);
                    x -= .009f;
                }
                put(value, x, at, each, size, r.on ? GREEN : chosen ? WHITE : GREY, 2);
                if (r.turns && chosen)
                    put("<", x - width(value, size) - .003f, at, each, size, AMBER, 2);
            }
            y += h;
        }
    }
    y += .004f;
    for (const std::string &text : m.notes) {
        put(fit(begin(text), .016f, room), left + edge, y, note, .016f, GREY);
        y += note;
    }
}

// ---- at the left

// A heading with lines under it, such as those of the track editor.
inline void list(const std::string &title, const std::vector<std::string> &lines) {
    constexpr float x = .012f, y = .142f, w = .235f, edge = .009f, head = .036f, row = .0225f;
    panel(x, y, w, head + row * float(lines.size()) + .008f);
    put(title, x + edge, y, head, .0205f, WHITE);
    for (size_t i = 0; i < lines.size(); ++i)
        put(fit(lines[i], .017f, w - 2 * edge), x + edge, y + head + row * float(i), row, .017f, 0xDCE1E4FF);
}
// A question in the middle of the view, with what was typed so far and a line on the keys.
inline void ask(const std::string &typed, const std::string &keys) {
    constexpr float x = .34f, y = .44f, w = .32f, edge = .012f;
    panel(x, y, w, .08f, 0x0C1013E6);
    put(fit(typed, .022f, w - 2 * edge), x + edge, y + .008f, .036f, .022f, WHITE);
    put(keys, x + edge, y + .046f, .024f, .016f, GREY);
}

// What the mod is and its keys.
struct Key {
    std::string key;
    const char *what;
};
inline void controls(const std::string &title, const std::vector<const char *> &about, const std::vector<Key> &keys, const std::vector<const char *> &credits) {
    constexpr float x = .012f, y = .142f, w = .29f, edge = .012f, head = .042f, line = .0215f, row = .0275f, gap = .01f, size = .0175f;
    panel(x, y, w, head + line * float(about.size() + credits.size()) + row * float(keys.size()) + 3 * gap);
    put(title, x + edge, y + .003f, head, .0225f, WHITE);
    float at = y + head;
    for (const char *text : about)
        put(text, x + edge, at, line, .016f, GREY), at += line;
    at += about.empty() ? 0 : gap;
    float column = 0;
    for (const Key &k : keys)
        column = std::max(column, key_wide(k.key, .016f));
    for (const Key &k : keys) {
        cap(k.key, x + edge, at + .002f, row - .004f, .016f);
        put(fit(k.what, size, w - 2 * edge - column - .01f), x + edge + column + .01f, at, row, size, WHITE);
        at += row;
    }
    at += gap;
    for (const char *text : credits)
        put(text, x + edge, at, line, .016f, GREY), at += line;
}

}  // namespace ui
