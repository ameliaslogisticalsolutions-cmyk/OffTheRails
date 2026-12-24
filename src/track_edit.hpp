// The track editor's own work: lines of nodes in files, a selection, changes that can be undone, and track packs.
// Knows nothing of the game, so that it can be tested without it. editor.hpp is the part in the game.
//
// A line is my-track-<number>.csv, "x,y,z,aside" a row. Only the rows of nodes that change are written anew; every other
// byte of a file stays as it was. Before the first change of a line since the game started, its file is copied to
// track-backups/<time>/.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace track_edit {

namespace fs = std::filesystem;
constexpr int most_lines = 200;  // numbers from 1 to 199, as in the rest of the mod
constexpr size_t most_undo = 200, most_file = 4 << 20;

struct Pos {
    double x = 0, y = 0, z = 0;
};
inline Pos operator+(Pos a, Pos b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Pos operator-(Pos a, Pos b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline double length(Pos p) { return std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z); }

struct Node {
    Pos at;
    size_t row = 0;    // which row of the file
    std::string rest;  // what follows the three numbers there
};
struct Line {
    std::string text;  // the whole file
    std::vector<Node> nodes;
    // Written by Hi-Rail: 999 on every row. Those nodes are 1 m above the rails, others where a player's middle was.
    bool felt = false;
};

inline std::vector<std::string> rows_of(const std::string &text) {
    std::vector<std::string> rows;
    for (size_t from = 0; from < text.size();) {
        const size_t to = std::min(text.find('\n', from), text.size() - 1);
        rows.push_back(text.substr(from, to - from + 1));
        from = to + 1;
    }
    return rows;
}
inline Line parse(std::string text) {
    Line line;
    const std::vector<std::string> rows = rows_of(text);
    size_t far = 0;
    for (size_t i = 0; i < rows.size(); ++i) {
        Node n;
        int used = 0;
        if (sscanf(rows[i].c_str(), "%lf,%lf,%lf%n", &n.at.x, &n.at.y, &n.at.z, &used) != 3 || !std::isfinite(n.at.x) ||
            !std::isfinite(n.at.y) || !std::isfinite(n.at.z))
            continue;
        n.row = i;
        n.rest = rows[i].substr(size_t(used));
        while (!n.rest.empty() && (n.rest.back() == '\n' || n.rest.back() == '\r'))
            n.rest.pop_back();
        far += n.rest.size() > 1 && atof(n.rest.c_str() + 1) >= 999;
        line.nodes.push_back(std::move(n));
    }
    line.felt = line.nodes.size() >= 3 && far == line.nodes.size();
    line.text = std::move(text);
    return line;
}
inline std::string row_text(const Pos &at, const std::string &rest) {
    char text[96];
    snprintf(text, sizeof text, "%.3f,%.3f,%.3f", at.x, at.y, at.z);
    return text + rest + "\n";
}

struct Ref {
    int line = 0;
    size_t node = 0;
    bool operator<(const Ref &o) const { return line != o.line ? line < o.line : node < o.node; }
    bool operator==(const Ref &o) const { return line == o.line && node == o.node; }
};
using Selection = std::set<Ref>;

// One step that can be undone: the files it changed, whole, before and after. None is no file.
struct Step {
    std::string what;
    std::map<int, std::pair<std::optional<std::string>, std::optional<std::string>>> files;
    Selection before, after;
    int kind = 0;
};
struct Pack {
    std::string file, name, author;
    std::vector<std::string> lines;
    size_t nodes = 0;
    bool on = false;
    std::string wrong;  // why it cannot be used
};

inline uint64_t mark_of(const std::string &text) {  // FNV-1a, the same on every computer
    uint64_t h = 0xCBF29CE484222325;
    for (unsigned char c : text)
        h = (h ^ c) * 0x100000001B3;
    return h;
}
inline std::string count_of(size_t n, const char *one) { return std::to_string(n) + " " + one + (n == 1 ? "" : "s"); }

// Along the nodes. A step of more than 100 m is no track: the mod starts a new piece there.
inline double step_length(const Pos &a, const Pos &b) {
    const double d = length(b - a);
    return d > 100 ? 0 : d;
}
inline double length_of(const std::vector<Node> &nodes, size_t from = 0, size_t to = size_t(-1)) {
    double all = 0;
    for (size_t i = from + 1; i < nodes.size() && i <= to; ++i)
        all += step_length(nodes[i - 1].at, nodes[i].at);
    return all;
}

class Store {
public:
    std::map<int, Line> lines;
    Selection selected;
    std::string error;     // why the last thing did not work
    std::set<int> changed;  // lines whose files are different now. The caller empties it

    void open(const std::string &folder) {
        dir = folder;
        reload();
    }

    // Takes in what others wrote to the files. True if anything did.
    bool reload() {
        bool any = false;
        for (int n = 1; n < most_lines; ++n) {
            const Stamp now = stamp_of(path(n));
            const auto old = stamps.find(n);
            if (old == stamps.end() ? !now.there : old->second == now)
                continue;
            any = true;
            std::optional<std::string> text = now.there ? read(path(n)) : std::nullopt;
            take(n, text);
            if (text)
                stamps[n] = now;
        }
        if (any)
            prune();
        return any;
    }

    const Node *node(const Ref &r) const {
        const auto l = lines.find(r.line);
        return l != lines.end() && r.node < l->second.nodes.size() ? &l->second.nodes[r.node] : nullptr;
    }

    // ---- the selection

    void toggle(const Ref &r) {
        if (node(r) && !selected.erase(r))
            selected.insert(r);
    }
    void select_line(int n) {
        if (const auto l = lines.find(n); l != lines.end())
            for (size_t i = 0; i < l->second.nodes.size(); ++i)
                selected.insert({n, i});
    }
    bool select_between(const Ref &a, const Ref &b) {
        if (!node(a) || !node(b) || a.line != b.line)
            return fail("those two nodes are not on the same line");
        for (size_t i = std::min(a.node, b.node); i <= std::max(a.node, b.node); ++i)
            selected.insert({a.line, i});
        return true;
    }
    size_t select_near(const Pos &here, double reach) {
        size_t n = 0;
        for (const auto &[number, l] : lines)
            for (size_t i = 0; i < l.nodes.size(); ++i)
                if (length(l.nodes[i].at - here) <= reach)
                    n += selected.insert({number, i}).second;
        return n;
    }
    std::set<int> selected_lines() const {
        std::set<int> all;
        for (const Ref &r : selected)
            all.insert(r.line);
        return all;
    }

    // How long the track between the picked nodes is. Two on one line: all the way from one to the other. More: only between
    // nodes that follow each other.
    double selected_length() const {
        double all = 0;
        const bool two = selected.size() == 2;
        for (auto i = selected.begin(); i != selected.end(); ++i)
            if (const auto next = std::next(i); next != selected.end() && next->line == i->line && (two || next->node == i->node + 1) && node(*next))
                all += length_of(lines.at(i->line).nodes, i->node, next->node);
        return all;
    }

    // ---- changes. Each is one step, and is in the files when it returns true.

    // more: goes on with the step before it, if that was a move of the same nodes.
    bool move(const Pos &by, bool more = false) {
        if (selected.empty())
            return fail("no node is selected");
        if (!(length(by) < 5000))
            return fail("that is too far");
        Step s;
        for (const int n : selected_lines()) {
            const Line &l = lines.at(n);
            std::vector<std::string> rows = rows_of(l.text);
            for (const Ref &r : selected)
                if (r.line == n) {
                    const Node &q = l.nodes[r.node];
                    rows[q.row] = row_text(q.at + by, q.rest);
                }
            s.files[n] = {l.text, together(rows)};
        }
        s.what = "move " + count_of(selected.size(), "node");
        s.before = s.after = selected;
        s.kind = 1;
        return apply(std::move(s), more);
    }
    bool erase() {
        if (selected.empty())
            return fail("no node is selected");
        Step s;
        for (const int n : selected_lines()) {
            const Line &l = lines.at(n);
            std::vector<std::string> rows = rows_of(l.text);
            size_t left = l.nodes.size();
            for (const Ref &r : selected)
                if (r.line == n)
                    rows[l.nodes[r.node].row].clear(), --left;
            s.files[n] = {l.text, left ? std::optional<std::string>(together(rows)) : std::nullopt};
        }
        s.what = "delete " + count_of(selected.size(), "node");
        s.before = selected;
        return apply(std::move(s));
    }
    // Nothing selected: a new line starts there. One node: the line goes on from it, or is led over there between two nodes. Two
    // that follow each other: new ones between them, on a curve, and the place does not count.
    // placed: how high above the rails that place is.
    bool add(const Pos &at, double placed = .6) {
        if (selected.empty()) {
            const int n = free_number();
            if (!n)
                return fail("there are 199 lines already, and that is the most");
            Step s;
            s.files[n] = {std::nullopt, row_text(at, ",0.00")};
            s.what = "start a line";
            s.after = {{n, 0}};
            return apply(std::move(s));
        }
        const Ref a = *selected.begin(), b = *selected.rbegin();
        const auto found = lines.find(a.line);
        if (selected.size() > 2 || a.line != b.line || (selected.size() == 2 && b.node != a.node + 1))
            return fail("select one node, or two that follow each other");
        const Line &l = found->second;
        const std::vector<Node> &q = l.nodes;
        std::vector<std::string> rows = rows_of(l.text);
        if (!rows.empty() && rows.back().back() != '\n')
            rows.back() += '\n';
        Step s;
        s.before = selected;
        std::string added;
        size_t row;
        if (selected.size() == 2) {
            const Pos p1 = q[a.node].at, p2 = q[b.node].at;
            const double far = length(p2 - p1);
            // Only close neighbours say which way the track runs there.
            const auto beside = [&](const Pos &end, const Pos &other, const Pos *next) {
                const double gap = next ? length(end - *next) : 0;
                if (gap < .3 || gap > 40)
                    return end + end - other;
                const double k = far / gap;
                return Pos{end.x + (next->x - end.x) * k, end.y + (next->y - end.y) * k, end.z + (next->z - end.z) * k};
            };
            const Pos p0 = beside(p1, p2, a.node ? &q[a.node - 1].at : nullptr);
            const Pos p3 = beside(p2, p1, b.node + 1 < q.size() ? &q[b.node + 1].at : nullptr);
            const size_t n = std::clamp<size_t>(size_t(std::max(0., std::round(far / 5) - 1)), 1, 400);
            for (size_t i = 1; i <= n; ++i) {
                const double t = double(i) / double(n + 1);
                const auto curve = [t](double a0, double a1, double a2, double a3) {
                    return .5 * (2 * a1 + (a2 - a0) * t + (2 * a0 - 5 * a1 + 4 * a2 - a3) * t * t + (3 * a1 - a0 - 3 * a2 + a3) * t * t * t);
                };
                added += row_text({curve(p0.x, p1.x, p2.x, p3.x), curve(p0.y, p1.y, p2.y, p3.y), curve(p0.z, p1.z, p2.z, p3.z)}, q[a.node].rest);
                s.after.insert({a.line, a.node + i});
            }
            row = q[b.node].row;
            s.what = "add " + count_of(n, "node");
        } else {
            Pos p = at;
            if (l.felt)
                p.z += 1 - placed;
            if (length(p - q[a.node].at) < .3)
                return fail("there is a node here already. Move on a little first");
            // Between two nodes it goes on the side where the line gets the least longer. The closer neighbour would be wrong at
            // the edge of a long gap.
            const auto longer = [&](const Pos &other) { return length(p - other) + length(p - q[a.node].at) - length(other - q[a.node].at); };
            bool after = a.node + 1 == q.size();
            if (a.node && !after)
                after = longer(q[a.node + 1].at) < longer(q[a.node - 1].at);
            // At the start of a line it goes before it, unless it lies between the first two.
            if (!a.node && q.size() > 1)
                after = length(p - q[1].at) < length(q[0].at - q[1].at);
            added = row_text(p, q[a.node].rest);
            row = q[a.node].row + after;
            s.after = {{a.line, a.node + after}};
            s.what = "add 1 node";
        }
        rows.insert(rows.begin() + long(row), added);
        s.files[a.line] = {l.text, together(rows)};
        return apply(std::move(s));
    }

    bool undo() { return back_or_on(done, undone, true); }
    bool redo() { return back_or_on(undone, done, false); }
    std::string can_undo() const { return done.empty() ? std::string() : done.back().what; }
    std::string can_redo() const { return undone.empty() ? std::string() : undone.back().what; }

    // ---- packs: lines of track in one file, to give to others. packs/<name>.track

    std::vector<Pack> packs() {
        std::vector<Pack> all;
        const std::vector<Owned> own = owned();
        std::error_code bad;
        for (fs::directory_iterator i(dir + "/packs", bad), end; !bad && i != end && all.size() < 200; i.increment(bad)) {
            if (i->path().extension() != ".track")
                continue;
            Pack p = read_pack(i->path().string());
            p.file = i->path().filename().string();
            p.on = std::any_of(own.begin(), own.end(), [&](const Owned &o) { return o.pack == p.file; });
            all.push_back(std::move(p));
        }
        std::sort(all.begin(), all.end(), [](const Pack &a, const Pack &b) { return a.file < b.file; });
        return all;
    }
    // Never over one that is there.
    bool save_pack(std::string name, std::string author, const std::set<int> &numbers, std::string *file = nullptr) {
        name = clean(name), author = clean(author);
        std::string slug;
        for (char c : name)
            slug += isalnum(static_cast<unsigned char>(c)) ? c : '-';
        if (name.empty() || slug.find_first_not_of('-') == std::string::npos)
            return fail("a pack needs a name");
        std::string text = "Off The Rails track pack 1\nname=" + name + "\nauthor=" + author + "\n";
        size_t n = 0;
        for (int number : numbers)
            if (const auto l = lines.find(number); l != lines.end() && !l->second.nodes.empty()) {
                text += "line\n", ++n;
                for (const Node &q : l->second.nodes)
                    text += row_text(q.at, tidy(q.rest));
            }
        if (!n)
            return fail("select a node of each line that belongs in the pack first");
        std::error_code bad;
        fs::create_directories(dir + "/packs", bad);
        const std::string to = dir + "/packs/" + slug + ".track";
        if (fs::exists(to, bad))
            return fail("there is a pack with that name already");
        if (!write(to, text))
            return fail("the pack could not be saved");
        if (file)
            *file = slug + ".track";
        return true;
    }
    // Copies the lines of a pack to free numbers. The ones that are there already are left out.
    bool pack_on(const std::string &file, size_t *added = nullptr) {
        reload();
        const Pack p = read_pack(dir + "/packs/" + file);
        if (!p.wrong.empty())
            return fail(p.wrong);
        std::vector<Owned> own = owned();
        if (std::any_of(own.begin(), own.end(), [&](const Owned &o) { return o.pack == file; }))
            return fail("this pack is on already");
        std::map<int, std::string> files;
        std::set<uint64_t> there;
        for (const auto &[n, l] : lines)
            there.insert(places_mark(l));
        int n = 0;
        for (const std::string &text : p.lines) {
            if (!there.insert(places_mark(parse(text))).second)
                continue;
            do
                ++n;
            while (n < most_lines && taken(n));
            if (n >= most_lines)
                return fail("there is no room for it: 199 lines is the most");
            files[n] = text;
        }
        if (files.empty())
            return fail("you have all lines of this pack already");
        // First what belongs to the pack: if the rest fails halfway, turning it off takes away what was copied.
        for (const auto &[number, text] : files)
            own.erase(std::remove_if(own.begin(), own.end(), [&, k = number](const Owned &o) { return o.number == k; }), own.end()),
                own.push_back({number, mark_of(text), file});
        if (!save_owned(own))
            return fail("the pack could not be turned on: its list could not be saved");
        for (const auto &[number, text] : files)
            if (!put(number, text)) {
                const std::string why = error;
                pack_off(file);
                return fail(why);
            }
        if (added)
            *added = files.size();
        return true;
    }
    std::set<int> lines_of_pack(const std::string &file) const {
        std::set<int> all;
        for (const Owned &o : owned())
            if (o.pack == file && lines.count(o.number))
                all.insert(o.number);
        return all;
    }
    // Lines that were changed since are the player's now, and stay.
    bool pack_off(const std::string &file, size_t *kept = nullptr) {
        reload();
        std::vector<Owned> own = owned(), left;
        size_t stay = 0;
        bool good = true;
        for (const Owned &o : own) {
            if (o.pack != file) {
                left.push_back(o);
                continue;
            }
            const auto l = lines.find(o.number);
            if (l == lines.end())
                continue;
            if (mark_of(l->second.text) != o.mark)
                ++stay;
            else if (!put(o.number, std::nullopt))
                left.push_back(o), good = false;
        }
        if (kept)
            *kept = stay;
        prune();
        if (!save_owned(left))
            return fail("the list of packs could not be saved");
        return good || fail("not all lines of the pack could be taken out");
    }

private:
    struct Stamp {
        bool there = false;
        long long size = 0, s = 0, ns = 0;
        unsigned long long node = 0;
        bool operator==(const Stamp &o) const { return there == o.there && size == o.size && s == o.s && ns == o.ns && node == o.node; }
    };
    struct Owned {
        int number;
        uint64_t mark;
        std::string pack;
    };
    std::string dir, backups;
    std::map<int, Stamp> stamps;
    std::set<int> kept;  // lines that have a copy by now
    std::vector<Step> done, undone;

    bool fail(const std::string &why) {
        error = why;
        return false;
    }
    std::string path(int n) const { return dir + "/my-track-" + std::to_string(n) + ".csv"; }
    static Stamp stamp_of(const std::string &name) {
        struct stat q;
        if (stat(name.c_str(), &q) != 0)
            return {};
        return {true, (long long)(q.st_size), (long long)(q.st_mtim.tv_sec), (long long)(q.st_mtim.tv_nsec), (unsigned long long)(q.st_ino)};
    }
    static std::optional<std::string> read(const std::string &name) {
        FILE *f = fopen(name.c_str(), "rb");
        if (!f)
            return std::nullopt;
        std::string text;
        char part[8192];
        for (size_t n; text.size() < most_file && (n = fread(part, 1, sizeof part, f)) > 0;)
            text.append(part, n);
        const bool bad = ferror(f);
        fclose(f);
        return bad ? std::nullopt : std::optional<std::string>(std::move(text));
    }
    // Whole or not at all, also if the computer stops halfway.
    static bool write(const std::string &name, const std::string &text) {
        const std::string part = name + ".new";
        FILE *f = fopen(part.c_str(), "wb");
        if (!f)
            return false;
        bool good = fwrite(text.data(), 1, text.size(), f) == text.size() && fflush(f) == 0 && fsync(fileno(f)) == 0;
        good = fclose(f) == 0 && good;
        if (good && rename(part.c_str(), name.c_str()) == 0)
            return true;
        ::remove(part.c_str());
        return false;
    }
    static std::string together(const std::vector<std::string> &rows) {
        std::string text;
        for (const std::string &r : rows)
            text += r;
        return text;
    }
    void take(int n, const std::optional<std::string> &text) {
        if (text)
            lines[n] = parse(*text);
        else
            lines.erase(n), stamps.erase(n);
    }
    void prune() {
        for (auto i = selected.begin(); i != selected.end();)
            i = node(*i) ? std::next(i) : selected.erase(i);
    }
    bool taken(int n) const { return lines.count(n) || stamp_of(path(n)).there; }
    int free_number() const {
        for (int n = 1; n < most_lines; ++n)
            if (!taken(n))
                return n;
        return 0;
    }
    bool keep_copy(int n) {
        if (kept.count(n) || !lines.count(n))
            return true;
        std::error_code bad;
        if (backups.empty()) {
            char name[64];
            const time_t now = time(nullptr);
            struct tm at;
            localtime_r(&now, &at);
            strftime(name, sizeof name, "/track-backups/%Y-%m-%d-%H%M%S", &at);
            std::string to = dir + name;
            for (int i = 2; fs::exists(to, bad); ++i)
                to = dir + name + "-" + std::to_string(i);
            fs::create_directories(to, bad);
            if (bad)
                return false;
            backups = to;
        }
        if (!write(backups + "/my-track-" + std::to_string(n) + ".csv", lines.at(n).text))
            return false;
        kept.insert(n);
        return true;
    }
    // The one place where a line's file is written.
    bool put(int n, const std::optional<std::string> &text) {
        if (!keep_copy(n))
            return fail("the line could not be copied first, so nothing was changed. Is the disk full?");
        if (text ? !write(path(n), *text) : ::remove(path(n).c_str()) != 0 && stamp_of(path(n)).there)
            return fail("my-track-" + std::to_string(n) + " could not be saved");
        take(n, text);
        if (text)
            stamps[n] = stamp_of(path(n));
        changed.insert(n);
        return true;
    }
    bool is_now(int n, const std::optional<std::string> &text) const {
        const auto l = lines.find(n);
        return text ? l != lines.end() && l->second.text == *text : l == lines.end();
    }
    // All files of a step, or none of them.
    bool write_step(const Step &s, bool back) {
        reload();
        for (const auto &[n, both] : s.files)
            if (!is_now(n, back ? both.second : both.first))
                return fail("my-track-" + std::to_string(n) + " was changed in another way since");
        std::vector<int> written;
        for (const auto &[n, both] : s.files) {
            if (put(n, back ? both.first : both.second)) {
                written.push_back(n);
                continue;
            }
            const std::string why = error;
            for (int w : written)
                put(w, back ? s.files.at(w).second : s.files.at(w).first);
            return fail(why);
        }
        return true;
    }
    bool apply(Step s, bool more = false) {
        if (!write_step(s, false)) {
            prune();
            return false;
        }
        selected = s.after;
        undone.clear();
        const auto follows = [&](const Step &last) {
            return last.kind == s.kind && last.after == s.before && std::all_of(s.files.begin(), s.files.end(), [&](const auto &f) {
                const auto i = last.files.find(f.first);
                return i != last.files.end() && i->second.second == f.second.first;
            });
        };
        if (more && !done.empty() && follows(done.back())) {
            for (auto &[n, both] : s.files)
                done.back().files.at(n).second = std::move(both.second);
            return true;
        }
        done.push_back(std::move(s));
        if (done.size() > most_undo)
            done.erase(done.begin());
        return true;
    }
    bool back_or_on(std::vector<Step> &from, std::vector<Step> &to, bool back) {
        if (from.empty())
            return fail(back ? "there is nothing to undo" : "there is nothing to redo");
        if (!write_step(from.back(), back)) {
            prune();
            return false;
        }
        Step s = std::move(from.back());
        from.pop_back();
        selected = back ? s.before : s.after;
        s.kind = 0;  // a move after this is a step of its own
        to.push_back(std::move(s));
        return true;
    }

    static std::string clean(const std::string &text) {
        std::string out;
        for (char c : text)
            if (static_cast<unsigned char>(c) >= 32 && c != 127 && out.size() < 40)
                out += c;
        while (!out.empty() && out.back() == ' ')
            out.pop_back();
        out.erase(0, std::min(out.find_first_not_of(' '), out.size()));
        return out;
    }
    static std::string tidy(const std::string &rest) {  // only the one number that means something
        char text[32];
        const double aside = rest.size() > 1 ? atof(rest.c_str() + 1) : 0;
        snprintf(text, sizeof text, ",%.2f", std::isfinite(aside) ? std::clamp(aside, 0., 999.) : 0.);
        return text;
    }
    static uint64_t places_mark(const Line &l) {
        std::string all;
        for (const Node &q : l.nodes)
            all += row_text(q.at, "");
        return mark_of(all);
    }
    // Made by someone else, so nothing in it is taken as it is.
    static Pack read_pack(const std::string &name) {
        Pack p;
        p.name = fs::path(name).stem().string();
        const auto text = read(name);
        const auto wrong = [&](const char *why) {
            p.wrong = why, p.lines.clear(), p.nodes = 0;
            return p;
        };
        if (!text)
            return wrong("this pack cannot be read");
        if (text->size() >= most_file)
            return wrong("this pack is too large");
        const std::vector<std::string> rows = rows_of(*text);
        if (rows.empty() || rows[0].rfind("Off The Rails track pack 1", 0) != 0)
            return wrong("this is not a track pack, or it needs a newer version of the mod");
        bool in = false;
        for (size_t i = 1; i < rows.size(); ++i) {
            const std::string &r = rows[i];
            if (!in && r.rfind("name=", 0) == 0) {
                if (const std::string is = clean(r.substr(5)); !is.empty())
                    p.name = is;
            } else if (!in && r.rfind("author=", 0) == 0) {
                p.author = clean(r.substr(7));
            } else if (r.rfind("line", 0) == 0) {
                in = true;
                p.lines.emplace_back();
            } else if (in) {
                const Line one = parse(r);
                if (one.nodes.empty())
                    continue;
                const Pos at = one.nodes[0].at;
                if (std::fabs(at.x) > 20000 || std::fabs(at.y) > 20000 || std::fabs(at.z) > 3000)
                    return wrong("this pack has nodes that are off the map");
                p.lines.back() += row_text(at, tidy(one.nodes[0].rest));
                ++p.nodes;
            }
        }
        p.lines.erase(std::remove(p.lines.begin(), p.lines.end(), std::string()), p.lines.end());
        if (p.lines.empty())
            return wrong("this pack has no track in it");
        if (p.lines.size() > 100)
            return wrong("this pack has more than 100 lines");
        return p;
    }
    // Which lines came from which pack: "number,mark,pack".
    std::vector<Owned> owned() const {
        std::vector<Owned> all;
        if (const auto text = read(dir + "/packs-on.csv"))
            for (const std::string &r : rows_of(*text)) {
                Owned o{};
                unsigned long long mark;
                int used = 0;
                if (sscanf(r.c_str(), "%d,%llx,%n", &o.number, &mark, &used) == 2 && used && o.number > 0 && o.number < most_lines) {
                    o.mark = mark, o.pack = r.substr(size_t(used));
                    while (!o.pack.empty() && o.pack.back() == '\n')
                        o.pack.pop_back();
                    all.push_back(std::move(o));
                }
            }
        return all;
    }
    bool save_owned(const std::vector<Owned> &all) const {
        std::string text;
        for (const Owned &o : all) {
            char row[48];
            snprintf(row, sizeof row, "%d,%016llx,", o.number, static_cast<unsigned long long>(o.mark));
            text += row + o.pack + "\n";
        }
        return write(dir + "/packs-on.csv", text);
    }
};

}  // namespace track_edit
