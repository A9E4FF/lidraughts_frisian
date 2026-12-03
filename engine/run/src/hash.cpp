
// includes

#include "bit.hpp"
#include "common.hpp"
#include "hash.hpp"
#include "libmy.hpp"
#include "pos.hpp"
#include "var.hpp"

namespace hash {

// variables

static Key Key_Turn;
static Key Key_Piece[Side_Size][Piece_Size][Square_Size];
static Key Key_Wolf[Side_Size][4][Square_Size];

// prototypes

// functions

void init() {

   // hash keys: one random key per piece, square and side (the 72-square port uses
   // per-square keys; the 10x10 rank tables are gone)

   Key_Turn = Key(ml::rand_int_64());

   for (int sd = 0; sd < Side_Size; sd++) {
      for (int pc = 0; pc < Piece_Size; pc++) {
         for (Square sq : bit::Squares) {
            Key_Piece[sd][pc][sq] = Key(ml::rand_int_64());
         }
      }
   }

   for (int sd = 0; sd < Side_Size; sd++) {
      for (int count = 1; count <= 3; count++) {
         for (Square sq : bit::Squares) {
            Key_Wolf[sd][count][sq] = Key(ml::rand_int_64());
         }
      }
   }
}

Key key(const Pos & pos) {

   Key key {};

   // men

   for (int sd = 0; sd < Side_Size; sd++) {
      for (Square sq : pos.man(Side(sd))) {
         key ^= Key_Piece[sd][Man][sq];
      }
   }

   // kings

   for (int sd = 0; sd < Side_Size; sd++) {
      for (Square sq : pos.king(Side(sd))) {
         key ^= Key_Piece[sd][King][sq];
      }
   }

   // wolves

   if (var::frisian_like()) {

      for (int side = 0; side < Side_Size; side++) {
         Side sd = side_make(side);
         if (pos.count(sd) != 0) key ^= Key_Wolf[sd][pos.count(sd)][pos.wolf(sd)];
      }
   }

   // turn

   if (pos.turn() != White) key ^= Key_Turn;

   return key;
}

} // namespace hash
