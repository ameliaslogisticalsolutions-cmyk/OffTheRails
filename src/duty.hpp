// What the driver's office needs to know of the timetables. The timetables fill these in; while they are empty, the office says
// that there are none. All of them are called from the script of the train menu.
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace duty {

struct Offer {
    std::string id;
    std::string name;     // "Metro, Tequesta to Airport"
    std::string leaves;   // "in 6 min", or empty
    std::string depot;    // the depot track its train is on, or empty
    int rank = 0;         // the lowest that may take it, counted from 0
    bool free = true;
    std::string why_not;  // when it is not free
    // More about it, in a few words each. Any of them can be empty.
    std::string service = {};  // "Passenger, metro"
    std::string route = {};    // its stations, "Airport Central, Manatees Stadium"
    std::string train = {};    // "AMLOCO locomotive, 3 cars"
    std::string collect = {};  // where the player gets it
    std::string takes = {};    // "about 43 min, 8 stops"
    std::string pays = {};
};
inline std::function<std::vector<Offer>()> offers;
inline std::function<bool(const std::string &id, std::string &why_not)> take;
inline std::function<void()> give_back;
inline std::function<std::string()> current;  // the id of the one that was taken, or empty

}  // namespace duty
