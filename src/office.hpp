// The driver's office: a place on the map where the player picks a timetable and a uniform, and a page of the train menu. The
// page and its keys are depot.cpp's; what its rows say and do is here. Dressing the player is a script of VISE's,
// scripts/off_the_rails_office.luau, which also draws the icon on the map.
#pragma once

#include "career.hpp"
#include "duty.hpp"
#if __has_include("duty_freight.hpp")
#include "duty_freight.hpp"
#endif

#include <pengvin_mod.hpp>

#include <atomic>
#include <cmath>
#include <string>
#include <vector>

namespace office {

constexpr float usual_x = -2102.7f, usual_y = 777.8f;  // beside the big yard north of the airport
constexpr const char *usual_name = "Balsero Railyard";
constexpr float reach = 15;                       // metres around it, at any height: the station has more than one level

struct Uniform {
    const char *key, *name;
    int rank;
};
constexpr Uniform uniforms[] = {
    {"own", "your own clothes", 0},
    {"shift", "shift uniform", 0},  // the one the player saved, and a train driver's until then
    {"driver", "train driver", 0},
    {"vest", "hi-vis vest", 0},  // over what the player wears
    {"track", "track worker", 0},
    {"dock", "dock worker", 2},
    {"senior", "airline uniform", 5},
};
constexpr int uniform_count = int(sizeof uniforms / sizeof *uniforms);

inline std::atomic<bool> enabled{true};  // the setting
inline std::atomic<bool> here{false};    // the player stands at it, on foot
inline std::atomic<bool> opened{false};  // E was pressed there
inline int uniform = 1, chosen = 0;      // in the menu
inline std::vector<duty::Offer> offers;
inline std::string current;

inline void place(float &x, float &y) {
    const career::Driver d = career::now();
    x = d.moved ? d.office_x : usual_x, y = d.moved ? d.office_y : usual_y;
}
inline std::string where() { return career::now().moved ? "where you put it" : std::string("at ") + usual_name; }

inline void tell(const char *name, const std::string &payload) {
    const auto &events = pengvin::host->events;
    events.emit(events.ctx, PENGVIN_UTF8_LIT("vise:emit_event"),
                pengvin::utf8((std::string("{\"name\":\"off_the_rails:") + name + "\",\"payload\":" + payload + "}").c_str()), PENGVIN_EVENT_EXCLUDE_SELF);
}
// Again every few seconds: the script may start later than the mod.
inline void show_on_map(bool on) {
    float x, y;
    place(x, y);
    char text[96];
    snprintf(text, sizeof text, "{\"show\":%s,\"x\":%.1f,\"y\":%.1f}", on ? "true" : "false", double(x), double(y));
    tell("office", text);
}

// Where the player is, a few times a second.
inline void look(float x, float y, bool on_foot) {
    float at_x, at_y;
    place(at_x, at_y);
    here = enabled && on_foot && std::hypot(x - at_x, y - at_y) < reach;
}
// E at the office. Only ever taken from the game there.
inline bool key(uint8_t vk, bool down, uint8_t modifiers, bool busy) {
    static std::atomic<bool> took{false};
    if (vk != PENGVIN_VK_E)
        return false;
    if (!down)
        return took.exchange(false);
    if (!here || busy || modifiers)
        return took;
    if (!took.exchange(true))
        opened = true;
    return true;
}

constexpr const char *freight_id = "freight";
inline bool freight_runs() {
#if __has_include("duty_freight.hpp")
    return duty::freight_on;
#else
    return false;
#endif
}
inline void refresh() {
    offers = duty::offers ? duty::offers() : std::vector<duty::Offer>{};
#if __has_include("duty_freight.hpp")
    // The freight job that is offered next comes after the timetables.
    if (const duty::FreightOffer &f = duty::freight; !f.type.empty()) {
        duty::Offer o;
        o.id = freight_id, o.name = f.type, o.rank = f.rank, o.free = f.why_not.empty(), o.why_not = f.why_not;
        o.service = f.type, o.route = f.from + " to " + f.to, o.train = f.load, o.pays = f.pays;
        if (f.from.empty() || f.to.empty())
            o.route = f.from + f.to;
        offers.push_back(std::move(o));
    }
#endif
    current = duty::current ? duty::current() : std::string();
    if (chosen >= int(offers.size()))
        chosen = 0;
}

// ---- the rows

inline std::string rank_row() { return "Rank: " + career::standing(); }
inline std::string timetable_row() {
    if (offers.empty())
        return "Timetable: none yet";
    const duty::Offer &o = offers[size_t(chosen)];
    std::string text = (o.id == freight_id ? "Job: < " : "Timetable: < ") + o.name + " >";
    if (o.id == freight_id && freight_runs())
        return text + " yours";
    if (!current.empty() && o.id == current)
        return text + " yours";
    if (!career::allowed(o.rank))
        return text + " from " + career::name_of(o.rank);
    return text + (!o.free ? " not now" : o.leaves.empty() ? "" : " " + o.leaves);
}
inline std::string uniform_row() {
    const Uniform &u = uniforms[uniform];
    return std::string("Uniform: < ") + u.name + " >" + (career::allowed(u.rank) ? "" : std::string(" from ") + career::name_of(u.rank));
}

// Each gives what to say, or nothing.
inline std::string go_there() { return "go to the driver's office first. It is " + where() + ", with an icon on the map"; }
inline std::string press_timetable() {
    if (offers.empty())
        return "there are no timetables to choose from yet";
    if (!here)
        return go_there();
    const duty::Offer o = offers[size_t(chosen)];
    if (!current.empty() && o.id == current) {
        if (duty::give_back)
            duty::give_back();
        refresh();
        return "you gave back the timetable " + o.name;
    }
    if (!career::allowed(o.rank))
        return career::why_not(o.rank);
    if (!o.free)
        return o.why_not.empty() ? "this timetable is taken. Choose another one" : o.why_not;
#if __has_include("duty_freight.hpp")
    if (o.id == freight_id) {
        if (freight_runs())
            return "you have a freight job already";
        if (!current.empty())
            return "give back your timetable first";
        duty::take_freight = true;
        return "your job is " + o.name + (o.train.empty() ? "" : ": " + o.train);
    }
#endif
    std::string why;
    if (!duty::take || !duty::take(o.id, why))
        return why.empty() ? "this timetable cannot be started now" : why;
    refresh();
    return "your timetable is " + o.name + (o.depot.empty() ? "" : ". Your train is on " + o.depot);
}
inline std::string press_uniform() {
    const Uniform &u = uniforms[uniform];
    if (!here)
        return go_there();
    if (!career::allowed(u.rank))
        return std::string("this uniform is for ranks from ") + career::name_of(u.rank);
    tell("uniform", std::string("{\"wear\":\"") + u.key + "\"}");
    return u.rank == 0 && uniform == 0 ? "changing back into your own clothes" : std::string("changing into: ") + u.name;
}
// What the player wears now becomes the shift uniform. The script says how it went.
inline std::string press_save(bool on_foot) {
    if (!here || !on_foot)
        return go_there();
    tell("uniform", "{\"wear\":\"save\"}");
    uniform = 1;
    return "saving what you wear as your shift uniform";
}
inline std::string press_place(float x, float y, bool on_foot) {
    if (!on_foot)
        return "get out first and stand where the office should be";
    career::move_office(x, y);
    show_on_map(true);
    return "the driver's office is here now";
}
template <class T> void turn(T &value, int by, int many) {
    if (many > 0)
        value = ((value + by) % many + many) % many;
}

// Text in lines of so many letters at most. All but the first are set in.
inline void wrap(std::vector<std::string> &lines, std::string text, size_t most = 46) {
    for (bool first = true; !text.empty(); first = false) {
        const std::string before = first ? "" : "    ";
        size_t cut = text.size();
        if (before.size() + text.size() > most)
            if (cut = text.rfind(' ', most - before.size()); cut == std::string::npos || !cut)
                cut = most - before.size();
        lines.push_back(before + text.substr(0, cut));
        text.erase(0, text.find_first_not_of(' ', cut));
    }
}
// Beside the open page while the timetable row is chosen: all there is to choose from, and more about the chosen one.
inline std::vector<std::string> timetables() {
    std::vector<std::string> lines;
    for (const duty::Offer &o : offers) {
        const bool yours = o.id == freight_id ? freight_runs() : !current.empty() && o.id == current;
        lines.push_back((&o == &offers[size_t(chosen)] ? "> " : "   ") + o.name +
                        (yours ? ", yours" : !career::allowed(o.rank) ? std::string(", from ") + career::name_of(o.rank) : !o.free ? ", not now" : o.leaves.empty() ? "" : ", " + o.leaves));
    }
    if (offers.empty())
        return {"There are none yet"};
    const duty::Offer &o = offers[size_t(chosen)];
    lines.push_back("");
    const auto line = [&](const char *what, const std::string &text) {
        if (!text.empty())
            wrap(lines, what + text);
    };
    const bool freight = o.id == freight_id, yours = freight ? freight_runs() : !current.empty() && o.id == current;
    line("Service: ", o.service);
    line("Route: ", o.route);
    line(freight ? "Load: " : "Train: ", o.train);
    line("Collect at: ", o.collect);
    line("Time: ", o.takes);
    line("Pays: ", o.pays);
    line("", yours                       ? freight ? "This is your job now" : "This is yours. Your train is on " + (o.depot.empty() ? "its line" : o.depot)
             : !career::allowed(o.rank) ? "For ranks from " + std::string(career::name_of(o.rank))
             : !o.free                   ? o.why_not
             : here                      ? "Press Enter to take it"
                                         : "Go to the driver's office to take it");
    return lines;
}
// Beside the open page: every rank, and what it unlocks.
inline std::vector<std::string> board() {
    std::vector<std::string> lines;
    const int mine = career::rank();
    for (int r = 0; r <= career::top_rank; ++r) {
        const career::Rank &one = career::ranks[r];
        lines.push_back(std::string(r == mine ? "> " : "") + one.name + (r ? ", " + career::number(one.xp) + " XP" : "") + (r < mine ? ", done" : ""));
        lines.push_back(std::string("    ") + one.unlocks + ", pay " + std::to_string(one.pay) + "%");
    }
    const career::Driver d = career::now();
    lines.push_back("");
    lines.push_back("Driven: " + career::number(int64_t(d.metres / 1000)) + " km, " + career::number(d.stops) + " stops, " + career::number(d.timetables) +
                    " timetables");
    return lines;
}

}  // namespace office
