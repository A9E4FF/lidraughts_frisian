// Checks the self-blockade prover (src/blockade.cpp) against an exhaustive search on random Maleys positions.
//
//   make -C tools check_blockade && ./tools/check_blockade [positions] [depth] [seed]     (run from the engine folder)
//
// For each position and depth D: the prover answers "can the side to move force a win within D plies?";
// an exhaustive boolean search with the same rules answers the same question.  They must agree, and a returned
// move must lead to a position the exhaustive search also wins.  Positions with a budget overrun are counted
// separately.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

#include "bit.hpp"
#include "blockade.hpp"
#include "common.hpp"
#include "gen.hpp"
#include "hash.hpp"
#include "libmy.hpp"
#include "list.hpp"
#include "move.hpp"
#include "pos.hpp"
#include "var.hpp"

// independent of blockade.cpp: the side to move wins at a finished game iff it still has pieces
static bool att_wins_end (const Pos & p, Side att) {
   Side t = p.turn();
   Side winner = (p.side(t) != 0) ? t : side_opp(t);
   return winner == att;
}

static Side turn_of (const Node & n) { const Pos & p = n; return p.turn(); }

static bool exhaustive (const Node & n, Side att, int depth) {
   const Pos & p = n;
   if (n.is_draw(3)) return false;
   if (pos::is_end(p)) return att_wins_end(p, att);
   if (depth == 0) return false;
   List list;
   gen_moves(list, p);
   if (p.turn() == att) {
      for (Move mv : list) if (exhaustive(n.succ(mv), att, depth - 1)) return true;
      return false;
   } else {
      for (Move mv : list) if (!exhaustive(n.succ(mv), att, depth - 1)) return false;
      return true;
   }
}

// random position: 1..max_men men and up to max_kings kings per side, random side to move
static Pos random_pos (std::mt19937 & rng, int max_men, int max_kings) {
   std::vector<int> squares;
   for (int d = 0; d < Dense_Size; d++) squares.push_back(d);
   std::shuffle(squares.begin(), squares.end(), rng);
   int nwm = 1 + int(rng() % max_men), nbm = 1 + int(rng() % max_men);
   int nwk = int(rng() % (max_kings + 1)), nbk = int(rng() % (max_kings + 1));
   Bit wm(u128(0)), bm(u128(0)), wk(u128(0)), bk(u128(0));
   int k = 0;
   for (int i = 0; i < nwm; i++) wm |= bit::bit(square_sparse(squares[k++]));
   for (int i = 0; i < nbm; i++) bm |= bit::bit(square_sparse(squares[k++]));
   for (int i = 0; i < nwk; i++) wk |= bit::bit(square_sparse(squares[k++]));
   for (int i = 0; i < nbk; i++) bk |= bit::bit(square_sparse(squares[k++]));
   Side turn = (rng() & 1) ? White : Black;
   return Pos(turn, wm, bm, wk, bk);
}

int main (int argc, char * argv[]) {

   int count = argc > 1 ? std::atoi(argv[1]) : 200;
   int depth = argc > 2 ? std::atoi(argv[2]) : 6;
   unsigned seed = argc > 3 ? (unsigned) std::atoi(argv[3]) : 1;
   long long node_budget = argc > 4 ? std::atoll(argv[4]) : 0;  // > 0: timing mode, prover only, with this node budget

   var::init();
   var::set("variant", "maleys10");
   var::set("book", "false");
   var::set("threads", "1");
   var::set("bb-size", "0");
   var::update();
   bit::init();
   hash::init();
   pos::init();
   ml::rand_init();

   std::mt19937 rng(seed);
   int tested = 0, wins = 0, mismatches = 0, budget = 0, bad_moves = 0;
   long long nodes = 0;

   if (node_budget > 0) {
      int found = 0, over = 0;
      auto t0 = std::chrono::steady_clock::now();
      for (int i = 0; i < count; i++) {
         Pos start = random_pos(rng, 4, 2);
         Node root(start);
         if (pos::is_end(root)) continue;
         blockade::Result r = blockade::find_win(root, depth, node_budget);
         nodes += r.nodes;
         found += r.found;
         over += r.budget;
      }
      double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      std::printf("timing: positions %d  found %d  budget overruns %d  nodes %lld  %.1f ms per position\n",
                  count, found, over, nodes, 1000.0 * secs / count);
      return 0;
   }

   for (int i = 0; i < count; i++) {

      Pos start = random_pos(rng, 4, 2);
      Node root(start);
      if (pos::is_end(root)) continue;

      blockade::Result r = blockade::find_win(root, depth, 2000000);
      nodes += r.nodes;
      if (r.budget) { budget++; continue; }

      Side att = turn_of(root);
      bool exact = exhaustive(root, att, depth);
      tested++;
      if (exact) wins++;

      if (r.found != exact) {
         mismatches++;
         if (mismatches <= 5) std::printf("MISMATCH: prover %d exhaustive %d  turn %d\n", r.found, exact, int(att));
      }

      if (r.found) {
         // the returned move must win within depth plies: after it, every reply loses for the attacker's opponent
         Node child = root.succ(r.move);
         if (!exhaustive(child, att, depth - 1)) bad_moves++;
      }
   }

   std::printf("positions %d  decided %d  wins %d  mismatches %d  budget overruns %d  bad moves %d  nodes %lld\n",
               count, tested, wins, mismatches, budget, bad_moves, nodes);
   return (mismatches == 0 && bad_moves == 0) ? 0 : 1;
}
