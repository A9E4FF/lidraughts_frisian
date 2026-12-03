#ifndef NNET12_HPP
#define NNET12_HPP

// Summed-vector evaluation for 12x12 Frisian draughts (72 squares).
//
// Same idea as the 10x10 net (see scan/src/nnet.hpp): every block of squares yields a
// small vector, the vectors are summed, a clipped ReLU and a dot product give the score.
//
//   - 13 overlapping 4x4 windows (8 dark squares each, 3^8 = 6561 states:
//     empty / own man / opponent man): a 3x3 grid at stride 4 (rows and files 0-3, 4-7, 8-11)
//     plus a 2x2 grid shifted by 2 (rows and files 2-5, 6-9)
//   - kings are an extra input: one vector per (own/opponent king, square)
//   - S = bias + sum of those vectors;  a = clip(S, 0, 1)
//   - score = o . a + material[(own men, own kings, opp men, opp kings)]
//           + king-restriction term + men-about-to-promote term
//
// Everything is seen from the side to move ("own" = side to move; the board is turned
// round when Black is to move).  The score is for the side to move, in units of one man.
//
// This header does not depend on the rest of Scan.  Bit positions refer to the 77-slot layout
// of scan72: dense square d (row-major, 0..71) has bit floor(13 * (d / 6) / 2) + d % 6.

#include <cstdint>
#include <string>
#include <vector>

namespace nn12 {

typedef unsigned __int128 u128;

// sizes

const int H        = 32;             // vector size
const int Windows  = 13;
const int Squares  = 8;              // dark squares per window
const int Configs  = 6561;           // 3^8
const int Board    = 72;             // dark squares
const int KingRows = 2 * Board;      // own king 0..71, opponent king 72..143
const int Men_Max  = 30;
const int King_Cap = 7;              // kings beyond this count as 7
const int Mat_Size = (Men_Max + 1) * (King_Cap + 1) * (Men_Max + 1) * (King_Cap + 1);
const int Wolf_Size  = 16;           // own count (0..3) * 4 + opponent count (0..3)
const int Promo_Size = 24;           // men one or two steps from promotion (12 + 12)
const int Max_Kings  = 60;
const int Max_Promo  = 48;

// position as seen by the evaluation: bit masks in the 77-slot layout, side to move, king-restriction counters

struct RawPos {
   u128 wm = 0, bm = 0, wk = 0, bk = 0;
   int turn = 0;       // 0 = White to move, 1 = Black to move
   int count[2] = {0, 0};
};

// sparse input of one position (what the network sees)

struct Features {
   int window[Windows];
   int nk;
   int king[Max_Kings];
   int np;
   int promo[Max_Promo];
   int mat;
   int wolf;
};

void init ();                                          // build tables (call once)
void extract (const RawPos & p, Features & f);

// the window squares: view-dense squares of window w, increasing (used by the transfer tool)
int  window_square (int w, int k);
int  window_start_row (int w);
int  window_start_col (int w);

// the network

struct Net {
   float table[Windows][Configs][H];
   float king[KingRows][H];
   float bias[H];
   float out[H];
   float mat[Mat_Size];       // in men
   float wolf[Wolf_Size];     // in men
   float promo[Promo_Size];   // in men
   float out_bias;

   // forward pass: returns the score in men; if s != nullptr the pre-activation sum is stored there
   float forward (const Features & f, float * s = nullptr) const;
};

Net * net_new ();                                      // allocated, zeroed
void  net_init_material (Net & net);                   // material-only start values
bool  net_load (Net & net, const std::string & file_name, std::string & error);
bool  net_save (const Net & net, const std::string & file_name);

} // namespace nn12

#endif // !defined NNET12_HPP
