// The freight service that is offered next, for the list of duties. The freight script fills it in and starts it.
#pragma once

#include <atomic>
#include <string>

namespace duty {

struct FreightOffer {
    std::string type;      // "Freight", "Urgent freight", "Special freight", "Container run" or "Stock move". Empty while there is none
    std::string load;      // "3 cars with paper", "a new metro train"
    std::string from, to;  // "the east track at the cargo dock"
    std::string pays;      // "$360, and $90 more within 16 min"
    int rank = 0;          // the lowest that may take it, counted from 0
    std::string why_not;   // empty if it can start now
};
inline FreightOffer freight;
inline std::atomic<bool> take_freight{false};  // set it to start this one
inline bool freight_on = false;                // a freight job runs

}  // namespace duty
