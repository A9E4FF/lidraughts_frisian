// Summed-vector evaluation: features and forward pass.  See nnet.hpp.

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <new>

#if defined(__BMI2__)
#include <immintrin.h>
#endif

#include "nnet10.hpp"

namespace nn10 {

namespace {

// Scan's sparse layout (see common.cpp): dense square 0..49 -> bit position
const int Sparse[50] {
    0,  1,  2,  3,  4,
    6,  7,  8,  9, 10,
   13, 14, 15, 16, 17,
   19, 20, 21, 22, 23,
   26, 27, 28, 29, 30,
   32, 33, 34, 35, 36,
   39, 40, 41, 42, 43,
   45, 46, 47, 48, 49,
   52, 53, 54, 55, 56,
   58, 59, 60, 61, 62,
};

int  Dense[64];                                 // bit position -> dense square (-1 if none)
int  Window_Square[Windows][Squares];           // view-dense squares of each window, increasing
int  Bit_Pos[2][Windows][Squares];              // [turn][window][k] -> bit position in the real position
int  Pow3[Squares];
uint64_t Window_Mask[2][Windows];               // [turn][window] -> bits of the window squares in the real position
int  Tri[256];                                  // 8 bits -> sum of 3^k for the set bits
uint8_t Rev8[256];                              // bit reversal of a byte
uint64_t Promo_Mask[2][2];                      // [turn][0 own men / 1 opponent men] -> bits of the squares one or two steps from promotion
int  Promo_Id[2][64];                           // [turn][bit position] -> feature id (own: 0..9, opponent: 10..19)
bool Ready = false;

inline int popcount (uint64_t b) {
#if defined(__GNUC__) || defined(__clang__)
   return __builtin_popcountll(b);
#else
   int n = 0;
   while (b) { b &= b - 1; n++; }
   return n;
#endif
}

inline int lowest (uint64_t b) {
#if defined(__GNUC__) || defined(__clang__)
   return __builtin_ctzll(b);
#else
   int n = 0;
   while (!((b >> n) & 1)) n++;
   return n;
#endif
}

} // namespace

int bit_of_dense(int dense) { return Sparse[dense]; }

void init() {

   if (Ready) return;

   for (int i = 0; i < 64; i++) Dense[i] = -1;
   for (int d = 0; d < 50; d++) Dense[Sparse[d]] = d;

   Pow3[0] = 1;
   for (int k = 1; k < Squares; k++) Pow3[k] = Pow3[k - 1] * 3;

   // 3x3 grid of 4x4 windows with stride 3: rows 0-3, 3-6, 6-9 and the same for the files
   for (int wr = 0; wr < 3; wr++) {
      for (int wc = 0; wc < 3; wc++) {
         int w = wr * 3 + wc;
         int n = 0;
         for (int d = 0; d < 50; d++) {
            int row = d / 5;
            int col = 2 * (d % 5) + ((row % 2 == 0) ? 1 : 0);
            if (row >= 3 * wr && row <= 3 * wr + 3 && col >= 3 * wc && col <= 3 * wc + 3) {
               Window_Square[w][n++] = d;
            }
         }
         if (n != Squares) std::fprintf(stderr, "nnet: window %d has %d squares\n", w, n);
      }
   }

   for (int turn = 0; turn < 2; turn++) {
      for (int w = 0; w < Windows; w++) {
         for (int k = 0; k < Squares; k++) {
            int view = Window_Square[w][k];
            int real = (turn == 0) ? view : 49 - view;
            Bit_Pos[turn][w][k] = Sparse[real];
         }
      }
   }

   for (int turn = 0; turn < 2; turn++) {
      for (int w = 0; w < Windows; w++) {
         Window_Mask[turn][w] = 0;
         for (int k = 0; k < Squares; k++) Window_Mask[turn][w] |= uint64_t(1) << Bit_Pos[turn][w][k];
      }
   }

   for (int x = 0; x < 256; x++) {
      Tri[x] = 0;
      int r = 0;
      for (int k = 0; k < 8; k++) {
         if ((x >> k) & 1) { Tri[x] += Pow3[k]; r |= 1 << (7 - k); }
      }
      Rev8[x] = (uint8_t) r;
   }

   for (int turn = 0; turn < 2; turn++) {
      for (int i = 0; i < 64; i++) Promo_Id[turn][i] = -1;
      Promo_Mask[turn][0] = Promo_Mask[turn][1] = 0;
      for (int view = 5; view <= 14; view++) {
         int real = (turn == 0) ? view : 49 - view;
         Promo_Mask[turn][0] |= uint64_t(1) << Sparse[real];
         Promo_Id[turn][Sparse[real]] = view - 5;
      }
      for (int view = 35; view <= 44; view++) {
         int real = (turn == 0) ? view : 49 - view;
         Promo_Mask[turn][1] |= uint64_t(1) << Sparse[real];
         Promo_Id[turn][Sparse[real]] = 10 + (view - 35);
      }
   }

   Ready = true;
}

void extract(const RawPos & p, Features & f) {

   const int t = p.turn;

   const uint64_t own_man = (t == 0) ? p.wm : p.bm;
   const uint64_t opp_man = (t == 0) ? p.bm : p.wm;
   const uint64_t own_king = (t == 0) ? p.wk : p.bk;
   const uint64_t opp_king = (t == 0) ? p.bk : p.wk;

   // windows: 8 own-man bits and 8 opponent-man bits per window, in the order of the window squares

   for (int w = 0; w < Windows; w++) {
#if defined(__BMI2__)
      unsigned own = (unsigned) _pext_u64(own_man, Window_Mask[t][w]);
      unsigned opp = (unsigned) _pext_u64(opp_man, Window_Mask[t][w]);
      if (t != 0) { own = Rev8[own]; opp = Rev8[opp]; } // real bit order is the reverse of the view order
      f.window[w] = Tri[own] + 2 * Tri[opp];
#else
      int index = 0;
      for (int k = 0; k < Squares; k++) {
         int bp = Bit_Pos[t][w][k];
         int digit = int((own_man >> bp) & 1) + 2 * int((opp_man >> bp) & 1);
         index += digit * Pow3[k];
      }
      f.window[w] = index;
#endif
   }

   // kings

   f.nk = 0;

   for (uint64_t b = own_king; b != 0; b &= b - 1) {
      int d = Dense[lowest(b)];
      int view = (t == 0) ? d : 49 - d;
      f.king[f.nk++] = view;
   }

   for (uint64_t b = opp_king; b != 0; b &= b - 1) {
      int d = Dense[lowest(b)];
      int view = (t == 0) ? d : 49 - d;
      f.king[f.nk++] = 50 + view;
   }

   // men about to promote

   f.np = 0;

   for (uint64_t b = own_man & Promo_Mask[t][0]; b != 0; b &= b - 1) f.promo[f.np++] = Promo_Id[t][lowest(b)];
   for (uint64_t b = opp_man & Promo_Mask[t][1]; b != 0; b &= b - 1) f.promo[f.np++] = Promo_Id[t][lowest(b)];

   // material

   int om = std::min(popcount(own_man), Men_Max);
   int pm = std::min(popcount(opp_man), Men_Max);
   int ok = std::min(popcount(own_king), King_Cap);
   int pk = std::min(popcount(opp_king), King_Cap);

   f.mat = ((om * (King_Cap + 1) + ok) * (Men_Max + 1) + pm) * (King_Cap + 1) + pk;

   // king restriction (own and opponent counters)

   int oc = std::min(std::max(p.count[t], 0), 3);
   int pc = std::min(std::max(p.count[1 - t], 0), 3);
   f.wolf = oc * 4 + pc;
}

float Net::forward(const Features & f, float * s_out) const {

   float s[H];
   for (int j = 0; j < H; j++) s[j] = bias[j];

   for (int w = 0; w < Windows; w++) {
      const float * row = table[w][f.window[w]];
      for (int j = 0; j < H; j++) s[j] += row[j];
   }

   for (int i = 0; i < f.nk; i++) {
      const float * row = king[f.king[i]];
      for (int j = 0; j < H; j++) s[j] += row[j];
   }

   float y = out_bias + mat[f.mat] + wolf[f.wolf];

   for (int i = 0; i < f.np; i++) y += promo[f.promo[i]];

   for (int j = 0; j < H; j++) {
      float a = s[j];
      a = a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a);
      y += out[j] * a;
   }

   if (s_out != nullptr) std::memcpy(s_out, s, sizeof(s));
   return y;
}

Net * net_new() {
   Net * net = new Net;
   std::memset(net, 0, sizeof(Net));
   return net;
}

void net_init_material(Net & net) {

   const float king_value = 2.0f;

   for (int om = 0; om <= Men_Max; om++)
   for (int ok = 0; ok <= King_Cap; ok++)
   for (int pm = 0; pm <= Men_Max; pm++)
   for (int pk = 0; pk <= King_Cap; pk++) {
      int index = ((om * (King_Cap + 1) + ok) * (Men_Max + 1) + pm) * (King_Cap + 1) + pk;
      net.mat[index] = float(om - pm) + king_value * float(ok - pk);
   }
}

static const char Magic[8] = {'F', 'N', 'E', 'T', '0', '0', '0', '1'};

bool net_save(const Net & net, const std::string & file_name) {

   std::FILE * f = std::fopen(file_name.c_str(), "wb");
   if (f == nullptr) return false;

   int32_t dims[4] = {H, Windows, Configs, Mat_Size};
   bool ok = std::fwrite(Magic, 1, 8, f) == 8
          && std::fwrite(dims, sizeof(int32_t), 4, f) == 4
          && std::fwrite(&net, sizeof(Net), 1, f) == 1;

   return std::fclose(f) == 0 && ok;
}

bool net_load(Net & net, const std::string & file_name, std::string & error) {

   std::FILE * f = std::fopen(file_name.c_str(), "rb");
   if (f == nullptr) { error = "unable to open \"" + file_name + "\""; return false; }

   char magic[8];
   int32_t dims[4];

   bool ok = std::fread(magic, 1, 8, f) == 8 && std::memcmp(magic, Magic, 8) == 0;
   if (!ok) { std::fclose(f); error = "\"" + file_name + "\" is not an evaluation file"; return false; }

   ok = std::fread(dims, sizeof(int32_t), 4, f) == 4
     && dims[0] == H && dims[1] == Windows && dims[2] == Configs && dims[3] == Mat_Size;
   if (!ok) { std::fclose(f); error = "\"" + file_name + "\" has a different network size"; return false; }

   ok = std::fread(&net, sizeof(Net), 1, f) == 1;
   std::fclose(f);
   if (!ok) error = "\"" + file_name + "\" is truncated";
   return ok;
}

float mob_value (const Mobility & m, int own, int opp) {
   int a = std::min(std::max(own, 0), Mob_Cap - 1);
   int b = std::min(std::max(opp, 0), Mob_Cap - 1);
   return m.table[a][b];
}

static const char Magic_Mob[8] = {'F', 'N', 'E', 'T', '0', '0', '1', '1'};

bool net_save_mob(const Net & net, const Mobility & mob, const std::string & file_name) {

   std::FILE * f = std::fopen(file_name.c_str(), "wb");
   if (f == nullptr) return false;

   int32_t dims[5] = {H, Windows, Configs, Mat_Size, Mob_Cap};
   bool ok = std::fwrite(Magic_Mob, 1, 8, f) == 8
          && std::fwrite(dims, sizeof(int32_t), 5, f) == 5
          && std::fwrite(&net, sizeof(Net), 1, f) == 1
          && std::fwrite(&mob, sizeof(Mobility), 1, f) == 1;

   return std::fclose(f) == 0 && ok;
}

bool net_load_mob(Net & net, Mobility & mob, const std::string & file_name, std::string & error) {

   std::FILE * f = std::fopen(file_name.c_str(), "rb");
   if (f == nullptr) { error = "unable to open \"" + file_name + "\""; return false; }

   char magic[8];
   bool ok = std::fread(magic, 1, 8, f) == 8;

   if (ok && std::memcmp(magic, Magic_Mob, 8) == 0) {

      int32_t dims[5];
      ok = std::fread(dims, sizeof(int32_t), 5, f) == 5
        && dims[0] == H && dims[1] == Windows && dims[2] == Configs && dims[3] == Mat_Size && dims[4] == Mob_Cap
        && std::fread(&net, sizeof(Net), 1, f) == 1
        && std::fread(&mob, sizeof(Mobility), 1, f) == 1;

   } else if (ok && std::memcmp(magic, Magic, 8) == 0) {

      int32_t dims[4];
      ok = std::fread(dims, sizeof(int32_t), 4, f) == 4
        && dims[0] == H && dims[1] == Windows && dims[2] == Configs && dims[3] == Mat_Size
        && std::fread(&net, sizeof(Net), 1, f) == 1;
      std::memset(&mob, 0, sizeof(Mobility));

   } else {
      std::fclose(f);
      error = "\"" + file_name + "\" is not an evaluation file";
      return false;
   }

   std::fclose(f);
   if (!ok) error = "\"" + file_name + "\" has a different network size or is truncated";
   return ok;
}

// lidraughts_frisian: window geometry for the pattern split (terms.cpp). Valid after init().
int window_bit (int turn, int w, int k) { return Bit_Pos[turn][w][k]; }
int dense_of_bit (int bit) { return Dense[bit]; }

} // namespace nn10
