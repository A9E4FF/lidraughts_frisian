// Endgame databases for Frisian draughts: index, values, files and probing.  See egdb.hpp.

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>

#include "bit.hpp"
#include "common.hpp"
#include "egdb.hpp"
#include "hash.hpp"
#include "libmy.hpp"
#include "pos.hpp"
#include "var.hpp"

namespace egdb {

// binomials

static uint64_t Binom[Max_Dense + 1][Max_Dense + 1];

static uint64_t binom (int n, int k) { return (k < 0 || n < 0 || k > n) ? 0 : Binom[n][k]; }

static void binom_init () {
   for (int n = 0; n <= Max_Dense; n++) {
      Binom[n][0] = 1;
      for (int k = 1; k <= n; k++) Binom[n][k] = Binom[n - 1][k - 1] + (k <= n - 1 ? Binom[n - 1][k] : 0);
   }
}

// combinations of k items among 0..n-1 (sorted ascending), colex rank

static uint64_t comb_rank (const int * c, int k) {
   uint64_t r = 0;
   for (int i = 0; i < k; i++) r += binom(c[i], i + 1);
   return r;
}

static void comb_unrank (uint64_t r, int k, int * c) {
   for (int i = k; i >= 1; i--) {
      int x = i - 1;
      while (binom(x + 1, i) <= r) x++;
      c[i - 1] = x;
      r -= binom(x, i);
   }
}

// variant

static std::string G_Variant;

void init(const std::string & variant) {
   var::init();
   var::set("variant", variant);
   var::update(); // variant, board size, square layout
   bit::init();
   ml::rand_reset();
   hash::init();
   pos::init();
   binom_init();
   G_Variant = variant;
}

// For hosts that have set up the engine themselves (the WebAssembly Hub build): no engine re-initialisation.
void attach(const std::string & variant) {
   binom_init();
   G_Variant = variant;
}

std::string variant() { return G_Variant; }

static int half () { return File_Size / 2; } // dark squares per row

// material

std::string Material::name() const {
   return "w" + std::to_string(wm) + "m" + std::to_string(wk) + "k_b" + std::to_string(bm) + "m" + std::to_string(bk) + "k";
}

bool operator<(const Material & a, const Material & b) {
   if (a.pieces() != b.pieces()) return a.pieces() < b.pieces();
   if (a.men() != b.men()) return a.men() < b.men();
   return a.key() < b.key();
}

bool side_has_counter(const Material & m, Side sd) {
   return var::frisian_like() && (sd == White ? (m.wm > 0 && m.wk > 0) : (m.bm > 0 && m.bk > 0));
}

std::vector<Material> materials(int max_pieces) {
   std::vector<Material> v;
   int men_max = Dense_Size - half();
   for (int n = 2; n <= max_pieces; n++) {
      for (int wm = 0; wm <= n; wm++) for (int bm = 0; wm + bm <= n; bm++) for (int wk = 0; wm + bm + wk <= n; wk++) {
         int bk = n - wm - bm - wk;
         if (wm + wk == 0 || bm + bk == 0) continue;
         if (wm > men_max || bm > men_max) continue;
         v.push_back({wm, bm, wk, bk});
      }
   }
   std::sort(v.begin(), v.end());
   return v;
}

// values

std::string value_to_string(Value v) {
   switch (v.result) {
      case Invalid : return "invalid";
      case Draw :    return "draw";
      case Loss :    return "loss in " + std::to_string(v.dist) + (v.dist == 1 ? " ply" : " plies");
      case Win :     return "win in " + std::to_string(v.dist) + (v.dist == 1 ? " ply" : " plies");
      default :      return "unknown";
   }
}

uint8_t value_to_byte(Value v) {
   switch (v.result) {
      case Draw : return 1;
      case Loss : if (v.dist > Max_Dist) throw std::runtime_error("distance too large"); return uint8_t(2 + v.dist);
      case Win :  if (v.dist > Max_Dist) throw std::runtime_error("distance too large"); return uint8_t(129 + v.dist);
      default :   return 0;
   }
}

Value value_from_byte(uint8_t b) {
   if (b == 0) return {Invalid, 0};
   if (b == 1) return {Draw, 0};
   if (b < 129) return {Loss, b - 2};
   return {Win, b - 129};
}

// index
//
// white men: combination over the dense squares a white man can stand on (not its promotion row), likewise black men;
// the two may overlap in the index (those entries are not positions).  White kings: combination over the squares the
// men leave free; black kings: over the squares still free.  Then the king-move counter state of White and of Black.

Index::Index(Material mat) : m_mat(mat) {
   int men_sq = Dense_Size - half();
   m_nwm = binom(men_sq, mat.wm);
   m_nbm = binom(men_sq, mat.bm);
   m_nwk = binom(Dense_Size - mat.wm - mat.bm, mat.wk);
   m_nbk = binom(Dense_Size - mat.wm - mat.bm - mat.wk, mat.bk);
   m_ncw = side_has_counter(mat, White) ? 1 + 3 * mat.wk : 1;
   m_ncb = side_has_counter(mat, Black) ? 1 + 3 * mat.bk : 1;
   m_size = m_nwm * m_nbm * m_nwk * m_nbk * m_ncw * m_ncb;
}

static Bit dense_bit (int d) { return bit::bit(square_sparse(d)); }

bool Index::pos(uint64_t index, Pos & pos) const {

   uint64_t cb = index % m_ncb; index /= m_ncb;
   uint64_t cw = index % m_ncw; index /= m_ncw;
   uint64_t ibk = index % m_nbk; index /= m_nbk;
   uint64_t iwk = index % m_nwk; index /= m_nwk;
   uint64_t ibm = index % m_nbm; index /= m_nbm;
   uint64_t iwm = index;

   int c[Max_Dense];
   bool occ[Max_Dense] {};
   Bit wm {}, bm {}, wk {}, bk {};

   comb_unrank(iwm, m_mat.wm, c);
   for (int i = 0; i < m_mat.wm; i++) { int d = c[i] + half(); occ[d] = true; wm |= dense_bit(d); }

   comb_unrank(ibm, m_mat.bm, c);
   for (int i = 0; i < m_mat.bm; i++) { int d = c[i]; if (occ[d]) return false; occ[d] = true; bm |= dense_bit(d); }

   int fr[Max_Dense];
   int nf = 0;
   for (int d = 0; d < Dense_Size; d++) if (!occ[d]) fr[nf++] = d;

   int wks[Max_Dense], bks[Max_Dense];

   comb_unrank(iwk, m_mat.wk, c);
   for (int i = 0; i < m_mat.wk; i++) { int d = fr[c[i]]; wks[i] = d; occ[d] = true; wk |= dense_bit(d); }

   nf = 0;
   for (int d = 0; d < Dense_Size; d++) if (!occ[d]) fr[nf++] = d;

   comb_unrank(ibk, m_mat.bk, c);
   for (int i = 0; i < m_mat.bk; i++) { int d = fr[c[i]]; bks[i] = d; bk |= dense_bit(d); }

   pos = Pos(White, wm, bm, wk, bk);

   if (cw != 0) pos.set_king_moves(White, square_sparse(wks[(cw - 1) / 3]), int((cw - 1) % 3) + 1);
   if (cb != 0) pos.set_king_moves(Black, square_sparse(bks[(cb - 1) / 3]), int((cb - 1) % 3) + 1);

   return true;
}

static int dense_list (Bit b, int * out) {
   int n = 0;
   for (Square sq : b) out[n++] = square_dense(sq);
   std::sort(out, out + n);
   return n;
}

uint64_t Index::index(const Pos & pos) const {

   assert(pos.turn() == White);

   int wm[Max_Dense], bm[Max_Dense], wk[Max_Dense], bk[Max_Dense];
   int nwm = dense_list(pos.wm(), wm);
   int nbm = dense_list(pos.bm(), bm);
   int nwk = dense_list(pos.wk(), wk);
   int nbk = dense_list(pos.bk(), bk);
   assert(nwm == m_mat.wm && nbm == m_mat.bm && nwk == m_mat.wk && nbk == m_mat.bk);

   bool occ[Max_Dense] {};
   for (int i = 0; i < nwm; i++) occ[wm[i]] = true;
   for (int i = 0; i < nbm; i++) occ[bm[i]] = true;

   int c[Max_Dense];

   for (int i = 0; i < nwm; i++) c[i] = wm[i] - half();
   uint64_t iwm = comb_rank(c, nwm);
   uint64_t ibm = comb_rank(bm, nbm);

   // a king's index among the free squares: its square minus the occupied squares below it
   auto free_rank = [&](int d) { int n = 0; for (int e = 0; e < d; e++) n += occ[e]; return d - n; };

   for (int i = 0; i < nwk; i++) c[i] = free_rank(wk[i]);
   uint64_t iwk = comb_rank(c, nwk);
   for (int i = 0; i < nwk; i++) occ[wk[i]] = true;

   for (int i = 0; i < nbk; i++) c[i] = free_rank(bk[i]);
   uint64_t ibk = comb_rank(c, nbk);

   uint64_t cw = 0, cb = 0;

   if (m_ncw > 1 && pos.count(White) != 0) {
      int w = square_dense(pos.wolf(White));
      int k = int(std::find(wk, wk + nwk, w) - wk);
      assert(k < nwk);
      cw = 1 + 3 * k + (pos.count(White) - 1);
   }

   if (m_ncb > 1 && pos.count(Black) != 0) {
      int w = square_dense(pos.wolf(Black));
      int k = int(std::find(bk, bk + nbk, w) - bk);
      assert(k < nbk);
      cb = 1 + 3 * k + (pos.count(Black) - 1);
   }

   return ((((iwm * m_nbm + ibm) * m_nwk + iwk) * m_nbk + ibk) * m_ncw + cw) * m_ncb + cb;
}

// positions

Material material(const Pos & pos) {
   return {bit::count(pos.wm()), bit::count(pos.bm()), bit::count(pos.wk()), bit::count(pos.bk())};
}

static Bit flip_bits (Bit b) {
   Bit r {};
   for (Square sq : b) r |= bit::bit(square_opp(sq));
   return r;
}

Pos flip(const Pos & pos) {
   Pos r(side_opp(pos.turn()), flip_bits(pos.bm()), flip_bits(pos.wm()), flip_bits(pos.bk()), flip_bits(pos.wk()));
   if (pos.count(Black) != 0) r.set_king_moves(White, square_opp(pos.wolf(Black)), pos.count(Black));
   if (pos.count(White) != 0) r.set_king_moves(Black, square_opp(pos.wolf(White)), pos.count(White));
   return r;
}

Pos white_to_move(const Pos & pos) {
   return pos.turn() == White ? pos : flip(pos);
}

// files

static const char Magic[8] = {'F', 'E', 'G', 'D', 'B', '1', '\n', '\0'};

std::string file_name(const std::string & dir, const Material & mat) {
   return dir + "/" + G_Variant + "/" + mat.name() + ".egdb";
}

// header: magic (8), board size, variant flags, wm, bm, wk, bk, 0, 0 (8), number of positions (8, little endian)

void save(const std::string & dir, const Material & mat, const std::vector<uint8_t> & data) {
   std::string name = file_name(dir, mat);
   std::ofstream f(name, std::ios::binary);
   if (!f) throw std::runtime_error("cannot write " + name);
   uint8_t h[24] {};
   std::memcpy(h, Magic, 8);
   h[8] = uint8_t(File_Size);
   h[9] = var::Variant == var::Maleys ? 1 : 0;
   h[10] = uint8_t(mat.wm); h[11] = uint8_t(mat.bm); h[12] = uint8_t(mat.wk); h[13] = uint8_t(mat.bk);
   uint64_t n = data.size();
   for (int i = 0; i < 8; i++) h[16 + i] = uint8_t(n >> (8 * i));
   f.write(reinterpret_cast<const char *>(h), 24);
   f.write(reinterpret_cast<const char *>(data.data()), std::streamsize(data.size()));
   if (!f) throw std::runtime_error("cannot write " + name);
}

bool load(const std::string & dir, const Material & mat, std::vector<uint8_t> & data) {
   std::string name = file_name(dir, mat);
   std::ifstream f(name, std::ios::binary);
   if (!f) return false;
   uint8_t h[24];
   f.read(reinterpret_cast<char *>(h), 24);
   if (!f || std::memcmp(h, Magic, 8) != 0) throw std::runtime_error("bad file " + name);
   if (h[8] != File_Size || h[9] != (var::Variant == var::Maleys ? 1 : 0)
    || h[10] != mat.wm || h[11] != mat.bm || h[12] != mat.wk || h[13] != mat.bk) {
      throw std::runtime_error("file " + name + " is for another variant or material");
   }
   uint64_t n = 0;
   for (int i = 0; i < 8; i++) n |= uint64_t(h[16 + i]) << (8 * i);
   if (n != Index(mat).size()) throw std::runtime_error("file " + name + " has the wrong size");
   data.resize(n);
   f.read(reinterpret_cast<char *>(data.data()), std::streamsize(n));
   if (!f) throw std::runtime_error("file " + name + " is truncated");
   return true;
}

// probing

const std::vector<uint8_t> * Probe::slice(const Material & mat) {
   auto it = m_slices.find(mat.key());
   if (it != m_slices.end()) return it->second.get();
   std::unique_ptr<std::vector<uint8_t>> p(new std::vector<uint8_t>);
   if (mat.pieces() > m_max || !load(m_dir, mat, *p)) p.reset();
   const std::vector<uint8_t> * r = p.get();
   m_slices[mat.key()] = std::move(p);
   return r;
}

bool Probe::has(const Pos & pos) {
   Pos p = white_to_move(pos);
   if (p.white() == 0 || p.black() == 0) return true;
   return slice(material(p)) != nullptr;
}

Value Probe::probe(const Pos & pos) {
   Pos p = white_to_move(pos);
   if (p.white() == 0) return {Loss, 0}; // the side to move has no pieces: the game is over
   if (p.black() == 0) return {Invalid, 0};
   Material mat = material(p);
   const std::vector<uint8_t> * s = slice(mat);
   if (s == nullptr) return {Unknown, 0};
   return value_from_byte((*s)[Index(mat).index(p)]);
}

} // namespace egdb
