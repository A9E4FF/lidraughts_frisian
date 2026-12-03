#ifndef NNET8_HPP
#define NNET8_HPP

// Summed-vector evaluation for Frisian draughts on 8 x 8.  Same design as nnet10.hpp (read it first):
//
//   - 9 overlapping 4x4 windows (8 dark squares each, 3^8 = 6561 states: empty / own man / opponent man).
//     On 10 x 10 the windows start at rows and columns 0, 3, 6; on 8 x 8 they start at 0, 2, 4, so
//     that the 3 x 3 grid still fits the board and the tables have the same shape;
//   - kings are an extra input: one vector per (own/opponent king, square);
//   - S = bias + sum of those vectors;  a = clip(S, 0, 1);
//   - score = o . a + material[(own men, own kings, opp men, opp kings)]
//           + king-restriction term + men-about-to-promote term.
//
// Squares are the 32 dark squares of the 8 x 8 board, numbered row by row (common.cpp, dense numbering).
// The bit of a dense square is the dense number itself (no sparse layout as in nnet10).
// The net is seen from the side to move, as in nnet10: when Black is to move the board is turned round
// (dense d -> 31 - d).  The score is for the side to move, in units of one man.
//
// This header is shared by the engine and the trainer (tools/trainer.cpp, built with -DNN_HEADER).

#include <cstdint>
#include <string>

namespace nn8 {

// sizes

const int H        = 32;             // vector size
const int Windows  = 9;
const int Squares  = 8;              // dark squares per window
const int Configs  = 6561;           // 3^8
const int Dense    = 32;             // dark squares on the board
const int KingRows = 64;             // own king 0..31, opponent king 32..63
const int Men_Max  = 12;             // 3 rows of 4 men at the start
const int King_Cap = 7;              // kings beyond this count as 7
const int Mat_Size = (Men_Max + 1) * (King_Cap + 1) * (Men_Max + 1) * (King_Cap + 1);
const int Wolf_Size  = 16;           // own count (0..3) * 4 + opponent count (0..3)
const int Promo_Size = 16;           // own men 0..7, opponent men 8..15: men one or two steps from promotion
const int Max_Kings  = 32;
const int Max_Promo  = 16;

// position as seen by the evaluation: dense bit masks (bit d = dense square d), side to move, king-restriction counters

struct RawPos {
   uint64_t wm = 0, bm = 0, wk = 0, bk = 0;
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

inline int bit_of_dense (int dense) { return dense; }  // kept for symmetry with nn10
void init ();                                          // build tables (call once)
void extract (const RawPos & p, Features & f);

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

// training samples: same record as nn10::Sample (the data files are shared by the 8 x 8 and 10 x 10 tools)

#pragma pack(push, 1)
struct Sample {
   uint64_t wm, bm, wk, bk;
   uint8_t  turn;
   uint8_t  count[2];
   int8_t   result;   // game result for the side to move: +1 win, 0 draw, -1 loss
   int16_t  score;    // search score for the side to move, in Scan units (100 = one man)
};
#pragma pack(pop)

inline RawPos to_raw (const Sample & s) {
   RawPos p;
   p.wm = s.wm; p.bm = s.bm; p.wk = s.wk; p.bk = s.bk;
   p.turn = s.turn; p.count[0] = s.count[0]; p.count[1] = s.count[1];
   return p;
}

} // namespace nn8

#endif // !defined NNET8_HPP
