
// includes

#include <string>

#include "bit.hpp"
#include "common.hpp"
#include "libmy.hpp"
#include "util.hpp"

// "constants"

// Square layout for 12x12 Frisian draughts.  A dark square (r, c), with
// (r + c) odd, has index floor(13 r / 2) + c / 2 in 0..76 (77 slots, 72 used).
// Every diagonal step changes the index by +-6 or +-7 and every orthogonal
// (two-cell) step by +-1 or +-13, so the shift-based move generator keeps its
// fixed increments.  Shifts across the right edge can alias to the next row,
// so generators must mask their sources (see bit::valid).

// board size of the running game: N = 8, 10 or 12, set by layout_init (see var::update)
int  File_Size  {12};
int  Rank_Size  {12};
int  Dense_Size {72};
u128 Board_Mask {0};

int Square_Sparse[Max_Dense];    // dense (row-major, 0..N*N/2-1) -> square index
int Square_Dense[Square_Size];   // square index -> dense, or -1 for a gap
int Square_File[Square_Size];
int Square_Rank[Square_Size];
static int Square_Row[Square_Size];
static int Square_Col[Square_Size];

static int square_index_of(int rk, int fl) { return (13 * rk) / 2 + fl / 2; }

// the N x N board occupies the top-left corner of the 12 x 12 frame, so the square index
// of a cell does not depend on N; only the dense numbering and the legal squares do
void layout_init(int board) {

   assert(board == 8 || board == 10 || board == 12);

   File_Size  = board;
   Rank_Size  = board;
   Dense_Size = board * board / 2;
   Board_Mask = 0;

   for (int i = 0; i < Square_Size; i++) {
      Square_Dense[i] = -1;
      Square_File[i] = -1;
      Square_Rank[i] = -1;
      Square_Row[i] = -1;
      Square_Col[i] = -1;
   }
   int dense = 0;
   for (int rk = 0; rk < Rank_Size; rk++) {
      for (int fl = 0; fl < File_Size; fl++) {
         if (((rk + fl) & 1) == 0) continue; // light square
         int sq = square_index_of(rk, fl);
         Square_Sparse[dense] = sq;
         Square_Dense[sq] = dense;
         Square_File[sq] = fl;
         Square_Rank[sq] = rk;
         Square_Row[sq] = rk;
         Square_Col[sq] = fl;
         Board_Mask |= u128(1) << sq;
         dense++;
      }
   }
   assert(dense == Dense_Size);
}

static const bool Layout_Ready = (layout_init(12), true); // default; var::update picks the real size

// geometric steps: diagonal (+-1, +-1), orthogonal to the next dark square (+-2, 0) and (0, +-2)
const int Dir_DR[Dir_Size] {-1, -1,  1,  1, -2,  0, 0, 2};
const int Dir_DC[Dir_Size] {-1,  1, -1,  1,  0, -2, 2, 0};

const Inc Dir_Inc[Dir_Size] {
   -J1, -I1, +I1, +J1,
   -L1, -K1, +K1, +L1, // for Frisian draughts
};

// functions

bool square_is_ok(int fl, int rk) {
   return (fl >= 0 && fl < File_Size)
       && (rk >= 0 && rk < Rank_Size)
       && square_is_dark(fl, rk);
}

bool square_is_ok(int sq) {
   return (sq >= 0 && sq < Square_Size) && Square_Dense[sq] >= 0;
}

bool square_is_light(int fl, int rk) {
   return !square_is_dark(fl, rk);
}

bool square_is_dark(int fl, int rk) {
   return (fl + rk) % 2 != 0;
}

Square square_make(int fl, int rk) {
   assert(square_is_ok(fl, rk));
   return Square(square_index_of(rk, fl));
}

Square square_make(int sq) {
   assert(square_is_ok(sq));
   return Square(sq);
}

Square square_sparse(int dense) {
   assert(dense >= 0 && dense < Dense_Size);
   return Square(Square_Sparse[dense]);
}

int square_dense(Square sq) {
   return Square_Dense[sq];
}

// the neighbour in direction dir (one geometric step), or -1 if off the board
int square_neighbor(int sq, int dir) {
   assert(dir >= 0 && dir < Dir_Size);
   int r = Square_Row[sq] + Dir_DR[dir];
   int c = Square_Col[sq] + Dir_DC[dir];
   if (r < 0 || r >= Rank_Size || c < 0 || c >= File_Size) return -1;
   return square_index_of(r, c);
}

Square square_from_std(int std) { // used for input
   if (std < 1 || std > Dense_Size) throw Bad_Input();
   return square_sparse(std - 1);
}

int square_to_std(Square sq) {
   int std = square_dense(sq) + 1;
   assert(std >= 1 && std <= Dense_Size);
   return std;
}

int square_file(Square sq) {
   return Square_File[sq];
}

int square_rank(Square sq) {
   return Square_Rank[sq];
}

Square square_opp(Square sq) {
   return square_make(File_Size - 1 - square_file(sq), Rank_Size - 1 - square_rank(sq));
}

int square_rank(Square sq, Side sd) {

   int rk = square_rank(sq);

   if (sd != Black) {
      return (Rank_Size - 1) - rk;
   } else {
      return rk;
   }
}

bool square_is_promotion(Square sq, Side sd) {
   return square_rank(sq, sd) == Rank_Size - 1;
}

std::string square_to_string(Square sq) {
   return std::to_string(square_to_std(sq));
}

bool string_is_square(const std::string & s) {

   if (!string_is_nat(s)) return false;

   int std = std::stoi(s);
   return std >= 1 && std <= Dense_Size;
}

Square square_from_string(const std::string & s) {
   if (!string_is_nat(s)) throw Bad_Input();
   return square_from_std(std::stoi(s));
}

Inc inc_make(int inc) {
   assert(inc != 0);
   return Inc(inc);
}

Inc dir_inc(int dir) {
   assert(dir >= 0 && dir < Dir_Size);
   return Dir_Inc[dir];
}

Side side_make(int sd) {
   assert(sd >= 0 && sd < Side_Size);
   return Side(sd);
}

Side side_opp(Side sd) {
   return side_make(sd ^ 1);
}

std::string side_to_string(Side sd) {
   return (sd == White) ? "white" : "black";
}

Piece_Side piece_side_make(int ps) { // excludes Empty
   assert(ps >= 0 && ps < Piece_Side_Size);
   return Piece_Side(ps);
}

bool piece_side_is_piece(Piece_Side ps, Piece pc) {
   return ps != Empty && (ps >> 1) == pc;
}

bool piece_side_is_side(Piece_Side ps, Side sd) {
   return ps != Empty && (ps & 1) == sd;
}

Square Bit::operator*() const {
   return bit::first(*this);
}

void Bit::operator++() {
   *this = bit::rest(*this);
}

