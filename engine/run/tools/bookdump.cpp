// Sample random positions from Scan's opening book (data/book_frisian).
//
//   bookdump <book file> <count> <seed> [min_ply] [max_ply] [max_abs_score]
//
// Walks the book tree in the same order Scan loads it, collects the leaf
// positions (end of each book line), and writes <count> distinct random ones
// as FEN lines, one per line, e.g.  W:W31-50:B1-20 .  Only positions with
// men only, a ply within [min_ply, max_ply] and a book score within
// +-max_abs_score (centipawn-like units of Scan) are used, so the openings
// are balanced.  The file can be used as the "positions" list of hub_match.
//
// Build: make -C scan/tools bookdump     Run from the scan/ folder.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <random>
#include <set>
#include <unordered_set>
#include <string>
#include <vector>

#include "bit.hpp"
#include "common.hpp"
#include "fen.hpp"
#include "gen.hpp"
#include "hash.hpp"
#include "libmy.hpp"
#include "list.hpp"
#include "move.hpp"
#include "pos.hpp"
#include "var.hpp"

struct Leaf {
   std::string fen;
   int ply;
   int score;
};

static std::vector<Leaf> G_Leaves;
static long long G_Nodes = 0;
static std::unordered_set<uint64> G_Done; // transpositions are stored only once in the file
static int G_Min_Ply, G_Max_Ply, G_Max_Score;

static void walk(std::istream & file, const Pos & pos, int ply) {

   // Scan's loader skips positions it has already finished, so the file holds
   // each position's subtree only once.  Do the same.
   uint64 key = uint64(hash::key(pos));
   if (G_Done.count(key)) return;

   int node;
   file >> node;
   if (!file) { std::cerr << "unexpected end of book file\n"; std::exit(1); }
   G_Nodes++;

   if (!node) { // leaf: a score follows
      int score;
      file >> score;
      if (!file) { std::cerr << "unexpected end of book file\n"; std::exit(1); }
      if (ply >= G_Min_Ply && ply <= G_Max_Ply && std::abs(score) <= G_Max_Score && pos.king() == 0) {
         G_Leaves.push_back({pos_fen(pos), ply, score});
      }
      G_Done.insert(key);
      return;
   }

   List list;
   gen_moves(list, pos);
   list.sort_static(pos); // same child order as Scan's book loader
   for (Move mv : list) walk(file, pos.succ(mv), ply + 1);
   G_Done.insert(key);
}

int main(int argc, char * argv[]) {

   if (argc < 4) {
      std::cerr << "usage: bookdump <book file> <count> <seed> [min_ply] [max_ply] [max_abs_score]\n";
      return 2;
   }

   std::string file_name = argv[1];
   int count = std::atoi(argv[2]);
   unsigned seed = (unsigned) std::atoi(argv[3]);
   G_Min_Ply = argc > 4 ? std::atoi(argv[4]) : 6;
   G_Max_Ply = argc > 5 ? std::atoi(argv[5]) : 14;
   G_Max_Score = argc > 6 ? std::atoi(argv[6]) : 40;

   bit::init();
   hash::init();
   pos::init();
   var::init();
   ml::rand_init();
   var::Variant = var::Frisian;
   bit::init(); // depends on the variant
   pos::init();

   std::ifstream file(file_name);
   if (!file) { std::cerr << "unable to open " << file_name << "\n"; return 1; }

   walk(file, pos::Start, 0);
   std::cerr << G_Nodes << " book nodes, " << G_Leaves.size() << " usable leaf positions\n";

   // distinct positions only
   std::mt19937 rng(seed);
   std::shuffle(G_Leaves.begin(), G_Leaves.end(), rng);
   std::set<std::string> seen;
   int written = 0;
   for (const Leaf & leaf : G_Leaves) {
      if (written >= count) break;
      if (!seen.insert(leaf.fen).second) continue;
      std::printf("%s\n", leaf.fen.c_str());
      written++;
   }
   if (written < count) std::cerr << "only " << written << " positions available\n";
   return 0;
}
