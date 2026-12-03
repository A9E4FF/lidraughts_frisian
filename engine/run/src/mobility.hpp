#ifndef MOBILITY_HPP
#define MOBILITY_HPP

// Mobility of a Maleys position for the evaluation: the number of legal moves of the side to move and of
// the opponent (as if it were to move).  Used by eval.cpp and by datagen, so training and play count alike.

#include "pos.hpp"

namespace mob {

void counts (const Pos & pos, int & own, int & opp);

} // namespace mob

#endif // !defined MOBILITY_HPP
