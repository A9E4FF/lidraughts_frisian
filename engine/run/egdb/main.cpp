// egdb: endgame database generator and probe for Frisian draughts (lidraughts_frisian, not part of upstream rún).
//
//   egdb gen     VARIANT MAX_PIECES DIR           generate all slices with 2..MAX_PIECES pieces into DIR/VARIANT/
//   egdb verify  VARIANT MAX_PIECES DIR           check every stored value against the values of its successors
//   egdb probe   VARIANT DIR FEN [OPTIONS]        value of a position and of each legal move
//   egdb sample  VARIANT DIR PIECES COUNT SEED    random positions with their values (for the cross-check with rún)
//   egdb dump    VARIANT DIR MATERIAL             every position of one slice, e.g. MATERIAL = w0m2k_b0m1k
//   egdb stats   VARIANT MAX_PIECES DIR           the table of DIR/VARIANT/stats.tsv as Markdown
//
// VARIANT is frisian8 (frisian10, frisian12 and maleys10 use the same code but have not been generated yet).
// FEN is the usual draughts FEN, e.g. W:W21,K5:BK28 (extra fields after the pieces are ignored).
// probe OPTIONS: --white-king-moves SQUARE:COUNT and --black-king-moves SQUARE:COUNT set the king-move counter of a
// side (its king on SQUARE has made COUNT quiet moves in a row, 1..3); without them the counter is empty.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include <sys/stat.h>

#include "bit.hpp"
#include "common.hpp"
#include "egdb.hpp"
#include "fen.hpp"
#include "gen.hpp"
#include "list.hpp"
#include "move.hpp"
#include "pos.hpp"
#include "var.hpp"

using namespace egdb;

// in-memory store of solved slices (and the group being solved)

struct Store {
   std::map<int, Index> index;
   std::map<int, std::vector<uint8_t>> data;
};

static Store G;

static uint8_t load_byte (const uint8_t * p) { return __atomic_load_n(p, __ATOMIC_RELAXED); }
static void store_byte (uint8_t * p, uint8_t v) { __atomic_store_n(p, v, __ATOMIC_RELAXED); }

static const uint8_t Unknown_Byte = 1; // same as draw: what is still unknown when generation ends is a draw

// value of the end of the game for the side to move, which has no legal move

static Value end_value (const Pos & pos) {
   if (pos.side(pos.turn()) == 0) return {Loss, 0};
   return var::Variant == var::Maleys ? Value{Win, 0} : Value{Loss, 0}; // Maleys: a blocked side with pieces wins
}

// value byte of a successor (any side to move), read from the store

static uint8_t child_byte (const Pos & child) {
   Pos p = white_to_move(child);
   if (p.white() == 0) return value_to_byte({Loss, 0});
   Material m = material(p);
   auto it = G.data.find(m.key());
   if (it == G.data.end()) throw std::runtime_error("missing slice " + m.name());
   return load_byte(&it->second[G.index.at(m.key()).index(p)]);
}

// one position from the values of its successors, counting only distances below `limit`
// (the pass of the generator; a huge limit gives the fixed-point check of verify)

static bool decide (const Pos & pos, int limit, Value & out) {

   List list;
   gen_moves(list, pos);

   if (list.size() == 0) { out = end_value(pos); return true; }

   int best_win = 1 << 30; // shortest win through a losing successor
   int longest  = -1;      // longest loss through winning successors
   bool all_win = true;

   for (Move mv : list) {
      Value v = value_from_byte(child_byte(pos.succ(mv)));
      if (v.result == Loss && v.dist < limit) {
         best_win = std::min(best_win, v.dist + 1);
      } else if (v.result == Win && v.dist < limit) {
         longest = std::max(longest, v.dist + 1);
      } else {
         all_win = false;
      }
   }

   if (best_win != 1 << 30) { out = {Win, best_win}; return true; }
   if (all_win)             { out = {Loss, longest}; return true; }
   out = {Draw, 0};
   return false;
}

struct Slice_Stats {
   Material mat;
   uint64_t size = 0, positions = 0, wins = 0, draws = 0, losses = 0;
   int max_dist = 0;
   double seconds = 0;
};

static void mkdirs (const std::string & dir) {
   mkdir(dir.c_str(), 0755);
   mkdir((dir + "/" + variant()).c_str(), 0755);
}

static void register_slice (const Material & m) {
   if (G.index.count(m.key()) == 0) G.index.emplace(m.key(), Index(m));
}

// solve one slice and its colour-flipped twin together (quiet moves of one lead into the other)

static int solve_group (const std::vector<Material> & group, int max_dep, std::vector<Slice_Stats> & stats) {

   auto t0 = std::chrono::steady_clock::now();

   for (const Material & m : group) {
      register_slice(m);
      G.data[m.key()].assign(G.index.at(m.key()).size(), 0);
   }

   // pass 0: positions, and game ends

   for (const Material & m : group) {
      const Index & ix = G.index.at(m.key());
      std::vector<uint8_t> & d = G.data[m.key()];
      #pragma omp parallel for schedule(dynamic, 4096)
      for (int64_t i = 0; i < int64_t(ix.size()); i++) {
         Pos pos;
         if (!ix.pos(uint64_t(i), pos)) { d[i] = 0; continue; }
         List list;
         gen_moves(list, pos);
         d[i] = list.size() == 0 ? value_to_byte(end_value(pos)) : Unknown_Byte;
      }
   }

   // pass k: wins and losses at distance k

   int max_dist = 0;

   for (int k = 1; ; k++) {

      if (k > Max_Dist) throw std::runtime_error("distance above " + std::to_string(Max_Dist));

      long changed = 0;

      for (const Material & m : group) {
         const Index & ix = G.index.at(m.key());
         std::vector<uint8_t> & d = G.data[m.key()];
         #pragma omp parallel for schedule(dynamic, 4096) reduction(+:changed)
         for (int64_t i = 0; i < int64_t(ix.size()); i++) {
            if (load_byte(&d[i]) != Unknown_Byte) continue;
            Pos pos;
            ix.pos(uint64_t(i), pos);
            Value v;
            if (decide(pos, k, v)) {
               if (v.dist != k) { std::fprintf(stderr, "internal error: distance %d in pass %d\n", v.dist, k); std::exit(EXIT_FAILURE); }
               store_byte(&d[i], value_to_byte(v));
               changed++;
            }
         }
      }

      if (changed != 0) max_dist = k;
      if (changed == 0 && k > max_dep + 1) break; // nothing left that a longer successor could still decide
   }

   double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

   for (const Material & m : group) {
      Slice_Stats s;
      s.mat = m;
      const std::vector<uint8_t> & d = G.data[m.key()];
      s.size = d.size();
      for (uint8_t b : d) {
         Value v = value_from_byte(b);
         if (v.result == Invalid) continue;
         s.positions++;
         if (v.result == Win) s.wins++;
         if (v.result == Draw) s.draws++;
         if (v.result == Loss) s.losses++;
         s.max_dist = std::max(s.max_dist, v.dist);
      }
      s.seconds = secs / double(group.size());
      stats.push_back(s);
   }

   return max_dist;
}

static std::vector<std::vector<Material>> groups (int max_pieces) {
   std::vector<std::vector<Material>> gs;
   std::map<int, bool> done;
   for (const Material & m : materials(max_pieces)) {
      if (done[m.key()]) continue;
      std::vector<Material> g {m};
      if (m.flip().key() != m.key()) g.push_back(m.flip());
      for (const Material & x : g) done[x.key()] = true;
      gs.push_back(g);
   }
   return gs;
}

static long file_size (const std::string & name) {
   struct stat st;
   return stat(name.c_str(), &st) == 0 ? long(st.st_size) : -1;
}

static void write_stats (const std::string & dir, const std::vector<Slice_Stats> & stats) {
   std::ofstream f(dir + "/" + variant() + "/stats.tsv");
   f << "material\tpieces\tindex_size\tpositions\twins\tdraws\tlosses\tmax_dist\tseconds\tbytes\n";
   for (const Slice_Stats & s : stats) {
      f << s.mat.name() << '\t' << s.mat.pieces() << '\t' << s.size << '\t' << s.positions << '\t' << s.wins << '\t'
        << s.draws << '\t' << s.losses << '\t' << s.max_dist << '\t' << s.seconds << '\t' << file_size(file_name(dir, s.mat)) << '\n';
   }
}

static int cmd_gen (int max_pieces, const std::string & dir) {

   mkdirs(dir);

   std::vector<Slice_Stats> stats;
   int max_dep = 0;
   auto t0 = std::chrono::steady_clock::now();

   for (const auto & g : groups(max_pieces)) {

      int d = solve_group(g, max_dep, stats);
      max_dep = std::max(max_dep, d);

      for (const Material & m : g) {
         save(dir, m, G.data[m.key()]);
         const Slice_Stats & s = *std::find_if(stats.begin(), stats.end(), [&](const Slice_Stats & x) { return x.mat.key() == m.key(); });
         std::printf("%-14s %10llu positions  W %9llu  D %9llu  L %9llu  max %3d plies  %7.1f s\n", m.name().c_str(),
                     (unsigned long long)s.positions, (unsigned long long)s.wins, (unsigned long long)s.draws,
                     (unsigned long long)s.losses, s.max_dist, s.seconds);
         std::fflush(stdout);
      }
   }

   write_stats(dir, stats);

   double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
   std::printf("done: %d slices in %.1f s\n", int(stats.size()), secs);
   return EXIT_SUCCESS;
}

static int cmd_verify (int max_pieces, const std::string & dir) {

   long bad = 0;
   uint64_t checked = 0;

   for (const Material & m : materials(max_pieces)) {
      register_slice(m);
      if (!load(dir, m, G.data[m.key()])) { std::fprintf(stderr, "missing %s\n", file_name(dir, m).c_str()); return EXIT_FAILURE; }
   }

   for (const Material & m : materials(max_pieces)) {
      const Index & ix = G.index.at(m.key());
      const std::vector<uint8_t> & d = G.data[m.key()];
      long bad_here = 0;
      #pragma omp parallel for schedule(dynamic, 4096) reduction(+:bad_here, checked)
      for (int64_t i = 0; i < int64_t(ix.size()); i++) {
         Pos pos;
         bool ok = ix.pos(uint64_t(i), pos);
         Value stored = value_from_byte(d[i]);
         if (!ok) { if (stored.result != Invalid) bad_here++; continue; }
         checked++;
         if (ix.index(pos) != uint64_t(i)) { bad_here++; continue; } // the index is a bijection
         Value v;
         decide(pos, 1 << 30, v);
         if (v.result != stored.result || v.dist != stored.dist) {
            #pragma omp critical
            if (bad_here < 5) std::fprintf(stderr, "%s: %s stored %s, successors say %s\n", m.name().c_str(),
                                           pos_fen(pos).c_str(), value_to_string(stored).c_str(), value_to_string(v).c_str());
            bad_here++;
         }
      }
      bad += bad_here;
      std::printf("%-14s %s\n", m.name().c_str(), bad_here == 0 ? "ok" : "FAILED");
   }

   std::printf("%llu positions checked, %ld wrong\n", (unsigned long long)checked, bad);
   return bad == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

static bool parse_counter (const std::string & s, Square & sq, int & count) {
   size_t c = s.find(':');
   if (c == std::string::npos) return false;
   int std_sq = std::atoi(s.substr(0, c).c_str());
   count = std::atoi(s.substr(c + 1).c_str());
   if (std_sq < 1 || std_sq > Dense_Size || count < 0 || count > 3) return false;
   sq = square_from_std(std_sq);
   return true;
}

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

static int cmd_probe (const std::string & dir, const std::string & fen, int argc, char * argv[]) {

   Pos pos = pos_from_fen(clean_fen(fen));

   for (int i = 0; i + 1 < argc; i += 2) {
      std::string opt = argv[i];
      Side sd;
      if (opt == "--white-king-moves") sd = White;
      else if (opt == "--black-king-moves") sd = Black;
      else { std::fprintf(stderr, "unknown option %s\n", opt.c_str()); return EXIT_FAILURE; }
      Square sq; int count;
      if (!parse_counter(argv[i + 1], sq, count) || (count != 0 && !pos.is_piece(sq, King)) || (count != 0 && !pos.is_side(sq, sd))) {
         std::fprintf(stderr, "bad king-move counter %s (SQUARE:COUNT with a king of that side on SQUARE)\n", argv[i + 1]);
         return EXIT_FAILURE;
      }
      if (count != 0 && pos.man(sd) == 0) count = 0; // no men: the limit does not apply
      pos.set_king_moves(sd, sq, count);
   }

   Probe probe(dir);

   Value v = probe.probe(pos);
   std::printf("%s\n", pos_fen(pos).c_str());
   std::printf("%s to move: %s\n", pos.turn() == White ? "white" : "black", value_to_string(v).c_str());
   if (v.result == Unknown) return 2;

   List list;
   gen_moves(list, pos);
   for (Move mv : list) {
      Value c = probe.probe(pos.succ(mv)); // for the opponent
      Value m = c;
      if (c.result == Win) m = {Loss, c.dist + 1};
      else if (c.result == Loss) m = {Win, c.dist + 1};
      std::printf("  %-12s %s\n", move::to_string(mv, pos).c_str(), value_to_string(m).c_str());
   }

   return EXIT_SUCCESS;
}

static int cmd_sample (const std::string & dir, int pieces, int count, unsigned seed) {

   Probe probe(dir);
   std::mt19937_64 rng(seed);

   std::vector<Material> mats;
   for (const Material & m : materials(pieces)) if (m.pieces() == pieces) mats.push_back(m);

   for (int n = 0; n < count; ) {
      const Material & m = mats[rng() % mats.size()];
      Index ix(m);
      Pos pos;
      uint64_t i = rng() % ix.size();
      if (!ix.pos(i, pos)) continue;
      if (pos.count(White) != 0 || pos.count(Black) != 0) continue; // a FEN carries no counter
      if (rng() & 1) pos = flip(pos);
      List list;
      gen_moves(list, pos);
      if (list.size() == 0) continue; // the Hub never searches a finished game
      Value v = probe.probe(pos);
      std::printf("%s\t%s\t%s\t%d\n", pos_hub(pos).c_str(), pos_fen(pos).c_str(),
                  v.result == Win ? "win" : v.result == Loss ? "loss" : "draw", v.dist);
      n++;
   }

   return EXIT_SUCCESS;
}

static Material parse_material (const std::string & s) {
   Material m {};
   if (std::sscanf(s.c_str(), "w%dm%dk_b%dm%dk", &m.wm, &m.wk, &m.bm, &m.bk) != 4) throw std::runtime_error("bad material " + s);
   return m;
}

static int cmd_dump (const std::string & dir, const std::string & name) {
   Material m = parse_material(name);
   std::vector<uint8_t> d;
   if (!load(dir, m, d)) { std::fprintf(stderr, "missing %s\n", file_name(dir, m).c_str()); return EXIT_FAILURE; }
   Index ix(m);
   for (uint64_t i = 0; i < ix.size(); i++) {
      Pos pos;
      if (!ix.pos(i, pos)) continue;
      std::string wc = pos.count(White) ? std::to_string(square_to_std(pos.wolf(White))) + ":" + std::to_string(pos.count(White)) : "-";
      std::string bc = pos.count(Black) ? std::to_string(square_to_std(pos.wolf(Black))) + ":" + std::to_string(pos.count(Black)) : "-";
      Value v = value_from_byte(d[i]);
      std::printf("%s\t%s\t%s\t%s\t%d\n", pos_fen(pos).c_str(), wc.c_str(), bc.c_str(),
                  v.result == Win ? "win" : v.result == Loss ? "loss" : "draw", v.dist);
   }
   return EXIT_SUCCESS;
}

static int cmd_stats (int max_pieces, const std::string & dir) {
   std::ifstream f(dir + "/" + variant() + "/stats.tsv");
   if (!f) { std::fprintf(stderr, "no stats.tsv\n"); return EXIT_FAILURE; }
   std::string line;
   std::getline(f, line);
   struct Row { uint64_t slices = 0, positions = 0, wins = 0, draws = 0, losses = 0, bytes = 0; int max_dist = 0; double secs = 0; };
   std::map<int, Row> rows;
   while (std::getline(f, line)) {
      std::istringstream is(line);
      std::string name; int pieces; uint64_t size, pos, w, d, l; int md; double secs; long bytes;
      is >> name >> pieces >> size >> pos >> w >> d >> l >> md >> secs >> bytes;
      if (pieces > max_pieces) continue;
      Row & r = rows[pieces];
      r.slices++; r.positions += pos; r.wins += w; r.draws += d; r.losses += l; r.bytes += uint64_t(bytes);
      r.max_dist = std::max(r.max_dist, md); r.secs += secs;
   }
   std::printf("| pieces | slices | positions | wins | draws | losses | longest (plies) | bytes | seconds |\n");
   std::printf("|---:|---:|---:|---:|---:|---:|---:|---:|---:|\n");
   for (auto & kv : rows) {
      const Row & r = kv.second;
      std::printf("| %d | %llu | %llu | %llu | %llu | %llu | %d | %llu | %.1f |\n", kv.first, (unsigned long long)r.slices,
                  (unsigned long long)r.positions, (unsigned long long)r.wins, (unsigned long long)r.draws,
                  (unsigned long long)r.losses, r.max_dist, (unsigned long long)r.bytes, r.secs);
   }
   return EXIT_SUCCESS;
}

static int usage () {
   std::fprintf(stderr,
      "usage: egdb gen VARIANT MAX_PIECES DIR\n"
      "       egdb verify VARIANT MAX_PIECES DIR\n"
      "       egdb probe VARIANT DIR FEN [--white-king-moves SQ:N] [--black-king-moves SQ:N]\n"
      "       egdb sample VARIANT DIR PIECES COUNT SEED\n"
      "       egdb dump VARIANT DIR MATERIAL\n"
      "       egdb stats VARIANT MAX_PIECES DIR\n");
   return EXIT_FAILURE;
}

int main(int argc, char * argv[]) {

   if (argc < 4) return usage();

   std::string cmd = argv[1];

   try {

      init(argv[2]);

      if (cmd == "gen" && argc == 5)    return cmd_gen(std::atoi(argv[3]), argv[4]);
      if (cmd == "verify" && argc == 5) return cmd_verify(std::atoi(argv[3]), argv[4]);
      if (cmd == "probe" && argc >= 5)  return cmd_probe(argv[3], argv[4], argc - 5, argv + 5);
      if (cmd == "sample" && argc == 7) return cmd_sample(argv[3], std::atoi(argv[4]), std::atoi(argv[5]), unsigned(std::atoi(argv[6])));
      if (cmd == "dump" && argc == 5)   return cmd_dump(argv[3], argv[4]);
      if (cmd == "stats" && argc == 5)  return cmd_stats(std::atoi(argv[3]), argv[4]);

   } catch (const std::exception & e) {
      std::fprintf(stderr, "error: %s\n", e.what());
      return EXIT_FAILURE;
   } catch (...) {
      std::fprintf(stderr, "error: bad input\n");
      return EXIT_FAILURE;
   }

   return usage();
}
