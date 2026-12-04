// lidraughts_frisian: Hub command "terms" for the pattern visualisation of the local analysis board (not part of
// upstream rún). Frisian 10 x 10 only: it reads the pattern and evaluation terms of the 10 x 10 network
// (nnet10, data/eval_frisian10.net) and the control of every square.
//
//   terms fen=W:W18,K22:B1
//
// answers two lines. Values are in men, from White's point of view (positive = good for White):
//   terms total=<x> pattern=<x> material=<x> wolf=<x> promo=<x> bias=<x>
//   control values="<50 numbers>"
// total is the network's score (the sum of the other terms); pattern is the summed-vector term (the 9 window tables
// and the king table, through the non-linear layer): sum over the output units of out[j] * clip(S[j], 0, 1).
// control gives, for every dark square in dense order (1..50, row by row from the top, as Hub numbers them), the
// pattern term when a White man stands on it minus the pattern term when a Black man stands on it (material, wolf and
// promotion terms left out, they count men and would add the same offset everywhere). Positive: White controls it.
// Errors: "error message=..." (not Frisian 10 x 10, bad position, network not loaded).

#include <cstdio>
#include <memory>
#include <string>

#include "bit.hpp"
#include "common.hpp"
#include "fen.hpp"
#include "hub.hpp"
#include "libmy.hpp"
#include "nnet10.hpp"
#include "pos.hpp"
#include "util.hpp"
#include "var.hpp"

namespace {

std::unique_ptr<nn10::Net> G_Net;   // loaded on the first command, kept for the other calls
bool G_Tried = false;

nn10::Net * net10 () {
   if (!G_Tried) {
      G_Tried = true;
      nn10::init();
      std::unique_ptr<nn10::Net> net(nn10::net_new());
      std::string error;
      if (nn10::net_load(*net, "data/eval_frisian10.net", error)) G_Net = std::move(net);
   }
   return G_Net.get();
}

int count_bits (uint64_t b) {
   int n = 0;
   while (b) { b &= b - 1; n++; }
   return n;
}

// the score terms of one position (sparse Scan bit masks, side to move), in men from the side to move
struct Terms {
   float total, pattern, material, wolf, promo, bias;
};

Terms evaluate (const nn10::Net & net, uint64_t wm, uint64_t bm, uint64_t wk, uint64_t bk, int turn) {

   nn10::RawPos p;
   p.wm = wm; p.bm = bm; p.wk = wk; p.bk = bk;
   p.turn = turn;
   p.count[0] = count_bits(wm | wk);
   p.count[1] = count_bits(bm | bk);

   nn10::Features f;
   nn10::extract(p, f);

   // the same sum as Net::forward, split by term
   float s[nn10::H];
   for (int j = 0; j < nn10::H; j++) s[j] = net.bias[j];

   for (int w = 0; w < nn10::Windows; w++) {
      const float * row = net.table[w][f.window[w]];
      for (int j = 0; j < nn10::H; j++) s[j] += row[j];
   }

   for (int i = 0; i < f.nk; i++) {
      const float * row = net.king[f.king[i]];
      for (int j = 0; j < nn10::H; j++) s[j] += row[j];
   }

   Terms t {};
   t.bias = net.out_bias;
   t.material = net.mat[f.mat];
   t.wolf = net.wolf[f.wolf];
   for (int i = 0; i < f.np; i++) t.promo += net.promo[f.promo[i]];

   for (int j = 0; j < nn10::H; j++) {
      float a = s[j] < 0.0f ? 0.0f : (s[j] > 1.0f ? 1.0f : s[j]);
      t.pattern += net.out[j] * a;
   }

   t.total = net.forward(f);
   return t;
}

// lidraughts FEN "W:W..:B..:+..." -> "W:W..:B.." (the extra fields are the king-move counters, not needed here)
std::string clean_fen (const std::string & fen) {
   std::string out;
   int colons = 0;
   for (char c : fen) {
      if (c == ':' && ++colons == 3) break;
      if (c != ' ') out += c;
   }
   return out;
}

std::string format (float x) {
   char buf[32];
   std::snprintf(buf, sizeof(buf), "%.3f", double(x));
   return buf;
}

} // namespace

void terms_command (hub::Scanner & scan) {

   std::string fen;

   while (!scan.eos()) {
      auto p = scan.get_pair();
      if (p.name == "fen") fen = p.value;
   }

   if (var::Variant != var::Frisian || var::Board_Size != 10) {
      hub::error("terms: only Frisian 10 x 10");
      return;
   }

   nn10::Net * net = net10();
   if (net == nullptr) {
      hub::error("terms: network not loaded");
      return;
   }

   try {

      Pos pos = pos_from_fen(clean_fen(fen));

      // Scan's sparse masks of the position
      auto sparse = [](Bit b) {
         uint64_t r = 0;
         for (Square sq : b) r |= uint64_t(1) << nn10::bit_of_dense(square_dense(sq));
         return r;
      };
      const uint64_t wm = sparse(pos.wm()), bm = sparse(pos.bm()), wk = sparse(pos.wk()), bk = sparse(pos.bk());

      const int turn = (pos.turn() == White) ? 0 : 1;
      const float sign = (turn == 0) ? 1.0f : -1.0f;   // the network scores the side to move

      Terms base = evaluate(*net, wm, bm, wk, bk, turn);

      std::string line = "terms";
      hub::add_pair(line, "total", std::string(format(sign * base.total)));
      hub::add_pair(line, "pattern", std::string(format(sign * base.pattern)));
      hub::add_pair(line, "material", std::string(format(sign * base.material)));
      hub::add_pair(line, "wolf", std::string(format(sign * base.wolf)));
      hub::add_pair(line, "promo", std::string(format(sign * base.promo)));
      hub::add_pair(line, "bias", std::string(format(sign * base.bias)));
      hub::write(line);

      // control: pattern term with a White man on the square minus the one with a Black man on it (other pieces stay)
      std::string values;

      for (int d = 0; d < Dense_Size; d++) {

         const uint64_t bit = uint64_t(1) << nn10::bit_of_dense(d);
         const uint64_t clear_wm = wm & ~bit, clear_bm = bm & ~bit, clear_wk = wk & ~bit, clear_bk = bk & ~bit;

         Terms as_white = evaluate(*net, clear_wm | bit, clear_bm, clear_wk, clear_bk, turn);
         Terms as_black = evaluate(*net, clear_wm, clear_bm | bit, clear_wk, clear_bk, turn);

         if (d > 0) values += ",";
         values += format(sign * (as_white.pattern - as_black.pattern));
      }

      hub::write("control values=\"" + values + "\"");

   } catch (const Bad_Input &) {
      hub::error("terms: bad position");
   }
}
