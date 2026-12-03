// Differential test: Scan's Frisian move generator against an independent,
// deliberately simple array-based reference implementation of the official
// Frisian draughts rules.
//
//   difftest perft <depth>            perft from the start position, both generators
//   difftest random <games> <seed>    random playouts, compare move sets at every ply
//
// Build: make -C tools difftest.  Run from the engine folder (needs scan.ini in the working directory).

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <random>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "bit.hpp"
#include "common.hpp"
#include "gen.hpp"
#include "hash.hpp"
#include "libmy.hpp"
#include "list.hpp"
#include "move.hpp"
#include "pos.hpp"
#include "var.hpp"

// ---------------------------------------------------------------------------
// Reference implementation (squares 1..50, row-major, 5 dark squares per row)
// ---------------------------------------------------------------------------

namespace ref {

enum Cell { Empty = 0, WMan, WKing, BMan, BKing };

inline bool is_white(int c) { return c == WMan || c == WKing; }
inline bool is_black(int c) { return c == BMan || c == BKing; }
inline bool is_king (int c) { return c == WKing || c == BKing; }

struct Board {
   int c[50] {};
   bool white_to_move {true};
   int wolf[2] {-1, -1}; // square index (0..49) of the king that made the last quiet moves
   int count[2] {0, 0};  // number of consecutive quiet moves of that king

   static Board start() {
      Board b;
      for (int i = 0; i < 20; i++) b.c[i] = BMan;
      for (int i = 30; i < 50; i++) b.c[i] = WMan;
      return b;
   }
};

// geometry: row r = i / 5; column of dark square: 2 * (i % 5) + (r % 2 == 0 ? 1 : 0)
inline int row(int i) { return i / 5; }
inline int col(int i) { return 2 * (i % 5) + ((i / 5) % 2 == 0 ? 1 : 0); }
inline int index_at(int r, int cl) {
   if (r < 0 || r > 9 || cl < 0 || cl > 9) return -1;
   if ((cl % 2) != ((r % 2 == 0) ? 1 : 0)) return -1; // light square
   return r * 5 + cl / 2;
}

// direction vectors in (row, col): 4 diagonal single steps, 4 orthogonal double steps
const int DR[8] = {-1, -1, 1, 1, -2, 2, 0, 0};
const int DC[8] = {-1, 1, -1, 1, 0, 0, -2, 2};

struct Move {
   int from, to;
   unsigned long long caps; // bitmask of captured squares
   bool by_king;
   int value;
   bool operator<(const Move & o) const { return std::tie(from, to, caps) < std::tie(o.from, o.to, o.caps); }
   bool operator==(const Move & o) const { return from == o.from && to == o.to && caps == o.caps; }
};

const int MAN_VALUE  = 1000;
const int KING_VALUE = 1999; // k kings are worth more than 2k-1 and less than 2k men

struct Gen {
   const Board & b;
   bool white;
   std::vector<Move> caps;
   int board[50];

   explicit Gen(const Board & bb) : b(bb), white(bb.white_to_move) {
      for (int i = 0; i < 50; i++) board[i] = bb.c[i];
   }

   bool mine(int c) const { return white ? is_white(c) : is_black(c); }
   bool theirs(int c) const { return white ? is_black(c) : is_white(c); }

   // continue a capture from square `at` (the piece has been lifted off the board: board[start] == Empty)
   void man_rec(int start, int at, unsigned long long taken, int value, int ncap) {
      bool any = false;
      for (int d = 0; d < 8; d++) {
         int r = row(at), cl = col(at);
         int over = index_at(r + DR[d], cl + DC[d]);
         int land = index_at(r + 2 * DR[d], cl + 2 * DC[d]);
         if (over < 0 || land < 0) continue;
         if (!theirs(board[over]) || (taken >> over & 1)) continue;
         if (board[land] != Empty) continue; // captured pieces stay on the board and block
         any = true;
         int v = value + (is_king(board[over]) ? KING_VALUE : MAN_VALUE);
         man_rec(start, land, taken | (1ULL << over), v, ncap + 1);
      }
      if (!any && ncap > 0) caps.push_back({start, at, taken, false, value});
   }

   void king_rec(int start, int at, unsigned long long taken, int value, int ncap) {
      bool any = false;
      for (int d = 0; d < 8; d++) {
         int r = row(at), cl = col(at);
         int x = at;
         // fly over empty squares
         while (true) {
            int nx = index_at(row(x) + DR[d], col(x) + DC[d]);
            if (nx < 0) { x = -1; break; }
            if (board[nx] == Empty) { x = nx; continue; }
            x = nx; break;
         }
         (void)r; (void)cl;
         if (x < 0) continue;
         int over = x;
         if (!theirs(board[over]) || (taken >> over & 1)) continue;
         int v = value + (is_king(board[over]) ? KING_VALUE : MAN_VALUE);
         // landing squares: any empty square beyond
         int land = index_at(row(over) + DR[d], col(over) + DC[d]);
         while (land >= 0 && board[land] == Empty) {
            any = true;
            king_rec(start, land, taken | (1ULL << over), v, ncap + 1);
            land = index_at(row(land) + DR[d], col(land) + DC[d]);
         }
      }
      if (!any && ncap > 0) caps.push_back({start, at, taken, true, value});
   }

   std::vector<Move> generate() {
      caps.clear();
      for (int i = 0; i < 50; i++) {
         if (!mine(board[i])) continue;
         int piece = board[i];
         board[i] = Empty; // lift the piece
         if (is_king(piece)) king_rec(i, i, 0, 0, 0);
         else man_rec(i, i, 0, 0, 0);
         board[i] = piece;
      }
      if (!caps.empty()) {
         int best = 0;
         for (auto & m : caps) best = std::max(best, m.value);
         bool king_best = false;
         for (auto & m : caps) if (m.value == best && m.by_king) king_best = true;
         std::vector<Move> out;
         for (auto & m : caps) {
            if (m.value != best) continue;
            if (king_best && !m.by_king) continue; // equal value: the king must capture
            out.push_back(m);
         }
         std::sort(out.begin(), out.end());
         out.erase(std::unique(out.begin(), out.end()), out.end());
         return out;
      }
      std::vector<Move> out;
      bool has_men = false;
      for (int i = 0; i < 50; i++) if (board[i] == (white ? WMan : BMan)) has_men = true;
      int side = white ? 0 : 1;
      for (int i = 0; i < 50; i++) {
         if (!mine(board[i])) continue;
         if (!is_king(board[i])) {
            int dr = white ? -1 : 1;
            for (int dc = -1; dc <= 1; dc += 2) {
               int t = index_at(row(i) + dr, col(i) + dc);
               if (t >= 0 && board[t] == Empty) out.push_back({i, t, 0, false, 0});
            }
         } else {
            // restricted king: three quiet moves in a row, while the side still has men
            if (has_men && b.wolf[side] == i && b.count[side] >= 3) continue;
            for (int d = 0; d < 4; d++) {
               int t = i;
               while (true) {
                  t = index_at(row(t) + DR[d], col(t) + DC[d]);
                  if (t < 0 || board[t] != Empty) break;
                  out.push_back({i, t, 0, true, 0});
               }
            }
         }
      }
      std::sort(out.begin(), out.end());
      return out;
   }
};

inline Board apply(const Board & b, const Move & m) {
   Board n = b;
   bool white = b.white_to_move;
   int side = white ? 0 : 1, opp = 1 - side;
   int piece = n.c[m.from];
   n.c[m.from] = Empty;
   for (int i = 0; i < 50; i++) if (m.caps >> i & 1) n.c[i] = Empty;
   if (!is_king(piece)) {
      bool crown = white ? (row(m.to) == 0) : (row(m.to) == 9);
      if (crown) piece = white ? WKing : BKing;
   }
   n.c[m.to] = piece;
   n.white_to_move = !white;

   // king restriction state
   bool opp_has_men = false, me_has_men = false;
   for (int i = 0; i < 50; i++) {
      if (n.c[i] == (white ? BMan : WMan)) opp_has_men = true;
      if (n.c[i] == (white ? WMan : BMan)) me_has_men = true;
   }
   // opponent keeps its counter (it does not change on our move) as long as that king still exists
   if (!(n.wolf[opp] >= 0 && is_king(n.c[n.wolf[opp]]) && opp_has_men && (white ? is_black(n.c[n.wolf[opp]]) : is_white(n.c[n.wolf[opp]])))) {
      n.wolf[opp] = -1; n.count[opp] = 0;
   }
   bool quiet_king = m.caps == 0 && is_king(b.c[m.from]);
   if (quiet_king && me_has_men) {
      if (b.wolf[side] == m.from) n.count[side] = b.count[side] + 1;
      else n.count[side] = 1;
      n.wolf[side] = m.to;
   } else {
      n.wolf[side] = -1; n.count[side] = 0;
   }
   return n;
}

inline unsigned long long perft(const Board & b, int depth) {
   if (depth == 0) return 1;
   Gen g(b);
   auto moves = g.generate();
   if (depth == 1) return moves.size();
   unsigned long long n = 0;
   for (auto & m : moves) n += perft(apply(b, m), depth - 1);
   return n;
}

} // namespace ref

// ---------------------------------------------------------------------------
// Scan side
// ---------------------------------------------------------------------------

struct ScanMove {
   int from, to; // standard 1..50, converted to 0..49
   unsigned long long caps;
   Move mv;
};

static std::vector<ScanMove> scan_moves(const Pos & pos) {
   List list;
   gen_moves(list, pos);
   std::vector<ScanMove> out;
   for (Move mv : list) {
      ScanMove s;
      s.from = square_to_std(move::from(mv, pos)) - 1;
      s.to = square_to_std(move::to(mv, pos)) - 1;
      s.caps = 0;
      Bit caps = move::captured(mv, pos);
      for (Square sq : caps) s.caps |= 1ULL << (square_to_std(sq) - 1);
      s.mv = mv;
      out.push_back(s);
   }
   return out;
}

static unsigned long long scan_perft(const Pos & pos, int depth) {
   if (depth == 0) return 1;
   List list;
   gen_moves(list, pos);
   if (depth == 1) return list.size();
   unsigned long long n = 0;
   for (Move mv : list) n += scan_perft(pos.succ(mv), depth - 1);
   return n;
}

static std::string describe(const ref::Move & m) {
   std::string s = std::to_string(m.from + 1) + (m.caps ? "x" : "-") + std::to_string(m.to + 1);
   if (m.caps) {
      s += " [";
      for (int i = 0; i < 50; i++) if (m.caps >> i & 1) s += std::to_string(i + 1) + " ";
      s += "]";
   }
   return s;
}

static std::string board_string(const ref::Board & b) {
   std::string s = b.white_to_move ? "W:" : "B:";
   for (int i = 0; i < 50; i++) {
      const char * t = "";
      switch (b.c[i]) { case ref::WMan: t = "w"; break; case ref::WKing: t = "W"; break; case ref::BMan: t = "b"; break; case ref::BKing: t = "B"; break; default: continue; }
      s += std::string(t) + std::to_string(i + 1) + " ";
   }
   return s;
}

static void init_scan() {
   var::init(); // variant frisian10 (10 x 10): sets the variant and the square layout first
   bit::init();
   hash::init();
   pos::init();
   ml::rand_init();
}

int main(int argc, char * argv[]) {

   if (argc < 2) {
      std::cerr << "usage: difftest perft <depth> | random <games> <seed>\n";
      return 2;
   }
   init_scan();
   std::string mode = argv[1];

   if (mode == "perft") {
      int maxd = argc > 2 ? atoi(argv[2]) : 6;
      ref::Board rb = ref::Board::start();
      bool ok = true;
      for (int d = 1; d <= maxd; d++) {
         auto a = scan_perft(pos::Start, d);
         auto r = ref::perft(rb, d);
         printf("depth %2d  scan %12llu  reference %12llu  %s\n", d, a, r, a == r ? "OK" : "MISMATCH");
         fflush(stdout);
         if (a != r) ok = false;
      }
      return ok ? 0 : 1;
   }

   if (mode == "random") {
      int games = argc > 2 ? atoi(argv[2]) : 100;
      unsigned seed = argc > 3 ? (unsigned)atoi(argv[3]) : 1;
      std::mt19937 rng(seed);
      long long positions = 0, mismatches = 0, with_kings = 0, restricted = 0, captures = 0, king_caps = 0;
      for (int g = 0; g < games; g++) {
         ref::Board rb = ref::Board::start();
         Pos pos = pos::Start;
         for (int ply = 0; ply < 400; ply++) {
            ref::Gen gen(rb);
            auto rm = gen.generate();
            auto sm = scan_moves(pos);
            positions++;
            { bool k = false; for (int i = 0; i < 50; i++) if (ref::is_king(rb.c[i])) k = true; if (k) with_kings++; }
            if (rb.count[rb.white_to_move ? 0 : 1] >= 3) restricted++;
            if (!rm.empty() && rm[0].caps) {
               captures++;
               for (auto & m : rm) { if (m.by_king) king_caps++; unsigned long long c = m.caps; for (int i = 0; i < 50; i++) if (c >> i & 1) { /* orthogonal capture heuristic: same row or column parity */ } }
            }
            std::set<std::tuple<int, int, unsigned long long>> rs, ss;
            for (auto & m : rm) rs.insert({m.from, m.to, m.caps});
            for (auto & m : sm) ss.insert({m.from, m.to, m.caps});
            if (rs != ss || rm.size() != sm.size()) {
               mismatches++;
               printf("MISMATCH game %d ply %d: %s\n", g, ply, board_string(rb).c_str());
               printf("  wolf/count W %d/%d B %d/%d\n", rb.wolf[0] + 1, rb.count[0], rb.wolf[1] + 1, rb.count[1]);
               printf("  reference only:");
               for (auto & t : rs) if (!ss.count(t)) printf(" %d>%d(%llx)", std::get<0>(t) + 1, std::get<1>(t) + 1, std::get<2>(t));
               printf("\n  scan only:");
               for (auto & t : ss) if (!rs.count(t)) printf(" %d>%d(%llx)", std::get<0>(t) + 1, std::get<1>(t) + 1, std::get<2>(t));
               printf("\n");
               if (mismatches >= 10) { printf("stopping after 10 mismatches\n"); return 1; }
               break;
            }
            if (rm.empty()) break;
            int k = rng() % rm.size();
            // find the same move in scan's list
            ScanMove found {};
            bool f = false;
            for (auto & m : sm) if (m.from == rm[k].from && m.to == rm[k].to && m.caps == rm[k].caps) { found = m; f = true; }
            if (!f) { printf("internal error: move not found\n"); return 3; }
            rb = ref::apply(rb, rm[k]);
            pos = pos.succ(found.mv);
         }
      }
      printf("%lld positions compared (%lld with kings, %lld with a restricted king, %lld capture positions, %lld king captures), %lld mismatches\n", positions, with_kings, restricted, captures, king_caps, mismatches);
      return mismatches ? 1 : 0;
   }

   std::cerr << "unknown mode\n";
   return 2;
}
