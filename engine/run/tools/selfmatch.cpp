// Quick strength check: the new network evaluation against the original Scan 3.1 pattern
// evaluation (scan/tools/legacy), same search, fixed depth, colours swapped on every opening.
//
//   selfmatch --net eval_frisian.net --legacy eval_frisian --openings book.txt --games 200 --depth 8
//
// Both evaluations are linked into one program (eval.cpp / eval_legacy.cpp are compiled with the
// functions renamed) and a small dispatcher below picks one per move.  The transposition table is
// cleared when the evaluation changes.  This ignores speed: it measures evaluation quality at equal
// depth only.  Real strength tests (equal time) are done with hub_match.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

#include "bb_comp.hpp"
#include "bb_index.hpp"
#include "bit.hpp"
#include "common.hpp"
#include "eval.hpp"
#include "fen.hpp"
#include "gen.hpp"
#include "hash.hpp"
#include "libmy.hpp"
#include "list.hpp"
#include "move.hpp"
#include "pos.hpp"
#include "score.hpp"
#include "search.hpp"
#include "tt.hpp"
#include "var.hpp"

Score eval_new(const Pos & pos);
Score eval_old(const Pos & pos);
void eval_init_new();
void eval_init_old();

static bool G_New = true;

Score eval(const Pos & pos) { return G_New ? eval_new(pos) : eval_old(pos); }
void eval_init() {}

// the two evaluations load their files relative to the working directory, under different names
static std::string G_Net_File, G_Old_File;

int main(int argc, char * argv[]) {

   std::string openings_file;
   int games = 100, depth = 8, tt = 21;
   unsigned seed = 1;
   int max_plies = 400;
   double adjudicate = 6.0;

   for (int i = 1; i < argc; i++) {
      std::string a = argv[i];
      auto next = [&]() -> std::string { if (i + 1 >= argc) std::exit(2); return argv[++i]; };
      if (a == "--openings") openings_file = next();
      else if (a == "--games") games = std::atoi(next().c_str());
      else if (a == "--depth") depth = std::atoi(next().c_str());
      else if (a == "--seed") seed = (unsigned) std::atoi(next().c_str());
      else if (a == "--tt") tt = std::atoi(next().c_str());
      else { std::cerr << "unknown option " << a << "\n"; return 2; }
   }

   std::vector<std::string> openings;
   {
      std::ifstream file(openings_file);
      std::string line;
      while (std::getline(file, line)) {
         while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
         if (!line.empty()) openings.push_back(line);
      }
      if (openings.empty()) { std::cerr << "need --openings\n"; return 2; }
   }

   bit::init(); hash::init(); pos::init(); var::init();
   bb::index_init(); bb::comp_init(); ml::rand_init();
   var::set("variant", "frisian"); var::set("book", "false"); var::set("threads", "1");
   var::set("bb-size", "0"); var::set("tt-size", std::to_string(tt));
   var::update();
   bit::init();
   eval_init_new();
   eval_init_old();
   G_TT.set_size(var::TT_Size);

   std::mt19937 rng(seed);
   double score_new = 0.0;
   int w = 0, d = 0, l = 0;

   for (int g = 0; g < games; g++) {

      // each opening is played twice, once with each colour
      std::string fen = openings[(g / 2 == 0 || g % 2 == 0) ? rng() % openings.size() : 0];
      static std::string last_fen;
      if (g % 2 == 0) last_fen = fen; else fen = last_fen;
      bool new_is_white = (g % 2 == 0);

      Pos start = pos_from_fen(fen);
      std::vector<Node> nodes;
      nodes.reserve(size_t(max_plies) + 2);
      nodes.push_back(Node(start));
      int winner = -1; // 0 white, 1 black
      int streak = 0, streak_side = -1;
      G_TT.clear();

      for (int ply = 0; ply < max_plies; ply++) {

         const Node & node = nodes.back();
         const Pos & pos = node;

         if (pos::is_end(pos)) { winner = (pos.turn() == White) ? 1 : 0; break; }
         if (node.is_end()) { winner = -1; break; }

         List list;
         gen_moves(list, pos);
         Move mv;

         if (list.size() == 1) {
            mv = list[0];
         } else {
            bool use_new = (pos.turn() == White) == new_is_white;
            if (use_new != G_New) { G_New = use_new; G_TT.clear(); }

            Search_Input si; si.init(); si.book = false; si.depth = Depth(depth);
            Search_Output so;
            search(so, node, si);
            mv = so.move;
            int sc = int(so.score);

            if (score::is_eval(Score(sc)) && std::abs(sc) >= int(adjudicate * 100)) {
               int side = (sc > 0) == (pos.turn() == White) ? 0 : 1;
               if (side == streak_side) streak++; else { streak_side = side; streak = 1; }
               if (streak >= 5) { winner = side; break; }
            } else { streak = 0; streak_side = -1; }
         }
         nodes.push_back(node.succ(mv));
      }

      double s = 0.5;
      if (winner >= 0) s = ((winner == 0) == new_is_white) ? 1.0 : 0.0;
      score_new += s;
      if (s == 1.0) w++; else if (s == 0.0) l++; else d++;

      if ((g + 1) % 10 == 0 || g + 1 == games) {
         double p = score_new / (g + 1);
         double elo = (p <= 0.0 || p >= 1.0) ? 0.0 : -400.0 * std::log10(1.0 / p - 1.0);
         std::fprintf(stderr, "games %d: new +%d =%d -%d  score %.1f%%  Elo %+.0f\n", g + 1, w, d, l, 100 * p, elo);
      }
   }
   return 0;
}
