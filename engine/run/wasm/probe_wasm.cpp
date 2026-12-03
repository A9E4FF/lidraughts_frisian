// lidraughts_frisian: the Hub command "probe" of the WebAssembly build (engine/run/wasm).  Not part of upstream rún.
//
//   probe fen=W:W18,K22:B1 [white-king=22:2] [black-king=1:3]
//
// answers one line:
//   probe result=win|loss|draw dist=<plies>        exact value for the side to move, from the endgame database
//   probe result=none                              no database value (other variant, more than 4 pieces, data not loaded)
//   error ...                                      bad position
//
// The FEN is a lidraughts FEN (extra fields are ignored); SQ:N sets the king-move counter of a side (its king on field
// SQ has made N quiet moves in a row), which lidraughts keeps in the last FEN field.  The databases (engine/run/egdb)
// are files /egdb/frisian8/*.egdb in the engine's file system, written by the page (loader.js) before the first probe.
// The search is not touched; the command must not be sent while the engine searches (any line aborts a search), so
// the page runs it in a worker of its own.

#include <cstdlib>
#include <memory>
#include <string>

#include "common.hpp"
#include "egdb.hpp"
#include "fen.hpp"
#include "hub.hpp"
#include "pos.hpp"
#include "util.hpp"
#include "var.hpp"

static std::unique_ptr<egdb::Probe> G_Probe;

static std::string clean_fen (const std::string & fen) {
   // keep "W:W..:B.." (lidraughts FENs can carry more fields)
   std::string out;
   int colons = 0;
   for (char c : fen) {
      if (c == ':' && ++colons == 3) break;
      if (c != ' ') out += c;
   }
   return out;
}

static bool set_counter (Pos & pos, Side sd, const std::string & s) {
   size_t c = s.find(':');
   if (c == std::string::npos) return false;
   int std_sq = std::atoi(s.substr(0, c).c_str());
   int count = std::atoi(s.substr(c + 1).c_str());
   if (std_sq < 1 || std_sq > Dense_Size || count < 0 || count > 3) return false;
   Square sq = square_from_std(std_sq);
   if (count != 0 && (!pos.is_piece(sq, King) || !pos.is_side(sq, sd))) return false;
   if (count != 0 && pos.man(sd) == 0) count = 0; // no men: the limit does not apply
   pos.set_king_moves(sd, sq, count);
   return true;
}

void egdb_probe_command (hub::Scanner & scan) {

   std::string fen, white_king, black_king;

   while (!scan.eos()) {
      auto p = scan.get_pair();
      if (p.name == "fen") fen = p.value;
      else if (p.name == "white-king") white_king = p.value;
      else if (p.name == "black-king") black_king = p.value;
   }

   try {

      Pos pos = pos_from_fen(clean_fen(fen));

      if ((!white_king.empty() && !set_counter(pos, White, white_king)) ||
          (!black_king.empty() && !set_counter(pos, Black, black_king))) {
         hub::error("bad king-move counter");
         return;
      }

      if (!G_Probe || egdb::variant() != var::get("variant")) {
         egdb::attach(var::get("variant"));
         G_Probe.reset(new egdb::Probe(std::string("/egdb")));
      }

      egdb::Value v = G_Probe->probe(pos);

      std::string line = "probe";
      if (v.result == egdb::Win || v.result == egdb::Loss) {
         hub::add_pair(line, "result", v.result == egdb::Win ? "win" : "loss");
         hub::add_pair(line, "dist", std::to_string(v.dist));
      } else if (v.result == egdb::Draw) {
         hub::add_pair(line, "result", "draw");
      } else {
         hub::add_pair(line, "result", "none");
      }
      hub::write(line);

   } catch (const Bad_Input &) {
      hub::error("bad position");
   }
}
