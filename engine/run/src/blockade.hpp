#ifndef BLOCKADE_HPP
#define BLOCKADE_HPP

// Forced wins for Maleys draughts: self-blockade and capture of all opposing pieces.
//
// In Maleys a side with pieces but no legal move wins, so a side can win by blocking its own pieces.
// The chains that lead there are long and forced (captures are mandatory), and the alpha-beta search
// of search.cpp does not see them within its depth.  This module answers one question with a
// proof-number search (AND/OR tree, depth-limited, no evaluation):
//
//   can the side to move force a win within max_plies plies?
//
// The side to move is OR: it needs one move that wins.  The opponent is AND: every reply must lose.
// A position where the side to move has no legal move wins for it if it still has pieces, loses if it
// has none; the same holds for the opponent.  A repetition (three occurrences, as Node::is_draw) is not a win.
//
// The tree is built over Node objects, so the move generator and the rules are the engine's own.
// A proof is a win for the side to move, so the first move of the proof is returned.

#include <cstdint>

#include "move.hpp"
#include "pos.hpp"

class Node;

namespace blockade {

struct Result {
   bool  found {false};     // a forced win was proved
   bool  budget {false};    // the node budget ran out before a decision
   Move  move {move::None}; // first move of the proof (valid when found)
   int64_t nodes {0};       // tree nodes created
};

// proof-number search from `root` (the side to move is the attacker)
Result find_win (const Node & root, int max_plies, int64_t max_nodes);

// settings of the root call in search() (Maleys only): the prover runs when at most Root_Pieces pieces are on the board
const int     Root_Plies  = 24;
const int64_t Root_Nodes  = 20000;
const int     Root_Pieces = 12;

} // namespace blockade

#endif // !defined BLOCKADE_HPP
