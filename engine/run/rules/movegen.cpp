// Frisian draughts board and move generator for N x N boards, N = 10 or 12.
//
// Array based and written for clarity: 72 dark squares fit in a std::array and
// the rules are those in the header comment of frisian_ref.py, which is the
// independent reference this file is tested against.  This is step one of the
// 12x12 port: it is not yet wired into Scan's bitboard position code.
//
// Build:  g++ -std=c++17 -O2 -Wall -Wextra -o movegen movegen.cpp
// Usage:  movegen perft N DEPTH        node counts from the start position
//         movegen check FILE           compare with the lines of frisian_ref.py playouts
//
// Square numbering (for input and output) is 1..N*N/2, row by row from row 0,
// the same as frisian_ref.py and scan/tools/difftest.cpp.

#include <array>
#include <bitset>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <tuple>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>

namespace fr {

constexpr int MaxSquares = 72;
constexpr int MAN_VALUE = 1000;
constexpr int KING_VALUE = 1999;

enum Piece : int8_t { Empty = 0, WMan = 1, WKing = 2, BMan = 3, BKing = 4 };
enum Side : int { White = 0, Black = 1 };

// Step vectors (row, column).  0..3 are diagonal, 4..7 are the orthogonal
// neighbours on the dark-square lattice (the next dark square in a row or column).
constexpr int DR[8] = {-1, -1, 1, 1, -2, 2, 0, 0};
constexpr int DC[8] = {-1, 1, -1, 1, 0, 0, -2, 2};

using Mask = std::bitset<MaxSquares>;

struct Board {
   int n = 10;
   int nsq = 50;
   std::array<int8_t, MaxSquares> sq {};
   int side = White;
   // king restriction: square of the king making quiet moves (-1 none) and count
   int streak_sq[2] {-1, -1};
   int streak_cnt[2] {0, 0};
};

// ---- geometry -----------------------------------------------------------

inline int row_of(int n, int idx) { return idx / (n / 2); }
inline int col_of(int n, int idx) {
   int r = row_of(n, idx);
   return 2 * (idx % (n / 2)) + (r % 2 == 0 ? 1 : 0);
}

// index of dark square (r, c), or -1 if off the board or a light square
inline int index_of(int n, int r, int c) {
   if (r < 0 || c < 0 || r >= n || c >= n) return -1;
   if (((r + c) & 1) == 0) return -1;
   return r * (n / 2) + c / 2;
}

// the square one step from idx in direction d, or -1
inline int step(int n, int idx, int d) {
   return index_of(n, row_of(n, idx) + DR[d], col_of(n, idx) + DC[d]);
}

inline bool is_king(int8_t p) { return p == WKing || p == BKing; }
inline bool is_white(int8_t p) { return p == WMan || p == WKing; }
inline bool is_black(int8_t p) { return p == BMan || p == BKing; }
inline bool owned_by(int8_t p, int side) { return side == White ? is_white(p) : is_black(p); }
inline int value_of(int8_t p) { return is_king(p) ? KING_VALUE : MAN_VALUE; }

inline bool has_men(const Board & b, int side) {
   int8_t man = side == White ? WMan : BMan;
   for (int i = 0; i < b.nsq; i++) if (b.sq[i] == man) return true;
   return false;
}

Board start_position(int n) {
   Board b;
   b.n = n;
   b.nsq = n * n / 2;
   int rows = n / 2 - 1;
   for (int i = 0; i < b.nsq; i++) {
      int r = row_of(n, i);
      if (r < rows) b.sq[i] = BMan;
      else if (r >= n - rows) b.sq[i] = WMan;
   }
   return b;
}

// ---- moves ----------------------------------------------------------------

struct Move {
   int from = -1, to = -1;
   std::vector<int> caps; // sorted square indices
   bool by_king = false;
   int value = 0;
};

struct CapSeq {
   int start, end, value;
   bool king;
   Mask taken;
};

// Depth-first search over capture sequences.  `work` is the board with the
// moving piece lifted; captured pieces stay in `work` (they block and cannot be
// jumped twice).
void capture_rec(const Board & b, bool king, int start, int at,
                 std::array<int8_t, MaxSquares> & work, const Mask & taken,
                 int value, int ncap, std::vector<CapSeq> & out) {
   bool found = false;
   int side = b.side;
   for (int d = 0; d < 8; d++) {
      if (king) {
         int x = step(b.n, at, d);
         while (x >= 0 && work[x] == Empty) x = step(b.n, x, d);
         if (x < 0) continue;
         int over = x;
         if (owned_by(work[over], side) || taken[over]) continue;
         int v = value + value_of(work[over]);
         Mask t2 = taken;
         t2.set(over);
         int land = step(b.n, over, d);
         while (land >= 0 && work[land] == Empty) {
            found = true;
            capture_rec(b, king, start, land, work, t2, v, ncap + 1, out);
            land = step(b.n, land, d);
         }
      } else {
         int over = step(b.n, at, d);
         if (over < 0 || work[over] == Empty || owned_by(work[over], side) || taken[over]) continue;
         int land = step(b.n, over, d);
         if (land < 0 || work[land] != Empty) continue;
         found = true;
         Mask t2 = taken;
         t2.set(over);
         capture_rec(b, false, start, land, work, t2, value + value_of(work[over]), ncap + 1, out);
      }
   }
   if (!found && ncap > 0) out.push_back({start, at, value, king, taken});
}

std::vector<Move> legal_moves(const Board & b) {
   // captures first: all complete sequences, then keep the greatest value
   std::vector<CapSeq> seqs;
   for (int i = 0; i < b.nsq; i++) {
      if (!owned_by(b.sq[i], b.side)) continue;
      std::array<int8_t, MaxSquares> work = b.sq;
      work[i] = Empty;
      capture_rec(b, is_king(b.sq[i]), i, i, work, Mask(), 0, 0, seqs);
   }
   std::vector<Move> moves;
   if (!seqs.empty()) {
      int best = 0;
      for (auto & s : seqs) best = std::max(best, s.value);
      bool king_best = false;
      for (auto & s : seqs) if (s.value == best && s.king) king_best = true;
      for (auto & s : seqs) {
         if (s.value != best) continue;
         if (king_best && !s.king) continue; // equal value: a king capture must be played
         Move m;
         m.from = s.start;
         m.to = s.end;
         m.by_king = s.king;
         m.value = s.value;
         for (int i = 0; i < b.nsq; i++) if (s.taken[i]) m.caps.push_back(i);
         moves.push_back(m);
      }
      // the same (from, to, captured) can arise from different orders
      std::sort(moves.begin(), moves.end(), [](const Move & x, const Move & y) {
         return std::tie(x.from, x.to, x.caps) < std::tie(y.from, y.to, y.caps);
      });
      moves.erase(std::unique(moves.begin(), moves.end(), [](const Move & x, const Move & y) {
         return x.from == y.from && x.to == y.to && x.caps == y.caps;
      }), moves.end());
      return moves;
   }

   // quiet moves
   int fwd = b.side == White ? -1 : 1;
   for (int i = 0; i < b.nsq; i++) {
      if (!owned_by(b.sq[i], b.side)) continue;
      if (!is_king(b.sq[i])) {
         int r = row_of(b.n, i), c = col_of(b.n, i);
         for (int dc = -1; dc <= 1; dc += 2) {
            int q = index_of(b.n, r + fwd, c + dc);
            if (q >= 0 && b.sq[q] == Empty) moves.push_back({i, q, {}, false, 0});
         }
      } else {
         if (b.streak_sq[b.side] == i && b.streak_cnt[b.side] >= 3 && has_men(b, b.side)) continue;
         for (int d = 0; d < 4; d++) {
            int q = step(b.n, i, d);
            while (q >= 0 && b.sq[q] == Empty) {
               moves.push_back({i, q, {}, false, 0});
               q = step(b.n, q, d);
            }
         }
      }
   }
   std::sort(moves.begin(), moves.end(), [](const Move & x, const Move & y) {
      return std::tie(x.from, x.to) < std::tie(y.from, y.to);
   });
   return moves;
}

Board apply(const Board & b, const Move & m) {
   Board n = b;
   int me = b.side, opp = 1 - me;
   int8_t piece = n.sq[m.from];
   bool was_king = is_king(piece);
   n.sq[m.from] = Empty;
   for (int c : m.caps) n.sq[c] = Empty;
   int row_to = row_of(b.n, m.to);
   if (!was_king && ((me == White && row_to == 0) || (me == Black && row_to == b.n - 1)))
      piece = me == White ? WKing : BKing;
   n.sq[m.to] = piece;
   n.side = opp;

   bool quiet = m.caps.empty() && was_king;
   if (quiet && has_men(n, me)) {
      int cnt = b.streak_sq[me] == m.from ? b.streak_cnt[me] + 1 : 1;
      n.streak_sq[me] = m.to;
      n.streak_cnt[me] = cnt;
   } else {
      n.streak_sq[me] = -1;
      n.streak_cnt[me] = 0;
   }
   // the opponent's count survives our move while its king stands and it has men
   if (b.streak_sq[opp] >= 0) {
      int8_t opp_king = opp == White ? WKing : BKing;
      if (!(has_men(n, opp) && n.sq[b.streak_sq[opp]] == opp_king)) {
         n.streak_sq[opp] = -1;
         n.streak_cnt[opp] = 0;
      }
   }
   return n;
}

unsigned long long perft(const Board & b, int depth) {
   if (depth == 0) return 1;
   auto moves = legal_moves(b);
   if (depth == 1) return moves.size();
   unsigned long long total = 0;
   for (auto & m : moves) total += perft(apply(b, m), depth - 1);
   return total;
}

// "from>to" or "from>to(c1,c2)" with 1-based numbers, as in frisian_ref.py
std::string canonical(const Move & m) {
   std::string s = std::to_string(m.from + 1) + ">" + std::to_string(m.to + 1);
   if (!m.caps.empty()) {
      s += "(";
      for (size_t i = 0; i < m.caps.size(); i++) {
         if (i) s += ",";
         s += std::to_string(m.caps[i] + 1);
      }
      s += ")";
   }
   return s;
}

// ---- reading position lines from frisian_ref.py -----------------------------

bool parse_line(const std::string & line, Board & b, std::string & expected) {
   std::map<std::string, std::string> f;
   std::istringstream in(line);
   std::string field;
   while (std::getline(in, field, '\t')) {
      auto eq = field.find('=');
      if (eq == std::string::npos) return false;
      f[field.substr(0, eq)] = field.substr(eq + 1);
   }
   if (f.count("N") == 0 || f.count("side") == 0 || f.count("moves") == 0) return false;
   int n = std::stoi(f["N"]);
   if (n != 10 && n != 12) return false;
   b = Board();
   b.n = n;
   b.nsq = n * n / 2;
   b.side = f["side"] == "w" ? White : Black;
   for (int side = 0; side < 2; side++) {
      std::string v = f[side == 0 ? "streak_w" : "streak_b"];
      b.streak_sq[side] = -1;
      b.streak_cnt[side] = 0;
      if (v != "-" && !v.empty()) {
         auto comma = v.find(',');
         b.streak_sq[side] = std::stoi(v.substr(0, comma)) - 1;
         b.streak_cnt[side] = std::stoi(v.substr(comma + 1));
      }
   }
   std::istringstream pieces(f["pieces"]);
   std::string tok;
   while (std::getline(pieces, tok, ',')) {
      if (tok.empty()) continue;
      int idx = std::stoi(tok.substr(2)) - 1;
      char who = tok[0], kind = tok[1];
      int8_t p = who == 'w' ? (kind == 'k' ? WKing : WMan) : (kind == 'k' ? BKing : BMan);
      b.sq[idx] = p;
   }
   expected = f["moves"];
   return true;
}

std::string join_sorted_moves(const Board & b) {
   std::vector<std::string> names;
   for (auto & m : legal_moves(b)) names.push_back(canonical(m));
   std::sort(names.begin(), names.end());
   std::string out;
   for (size_t i = 0; i < names.size(); i++) {
      if (i) out += ";";
      out += names[i];
   }
   return out;
}

} // namespace fr

#ifndef FR_NO_MAIN
int main(int argc, char * argv[]) {
   if (argc < 3) {
      std::cerr << "usage: movegen perft N DEPTH | movegen check FILE\n";
      return 2;
   }
   std::string mode = argv[1];
   if (mode == "perft") {
      if (argc < 4) return 2;
      int n = std::atoi(argv[2]), depth = std::atoi(argv[3]);
      if (n != 10 && n != 12) { std::cerr << "N must be 10 or 12\n"; return 2; }
      fr::Board b = fr::start_position(n);
      for (int d = 1; d <= depth; d++)
         std::printf("N=%d depth %d  nodes %llu\n", n, d, fr::perft(b, d));
      return 0;
   }
   if (mode == "check") {
      std::ifstream file(argv[2]);
      if (!file) { std::cerr << "cannot open " << argv[2] << "\n"; return 2; }
      std::string line;
      long long lines = 0, mismatches = 0;
      while (std::getline(file, line)) {
         if (line.empty()) continue;
         fr::Board b;
         std::string expected;
         if (!fr::parse_line(line, b, expected)) {
            std::cerr << "cannot parse line " << lines + 1 << "\n";
            return 2;
         }
         lines++;
         std::string got = fr::join_sorted_moves(b);
         if (got != expected) {
            mismatches++;
            if (mismatches <= 10) {
               std::printf("MISMATCH line %lld\n  expected: %s\n  got:      %s\n", lines, expected.c_str(), got.c_str());
            }
         }
      }
      std::printf("%lld positions checked, %lld mismatches\n", lines, mismatches);
      return mismatches ? 1 : 0;
   }
   std::cerr << "unknown mode\n";
   return 2;
}
#endif // FR_NO_MAIN
