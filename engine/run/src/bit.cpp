
// includes

#include <algorithm>

#include "bit.hpp"
#include "common.hpp"
#include "libmy.hpp"
#include "var.hpp"

namespace bit {

// variables

Bit Squares;
Bit Right_K1;
Bit Left_K1;
Bit Right_K2;
Bit Left_K2;

static Bit File[Max_Board];
static Bit Rank[Max_Board];

static Bit Capture_Mask[Square_Size][Square_Size];
static Bit Beyond[Square_Size][Square_Size];
static int Line_Inc[Square_Size][Square_Size];

static Bit Man_Moves[Square_Size];
static Bit King_Moves[Square_Size];

static Bit Man_Captures[Square_Size];
static Bit King_Captures[Square_Size];

// prototypes

static Bit ray_first (Square from, int dir);
static Bit ray_last  (Square from, int dir);
static Bit ray_all   (Square from, int dir);

// functions

void init() {

   static_assert(sizeof(Bit) == 16, "");

   // board: the legal squares and the sideways masks for the current size N

   Squares = Bit(Board_Mask);

   Right_K1 = Bit(u128(0));
   Left_K1  = Bit(u128(0));
   Right_K2 = Bit(u128(0));
   Left_K2  = Bit(u128(0));

   for (Square sq : Squares) {
      int fl = square_file(sq);
      if (fl <= File_Size - 3) set(Right_K1, sq);
      if (fl >= 2)             set(Left_K1,  sq);
      if (fl <= File_Size - 5) set(Right_K2, sq);
      if (fl >= 4)             set(Left_K2,  sq);
   }

   // files and ranks

   for (int i = 0; i < Max_Board; i++) {
      File[i] = Bit(u128(0));
      Rank[i] = Bit(u128(0));
   }

   for (Square sq : Squares) {
      set(File[square_file(sq)], sq);
      set(Rank[square_rank(sq)], sq);
   }

   // king attacks

   // lidraughts_frisian: start from empty tables, so that init can run again after a variant change
   // (Hub set-param variant); the moves below are or-ed in
   for (int i = 0; i < Square_Size; i++) {
      Man_Moves[i]     = Bit(u128(0));
      King_Moves[i]    = Bit(u128(0));
      Man_Captures[i]  = Bit(u128(0));
      King_Captures[i] = Bit(u128(0));
      for (int j = 0; j < Square_Size; j++) {
         Capture_Mask[i][j] = Bit(u128(0));
         Beyond[i][j]       = Bit(u128(0));
         Line_Inc[i][j]     = 0;
      }
   }

   for (Square from : Squares) {

      Man_Captures[from]  = Bit(u128(0));
      King_Captures[from] = Bit(u128(0));

      for (int dir = 0; dir < Dir_Size; dir++) {

         Inc inc = dir_inc(dir);

         if (dir < 4) {
            Man_Moves[from]  |= ray_first(from, dir); // HACK: all directions
         }

         // kings move along the diagonals; Maleys kings also along rows and columns (dirs 4..7)
         if (dir < 4 || var::Variant == var::Maleys) {
            King_Moves[from] |= ray_all  (from, dir);
         }

         if (dir < 4 || var::frisian_like()) {
            Man_Captures[from]  |= ray_first(from, dir) & ~ray_last(from, dir);
            King_Captures[from] |= ray_all  (from, dir) & ~ray_last(from, dir);
         }

         for (Square to : ray_all(from, dir)) {
            Capture_Mask[from][to] = (ray_all(from, dir) & ~bit(to) & ~ray_all(to, dir)) | ray_first(to, dir);
            Beyond[from][to]       = ray_all(to, dir);
            Line_Inc[from][to]     = inc;
         }
      }
   }
}

// the squares along direction dir from `from`: the first one, the last one, all of them
static Bit ray_first(Square from, int dir) {
   Bit b {};
   int sq = square_neighbor(from, dir);
   if (sq >= 0) set(b, Square(sq));
   return b;
}

static Bit ray_last(Square from, int dir) {
   Bit b {};
   int sq = square_neighbor(from, dir);
   if (sq >= 0) {
      int next = square_neighbor(sq, dir);
      while (next >= 0) { sq = next; next = square_neighbor(sq, dir); }
      set(b, Square(sq));
   }
   return b;
}

static Bit ray_all(Square from, int dir) {
   Bit b {};
   for (int sq = square_neighbor(from, dir); sq >= 0; sq = square_neighbor(sq, dir)) {
      set(b, Square(sq));
   }
   return b;
}

Bit rows(int lo, int hi) {
   Bit b {};
   for (int rk = std::max(lo, 0); rk <= std::min(hi, Rank_Size - 1); rk++) b |= Rank[rk];
   return b & Squares;
}

Bit file(int fl) {
   assert(fl >= 0 && fl < File_Size);
   return File[fl];
}

Bit rank(int rk) {
   assert(rk >= 0 && rk < Rank_Size);
   return Rank[rk];
}

Bit rank(int rk, Side sd) {
   assert(rk >= 0 && rk < Rank_Size);
   if (sd != Black) rk = (Rank_Size - 1) - rk;
   return Rank[rk];
}

Bit capture_mask(Square from, Square to) {
   assert(has(King_Captures[from], to));
   return Capture_Mask[from][to];
}

Bit beyond(Square from, Square to) {
   assert(has(King_Captures[from], to));
   return Beyond[from][to];
}

Inc line_inc(Square from, Square to) {
   assert(has(King_Captures[from], to));
   return inc_make(Line_Inc[from][to]);
}

Bit man_moves(Square from) {
   return Man_Moves[from];
}

Bit man_captures(Square from) {
   return Man_Captures[from];
}

Bit king_captures(Square from) {
   return King_Captures[from];
}

Bit king_moves(Square from, Bit empty) {
   return attack(from, King_Moves[from], empty);
}

Bit king_captures(Square from, Bit empty) {
   return attack(from, King_Captures[from], empty);
}

Bit attack(Square from, Bit tos, Bit empty) {

   for (Square sq : tos & King_Captures[from] & ~empty) {
      tos &= ~Beyond[from][sq];
   }

   return tos;
}

} // namespace bit

