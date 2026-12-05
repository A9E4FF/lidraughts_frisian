#ifndef NNET10_HPP
#define NNET10_HPP

// Summed-vector evaluation for Frisian draughts.
//
// Idea (own implementation, described on the World Draughts Forum for AnaDam):
// instead of adding one value per pattern block, every block yields a small
// vector; the vectors are summed and one non-linear layer turns the sum into
// the score.  That is a small network on top of pattern tables.
//
//   - 9 overlapping 4x4 windows (8 dark squares each, 3^8 = 6561 states:
//     empty / own man / opponent man) -> one vector of H values per state
//   - kings are an extra input: one vector per (own/opponent king, square)
//   - S = bias + sum of those vectors;  a = clip(S, 0, 1)
//   - score = o . a + material[(own men, own kings, opp men, opp kings)]
//           + king-restriction term + men-about-to-promote term
//
// Everything is seen from the side to move ("own" = side to move; the board is
// turned round when Black is to move), so one set of tables serves both
// colours.  The score is for the side to move, in units of one man.
//
// This header is shared by the engine and the trainer: it knows nothing about
// the rest of Scan.  Bit positions refer to Scan's sparse board layout.

#include <cstdint>
#include <string>
#include <vector>

namespace nn10 {

// sizes

const int H        = 32;             // vector size
const int Windows  = 9;
const int Squares  = 8;              // dark squares per window
const int Configs  = 6561;           // 3^8
const int KingRows = 100;            // own king 0..49, opponent king 50..99
const int Men_Max  = 20;
const int King_Cap = 7;              // kings beyond this count as 7
const int Mat_Size = (Men_Max + 1) * (King_Cap + 1) * (Men_Max + 1) * (King_Cap + 1);
const int Wolf_Size  = 16;           // own count (0..3) * 4 + opponent count (0..3)
const int Promo_Size = 20;           // men one or two steps from promotion
const int Max_Kings  = 40;
const int Max_Promo  = 40;

// position as seen by the evaluation: Scan bit masks, side to move, king-restriction counters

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

int  bit_of_dense (int dense);                       // Scan's sparse bit of a dense square (row-major, 0..49)
int  window_bit (int turn, int w, int k);             // real-board bit of the k-th square of window w (turn to move); after init()
int  dense_of_bit (int bit);                          // dense square (0..49) of a bit, -1 if none; after init()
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

// training samples: one position, label from a search, result of the game

#pragma pack(push, 1)
struct Sample {
   uint64_t wm, bm, wk, bk;
   uint8_t  turn;
   uint8_t  count[2];
   int8_t   result;   // game result for the side to move: +1 win, 0 draw, -1 loss
   int16_t  score;    // search score for the side to move, in Scan units (100 = one man)
};
#pragma pack(pop)

// Maleys: mobility table (see mobility.hpp).  The score is the network's score plus table[own][opp],
// where own and opp are the legal-move counts of the side to move and of the opponent, each capped at Mob_Cap - 1.
// Saved in a file with magic FNET0011 (net_save_mob); an FNET0001 file loads with an all-zero table.

#define NN_HAS_MOBILITY 1

const int Mob_Cap = 16;

struct Mobility {
   float table[Mob_Cap][Mob_Cap];   // in men
};

float mob_value (const Mobility & m, int own, int opp);
bool  net_load_mob (Net & net, Mobility & mob, const std::string & file_name, std::string & error);
bool  net_save_mob (const Net & net, const Mobility & mob, const std::string & file_name);

// Maleys training record: the sample plus the mobility counts of the position (datagen writes these)
#pragma pack(push, 1)
struct SampleM {
   Sample  s;
   uint8_t own;
   uint8_t opp;
};
#pragma pack(pop)

inline RawPos to_raw (const Sample & s) {
   RawPos p;
   p.wm = s.wm; p.bm = s.bm; p.wk = s.wk; p.bk = s.bk;
   p.turn = s.turn; p.count[0] = s.count[0]; p.count[1] = s.count[1];
   return p;
}

} // namespace nn10

#endif // !defined NNET10_HPP
