
// includes

#include <cmath>

#include "bit.hpp"
#include "common.hpp"
#include "gen.hpp"
#include "libmy.hpp"
#include "list.hpp"
#include "pos.hpp"
#include "var.hpp"

// prototypes

static void gen_quiets (List & list, const Pos & pos);

static void add_man_moves         (List & list, const Pos & pos, Bit froms);
static void add_man_captures      (List & list, const Pos & pos, Bit bd, Bit be, Bit froms);
static void add_man_captures      (List & list, const Pos & pos, Bit bd, Bit be, Square from, Inc inc);
static void add_man_captures_rec  (List & list, const Pos & pos, Bit bd, Bit be, Square start, Square jump, Square from, Bit caps);

static void add_king_moves        (List & list, const Pos & pos, Square from);
static void add_king_captures     (List & list, const Pos & pos, Bit bd, Bit be, Square from);
static void add_king_captures_rec (List & list, const Pos & pos, Bit bd, Bit be, Square start, Square jump, Inc inc, Bit caps);

static Bit  contact_captures (const Pos & pos, Side sd);
static bool king_can_capture (const Pos & pos, Square from, Side def);

static void add_moves_from (List & list, Bit froms, Inc inc);
static void add_moves_to   (List & list, Bit tos, Inc inc);

// functions

void gen_moves(List & list, const Pos & pos) {
   gen_captures(list, pos);
   if (list.size() == 0) gen_quiets(list, pos);
}

void gen_captures(List & list, const Pos & pos) {

   list.clear();

   if (var::Variant == var::Maleys) {
      malays_captures(list, pos, pos.turn());
      return;
   }

   Side atk = pos.turn();
   Side def = side_opp(atk);

   Bit bd = pos.side(def);
   Bit be = pos.empty();

   // men

   add_man_captures(list, pos, bd, be, pos.man(atk));

   // kings

   for (Square from : pos.king(atk)) {
      add_king_captures(list, pos, bd, be, from);
   }
}

void gen_promotions(List & list, const Pos & pos) {

   list.clear();

   Side atk = pos.turn();
   add_man_moves(list, pos, pos.man(atk) & bit::rank(Rank_Size - 2, atk));
}

static void gen_quiets(List & list, const Pos & pos) {

   list.clear();

   Side atk = pos.turn();

   // men

   add_man_moves(list, pos, pos.man(atk));

   // kings

   for (Square from : pos.king(atk)) {

      if (var::frisian_like() && pos.count(atk) >= 3 && from == pos.wolf(atk)) continue;

      add_king_moves(list, pos, from);
   }
}

static void add_man_moves(List & list, const Pos & pos, Bit froms) {

   Side atk = pos.turn();

   Bit be = pos.empty();

   if (atk == White) {
      add_moves_from(list, froms & (be << I1), -I1);
      add_moves_from(list, froms & (be << J1), -J1);
   } else {
      add_moves_from(list, froms & (be >> I1), +I1);
      add_moves_from(list, froms & (be >> J1), +J1);
   }
}

static void add_man_captures(List & list, const Pos & pos, Bit bd, Bit be, Bit froms) {

   for (Square from : froms & (bd << J1) & (be << J2)) add_man_captures(list, pos, bd, be, from, -J1);
   for (Square from : froms & (bd << I1) & (be << I2)) add_man_captures(list, pos, bd, be, from, -I1);
   for (Square from : froms & (bd >> I1) & (be >> I2)) add_man_captures(list, pos, bd, be, from, +I1);
   for (Square from : froms & (bd >> J1) & (be >> J2)) add_man_captures(list, pos, bd, be, from, +J1);

   if (var::frisian_like()) {
      for (Square from : froms & (bd << L1) & (be << L2)) add_man_captures(list, pos, bd, be, from, -L1);
      for (Square from : froms & bit::Left_K2 & (bd << K1) & (be << K2)) add_man_captures(list, pos, bd, be, from, -K1);
      for (Square from : froms & bit::Right_K2 & (bd >> K1) & (be >> K2)) add_man_captures(list, pos, bd, be, from, +K1);
      for (Square from : froms & (bd >> L1) & (be >> L2)) add_man_captures(list, pos, bd, be, from, +L1);
   }
}

static void add_man_captures(List & list, const Pos & pos, Bit bd, Bit be, Square from, Inc inc) {
   Square sq = square_make(from + inc);
   add_man_captures_rec(list, pos, bd, bit::add(be, from), from, sq, square_make(sq + inc), Bit(0));
}

static void add_man_captures_rec(List & list, const Pos & pos, Bit bd, Bit be, Square start, Square jump, Square from, Bit caps) {

   assert(bit::has(be, from));

   bd = bit::remove(bd, jump);
   caps = bit::add(caps, jump);

   for (Square sq : bit::man_captures(from) & bd) {
      Square to = square_make(sq * 2 - from); // square behind sq
      if (bit::has(be, to)) add_man_captures_rec(list, pos, bd, be, start, sq, to, caps);
   }

   list.add_capture(start, from, caps, pos, 0);
}

static void add_king_moves(List & list, const Pos & pos, Square from) {

   Bit be = pos.empty();

   for (Square to : bit::king_moves(from, be) & be) {
      list.add_move(from, to);
   }
}

static void add_king_captures(List & list, const Pos & pos, Bit bd, Bit be, Square from) {

   be = bit::add(be, from);

   for (Square sq : bit::king_captures(from) & bd) {
      if (bit::is_incl(bit::capture_mask(from, sq), be)) {
         Inc inc = bit::line_inc(from, sq);
         add_king_captures_rec(list, pos, bd, be, from, sq, inc, Bit(0));
      }
   }
}

static void add_king_captures_rec(List & list, const Pos & pos, Bit bd, Bit be, Square start, Square jump, Inc inc, Bit caps) {

   Square next = square_make(jump + inc);
   assert(bit::has(be, next));

   bd = bit::remove(bd, jump);
   caps = bit::add(caps, jump);

   Bit ray = bit::beyond(square_make(jump - inc), jump); // ray(jump, inc)
   Bit froms = bit::attack(jump, ray, be);

   for (Square from : froms & be) {

      for (Square sq : bit::king_captures(from) & bd) {

         if (bit::is_incl(bit::capture_mask(from, sq), be)) {

            Inc new_inc = bit::line_inc(from, sq);

            assert(new_inc != -inc);
            if (new_inc == +inc && from != next) continue; // duplicate capture

            add_king_captures_rec(list, pos, bd, be, start, sq, new_inc, caps);
         }
      }

      bool cond = var::Variant == var::Killer && pos.is_piece(jump, King) && from != next;
      if (!cond) list.add_capture(start, from, caps, pos, 1);
   }
}

void add_sacs(List & list, const Pos & pos) {
   // Killer draughts only: not supported by the 72-square port (the shift masks
   // for the sacrifice patterns are 10x10 specific).
   (void)list; (void)pos;
}

bool can_move(const Pos & pos, Side sd) {

   if (var::Variant == var::Maleys) return malays_can_move(pos, sd);

   Side atk = sd;
   Side def = side_opp(atk);

   Bit be = pos.empty();

   // man moves

   Bit bm = pos.man(atk);

   if (atk == White) {
      bm &= (be << I1) | (be << J1);
   } else {
      bm &= (be >> I1) | (be >> J1);
   }

   if (bm != 0) return true;

   // contact captures

   if (contact_captures(pos, atk) != 0) return true;

   // king moves

   for (Square from : pos.king(atk)) {

      if (var::frisian_like() && pos.count(atk) >= 3 && from == pos.wolf(atk)) continue;

      if ((bit::man_moves(from) & be) != 0) return true; // HACK: single step
   }

   // king captures

   if (var::frisian_like()) { // superfluous for other variants
      for (Square from : pos.king(atk)) {
         if (king_can_capture(pos, from, def)) return true;
      }
   }

   return false;
}

bool can_capture(const Pos & pos, Side sd) {

   if (var::Variant == var::Maleys) return malays_can_capture(pos, sd);

   Side atk = sd;
   Side def = side_opp(atk);

   // men

   if (contact_captures(pos, atk) != 0) return true;

   // kings

   for (Square from : pos.king(atk)) {
      if (king_can_capture(pos, from, def)) return true;
   }

   return false;
}

static Bit contact_captures(const Pos & pos, Side sd) {

   Bit ba = pos.side(sd);
   Bit bd = pos.side(side_opp(sd));
   Bit be = pos.empty();

   Bit b {};

   b |= ((bd << J1) & (be << J2)) | ((bd << I1) & (be << I2));
   b |= ((bd >> I1) & (be >> I2)) | ((bd >> J1) & (be >> J2));

   if (var::frisian_like()) {
      b |= ((bd << L1) & (be << L2)) | (bit::Left_K2 & (bd << K1) & (be << K2));
      b |= (bit::Right_K2 & (bd >> K1) & (be >> K2)) | ((bd >> L1) & (be >> L2));
   }

   return ba & b;
}

static bool king_can_capture(const Pos & pos, Square from, Side def) {

   Bit bd = pos.side(def);
   Bit be = pos.empty();

   for (Square sq : bit::king_captures(from) & bd) {
      if (bit::is_incl(bit::capture_mask(from, sq), be)) return true;
   }

   return false;
}

static void add_moves_from(List & list, Bit froms, Inc inc) {
   for (Square from : froms) {
      list.add_move(from, square_make(from + inc));
   }
}

static void add_moves_to(List & list, Bit tos, Inc inc) {
   for (Square to : tos) {
      list.add_move(square_make(to - inc), to);
   }
}

