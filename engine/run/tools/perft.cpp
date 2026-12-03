// perft and random-game walks for the unified engine, any board size (8, 10 or 12).
//
//   perft VARIANT depth                 node counts from the start position, depths 1..depth
//   perft VARIANT walk games seed out   random games; every position with its sorted move list
//                                       and the move played (checked by check_walk.py)
//   VARIANT = frisian8, frisian10, frisian12 or maleys10
//
// build: see Makefile; run from the engine folder.

#include <cstdio>
#include <cstdlib>
#include "bit.hpp"
#include "common.hpp"
#include "gen.hpp"
#include "hash.hpp"
#include "libmy.hpp"
#include "list.hpp"
#include "move.hpp"
#include "pos.hpp"
#include "var.hpp"

static unsigned long long perft(const Pos & pos, int depth) {
   if (depth == 0) return 1;
   List list;
   gen_moves(list, pos);
   if (depth == 1) return list.size();
   unsigned long long n = 0;
   for (Move mv : list) n += perft(pos.succ(mv), depth - 1);
   return n;
}

#include <random>
#include <string>
#include <vector>
#include <algorithm>

static std::string canon(const Pos & pos, Move mv) {
   std::string s = std::to_string(square_to_std(move::from(mv, pos))) + ">" + std::to_string(square_to_std(move::to(mv, pos)));
   std::vector<int> caps;
   for (Square sq : move::captured(mv, pos)) caps.push_back(square_to_std(sq));
   std::sort(caps.begin(), caps.end());
   if (!caps.empty()) {
      s += "(";
      for (size_t i = 0; i < caps.size(); i++) { if (i) s += ","; s += std::to_string(caps[i]); }
      s += ")";
   }
   return s;
}

// random games: for each position print the sorted move list and the move played
static void walk(int games, unsigned seed, const char * out) {
   std::mt19937 rng(seed);
   FILE * f = fopen(out, "w");
   for (int g = 0; g < games; g++) {
      Pos pos = pos::Start;
      fprintf(f, "G\n");
      for (int ply = 0; ply < 400; ply++) {
         List list;
         gen_moves(list, pos);
         std::vector<std::string> names;
         std::vector<Move> mvs;
         for (Move mv : list) { names.push_back(canon(pos, mv)); mvs.push_back(mv); }
         std::vector<size_t> order(names.size());
         for (size_t i = 0; i < order.size(); i++) order[i] = i;
         std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return names[a] < names[b]; });
         fprintf(f, "P\t");
         for (size_t k = 0; k < order.size(); k++) fprintf(f, "%s%s", k ? ";" : "", names[order[k]].c_str());
         if (names.empty()) { fprintf(f, "\n"); break; }
         size_t pick = rng() % names.size();
         fprintf(f, "\t%s\n", names[pick].c_str());
         pos = pos.succ(mvs[pick]);
      }
   }
   fclose(f);
}

static void setup(const std::string & variant) {
   var::init(); // defaults for all settings
   var::set("variant", variant);
   var::update(); // sets the variant, the board size and the square layout
   bit::init();
   hash::init();
   pos::init();
   ml::rand_init();
}

int main(int argc, char * argv[]) {
   if (argc < 3) {
      std::fprintf(stderr, "usage: perft VARIANT depth | perft VARIANT walk games seed out\n");
      return 1;
   }
   std::string variant = argv[1];
   setup(variant);
   if (std::string(argv[2]) == "walk") {
      walk(std::atoi(argv[3]), (unsigned)std::atoi(argv[4]), argv[5]);
      return 0;
   }
   int maxd = std::atoi(argv[2]);
   for (int d = 1; d <= maxd; d++) std::printf("%s depth %d  nodes %llu\n", variant.c_str(), d, perft(pos::Start, d));
   return 0;
}
