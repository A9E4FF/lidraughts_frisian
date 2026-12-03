#include "mobility.hpp"

#include "gen.hpp"
#include "list.hpp"

namespace mob {

// Only for positions where the side to move has pieces and a move (the flipped position then has the
// side to move's pieces as the side not to move, as the Pos constructor requires).
void counts (const Pos & pos, int & own, int & opp) {

   List a;
   gen_moves(a, pos);
   own = int(a.size());

   Pos flipped(side_opp(pos.turn()), pos.wm(), pos.bm(), pos.wk(), pos.bk());

   List b;
   gen_moves(b, flipped);
   opp = int(b.size());
}

} // namespace mob
