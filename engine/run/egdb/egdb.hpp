// Endgame databases for Frisian draughts (lidraughts_frisian, not part of upstream rún).
//
// A database is a set of slices, one per material signature (white men, black men, white kings, black kings) with
// White to move; a position with Black to move is probed through its colour-flipped twin (board turned by 180
// degrees, colours swapped).  Every position stores its exact value for the side to move: win, loss or draw, and for
// wins and losses the distance in plies to the end of the game with best play (the winner hurries, the loser delays).
//
// Rules are rún's (src/gen.cpp, src/pos.cpp): majority capture by value, captured pieces stay until the sequence ends,
// and the king-move limit (a side that has men may not move the same king quietly more than three times in a row).
// The limit makes a position depend on its history, so the counter is part of the index: for each side that has men
// and kings, one of 1 + 3 * kings states (no counter, or king k of that side sorted by square with 1, 2 or 3 moves).
// Draws are positions neither side can force to an end, i.e. repetition draws.  The site's extra move-count draw rules
// for kings-only endings (lidraughts Frisian.maxDrawingMoves) are not applied here; the distances let a caller apply them.

#ifndef EGDB_HPP
#define EGDB_HPP

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "common.hpp"
#include "pos.hpp"

namespace egdb {

// material with White to move

struct Material {
   int wm, bm, wk, bk;
   int pieces () const { return wm + bm + wk + bk; }
   int men    () const { return wm + bm; }
   int key    () const { return wm | (bm << 4) | (wk << 8) | (bk << 12); }
   Material flip () const { return {bm, wm, bk, wk}; }
   std::string name () const; // e.g. "w1m1k_b0m1k"
};

bool operator < (const Material & a, const Material & b); // generation order: fewer pieces, then fewer men

// values

enum Result : int { Invalid, Draw, Loss, Win, Unknown };

struct Value {
   Result result;
   int dist; // plies to the end of the game for Win and Loss
};

std::string value_to_string (Value v);

// stored byte: 0 invalid, 1 draw, 2 + d loss in d plies, 129 + d win in d plies (d <= 126)
const int Max_Dist = 126;
uint8_t value_to_byte (Value v);
Value   value_from_byte (uint8_t b);

// index of the positions of one material slice

class Index {

public:

   explicit Index (Material mat);

   Material material () const { return m_mat; }
   uint64_t size () const { return m_size; }

   bool     pos   (uint64_t index, Pos & pos) const; // false for an index that is not a position
   uint64_t index (const Pos & pos) const;           // pos: White to move, of this material

private:

   Material m_mat;
   uint64_t m_nwm, m_nbm, m_nwk, m_nbk, m_ncw, m_ncb;
   uint64_t m_size;
};

// positions

void init (const std::string & variant); // frisian8, frisian10, frisian12 or maleys10: rún's set-up for that variant
void attach (const std::string & variant); // the engine is already set up for `variant` (the Hub build): only the tables
std::string variant ();

Material material (const Pos & pos);          // pos: White to move
Pos      flip     (const Pos & pos);          // colours swapped and board turned; the side to move changes too
Pos      white_to_move (const Pos & pos);     // pos itself or its flipped twin
bool     side_has_counter (const Material & m, Side sd);

std::vector<Material> materials (int max_pieces); // all slices with 2..max_pieces pieces, each side at least one, in order

// files: <dir>/<variant>/<material>.egdb

std::string file_name (const std::string & dir, const Material & mat);
void save (const std::string & dir, const Material & mat, const std::vector<uint8_t> & data);
bool load (const std::string & dir, const Material & mat, std::vector<uint8_t> & data);

// probing

class Probe {

public:

   explicit Probe (const std::string & dir, int max_pieces = 99) : m_dir(dir), m_max(max_pieces) {}

   bool  has   (const Pos & pos);  // its slice is available
   Value probe (const Pos & pos);  // any side to move; Unknown if the slice is missing

private:

   std::string m_dir;
   int m_max;
   std::map<int, std::unique_ptr<std::vector<uint8_t>>> m_slices; // nullptr: missing

   const std::vector<uint8_t> * slice (const Material & mat);
};

} // namespace egdb

#endif // !defined EGDB_HPP
