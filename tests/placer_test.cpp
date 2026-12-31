// The object placer without the game: its file, undo and geometry.
#include "placer_core.hpp"

#include <cstdio>
#include <cstdlib>

using namespace placing;
static int bad = 0, count = 0;
#define CHECK(c) do { ++count; if (!(c)) ++bad, printf("FAIL line %d: %s\n", __LINE__, #c); } while (0)
static bool close(V a, V b, float by = .002f) { return length(a - b) < by; }
static std::string all_of(const std::filesystem::path &p) {
    std::ifstream in(p);
    return {std::istreambuf_iterator<char>(in), {}};
}

int main() {
    namespace fs = std::filesystem;
    char dir_name[] = "/tmp/placer_test_XXXXXX";
    const fs::path dir = mkdtemp(dir_name), data = dir / "data", mod = dir / "mod";
    fs::create_directories(data), fs::create_directories(mod / "objects");

    // A number that the game is known to have for a name.
    CHECK(model_of("prop_am_rail_sleepers_01a") != 0 && model_of("train") == 0xB93E52D4DD9036FF && model_of("freight") == 0x9C1EF98E53D915CF);
    CHECK(plain("prop_am_bench_wait_03a") == "bench wait 03a" && plain("lo_x") == "lo x");
    CHECK(matches("prop_am_bench_wait_03a", "wait ben") && !matches("prop_am_bench_01a", "bench wait") && matches("x", ""));

    // The turned directions: right-handed, and the same as turning step by step.
    for (const Turn t : {Turn{0, 0, 90}, Turn{30, 0, 0}, Turn{0, 40, 0}, Turn{25, -70, 130}, Turn{-80, 170, -45}}) {
        const Axes a = axes_of(t);
        CHECK(std::fabs(length(a.x) - 1) < 1e-4f && std::fabs(dot(a.x, a.y)) < 1e-4f && std::fabs(dot(a.y, a.z)) < 1e-4f);
        const V cross{a.x.y * a.y.z - a.x.z * a.y.y, a.x.z * a.y.x - a.x.x * a.y.z, a.x.x * a.y.y - a.x.y * a.y.x};
        CHECK(close(cross, a.z));
    }
    CHECK(close(axes_of({0, 0, 90}).y, {-1, 0, 0}) && close(axes_of({90, 0, 0}).y, {0, 0, 1}) && close(axes_of({0, 90, 0}).z, {1, 0, 0}));

    // On a floor, a wall and a ceiling: it touches and doesn't go through, however it is turned.
    const Box box{{-1, -.3f, -.1f}, {1, .5f, 1.4f}};
    for (const V n : {V{0, 0, 1}, V{1, 0, 0}, V{0, -1, 0}, V{0, 0, -1}, V{.6f, 0, .8f}})
        for (const Turn t : {Turn{}, Turn{0, 0, 33}, Turn{20, 10, 200}}) {
            const V hit{100, 200, 30};
            Thing thing{1, 2, "", resting(t, box, hit, n), t};
            V c[8];
            corners(thing, box, c);
            float least = 1e9f;
            for (const V p : c)
                least = std::min(least, dot(p - hit, n));
            CHECK(std::fabs(least) < .003f);
        }
    {
        const Thing t{1, 2, "", {10, 0, 0}, {0, 0, 90}};  // its x points along the world's y
        CHECK(std::fabs(ray({0, 0, .5f}, {1, 0, 0}, t, box) - 9.5f) < .01f);
        CHECK(ray({0, .9f, .5f}, {1, 0, 0}, t, box) > 0 && ray({0, 1.1f, .5f}, {1, 0, 0}, t, box) < 0 && ray({0, 0, .5f}, {-1, 0, 0}, t, box) < 0);
        CHECK(ray({10, 0, .5f}, {1, 0, 0}, t, box) == 0);  // from inside
    }
    // The arrows go along its own sides, by the one closest to where the camera looks.
    CHECK(close(step_way(0, 10, 0, 1), {0, 1, 0}) && close(step_way(0, 80, 0, 1), {-1, 0, 0}) && close(step_way(30, 35, 1, 0), {std::cos(30 * per_degree), std::sin(30 * per_degree), 0}));
    CHECK(close(step_way(170, -170, 0, 1), step_way(170, 170, 0, 1)));

    // Lines of the file.
    const Thing one{0xAB, 0xCD, "prop_am_bench_01a", {-1234.5678f, 0, 12.25f}, {1.5f, -2, 179.999f}};
    CHECK(read_line(line_of(one)).what == Line::THING && same(read_line(line_of(one)).thing, one) && read_line(line_of(one)).thing.name == one.name);
    CHECK(read_line(line_of(one) + "\r").what == Line::THING && read_line("").what == Line::NOTHING && read_line("# x").what == Line::NOTHING);
    for (const char *text : {"nonsense", "1,2,x,1,2,3,4,5", "1,2,x,1,2,nan,4,5,6", "0,2,x,1,2,3,4,5,6", "1,2,x,1e9,2,3,4,5,6", "gone,", "gone,zz", "1,2,x,1,2,3,4,5,6,7"})
        CHECK(read_line(text).what == Line::UNREAD);

    // Placing, saving and reading back.
    Store s;
    CHECK(s.open(data, mod) && s.things.empty() && !s.dirty && !fs::exists(data / "objects"));
    Thing a{s.new_id(), 5, "a", {1, 2, 3}, {}}, b{s.new_id(), 6, "b", {4, 5, 6}, {0, 0, 90}};
    s.set(a, "place a"), s.set(b, "place b");
    CHECK(s.dirty && s.save() && !s.dirty);
    Store r;
    CHECK(r.open(data, mod) && r.things.size() == 2 && same(r.things[a.id], a) && same(r.things[b.id], b));
    // Undo and redo, with small steps taken together.
    for (int i = 0; i < 5; ++i)
        a.at.x += .1f, r.set(a, "move a", i * .2, true);
    CHECK(std::fabs(r.things[a.id].at.x - 1.5f) < .001f && r.undo().first == a.id && r.things[a.id].at.x == 1);
    CHECK(r.redo().first == a.id && std::fabs(r.things[a.id].at.x - 1.5f) < .001f && !r.redo().first);
    r.remove(b.id);
    CHECK(r.things.size() == 1 && r.undo().second == "delete" && same(r.things[b.id], b));
    r.redo();
    CHECK(r.save() && all_of(data / "objects/my-objects.csv").find("\ngone,") == std::string::npos);  // it never came with the mod
    CHECK(all_of(data / "objects/my-objects.before.csv").find(hex(b.id)) != std::string::npos);      // the one from before

    // What comes with the mod. The player's changes stay, and what they deleted stays away, also with a newer file.
    const auto ship = [&](const char *name, std::vector<std::string> lines) {
        std::ofstream out(mod / "objects" / name);
        for (const std::string &l : lines)
            out << l << "\r\n";
    };
    Thing p{0x11, 7, "p", {1, 1, 1}, {}}, q{0x22, 8, "q", {2, 2, 2}, {}}, t{0x33, 9, "t", {3, 3, 3}, {}};
    ship("a.csv", {head, line_of(p), line_of(q), line_of(t)});
    ship("notes.txt", {"not read"});
    CHECK(r.open(data, mod) && r.things.size() == 4);
    p.at.x = 50, r.set(p, "move p"), r.remove(q.id);
    CHECK(r.save());
    p.at.x = 1, t.at.x = 77;
    ship("b.csv", {line_of(p), line_of(t), "gone," + hex(0x44)});
    CHECK(r.open(data, mod) && r.things.size() == 3 && r.things[p.id].at.x == 50 && !r.find(q.id) && r.things[t.id].at.x == 77);
    // The mod maker's own file becomes the next release's: they see no doubles, another player sees the same.
    fs::copy_file(data / "objects/my-objects.csv", mod / "objects/c.csv");
    CHECK(r.open(data, mod) && r.things.size() == 3);
    Store other;
    CHECK(other.open(dir / "someone", mod) && other.things.size() == 3 && other.things[p.id].at.x == 50 && !other.find(q.id));
    // A deleted one that is placed again by undo.
    CHECK(other.open(dir / "someone", mod));
    other.remove(p.id), other.undo();
    CHECK(other.save() && other.open(dir / "someone", mod) && other.find(p.id));

    // Lines of a later version are kept. A file that can't be read is never written over.
    std::ofstream(data / "objects/my-objects.csv", std::ios::app) << "light,1,2,3\n";
    CHECK(r.open(data, mod) && r.bad_lines == 1);
    r.remove(t.id);
    CHECK(r.save() && all_of(data / "objects/my-objects.csv").find("light,1,2,3") != std::string::npos);
    fs::create_directories(dir / "blocked/objects/my-objects.csv");
    CHECK(!r.open(dir / "blocked", mod) && !r.save() && fs::is_directory(dir / "blocked/objects/my-objects.csv"));

    fs::remove_all(dir);
    printf("placer: %d of %d checks passed\n", count - bad, count);
    return bad != 0;
}
