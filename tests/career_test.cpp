// The ranks and the office without the game. c++ -std=c++17 -I<source> -I<pengvin-mod/include> -I<sdk/include> career_test.cpp, then run it with an empty folder
#include "office.hpp"
#include <cstring>
#include <fstream>
#include <sstream>
static int bad = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %d: %s\n", __LINE__, #c); ++bad; } } while (0)
static std::string slurp(const std::string &p) { std::ifstream f(p); std::stringstream s; s << f.rdbuf(); return s.str(); }
static std::string sent;
int main(int, char **v) {
    using namespace career;
    static pengvin_host_api_t host{};
    host.events.emit = [](uintptr_t, pengvin_utf8_t, pengvin_utf8_t p, uint32_t) { sent.assign((const char *)p.data, p.len); return true; };
    pengvin::host = &host;
    // the tables
    for (int r = 1; r <= top_rank; ++r)
        CHECK(ranks[r].xp > ranks[r - 1].xp && rank_at(double(ranks[r].xp)) == r && rank_at(double(ranks[r].xp) - .1) == r - 1);
    CHECK(rank_at(1e12) == top_rank);
    CHECK(rank_to_get(0, metro, 4) == 0 && rank_to_get(0, mule, 1) == 0 && rank_to_get(0, 123, 30) == 0);
    CHECK(rank_to_get(0, amloco, 4) == 1 && rank_to_get(0, amloco, 9) == 3 && rank_to_get(0, amloco, 14) == 5);
    CHECK(rank_to_get(0, freight, 1) == 2 && rank_to_get(0, freight, 10) == 4 && rank_to_get(0, freight, 17) == 6 && rank_to_get(special_kind, freight, 14) == top_rank);
    CHECK(number(0) == "0" && number(999) == "999" && number(1000) == "1,000" && number(1234567) == "1,234,567" && number(-1000) == "-1,000");
    // the file
    const std::string path = std::string(v[1]) + "/driver.txt";
    remove(path.c_str());
    CHECK(load(path) && now().xp == 0 && slurp(path).empty());
    CHECK(!allowed(1) && allowed(0));
    for (int i = 0; i < 1000; ++i) drove(1, false);
    CHECK(std::fabs(now().xp - 20) < .01 && std::fabs(now().metres - 1000) < .01);
    drove(50, true); CHECK(std::fabs(now().xp - 20) < .01);
    drove(500, false); drove(NAN, false); drove(-1, false); CHECK(std::fabs(now().metres - 1050) < .01);
    served(true, 30); CHECK(std::fabs(now().xp - 90) < .01 && now().stops == 1 && now().passengers == 30);
    CHECK(tick(1, true, 2)); CHECK(slurp(path).find("xp=90.0") != std::string::npos);
    earn(200); CHECK(std::fabs(now().xp - 490) < .01 && rank() == 1);  // twice as fast
    tick(1, true, 1); CHECK(slurp(path).find("xp=490.0") != std::string::npos);  // a promotion is saved at once
    CHECK(promotion() == "You are now Driver! Unlocked: Amloco with up to 5 cars." && promotion().empty());
    CHECK(shift_over() == "+490 XP. 710 more to become Freight Driver" && shift_over().empty());
    CHECK(allowed(1) && !allowed(2)); tick(0, false, 1); CHECK(allowed(top_rank)); tick(0, true, 1);
    finished(TIMETABLE, 1); finished(TIMETABLE, 0); finished(TIMETABLE, 7); CHECK(std::fabs(now().xp - 1240) < .01 && now().timetables == 3);
    CHECK(why_not(5).find("an Express Driver") != std::string::npos && why_not(5).find("1,240 of 10,000") != std::string::npos);
    tick(0, true, 0); earn(100); CHECK(std::fabs(now().xp - 1240) < .01); tick(0, true, 1);
    earn(1e6); CHECK(rank() == top_rank && shift_over().find("You are Chief Driver") != std::string::npos);
    Driver d; d.xp = 5; CHECK(!from_text("", d) && !from_text("junk", d) && !from_text("Off The Rails driver 1\nmetres=4\n", d) && d.xp == 5);
    CHECK(from_text("Off The Rails driver 1\nxp=-4\noffice=1.5,-2.5\nodd\n=\nstops=x\nxp2=3", d) && d.xp == 0 && d.moved && d.office_y == -2.5f);
    CHECK(from_text("Off The Rails driver 1\nxp=nan\nxp=7", d) && d.xp == 7 && !d.moved);
    Driver e; CHECK(from_text(to_text(now()), e) && std::fabs(e.xp - now().xp) < .1 && e.stops == now().stops);
    // one that cannot be read is kept, and what was earned before reading stays
    detail::path.clear(); detail::driver = {}; detail::driver.xp = 3; std::ofstream(path) << "broken";
    CHECK(!load(path) && slurp(path + ".unreadable") == "broken" && now().xp == 3);
    detail::path.clear(); std::ofstream(path) << "Off The Rails driver 1\nxp=100\n"; CHECK(load(path) && now().xp == 103);
    detail::dirty = true; detail::path = "/no/such/folder/driver.txt"; CHECK(!save()); detail::path = path;
    // the office
    detail::driver = {};
    office::look(office::usual_x + 4, office::usual_y + 3, true); CHECK(office::here); office::look(office::usual_x + 4, office::usual_y + 3, false); CHECK(!office::here);
    office::refresh(); CHECK(office::timetable_row() == "Timetable: none yet");
    CHECK(office::press_timetable().find("no timetables") != std::string::npos);
    static std::string mine; static int gave = 0;
    duty::offers = [] { return std::vector<duty::Offer>{{"a", "Metro ring", "in 6 min", "", 0, true, ""}, {"b", "Main line", "", "track 3", 1, true, ""}, {"c", "Airport", "", "", 0, false, "its train is out"}}; };
    duty::take = [](const std::string &id, std::string &) { mine = id; return true; };
    duty::give_back = [] { mine.clear(), ++gave; };
    duty::current = [] { return mine; };
    office::refresh(); CHECK(office::timetable_row() == "Timetable: < Metro ring > in 6 min");
    CHECK(office::press_timetable().find(office::usual_name) != std::string::npos && mine.empty());
    office::here = true;
    CHECK(office::press_timetable() == "your timetable is Metro ring" && mine == "a" && office::timetable_row() == "Timetable: < Metro ring > yours");
    CHECK(office::press_timetable().find("gave back") != std::string::npos && gave == 1 && mine.empty());
    office::turn(office::chosen, 1, 3); CHECK(office::timetable_row() == "Timetable: < Main line > from Driver");
    CHECK(office::press_timetable().find("you need to be a Driver") == 0 && mine.empty());
    office::turn(office::chosen, 1, 3); CHECK(office::press_timetable() == "its train is out");
    office::turn(office::chosen, 1, 3); CHECK(office::chosen == 0); office::turn(office::chosen, -1, 3); CHECK(office::chosen == 2);
    duty::offers = nullptr; office::refresh(); CHECK(office::chosen == 0);
    CHECK(office::press_uniform() == "changing into: shift uniform" && sent == "{\"name\":\"off_the_rails:uniform\",\"payload\":{\"wear\":\"shift\"}}");
    sent.clear(); office::uniform = 5; CHECK(office::press_uniform().find("Freight Driver") != std::string::npos && sent.empty());
    CHECK(office::press_place(5, 6, false).find("get out") == 0 && !now().moved);
    office::press_place(5, 6, true); CHECK(now().moved && sent.find("\"x\":5.0,\"y\":6.0") != std::string::npos);
    office::look(6, 6, true); CHECK(office::here); office::look(-1540, -190, true); CHECK(!office::here);
    // pay by rank
    detail::driver.xp = 0; pay_by_rank(false); CHECK(raise() == 1 && paid(15) == 15);
    pay_by_rank(true); CHECK(raise() == .7 && paid(15) == 11 && paid(60) == 42 && paid(150) == 105);
    for (int r = 0; r <= top_rank; ++r) { detail::driver.xp = double(ranks[r].xp); CHECK(paid(100) == ranks[r].pay && (!r || ranks[r].pay > ranks[r - 1].pay)); }
    CHECK(paid(400) == 800 && office::board()[15].find("pay 200%") != std::string::npos);
    detail::driver.xp = 399, detail::promoted = 0, detail::rate = 1; earn(1); CHECK(promotion().find("Your pay is now 85%") != std::string::npos);
    // its key
    using office::key;
    office::here = false; CHECK(!key('E', true, 0, false) && !key('E', false, 0, false));
    office::here = true; CHECK(!key('W', true, 0, false) && !key('E', true, 0, true) && !office::opened);
    CHECK(key('E', true, 0, false) && office::opened.exchange(false) && key('E', true, 0, true) && !office::opened && key('E', false, 0, true) && !key('E', false, 0, true));
    CHECK(office::board().size() == size_t(top_rank + 1) * 2 + 2);
    puts(bad ? "career: FAILED" : "career: 0 failed");
    return bad != 0;
}
