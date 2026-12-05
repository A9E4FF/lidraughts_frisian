// lidraughts_frisian: Hub command "terms" for the pattern visualisation of the local analysis board (not part of
// upstream rún). Frisian 10 x 10 only: it reads the pattern and evaluation terms of the 10 x 10 network
// (nnet10, data/eval_frisian10.net).
//
//   terms fen=W:W18,K22:B1
//
// answers three lines. Values are in men, from White's point of view (positive = good for White):
//   terms total=<x> pattern=<x> material=<x> wolf=<x> promo=<x> bias=<x> kings=<x> units=<x>
//   windows values="<9 numbers>"
//   control values="<50 numbers>"
// total is the network's score: the sum of the other terms. The pattern term is the summed-vector term, the sum over the
// 32 output units of out[j] * clip(S[j], 0, 1), where S[j] = bias[j] + the 9 window rows + the king rows.
// That term is split linearly: every unit's output is shared among its parts in proportion to their pre-clip values
// (window w gets out[j] * clip(S[j]) * row_w[j] / S[j]). So the 9 window shares, the king share and the in-unit bias
// share (units) add up exactly to the pattern term.
// control gives, for every dark square in dense order (1..50, row by row from the top, as Hub numbers them), the
// eighth of each window's share, summed over the windows the square lies in. Positive: the square is in the windows
// that favour White.
// Errors: "error message=..." (not Frisian 10 x 10, bad position, network not loaded).

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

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
   float total, pattern, material, wolf, promo, bias;   // as in the terms line
   float window[nn10::Windows];                          // pattern share of each window
   float kings;                                          // pattern share of the king rows
   float king_share[nn10::Max_Kings];                    // pattern share of each king row (in the order of f.king)
   int index[nn10::Windows];                             // pattern index of each window (digits in the window's square order)
   float units;                                          // pattern share of the in-unit biases
};

Terms evaluate (const nn10::Net & net, uint64_t wm, uint64_t bm, uint64_t wk, uint64_t bk, int turn) {

   nn10::RawPos p;
   p.wm = wm; p.bm = bm; p.wk = wk; p.bk = bk;
   p.turn = turn;
   p.count[0] = count_bits(wm | wk);
   p.count[1] = count_bits(bm | bk);

   nn10::Features f;
   nn10::extract(p, f);

   // the rows that are summed before the clip, kept apart: one per window, the king rows together
   float win[nn10::Windows][nn10::H];
   float kg[nn10::H];
   for (int w = 0; w < nn10::Windows; w++) {
      const float * row = net.table[w][f.window[w]];
      for (int j = 0; j < nn10::H; j++) win[w][j] = row[j];
   }
   for (int j = 0; j < nn10::H; j++) kg[j] = 0.0f;
   for (int i = 0; i < f.nk; i++) {
      const float * row = net.king[f.king[i]];
      for (int j = 0; j < nn10::H; j++) kg[j] += row[j];
   }

   Terms t {};
   for (int i = 0; i < nn10::Max_Kings; i++) t.king_share[i] = 0.0f;
   for (int w = 0; w < nn10::Windows; w++) t.index[w] = f.window[w];
   t.bias = net.out_bias;
   t.material = net.mat[f.mat];
   t.wolf = net.wolf[f.wolf];
   for (int i = 0; i < f.np; i++) t.promo += net.promo[f.promo[i]];

   for (int j = 0; j < nn10::H; j++) {

      float sj = net.bias[j] + kg[j];
      for (int w = 0; w < nn10::Windows; w++) sj += win[w][j];

      float a = sj < 0.0f ? 0.0f : (sj > 1.0f ? 1.0f : sj);
      float cj = net.out[j] * a;             // the unit's output, its share of the pattern term
      t.pattern += cj;

      if (sj != 0.0f) {                      // a unit with S = 0 has a = 0: nothing to share
         float f_j = cj / sj;                // shares in proportion to the pre-clip values
         for (int w = 0; w < nn10::Windows; w++) t.window[w] += f_j * win[w][j];
         t.kings += f_j * kg[j];
         for (int i = 0; i < f.nk; i++) t.king_share[i] += f_j * net.king[f.king[i]][j];
         t.units += f_j * net.bias[j];
      }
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
      hub::add_pair(line, "kings", std::string(format(sign * base.kings)));
      hub::add_pair(line, "units", std::string(format(sign * base.units)));
      hub::write(line);

      std::string windows;
      for (int w = 0; w < nn10::Windows; w++) {
         if (w > 0) windows += ",";
         windows += format(sign * base.window[w]);
      }
      hub::write("windows values=\"" + windows + "\"");

      // lidraughts_frisian (pattern list on the board): the patterns the evaluation uses in this position, with their
      // shares (White's point of view, men) and where they stand, in absolute dense squares. Per window: the index of
      // its pattern (digit k: 0 empty, 1 side to move, 2 the other side, on the k-th square of the window), its 8
      // squares and the White and the Black men on them. Per king: its square, colour and share, in the order of the
      // network's king rows (the side to move's kings first, then the others).
      {
         const uint64_t white_man = (turn == 0) ? wm : bm, black_man = (turn == 0) ? bm : wm;
         auto list = [](const std::vector<int> & v) {
            std::string out;
            for (size_t i = 0; i < v.size(); i++) out += (i ? "," : "") + std::to_string(v[i]);
            return out;
         };
         for (int w = 0; w < nn10::Windows; w++) {
            std::vector<int> squares, white, black;
            for (int k = 0; k < nn10::Squares; k++) {
               int bit = nn10::window_bit(turn, w, k);
               int d = nn10::dense_of_bit(bit);
               if (d < 0 || d >= Dense_Size) continue;
               squares.push_back(d);
               if ((white_man >> bit) & 1) white.push_back(d);
               if ((black_man >> bit) & 1) black.push_back(d);
            }
            hub::write("active window=" + std::to_string(w) + " index=" + std::to_string(base.index[w]) +
                       " share=\"" + format(sign * base.window[w]) + "\" squares=\"" + list(squares) +
                       "\" white=\"" + list(white) + "\" black=\"" + list(black) + "\"");
         }
         std::vector<std::pair<int, bool>> kings; // dense square, is a White king
         for (uint64_t b = (turn == 0 ? wk : bk); b != 0; b &= b - 1) kings.push_back({nn10::dense_of_bit(__builtin_ctzll(b)), turn == 0});
         for (uint64_t b = (turn == 0 ? bk : wk); b != 0; b &= b - 1) kings.push_back({nn10::dense_of_bit(__builtin_ctzll(b)), turn != 0});
         for (size_t k = 0; k < kings.size() && k < size_t(nn10::Max_Kings); k++) {
            hub::write("active king colour=" + std::string(kings[k].second ? "white" : "black") + " square=" +
                       std::to_string(kings[k].first) + " share=\"" + format(sign * base.king_share[k]) + "\"");
         }
      }

      // control: each window's share, an eighth on each of its 8 squares, summed per square
      float square[50] = {0};
      for (int w = 0; w < nn10::Windows; w++) {
         for (int k = 0; k < 8; k++) {
            int d = nn10::dense_of_bit(nn10::window_bit(turn, w, k));
            if (d >= 0 && d < Dense_Size) square[d] += base.window[w] / 8.0f;
         }
      }

      std::string values;
      for (int d = 0; d < Dense_Size; d++) {
         if (d > 0) values += ",";
         values += format(sign * square[d]);
      }

      hub::write("control values=\"" + values + "\"");

   } catch (const Bad_Input &) {
      hub::error("terms: bad position");
   }
}

// lidraughts_frisian: Hub command "patterns" (no input): the patterns the 10 x 10 evaluation uses, for the pattern list
// page (ui/local/patterns.html). Answers, for each of the 9 windows, two lines:
//   patterns window=<w> squares="<8 dense squares>"   the window's squares in the order of the pattern digits
//   patterns window=<w> values="<6561 numbers>"       for every configuration (digit k: 0 empty, 1 own man, 2 opponent
//                                                     man, on square k): out . table[w][config], in men
// then patterns kings values="<100 numbers>" (own king 0..49, opponent king 50..99, the same way) and patterns bias=<x>.
// "own" is the side to move. The values are linear: the network's clip is not applied, so they are not the exact share
// of a pattern in one evaluation; the exact split is the terms command.
void patterns_command(hub::Scanner & scan) {

   (void) scan;

   if (var::Variant != var::Frisian || var::Board_Size != 10) {
      hub::error("patterns: only Frisian 10 x 10");
      return;
   }

   nn10::Net * net = net10();
   if (net == nullptr) {
      hub::error("patterns: network not loaded");
      return;
   }

   for (int w = 0; w < nn10::Windows; w++) {

      std::string squares;
      for (int k = 0; k < nn10::Squares; k++) {
         if (k > 0) squares += ",";
         squares += std::to_string(nn10::dense_of_bit(nn10::window_bit(0, w, k)));
      }
      hub::write("patterns window=" + std::to_string(w) + " squares=\"" + squares + "\"");

      std::string values;
      for (int c = 0; c < nn10::Configs; c++) {
         float v = 0.0f;
         for (int j = 0; j < nn10::H; j++) v += net->out[j] * net->table[w][c][j];
         if (c > 0) values += ",";
         values += format(v);
      }
      hub::write("patterns window=" + std::to_string(w) + " values=\"" + values + "\"");
   }

   std::string kings;
   for (int r = 0; r < nn10::KingRows; r++) {
      float v = 0.0f;
      for (int j = 0; j < nn10::H; j++) v += net->out[j] * net->king[r][j];
      if (r > 0) kings += ",";
      kings += format(v);
   }
   hub::write("patterns kings values=\"" + kings + "\"");
   hub::write("patterns bias=" + format(net->out_bias));
}
