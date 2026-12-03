// Strength check on the 72-square board: two evaluations (a network file or plain
// material) play each other with the same search at fixed depth.  Every opening
// is played twice with the colours swapped.  Openings are random: --open-plies
// random moves from the start position.
//
//   match72 --a data/eval_frisian12.net --b material --games 100 --depth 6
//
// Build: see tools/README.md.  Run from scan72/ (needs nothing else).

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <random>
#include <string>
#include <vector>

#include "bb_comp.hpp"
#include "bb_index.hpp"
#include "bit.hpp"
#include "common.hpp"
#include "eval.hpp"
#include "gen.hpp"
#include "hash.hpp"
#include "libmy.hpp"
#include "list.hpp"
#include "move.hpp"
#include "nnet12.hpp"
#include "pos.hpp"
#include "score.hpp"
#include "search.hpp"
#include "tt.hpp"
#include "var.hpp"

static nn12::Net * G_Net[2] {nullptr, nullptr};
static int G_Cur = 0;

void eval_init() {}

Score eval(const Pos & pos) {

   if (G_Net[G_Cur] == nullptr) {
      int men   = bit::count(pos.man(pos.turn()))  - bit::count(pos.man(side_opp(pos.turn())));
      int kings = bit::count(pos.king(pos.turn())) - bit::count(pos.king(side_opp(pos.turn())));
      return Score(100 * men + 199 * kings);
   }

   nn12::RawPos p;
   p.wm = u128(pos.wm());
   p.bm = u128(pos.bm());
   p.wk = u128(pos.wk());
   p.bk = u128(pos.bk());
   p.turn = (pos.turn() == White) ? 0 : 1;
   p.count[0] = pos.count(White);
   p.count[1] = pos.count(Black);

   nn12::Features f;
   nn12::extract(p, f);
   float men = G_Net[G_Cur]->forward(f);
   return score::clamp(Score(int(std::lround(men * 100.0f))));
}

static nn12::Net * load(const std::string & name) {
   if (name == "material") return nullptr;
   nn12::Net * net = nn12::net_new();
   std::string error;
   if (!nn12::net_load(*net, name, error)) { std::cerr << error << "\n"; std::exit(2); }
   return net;
}

int main(int argc, char * argv[]) {

   std::string name_a = "material", name_b = "material";
   int games = 100, depth = 6, tt = 21, open_plies = 6;
   unsigned seed = 1;
   int max_plies = 400;
   double adjudicate = 6.0;

   for (int i = 1; i < argc; i++) {
      std::string a = argv[i];
      auto next = [&]() -> std::string { if (i + 1 >= argc) std::exit(2); return argv[++i]; };
      if (a == "--a") name_a = next();
      else if (a == "--b") name_b = next();
      else if (a == "--games") games = std::atoi(next().c_str());
      else if (a == "--depth") depth = std::atoi(next().c_str());
      else if (a == "--seed") seed = (unsigned) std::atoi(next().c_str());
      else if (a == "--tt") tt = std::atoi(next().c_str());
      else if (a == "--open-plies") open_plies = std::atoi(next().c_str());
      else { std::cerr << "unknown option " << a << "\n"; return 2; }
   }

   nn12::init();
   G_Net[0] = load(name_a);
   G_Net[1] = load(name_b);

   bit::init(); hash::init(); pos::init(); var::init();
   bb::index_init(); bb::comp_init(); ml::rand_init();
   var::set("variant", "frisian"); var::set("book", "false"); var::set("threads", "1");
   var::set("bb-size", "0"); var::set("tt-size", std::to_string(tt));
   var::update();
   bit::init();
   pos::init();
   G_TT.set_size(var::TT_Size);

   std::mt19937 rng(seed);
   double score_a = 0.0;
   int w = 0, d = 0, l = 0;
   Pos opening_pos;

   for (int g = 0; g < games; g++) {

      // each random opening is played twice, once with each colour
      if (g % 2 == 0) {
         for (;;) {
            Pos p = pos::Start;
            for (int i = 0; i < open_plies; i++) {
               List list;
               gen_moves(list, p);
               if (list.size() == 0) break;
               p = p.succ(list[rng() % list.size()]);
            }
            List list;
            gen_moves(list, p);
            if (list.size() > 0) { opening_pos = p; break; }
         }
      }
      bool a_is_white = (g % 2 == 0);

      std::vector<Node> nodes;
      nodes.reserve(size_t(max_plies) + 2);
      nodes.push_back(Node(opening_pos));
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
            bool use_a = (pos.turn() == White) == a_is_white;
            int cur = use_a ? 0 : 1;
            if (cur != G_Cur) { G_Cur = cur; G_TT.clear(); }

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
      if (winner >= 0) s = ((winner == 0) == a_is_white) ? 1.0 : 0.0;
      score_a += s;
      if (s == 1.0) w++; else if (s == 0.0) l++; else d++;

      if ((g + 1) % 10 == 0 || g + 1 == games) {
         double p = score_a / (g + 1);
         double elo = (p <= 0.0 || p >= 1.0) ? 0.0 : -400.0 * std::log10(1.0 / p - 1.0);
         std::fprintf(stderr, "games %d: A +%d =%d -%d  score %.1f%%  Elo %+.0f\n", g + 1, w, d, l, 100 * p, elo);
      }
   }
   return 0;
}
