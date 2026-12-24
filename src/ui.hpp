// How Off The Rails looks on the screen. The other files say what there is to show, in plain values; everything here only draws.
// All of it is drawn anew every frame. Places and sizes are fractions of the view, colours are 0xRRGGBBAA.
//
// The look: one dark shade, white for what is so, grey for what only explains it, and a colour only where a signal would have one:
// green for go, amber for take care, red for stop. No capitals, no frames.
#pragma once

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
constexpr float SHAPE = 16.f / 9;  // of the view. On another one, squares are a little off and nothing else is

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
    return float(sum) / 1000 * size / SHAPE;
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
// A lamp: a round one, out of rectangles through its middle that get wider as they get lower. For colours without transparency.
inline void lamp(float x, float y, float radius, uint32_t colour) {
    constexpr int steps = 8;
    for (int i = 0; i < steps; ++i) {
        const float turn = (float(i) + .5f) / steps * 1.5708f, half = radius * std::sin(turn) / SHAPE, up = radius * std::cos(turn);
        pengvin::rect(x - half, y - up, 2 * half, 2 * up, colour);
    }
}
// A key, as it is on the keyboard. Returns how wide it is.
inline float key_wide(const std::string &key, float size) { return std::max(width(key, size) + .008f, .0165f); }
inline float cap(const std::string &key, float x, float y, float high, float size) {
    const float w = key_wide(key, size);
    pengvin::rect(x, y, w, high, WHITE);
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
    float limit = -1;               // m/s for the corner that is close, or -1
    float power = 0, brake = 0;     // 0 to 1, what the driver asks for
    std::string state;              // POWER, ROLLING, BRAKING, STOPPED, REVERSE, ...
    Tone state_tone = Tone::PLAIN;  // ALARM for DERAILED, BLOCKED and the like

    bool job = false;  // pay and passengers are on
    long long pay = 0;
    size_t riders = 0;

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

    // The most urgent thing to know. Empty most of the time.
    std::string warning;
    float warning_far = -1;  // metres, or -1
    Tone warning_tone = Tone::WARN;
};

// Speed at the left. At the right, what comes along the track: the nearest at the bottom, the farthest at the top, on a line that
// is the track. A warning goes above both, so nothing moves when it comes.
inline void cab(const Cab &c) {
    constexpr float y = .735f, high = .104f, gauge = .144f, list = .236f, x = .5f - (gauge + list) / 2, row = high / 3;
    const float unit = c.metric ? 3.6f : 2.23694f;
    char line[96];

    enum What { STATION, SIGNAL, SWITCH };
    struct Next {
        What what;
        float far;
    };
    std::vector<Next> next;
    if (c.signal_far >= 0)
        next.push_back({SIGNAL, c.signal_far});
    if (c.switch_far >= 0)
        next.push_back({SWITCH, c.switch_far});
    if (!c.to.empty())
        next.push_back({STATION, c.to_far >= 0 ? c.to_far : 1e9f});
    std::stable_sort(next.begin(), next.end(), [](const Next &a, const Next &b) { return a.far < b.far; });
    const float wide = next.empty() ? gauge : gauge + list;

    if (!c.warning.empty()) {
        const std::string far = c.warning_far >= 0 ? far_text(c.warning_far, c.metric) : "";
        constexpr float size = .0195f, tall = .034f;
        const float room = wide - .024f - (far.empty() ? 0 : width(far, size) + .012f), at = y - tall - .004f;
        pengvin::rect(x, at, wide, tall, colour_of(c.warning_tone));
        put(fit(calm(c.warning), size, room), x + .012f, at, tall, size, INK);
        put(far, x + wide - .012f, at, tall, size, INK, 2);
    }

    // ---- the speed, and the lever: power to the right of its middle, brake to the left
    pengvin::rect(x, y, wide, high, SHADE);
    snprintf(line, sizeof line, "%.0f", double(std::fabs(c.speed) * unit));
    put(line, x + .063f, y + .008f, .046f, .052f, WHITE, 2);
    put(c.metric ? "km/h" : "mph", x + .067f, y + .0265f, .025f, .0185f, GREY);
    if (c.limit >= 0) {  // a speed board, as beside the track
        const bool over = std::fabs(c.speed) > c.limit + .5f;
        snprintf(line, sizeof line, "%.0f", double(c.limit * unit));
        pengvin::rect(x + .1075f, y + .011f, .0245f, .04f, over ? AMBER : WHITE);
        put(line, x + .1075f + .01225f, y + .011f, .04f, .024f, INK, 1);
    }
    constexpr float left = x + .012f, full = gauge - .024f, middle = left + full / 2, bar = y + .0645f, thin = .005f;
    pengvin::rect(left, bar, full, thin, FAINT);
    const float power = std::clamp(c.power, 0.f, 1.f) * full / 2, brake = std::clamp(c.brake, 0.f, 1.f) * full / 2;
    if (brake > 0)
        pengvin::rect(middle - brake, bar, brake, thin, AMBER);
    else if (power > 0)
        pengvin::rect(middle, bar, power, thin, GREEN);
    pengvin::rect(middle - .0006f, bar - .003f, .0012f, thin + .006f, WHITE);
    const std::string state = calm(c.state);
    constexpr float small = .0165f, foot = y + .0755f, foot_high = .0225f;
    put(fit(state, small, full), left, foot, foot_high, small, colour_of(c.state_tone));
    if (c.job) {
        // What the train does comes first, then the pay, then who is on board.
        const auto room = [&] { return width(state, small) + width(line, small) + .008f <= full; };
        snprintf(line, sizeof line, "%zu aboard  $%lld", c.riders, c.pay);
        if (!c.riders || !room())
            snprintf(line, sizeof line, "$%lld", c.pay);
        if (room())
            put(line, left + full, foot, foot_high, small, GREY, 2);
    }
    if (next.empty())
        return;

    // ---- what comes
    constexpr float from = x + gauge, track = from + .014f, words = from + .028f, end = x + gauge + list - .012f, size = .0185f, dash = .0018f;
    pengvin::rect(track - dash / 2, y, dash, high, FAINT);
    for (size_t i = 0; i < next.size(); ++i) {
        const float top = y + high - row * float(i + 1), mid = top + row / 2;
        std::string text, far = next[i].far < 1e8f ? far_text(next[i].far, c.metric) : "";
        uint32_t colour = WHITE;
        float right = end;
        if (next[i].what == STATION) {
            text = c.to;
            pengvin::rect(track - .007f / SHAPE, mid - .007f, .014f / SHAPE, .014f, WHITE);
        } else if (next[i].what == SIGNAL) {
            text = !c.signal_says.empty()         ? c.signal_says
                   : c.signal == Aspect::CLEAR    ? "Signal clear"
                   : c.signal == Aspect::CAUTION ? "Signal at caution"
                                                  : "Stop at signal";
            lamp(track, mid, .0115f, INK);
            lamp(track, mid, .0085f, c.signal == Aspect::CLEAR ? GREEN : c.signal == Aspect::CAUTION ? AMBER : RED);
            if (c.signal != Aspect::CLEAR)
                colour = c.signal == Aspect::CAUTION ? AMBER : RED;
        } else {
            const std::string set = calm(c.switch_set);
            text = set + (c.switch_leads.empty() ? "" : ", to " + c.switch_leads);
            if (c.switch_wrong)
                colour = AMBER;
            // The way that is set is bright, the other one faint. The leg goes to the left only if one of them does.
            const bool to_left = set == "Left", aside = to_left || set == "Right" || set == "Own track";
            constexpr int steps = 12;
            constexpr float tall = .024f;
            for (int part = 0; part < 2; ++part) {
                const bool leg = part == int(aside);  // the bright one last
                const uint32_t shown = leg == aside ? colour : 0x8A9298FF;
                if (!leg)
                    pengvin::rect(track - dash / 2, mid - tall / 2, dash, tall, shown);
                else
                    for (int k = 0; k < steps; ++k)
                        pengvin::rect(track - dash / 2 + (to_left ? -1.f : 1.f) * .0075f * float(k) / steps, mid + .004f - (.004f + tall / 2) * float(k + 1) / steps, dash,
                                      (.004f + tall / 2) / steps * (k ? 1.6f : 1.f), shown);
            }
            if (aside)
                pengvin::rect(track - dash / 2, mid + .004f, dash, tall / 2 - .004f, colour);
            if (!c.switch_key.empty()) {
                right = end - key_wide(c.switch_key, .0165f);
                cap(c.switch_key, right, mid - .0125f, .025f, .0165f);
                right -= .008f;
            }
        }
        put(far, right, top, row, size, colour == WHITE ? GREY : colour, 2);
        put(fit(text, size, right - words - (far.empty() ? 0 : width(far, size) + .008f)), words, top, row, size, colour);
    }
}

// What the freight job asks for now, on foot as well.
struct Task {
    std::string text;       // "Push the cars onto the west dock track and uncouple"
    std::string left;       // "22 min left", "late" or empty
    std::string note;       // where to stop: "stop in 40 m", or empty
};
inline void task(const Task &t) {
    constexpr float size = .0185f, y = .03f, high = .036f, gap = .014f;
    const std::string parts[] = {t.text, t.note, t.left};
    float w = gap;
    for (const std::string &part : parts)
        w += part.empty() ? 0 : width(part, size) + gap;
    float x = .5f - w / 2;
    pengvin::rect(x, y, w, high, SHADE);
    x += gap;
    for (const std::string &part : parts) {
        if (part.empty())
            continue;
        put(part, x, y, high, size, &part == parts ? WHITE : &part == parts + 2 && t.left == "late" ? AMBER : GREY);
        x += width(part, size) + gap;
    }
}

// ---- on foot

// A key and what it does, or without a key a short note. `raised` keeps it clear of the speed panel and its warning.
inline void prompt(const std::string &key, const std::string &what, bool raised) {
    if (what.empty())
        return;
    constexpr float size = .0195f, high = .036f, edge = .01f;
    const float key_w = key.empty() ? 0 : key_wide(key, size) + .008f, w = 2 * edge + key_w + width(what, size), x = .5f - w / 2, y = raised ? .652f : .8f;
    pengvin::rect(x, y, w, high, SHADE);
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
    pengvin::rect(x, y, w, high, SHADE);
    if (!key.empty())
        cap(key, x + edge, y + .004f, high - .008f, size);
    put(text, x + edge + key_w, y, high, size, WHITE);
}

// A line for a place in the world, such as over the arch that shows where to stop. The point is just above that place.
inline void label(float x, float y, const std::string &text, uint32_t rgb) {
    constexpr float size = .0195f, high = .032f;
    const float w = width(text, size) + .016f;
    y = std::max(y - .035f, .075f);
    pengvin::rect(x - w / 2, y, w, high, SHADE);
    pengvin::rect(x - w / 2, y + high - .003f, w, .003f, rgb << 8 | 0xFF);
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
        pengvin::rect(x, y, wide, box, SHADE);
        pengvin::rect(x, y, .0018f, box, WHITE);
        for (size_t i = 0; i < m.said.size(); ++i)
            put(i ? m.said[i] : begin(m.said[i]), x + edge, y + .006f + note * float(i), note, .017f, WHITE);
    }
    if (!m.map && !m.open)
        return;
    pengvin::rect(left, top, wide, end - top, SHADE);
    if (m.map) {
        for (const Dot &d : m.dots) {
            const float w = .0011f * d.size, h = w * SHAPE;
            pengvin::rect(left + wide * (.5f + d.x / 2) - w / 2, top + high * (.5f - d.y / 2) - h / 2, w, h, d.colour);
        }
        lamp(left + wide / 2, top + high / 2, .0045f, WHITE);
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
    constexpr float x = .012f, y = .1f, w = .235f, edge = .009f, head = .036f, row = .0225f;
    pengvin::rect(x, y, w, head + row * float(lines.size()) + .008f, SHADE);
    put(title, x + edge, y, head, .0205f, WHITE);
    for (size_t i = 0; i < lines.size(); ++i)
        put(fit(lines[i], .017f, w - 2 * edge), x + edge, y + head + row * float(i), row, .017f, 0xDCE1E4FF);
}
// A question in the middle of the view, with what was typed so far and a line on the keys.
inline void ask(const std::string &typed, const std::string &keys) {
    constexpr float x = .34f, y = .44f, w = .32f, edge = .012f;
    pengvin::rect(x, y, w, .08f, 0x0C1013E6);
    put(fit(typed, .022f, w - 2 * edge), x + edge, y + .008f, .036f, .022f, WHITE);
    put(keys, x + edge, y + .046f, .024f, .016f, GREY);
}

// What the mod is and its keys.
struct Key {
    std::string key;
    const char *what;
};
inline void controls(const std::string &title, const std::vector<const char *> &about, const std::vector<Key> &keys, const std::vector<const char *> &credits) {
    constexpr float x = .012f, y = .1f, w = .29f, edge = .012f, head = .042f, line = .0215f, row = .0275f, gap = .01f, size = .0175f;
    pengvin::rect(x, y, w, head + line * float(about.size() + credits.size()) + row * float(keys.size()) + 3 * gap, SHADE);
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
