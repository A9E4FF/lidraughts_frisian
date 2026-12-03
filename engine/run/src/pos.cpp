
// includes

#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <string>

#include "bb_base.hpp"
#include "bit.hpp"
#include "common.hpp"
#include "gen.hpp"
#include "libmy.hpp"
#include "move.hpp"
#include "pos.hpp"
#include "score.hpp"
#include "var.hpp"

// functions

Pos::Pos(Side turn, Bit wm, Bit bm, Bit wk, Bit bk)
: Pos(wm | bm, wk | bk, wm | wk, bm | bk, wm | bm | wk | bk, turn)
{
   assert(bit::count(wm | bm | wk | bk) == bit::count(wm) + bit::count(bm) + bit::count(wk) + bit::count(bk)); // all disjoint?

   assert(bit::is_incl(wm, bit::Squares));
   assert(bit::is_incl(bm, bit::Squares));
}

Pos::Pos(Bit man, Bit king, Bit white, Bit black, Bit all, Side turn) {

   assert((man ^ king) == all);
   assert((white ^ black) == all);

   assert(bit::is_incl(man & white, bit::Squares));
   assert(bit::is_incl(man & black, bit::Squares));

   Bit side[Side_Size] { white, black }; // for debug
   assert(side[side_opp(turn)] != 0);
   if (var::Variant == var::BT) assert((side[turn] & king) == 0);

   m_piece = { man, king };
   m_side = { white, black };
   m_all = all;
   m_turn = turn;

   for (int sd = 0; sd < Side_Size; sd++) {
      m_wolf[sd] = -1;
      m_count[sd] = 0;
   }
}

Pos Pos::succ(Move mv) const {

   Square from = move::from(mv, *this);
   Square to   = move::to(mv, *this);
   Bit    caps = move::captured(mv, *this);

   Side atk = m_turn;
   Side def = side_opp(atk);

   assert(is_side(from, atk));
   assert(from == to || is_empty(to));
   assert(bit::is_incl(caps, side(def)));

   auto piece = m_piece;
   auto side = m_side;
   Bit all = this->all();

   Bit delta = bit::bit(from) ^ bit::bit(to);

   side[atk] ^= delta;
   all ^= delta;

   if (is_piece(from, King)) { // king move
      piece[King] ^= delta;
   } else if (square_is_promotion(to, atk)) { // promotion
      bit::clear(piece[Man], from);
      bit::set(piece[King], to);
   } else { // man move
      piece[Man] ^= delta;
   }

   piece[Man]  &= ~caps;
   piece[King] &= ~caps;
   side[def]   &= ~caps;
   all         &= ~caps;

   Pos pos(piece[Man], piece[King], side[White], side[Black], all, def);

   if (var::frisian_like()) {

      if (m_count[def] != 0 && pos.is_piece(square_make(m_wolf[def]), King) && pos.man(def) != 0) {
         pos.m_wolf[def] = m_wolf[def];
         pos.m_count[def] = m_count[def];
      }

      if (pos.man(atk) != 0 && !move::is_conversion(mv, *this)) { // quiet king move

         if (from == m_wolf[atk]) pos.m_count[atk] = m_count[atk]; // same king

         pos.m_wolf[atk] = to;
         pos.m_count[atk] += 1;
         assert(pos.m_count[atk] <= 3);
      }
   }

   return pos;
}

bool operator==(const Pos & p0, const Pos & p1) { // for repetition detection

   if (p0.m_all != p1.m_all) return false;

   for (int pc = 0; pc < Piece_Size; pc++) {
      if (p0.m_piece[pc] != p1.m_piece[pc]) return false;
   }

   for (int sd = 0; sd < Side_Size; sd++) {
      if (p0.m_side[sd] != p1.m_side[sd]) return false;
   }

   if (p0.m_turn != p1.m_turn) return false;

   if (var::frisian_like()) {

      for (int sd = 0; sd < Side_Size; sd++) {
         if (p0.m_count[sd] != p1.m_count[sd]) return false;
         if (p0.m_count[sd] != 0 && p0.m_wolf[sd] != p1.m_wolf[sd]) return false;
      }
   }

   return true;
}

Node::Node(const Pos & pos) : Node{pos, 0, nullptr} {}

Node::Node(const Pos & pos, int ply, const Node * parent) {
   m_pos = pos;
   m_ply = ply;
   m_parent = parent;
}

Node Node::succ(Move mv) const {

   Pos new_pos = m_pos.succ(mv);

   if (move::is_conversion(mv, m_pos)) {
      return Node{new_pos};
   } else {
      return Node{new_pos, m_ply + 1, this};
   }
}

bool Node::is_end() const {
   return pos::is_end(m_pos) || is_draw(3) || is_king_draw();
}

// lidraughts_frisian (R7): the count of half moves since the last capture or promotion, while the position is one
// of the Frisian king draw positions (see pos::king_draw_limit); the game is drawn when it reaches the limit.
// The site counts the same way (Board.autoDraw, FrisianRules.updatePositionHashes).
bool Node::is_king_draw() const {

   int limit = pos::king_draw_limit(m_pos);
   if (limit == 0) return false;

   int clock = 0;
   const Node * node = this;

   while (node->m_parent != nullptr && pos::king_draw_limit(node->m_pos) != 0) {

      const Node * parent = node->m_parent;

      // a capture or a promotion restarts the count
      if (bit::count(parent->m_pos.all()) != bit::count(node->m_pos.all())) break;
      if (bit::count(parent->m_pos.man()) != bit::count(node->m_pos.man())) break;

      clock += 1;
      node = parent;
   }

   return clock >= limit;
}

bool Node::is_draw(int rep) const {

   // lidraughts_frisian (R7): repetition is not a draw in Frisian draughts (Maleys is Frisian-like)
   if (var::frisian_like()) return false;

   if (m_ply < 4) return false;

   int n = 1;

   const Node * node = this;

   for (int i = 0; i < m_ply / 2; i++) {

      node = node->m_parent;
      assert(node != nullptr);

      node = node->m_parent;
      assert(node != nullptr);

      if (node->m_pos == m_pos) {
         n += 1;
         if (n == rep) return true;
      }
   }

   return false;
}

namespace pos { // ###

// types

using fun_t = int (Piece pc, Side sd, Square sq);

// constants


// variables

Pos Start;

// prototypes


// functions

void init() {

   // starting position: N / 2 - 1 rows of men each side (8x8: 3 rows, 10x10: 4, 12x12: 5)
   // with N = 8, 10 or 12 (Board_Size); White moves first

   int rows = var::Board_Size / 2 - 1;

   Start = Pos(White, bit::rows(Rank_Size - rows, Rank_Size - 1), bit::rows(0, rows - 1), Bit(u128(0)), Bit(u128(0)));
}

int king_draw_limit(const Pos & pos) {

   if (!var::frisian_like()) return 0;
   if (pos.man() != 0) return 0; // any men on the board: no king draw

   int pieces = bit::count(pos.all());
   if (pieces > 3) return 0;
   return pieces == 3 ? 14 : 4;
}

bool is_end(const Pos & pos) {
   return !can_move(pos, pos.turn())
       || (var::Variant == var::BT && has_king(pos, side_opp(pos.turn())));
}

bool is_wipe(const Pos & pos) { // fast subset of "is_end", for BT variant
   return pos.side(pos.turn()) == 0
       || (var::Variant == var::BT && has_king(pos, side_opp(pos.turn())));
}

int result(const Pos & pos, Side sd) { // for losing variant

   assert(is_end(pos));

   // a stuck side wins in Losing draughts, and in Maleys draughts while it still has pieces
   bool stuck_wins = var::Variant == var::Losing || (var::Variant == var::Maleys && pos.side(pos.turn()) != 0);
   int res = stuck_wins ? +1 : -1; // for turn
   res = score::side(res, pos.turn()); // for white
   return score::side(res, sd); // for sd
}

Piece_Side piece_side(const Pos & pos, Square sq) {

   int ps = (bit::bit(pos.empty(), sq) << 2)
          | (bit::bit(pos.king(),  sq) << 1)
          | (bit::bit(pos.black(), sq) << 0);

   return Piece_Side(ps); // can be Empty
}

int tempo(const Pos & pos) {

   // advancement of the men, in rows; the 10x10 rank tables are not used on the 72-square board
   int tempo = 0;

   for (Square sq : pos.wm()) tempo += (Rank_Size - 1) - square_rank(sq);
   for (Square sq : pos.bm()) tempo += square_rank(sq);

   return tempo / 6;
}

int skew(const Pos & pos, Side sd) {

   // skew (file position of the men) is not used by the material evaluation
   (void)pos; (void)sd;
   return 0;
}

void disp(const Pos & pos) {

   // pieces

   for (int rk = 0; rk < Rank_Size; rk++) {

      for (int fl = 0; fl < File_Size; fl++) {

         if (square_is_light(fl, rk)) {

            std::cout << "  ";

         } else {

            Square sq = square_make(fl, rk);

            switch (piece_side(pos, sq)) {
               case White_Man :  std::cout << "O "; break;
               case Black_Man :  std::cout << "* "; break;
               case White_King : std::cout << "@ "; break;
               case Black_King : std::cout << "# "; break;
               case Empty :      std::cout << "- "; break;
            }
         }
      }

      std::cout << "  ";

      for (int fl = 0; fl < File_Size; fl++) {

         if (square_is_light(fl, rk)) {
            std::cout << "  ";
         } else {
            Square sq = square_make(fl, rk);
            std::cout << std::right << std::setfill('0') << std::setw(2) << square_to_std(sq);
         }
      }

      std::cout << '\n';
   }

   std::cout << '\n';

   // turn/result

   Side atk = pos.turn();
   Side def = side_opp(atk);

   if (is_end(pos)) {
      bool atk_wins = var::Variant == var::Losing || (var::Variant == var::Maleys && pos.side(atk) != 0);
      std::cout << side_to_string(atk_wins ? atk : def) << " wins #";
   } else {
      std::cout << side_to_string(atk) << " to play";
      if (bb::pos_is_load(pos)) std::cout << ", bitbase " << bb::value_to_string(bb::probe(pos));
   }

   std::cout << '\n';
   std::cout << std::endl;
}

} // namespace pos

