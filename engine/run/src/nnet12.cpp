// Summed-vector evaluation for 12x12: features and forward pass.  See nnet.hpp.

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <new>

#include "nnet12.hpp"

namespace nn12 {

namespace {

int  Window_Row[Windows];                       // start row and file of each window
int  Window_Col[Windows];
int  Window_Square[Windows][Squares];           // view-dense squares of each window, increasing
int  Bit_Pos[2][Windows][Squares];              // [turn][window][k] -> bit position in the real position
int  Dense_Of_Bit[80];                          // bit position -> dense square (-1 if none)
int  Pow3[Squares];
u128 Promo_Mask[2][2];                          // [turn][0 own men / 1 opponent men] -> bits of the squares one or two steps from promotion
int  Promo_Id[2][80];                           // [turn][bit position] -> feature id (own: 0..11, opponent: 12..23)
bool Ready = false;

inline int bit_of_dense (int d) { return (13 * (d / 6)) / 2 + d % 6; }

inline int popcount (u128 b) {
   return __builtin_popcountll((uint64_t) b) + __builtin_popcountll((uint64_t) (b >> 64));
}

inline int lowest (u128 b) {
   uint64_t lo = (uint64_t) b;
   return lo != 0 ? __builtin_ctzll(lo) : 64 + __builtin_ctzll((uint64_t) (b >> 64));
}

inline int bit_at (u128 b, int pos) { return (int) ((b >> pos) & 1); }

} // namespace

void init() {

   if (Ready) return;

   for (int i = 0; i < 80; i++) Dense_Of_Bit[i] = -1;
   for (int d = 0; d < Board; d++) Dense_Of_Bit[bit_of_dense(d)] = d;

   Pow3[0] = 1;
   for (int k = 1; k < Squares; k++) Pow3[k] = Pow3[k - 1] * 3;

   // windows: 3x3 grid at stride 4 (starts 0, 4, 8), then 2x2 grid shifted by 2 (starts 2, 6)
   int w = 0;
   for (int wr = 0; wr < 3; wr++) for (int wc = 0; wc < 3; wc++, w++) { Window_Row[w] = 4 * wr; Window_Col[w] = 4 * wc; }
   for (int wr = 0; wr < 2; wr++) for (int wc = 0; wc < 2; wc++, w++) { Window_Row[w] = 2 + 4 * wr; Window_Col[w] = 2 + 4 * wc; }

   for (int x = 0; x < Windows; x++) {
      int n = 0;
      for (int d = 0; d < Board; d++) {
         int row = d / 6;
         int col = 2 * (d % 6) + ((row % 2 == 0) ? 1 : 0);
         if (row >= Window_Row[x] && row <= Window_Row[x] + 3 && col >= Window_Col[x] && col <= Window_Col[x] + 3) {
            if (n < Squares) Window_Square[x][n] = d;
            n++;
         }
      }
      if (n != Squares) std::fprintf(stderr, "nnet: window %d has %d squares\n", x, n);
   }

   for (int turn = 0; turn < 2; turn++) {
      for (int x = 0; x < Windows; x++) {
         for (int k = 0; k < Squares; k++) {
            int view = Window_Square[x][k];
            int real = (turn == 0) ? view : (Board - 1) - view;
            Bit_Pos[turn][x][k] = bit_of_dense(real);
         }
      }
   }

   for (int turn = 0; turn < 2; turn++) {
      for (int i = 0; i < 80; i++) Promo_Id[turn][i] = -1;
      Promo_Mask[turn][0] = Promo_Mask[turn][1] = 0;
      for (int view = 6; view <= 17; view++) {          // rows 1 and 2 of the view: own men one or two steps from promotion
         int real = (turn == 0) ? view : (Board - 1) - view;
         Promo_Mask[turn][0] |= (u128) 1 << bit_of_dense(real);
         Promo_Id[turn][bit_of_dense(real)] = view - 6;
      }
      for (int view = 54; view <= 65; view++) {         // rows 9 and 10: opponent men one or two steps from promotion
         int real = (turn == 0) ? view : (Board - 1) - view;
         Promo_Mask[turn][1] |= (u128) 1 << bit_of_dense(real);
         Promo_Id[turn][bit_of_dense(real)] = 12 + (view - 54);
      }
   }

   Ready = true;
}

int window_square(int w, int k) { return Window_Square[w][k]; }
int window_start_row(int w) { return Window_Row[w]; }
int window_start_col(int w) { return Window_Col[w]; }

void extract(const RawPos & p, Features & f) {

   const int t = p.turn;

   const u128 own_man = (t == 0) ? p.wm : p.bm;
   const u128 opp_man = (t == 0) ? p.bm : p.wm;
   const u128 own_king = (t == 0) ? p.wk : p.bk;
   const u128 opp_king = (t == 0) ? p.bk : p.wk;

   for (int w = 0; w < Windows; w++) {
      int index = 0;
      for (int k = 0; k < Squares; k++) {
         int bp = Bit_Pos[t][w][k];
         int digit = bit_at(own_man, bp) + 2 * bit_at(opp_man, bp);
         index += digit * Pow3[k];
      }
      f.window[w] = index;
   }

   // kings

   f.nk = 0;

   for (u128 b = own_king; b != 0; b &= b - 1) {
      int d = Dense_Of_Bit[lowest(b)];
      int view = (t == 0) ? d : (Board - 1) - d;
      f.king[f.nk++] = view;
   }

   for (u128 b = opp_king; b != 0; b &= b - 1) {
      int d = Dense_Of_Bit[lowest(b)];
      int view = (t == 0) ? d : (Board - 1) - d;
      f.king[f.nk++] = Board + view;
   }

   // men about to promote

   f.np = 0;

   for (u128 b = own_man & Promo_Mask[t][0]; b != 0; b &= b - 1) f.promo[f.np++] = Promo_Id[t][lowest(b)];
   for (u128 b = opp_man & Promo_Mask[t][1]; b != 0; b &= b - 1) f.promo[f.np++] = Promo_Id[t][lowest(b)];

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

static const char Magic[8] = {'F', 'N', 'E', 'T', '1', '2', '0', '1'};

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
   if (!ok) { std::fclose(f); error = "\"" + file_name + "\" is not a 12x12 evaluation file"; return false; }

   ok = std::fread(dims, sizeof(int32_t), 4, f) == 4
     && dims[0] == H && dims[1] == Windows && dims[2] == Configs && dims[3] == Mat_Size;
   if (!ok) { std::fclose(f); error = "\"" + file_name + "\" has a different network size"; return false; }

   ok = std::fread(&net, sizeof(Net), 1, f) == 1;
   std::fclose(f);
   if (!ok) error = "\"" + file_name + "\" is truncated";
   return ok;
}

} // namespace nn12
