// Checks nnet8 feature extraction on random 8 x 8 positions (build: make -C tools check_nnet8; run from the engine folder).
//
//   1. the window indices of nn8::extract (bit-parallel path when compiled with -mbmi2) equal a direct
//      computation square by square;
//   2. the features of a position with Black to move equal those of the colour-swapped, 180-degree turned
//      position with White to move (dense d -> 31 - d), so Black and White share one set of tables.
//
// Random games are played from the start position with the engine's move generator.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
#include "bit.hpp"
#include "common.hpp"
#include "gen.hpp"
#include "hash.hpp"
#include "libmy.hpp"
#include "list.hpp"
#include "move.hpp"
#include "nnet8.hpp"
#include "pos.hpp"
#include "var.hpp"

static nn8::RawPos raw_of (const Pos & pos) {
   nn8::RawPos p;
   for (Square sq : pos.wm()) p.wm |= uint64_t(1) << square_dense(sq);
   for (Square sq : pos.bm()) p.bm |= uint64_t(1) << square_dense(sq);
   for (Square sq : pos.wk()) p.wk |= uint64_t(1) << square_dense(sq);
   for (Square sq : pos.bk()) p.bk |= uint64_t(1) << square_dense(sq);
   p.turn = (pos.turn() == White) ? 0 : 1;
   p.count[0] = pos.count(White);
   p.count[1] = pos.count(Black);
   return p;
}

static uint64_t turn_round (uint64_t b) {
   uint64_t r = 0;
   for (int d = 0; d < nn8::Dense; d++) if ((b >> d) & 1) r |= uint64_t(1) << (nn8::Dense - 1 - d);
   return r;
}

// the reference: window index square by square, from the side to move
static void reference (const nn8::RawPos & p, int window_index[nn8::Windows]) {
   nn8::init();
   int t = p.turn;
   uint64_t own = (t == 0) ? p.wm : p.bm, opp = (t == 0) ? p.bm : p.wm;
   for (int w = 0; w < nn8::Windows; w++) {
      int idx = 0, pow = 1;
      // view squares of window w: those squares d with (row, file) inside the window, in increasing view order
      int wr = w / 3, wc = w % 3, r0 = 2 * wr, c0 = 2 * wc, k = 0;
      for (int v = 0; v < nn8::Dense; v++) {
         int row = v / 4, col = 2 * (v % 4) + ((row % 2 == 0) ? 1 : 0);
         if (row >= r0 && row <= r0 + 3 && col >= c0 && col <= c0 + 3) {
            int real = (t == 0) ? v : nn8::Dense - 1 - v;
            int digit = int((own >> real) & 1) + 2 * int((opp >> real) & 1);
            idx += digit * pow;
            pow *= 3;
            k++;
         }
      }
      if (k != 8) { std::printf("window %d has %d squares\n", w, k); std::exit(1); }
      window_index[w] = idx;
   }
}

int main () {

   var::init();
   var::set("variant", "frisian8");
   var::set("book", "false");
   var::set("threads", "1");
   var::set("bb-size", "0");
   var::update();
   bit::init();
   hash::init();
   pos::init();
   ml::rand_init();
   nn8::init();

   std::mt19937 rng(7);
   long long positions = 0, mismatches = 0, symmetry_mismatches = 0;

   for (int game = 0; game < 300; game++) {
      Pos pos = pos::Start;
      for (int ply = 0; ply < 200; ply++) {
         if (pos::is_end(pos)) break;
         List list;
         gen_moves(list, pos);
         nn8::RawPos p = raw_of(pos);
         nn8::Features f;
         nn8::extract(p, f);

         int ref[nn8::Windows];
         reference(p, ref);
         for (int w = 0; w < nn8::Windows; w++) if (ref[w] != f.window[w]) mismatches++;

         // colour swap + 180-degree turn, with White to move
         nn8::RawPos q;
         q.wm = turn_round(p.bm); q.bm = turn_round(p.wm);
         q.wk = turn_round(p.bk); q.bk = turn_round(p.wk);
         q.turn = 1 - p.turn;
         q.count[0] = p.count[1]; q.count[1] = p.count[0];
         nn8::Features g;
         nn8::extract(q, g);
         // king and promotion lists are compared as multisets: the forward pass sums them, the order is not meaningful
         std::vector<int> fk(f.king, f.king + f.nk), gk(g.king, g.king + g.nk);
         std::vector<int> fp(f.promo, f.promo + f.np), gp(g.promo, g.promo + g.np);
         std::sort(fk.begin(), fk.end()); std::sort(gk.begin(), gk.end());
         std::sort(fp.begin(), fp.end()); std::sort(gp.begin(), gp.end());
         bool same = f.nk == g.nk && f.np == g.np && f.mat == g.mat && f.wolf == g.wolf && fk == gk && fp == gp;
         for (int w = 0; same && w < nn8::Windows; w++) same = f.window[w] == g.window[w];
         if (!same) symmetry_mismatches++;

         positions++;
         if (list.size() == 0) break;
         std::uniform_int_distribution<size_t> pick(0, list.size() - 1);
         pos = pos.succ(list[pick(rng)]);
      }
   }

   std::printf("positions %lld  window mismatches %lld  symmetry mismatches %lld\n", positions, mismatches, symmetry_mismatches);
   return (mismatches == 0 && symmetry_mismatches == 0) ? 0 : 1;
}
