
#ifndef BIT_HPP
#define BIT_HPP

// includes

#include "common.hpp"
#include "libmy.hpp"

namespace bit {

// constants

// constants: all of them depend on the board size N (8, 10 or 12) and are set by init()

// legal squares: the N * N / 2 dark squares of the board, in the 77-slot layout
extern Bit Squares;

// a source square can step two cells to the right (K1) or left (-K1), or four cells (K2),
// when its column allows it; the masks keep the shift-based generators from wrapping
extern Bit Right_K1; // c + 2 <= N - 1
extern Bit Left_K1;  // c - 2 >= 0
extern Bit Right_K2; // c + 4 <= N - 1
extern Bit Left_K2;  // c - 4 >= 0

// functions

void init ();

Bit rows (int lo, int hi); // the legal squares whose row lies in [lo, hi]

inline bool is_ok (Bit b) { return (u128(b) & ~u128(Squares)) == 0; }

inline Bit bit (Square sq) { return Bit(u128(1) << sq); }

inline bool has (Bit b, Square sq) { return (b & bit(sq)) != 0; }
inline int  bit (Bit b, Square sq) { return int((u128(b) >> sq) & 1); }

inline bool is_incl (Bit b0, Bit b1) { return (u128(b0) & ~u128(b1)) == 0; }

inline void set   (Bit & b, Square sq) { b |=  bit(sq); }
inline void clear (Bit & b, Square sq) { b &= ~bit(sq); }

inline Bit add    (Bit b, Square sq) { assert(!has(b, sq)); return b ^ bit(sq); }
inline Bit remove (Bit b, Square sq) { assert( has(b, sq)); return b ^ bit(sq); }

inline Square first (Bit b) { assert(u128(b) != 0); return Square(ml::bit_first(u128(b))); }
inline Bit    rest  (Bit b) { assert(u128(b) != 0); return Bit(u128(b) & (u128(b) - 1)); }
inline int    count (Bit b) { return ml::bit_count(u128(b)); }

Bit file (int fl);
Bit rank (int rk);
Bit rank (int rk, Side sd);

Bit capture_mask (Square from, Square to);
Bit beyond       (Square from, Square to);
Inc line_inc     (Square from, Square to);

Bit man_moves     (Square from);
Bit man_captures  (Square from);
Bit king_captures (Square from);

Bit king_moves    (Square from, Bit empty);
Bit king_captures (Square from, Bit empty);
Bit attack        (Square from, Bit tos, Bit empty);

} // namespace bit

#endif // !defined BIT_HPP

