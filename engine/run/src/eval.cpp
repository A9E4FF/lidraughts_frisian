
// Evaluation for Frisian and Maleys draughts, all board sizes.
//
//   10 x 10 Frisian: summed-vector network nnet10 (data/eval_frisian10.net, required)
//   10 x 10 Maleys: the same network type on Maleys positions (data/eval_maleys10.net); material only if the file is missing
//    8 x 8 Frisian: summed-vector network nnet8 (data/eval_frisian8.net); material only if the file is missing
//   12 x 12: summed-vector network nnet12 (data/eval_frisian12.net); material only if the file is missing
//
// Material only: a man is worth 100, a king 199.  The score is for the side to move.
// Maleys: the self-blockade win (a side with no move, but with pieces, wins) is a search result, see search.cpp;
// the network does not score it, so the search must find it (see blockade.cpp).

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

#include "bit.hpp"
#include "common.hpp"
#include "eval.hpp"
#include "libmy.hpp"
#include "nnet10.hpp"
#include "nnet12.hpp"
#include "mobility.hpp"
#include "nnet8.hpp"
#include "pos.hpp"
#include "score.hpp"
#include "var.hpp"

static nn10::Net * G_Net10 {nullptr};   // 10 x 10 Frisian or Maleys
static nn10::Mobility * G_Mob10 {nullptr};  // Maleys only: mobility table added to the score (null for Frisian)
static nn8::Net  * G_Net8  {nullptr};   // 8 x 8 Frisian
static nn12::Net * G_Net12 {nullptr};   // 12 x 12 Frisian

// load a 10 x 10 network file into G_Net10; a missing file leaves G_Net10 null when optional
static void load_net10 (const std::string & file_name, bool required) {

   nn10::init();

   nn10::Net * net = nn10::net_new();

   std::string error;
   if (nn10::net_load(*net, file_name, error)) {
      G_Net10 = net;
      std::cout << "init eval: network " << file_name << std::endl;
   } else if (required) {
      std::cerr << error << std::endl;
      std::exit(EXIT_FAILURE);
   } else {
      delete net;
      std::cout << "init eval: material only (" << error << ")" << std::endl;
   }
}

void eval_init() {

   // the variant can change between two inits (Hub set-param variant): drop the previous networks
   delete G_Net8;  G_Net8  = nullptr;
   delete G_Net10; G_Net10 = nullptr;
   delete G_Mob10; G_Mob10 = nullptr;
   delete G_Net12; G_Net12 = nullptr;

   if (var::Variant == var::Frisian && var::Board_Size == 10) {

      load_net10("data/eval_frisian10.net", true);

   } else if (var::Variant == var::Maleys && var::Board_Size == 10) {

      nn10::init();

      std::string file_name = "data/eval_maleys10.net";
      nn10::Net * net = nn10::net_new();
      nn10::Mobility * mob = new nn10::Mobility;
      std::memset(mob, 0, sizeof(nn10::Mobility));

      std::string error;
      if (nn10::net_load_mob(*net, *mob, file_name, error)) {
         G_Net10 = net;
         G_Mob10 = mob;
         std::cout << "init eval: network " << file_name << " with mobility" << std::endl;
      } else {
         delete net;
         delete mob;
         std::cout << "init eval: material only (" << error << ")" << std::endl;
      }

   } else if (var::Variant == var::Frisian && var::Board_Size == 8) {

      nn8::init();

      std::string file_name = "data/eval_frisian8.net";
      nn8::Net * net = nn8::net_new();

      std::string error;
      if (nn8::net_load(*net, file_name, error)) {
         G_Net8 = net;
         std::cout << "init eval: network " << file_name << std::endl;
      } else {
         delete net;
         std::cout << "init eval: material only (" << error << ")" << std::endl;
      }

   } else if (var::Board_Size == 12) {

      nn12::init();

      std::string file_name = "data/eval_frisian12.net";
      nn12::Net * net = nn12::net_new();

      std::string error;
      if (nn12::net_load(*net, file_name, error)) {
         G_Net12 = net;
         std::cout << "init eval: network " << file_name << std::endl;
      } else {
         delete net;
         std::cout << "init eval: material only (" << error << ")" << std::endl;
      }

   } else {

      std::cout << "init eval: material only" << std::endl;
   }
}

// bits of a position in the 10 x 10 network's own layout (Scan's 64-bit sparse layout)
static uint64_t sparse10 (Bit b) {
   uint64_t r = 0;
   for (Square sq : b) r |= uint64_t(1) << nn10::bit_of_dense(square_dense(sq));
   return r;
}

// bits of a position in the 8 x 8 network's layout (dense numbering)
static uint64_t dense8 (Bit b) {
   uint64_t r = 0;
   for (Square sq : b) r |= uint64_t(1) << square_dense(sq);
   return r;
}

Score eval(const Pos & pos) {

   if (G_Net10 != nullptr) {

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

      float men = G_Net10->forward(f);

      if (G_Mob10 != nullptr) { // Maleys: legal-move counts of both sides
         int own = 0, opp = 0;
         mob::counts(pos, own, opp);
         men += nn10::mob_value(*G_Mob10, own, opp);
      }

      return score::clamp(Score(int(std::lround(men * 100.0f))));
   }

   if (G_Net8 != nullptr) {

      nn8::RawPos p;
      p.wm = dense8(pos.wm());
      p.bm = dense8(pos.bm());
      p.wk = dense8(pos.wk());
      p.bk = dense8(pos.bk());
      p.turn = (pos.turn() == White) ? 0 : 1;
      p.count[0] = pos.count(White);
      p.count[1] = pos.count(Black);

      nn8::Features f;
      nn8::extract(p, f);

      float men = G_Net8->forward(f);
      return score::clamp(Score(int(std::lround(men * 100.0f))));
   }

   if (G_Net12 != nullptr) {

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

      float men = G_Net12->forward(f);
      return score::clamp(Score(int(std::lround(men * 100.0f))));
   }

   int men   = bit::count(pos.man(pos.turn()))  - bit::count(pos.man(side_opp(pos.turn())));
   int kings = bit::count(pos.king(pos.turn())) - bit::count(pos.king(side_opp(pos.turn())));
   return Score(100 * men + 199 * kings);
}
