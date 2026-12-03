// Strength check on the 10 x 10 board (adapted from match8): two evaluations (a 10 x 10 network file or
// plain material) play each other with the same search at fixed depth.  Every opening is played twice
// with the colours swapped.  Openings are random: --open-plies random moves from the start position.
// --variant frisian10 or maleys10 (in Maleys a side with no move and pieces wins).
//
//   match10 --variant maleys10 --a data/eval_maleys10.net --b material --games 200 --depth 6
//
// Build: make -C tools match10.  Run from the engine folder.

#include <algorithm>
#include <cstring>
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
#include "mobility.hpp"
#include "nnet10.hpp"
#include "pos.hpp"
#include "score.hpp"
#include "search.hpp"
#include "tt.hpp"
#include "var.hpp"

static uint64_t sparse10 (Bit b) {
   uint64_t r = 0;
   for (Square sq : b) r |= uint64_t(1) << nn10::bit_of_dense(square_dense(sq));
   return r;
}

static nn10::Net * G_Net[2] {nullptr, nullptr};
static nn10::Mobility * G_Mob[2] {nullptr, nullptr};   // Maleys networks with a mobility table
static int G_Cur = 0;

void eval_init() {}

Score eval(const Pos & pos) {

   if (G_Net[G_Cur] == nullptr) {
      int men   = bit::count(pos.man(pos.turn()))  - bit::count(pos.man(side_opp(pos.turn())));
      int kings = bit::count(pos.king(pos.turn())) - bit::count(pos.king(side_opp(pos.turn())));
      return Score(100 * men + 199 * kings);
   }

   nn10::RawPos p;
   p.wm = sparse10(pos.wm());
   p.bm = sparse10(pos.bm());
   p.wk = sparse10(pos.wk());
   p.bk = sparse10(pos.bk());
   p.turn = (pos.turn() == White) ? 0 : 1;
   p.count[0] = pos.count(White);
   p.count[1] = pos.count(Black);

   nn10::Features f;
   nn10::extract(p, f);
   float men = G_Net[G_Cur]->forward(f);
   if (G_Mob[G_Cur] != nullptr) { // Maleys: legal-move counts of both sides, as in eval.cpp
      int own = 0, opp = 0;
      mob::counts(pos, own, opp);
      men += nn10::mob_value(*G_Mob[G_Cur], own, opp);
   }
   return score::clamp(Score(int(std::lround(men * 100.0f))));
}

static nn10::Net * load(const std::string & name, nn10::Mobility *& mob) {
   if (name == "material") return nullptr;
   nn10::Net * net = nn10::net_new();
   std::string error;
   mob = new nn10::Mobility;
   std::memset(mob, 0, sizeof(nn10::Mobility));
   if (!nn10::net_load_mob(*net, *mob, name, error)) { std::cerr << error << "\n"; std::exit(2); }
   return net;
}

int main(int argc, char * argv[]) {

   std::string name_a = "material", name_b = "material", variant = "maleys10";
   int games = 100, depth = 6, tt = 21, open_plies = 6;
   unsigned seed = 1;
   int max_plies = 400;
   double adjudicate = 6.0;

   for (int i = 1; i < argc; i++) {
      std::string a = argv[i];
      auto next = [&]() -> std::string { if (i + 1 >= argc) std::exit(2); return argv[++i]; };
      if (a == "--variant") variant = next();
      else if (a == "--a") name_a = next();
      else if (a == "--b") name_b = next();
      else if (a == "--games") games = std::atoi(next().c_str());
      else if (a == "--depth") depth = std::atoi(next().c_str());
      else if (a == "--seed") seed = (unsigned) std::atoi(next().c_str());
      else if (a == "--tt") tt = std::atoi(next().c_str());
      else if (a == "--open-plies") open_plies = std::atoi(next().c_str());
      else { std::cerr << "unknown option " << a << "\n"; return 2; }
   }

   // the variant first: the tables depend on the board size
   var::init();
   var::set("variant", variant); var::set("book", "false"); var::set("threads", "1");
   var::set("bb-size", "0"); var::set("tt-size", std::to_string(tt));
   var::update();
   bit::init(); hash::init(); pos::init();
   bb::index_init(); bb::comp_init(); ml::rand_init();
   nn10::init();
   G_Net[0] = load(name_a, G_Mob[0]);
   G_Net[1] = load(name_b, G_Mob[1]);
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

         if (pos::is_end(pos)) { // side to move has no move: it loses, but in Maleys it wins while it still has pieces
            bool stuck_wins = var::Variant == var::Maleys && pos.side(pos.turn()) != 0;
            int turn_side = (pos.turn() == White) ? 0 : 1;
            winner = stuck_wins ? turn_side : 1 - turn_side;
            break;
         }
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
