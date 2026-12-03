// Captures and move availability for Maleys draughts (Malay draughts, 10 x 10).
//
// Frisian draughts with three changes from the rules sheet:
//   - a man captures only over an opponent piece that has an empty square between it and the
//     man: the man goes from A over the empty square B and the piece C, and lands on the empty
//     square D beyond C (B is the first dark square of the line, in any of the eight directions);
//   - a king captures only if at least one empty square lies between it and the opponent piece;
//     it flies, and may land on any empty square beyond the piece (king moves are in the same
//     eight directions, see bit.cpp);
//   - a side that is stuck (no move and no capture, but still has pieces) wins: see pos::result.
// Everything else is as in Frisian: captures continue until no further capture is possible,
// captured pieces stay on the board until the sequence ends, and List::add_capture keeps the
// captures with the highest score.

#include "bit.hpp"
#include "common.hpp"
#include "gen.hpp"
#include "list.hpp"
#include "pos.hpp"
#include "var.hpp"

namespace {

struct Search {

   const Pos & pos;
   Square      origin;   // square the capturing piece starts from
   bool        king0;    // the capturing piece starts as a king (for the capture score)
   Bit         free0;    // squares without a piece, the origin included
   Bit         opp;      // all opponent pieces, captured ones included (they stay on the board)

   Search (const Pos & p, Square from, bool king) : pos(p), origin(from), king0(king) {
      Side atk = p.turn();
      free0 = p.empty() | bit::bit(from);
      opp   = p.side(side_opp(atk));
   }

   // free: no piece on it now, or the capturing piece has already left it (moved holds those squares)
   bool free (int sq, Bit moved) const { return bit::has(free0 | moved, Square(sq)); }

   // a victim: an opponent piece that has not been captured in this sequence yet
   bool victim (int sq, Bit caps) const { return bit::has(opp, Square(sq)) && !bit::has(caps, Square(sq)); }

   // extend the sequence from square `at` (the piece stands there now; moved has every square it has left)
   void extend (int at, bool king, Bit caps, Bit moved, List & list) const {

      bool more = false;

      for (int dir = 0; dir < Dir_Size; dir++) {

         if (!king) { // man: empty square, opponent piece, empty landing square

            int s1 = square_neighbor(at, dir);
            if (s1 < 0 || !free(s1, moved)) continue;

            int s2 = square_neighbor(s1, dir);
            if (s2 < 0 || !victim(s2, caps)) continue;

            int s3 = square_neighbor(s2, dir);
            if (s3 < 0 || !free(s3, moved)) continue;

            more = true;
            extend(s3, false, caps | bit::bit(Square(s2)), moved | bit::bit(Square(at)), list);

         } else { // king: flies over empty squares, at least one of them before the piece

            int s = square_neighbor(at, dir);
            if (s < 0 || !free(s, moved)) continue;

            while (s >= 0 && free(s, moved)) s = square_neighbor(s, dir);
            if (s < 0 || !victim(s, caps)) continue;

            int land = square_neighbor(s, dir);
            while (land >= 0 && free(land, moved)) {
               more = true;
               extend(land, true, caps | bit::bit(Square(s)), moved | bit::bit(Square(at)), list);
               land = square_neighbor(land, dir);
            }
         }
      }

      if (!more && caps != Bit(u128(0))) list.add_capture(origin, Square(at), caps, pos, king0);
   }
};

} // namespace

void malays_captures(List & list, const Pos & pos, Side atk) {

   // the captures of side atk; generated for the side to move (pos.turn() == atk) by gen_captures

   for (Square from : pos.man(atk)) {
      Search s(pos, from, false);
      s.extend(int(from), false, Bit(u128(0)), bit::bit(from), list);
   }

   for (Square from : pos.king(atk)) {
      Search s(pos, from, true);
      s.extend(int(from), true, Bit(u128(0)), bit::bit(from), list);
   }
}

bool malays_can_capture(const Pos & pos, Side sd) {

   List list;
   malays_captures(list, pos, sd);
   return list.size() != 0;
}

bool malays_can_move(const Pos & pos, Side sd) {

   if (malays_can_capture(pos, sd)) return true;

   Bit be = pos.empty();

   // men: one diagonal step forward (as add_man_moves)

   if (sd == White) {
      if ((pos.man(sd) & ((be << I1) | (be << J1))) != 0) return true;
   } else {
      if ((pos.man(sd) & ((be >> I1) | (be >> J1))) != 0) return true;
   }

   // kings: any step in the eight directions; the restricted king may not move

   for (Square from : pos.king(sd)) {
      if (pos.count(sd) >= 3 && from == pos.wolf(sd)) continue;
      if ((bit::king_moves(from, be) & be) != 0) return true;
   }

   return false;
}
