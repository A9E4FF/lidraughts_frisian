// Self-play data generator for training the evaluation.
//
//   datagen --variant frisian10 --out samples.bin --games 1000 --depth 8 --seed 1
//   datagen --variant maleys10 --out D:/data/gen1 --processes 9 --games 3000 --depth 8 --seed 100 --openings book.txt
//     (starts 9 copies of itself; --out is then a prefix, files <out>_<seed>.bin / .log)
//           [--openings book.txt] [--random-plies 4] [--random-prob 0.05]
//           [--tt 22] [--max-plies 400] [--adjudicate 6.0]
//
// --variant: frisian8, frisian10 or maleys10 (default frisian10).  The engine's evaluation for that variant is
// used: data/eval_frisian8.net (nnet8), data/eval_frisian10.net or data/eval_maleys10.net (nnet10); a variant
// without its file plays on material.  Run it from the engine folder.
//
// Plays games of the engine against itself; one process = one search thread.
// --processes P starts P copies of the program in parallel (Windows and Linux).  For every position where the side to move
// has no capture (a quiet position) it stores the search score and, after the game, the result, as nn10::Sample
// records (the same record for every board size; 8 x 8 positions use the dense bit numbering, see sparse_bits).
//
// Openings: a text file with one FEN per line (see bookdump); one is picked at random per game.
// Without --openings the games start from the standard position after --random-plies random moves.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "bb_comp.hpp"
#include "bb_index.hpp"
#include "bit.hpp"
#include "common.hpp"
#include "eval.hpp"
#include "fen.hpp"
#include "gen.hpp"
#include "hash.hpp"
#include "libmy.hpp"
#include "list.hpp"
#include "move.hpp"
#include "mobility.hpp"
#include "nnet10.hpp"

#include "pos.hpp"
#include "score.hpp"
#include "search.hpp"
#include "tt.hpp"
#include "var.hpp"

// bits of a position in the layout of the network for the board size: 10 x 10 uses Scan's 64-bit sparse
// layout (nnet10), 8 x 8 the dense numbering (nnet8)
static uint64 sparse_bits (Bit b) {
   uint64 r = 0;
   for (Square sq : b) {
      int d = square_dense(sq);
      r |= uint64(1) << (var::Board_Size == 8 ? d : nn10::bit_of_dense(d));
   }
   return r;
}

struct Settings {
   std::string variant = "frisian10";
   std::string out;
   std::string openings;
   int games = 100;
   int depth = 8;
   unsigned seed = 1;
   int random_plies = 4;     // random moves at the start when there is no opening book
   double random_prob = 0.05; // chance of a random move per ply in the first 30 plies
   int tt = 22;
   int max_plies = 400;
   double adjudicate = 6.0;  // |score| in men that decides a game when held for 5 plies
   int processes = 1;        // > 1: start this many copies of the program (see launch())
   std::string log;          // write the progress lines to this file instead of the screen
};

// Start `n` copies of this program, each with its own seed, output file and log file, and wait for
// them.  One search per process: Scan's search state is global, so processes (not threads) are used.
// --out is then a prefix: the children write <out>_<seed>.bin and <out>_<seed>.log.
static int launch(const Settings & set, const std::vector<std::string> & args, const char * self) {

   std::vector<std::string> lines;
   for (int i = 1; i <= set.processes; i++) {
      unsigned seed = set.seed + (unsigned) i;
      std::string line;
      std::vector<std::string> a;
      for (size_t k = 0; k < args.size(); k++) {
         const std::string & x = args[k];
         if (x == "--processes" || x == "--seed" || x == "--out" || x == "--log") { k++; continue; }
         a.push_back(x);
      }
      a.push_back("--seed");  a.push_back(std::to_string(seed));
      a.push_back("--out");   a.push_back(set.out + "_" + std::to_string(seed) + ".bin");
      a.push_back("--log");   a.push_back(set.out + "_" + std::to_string(seed) + ".log");
      for (const std::string & x : a) line += " \"" + x + "\"";
      lines.push_back(line);
   }

   std::cerr << "starting " << set.processes << " processes; progress in " << set.out << "_<seed>.log" << std::endl;

#ifdef _WIN32
   char exe[MAX_PATH];
   GetModuleFileNameA(nullptr, exe, MAX_PATH);
   std::vector<HANDLE> handles;
   for (const std::string & l : lines) {
      std::string cmd = "\"" + std::string(exe) + "\"" + l;
      STARTUPINFOA si; ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si);
      PROCESS_INFORMATION pi; ZeroMemory(&pi, sizeof(pi));
      std::vector<char> buf(cmd.begin(), cmd.end()); buf.push_back('\0');
      if (!CreateProcessA(nullptr, buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
         std::cerr << "cannot start a process\n";
         continue;
      }
      CloseHandle(pi.hThread);
      handles.push_back(pi.hProcess);
   }
   for (size_t i = 0; i < handles.size(); i += 60) { // WaitForMultipleObjects handles at most 64
      DWORD n = (DWORD) std::min<size_t>(60, handles.size() - i);
      WaitForMultipleObjects(n, &handles[i], TRUE, INFINITE);
   }
   for (HANDLE h : handles) CloseHandle(h);
#else
   int started = 0;
   for (const std::string & l : lines) {
      pid_t pid = fork();
      if (pid == 0) {
         std::string cmd = "exec \"" + std::string(self) + "\"" + l;
         execl("/bin/sh", "sh", "-c", cmd.c_str(), (char *) nullptr);
         _exit(127);
      }
      if (pid > 0) started++;
   }
   for (int i = 0; i < started; i++) wait(nullptr);
#endif

   std::cerr << "all processes finished" << std::endl;
   return 0;
}

struct Record {
   nn10::Sample sample;
   int turn;
   int own = 0, opp = 0;   // Maleys: legal-move counts of the side to move and of the opponent
};

static int result_for(int winner, int turn) { // winner: 0 white, 1 black, -1 draw
   if (winner < 0) return 0;
   return winner == turn ? +1 : -1;
}

int main(int argc, char * argv[]) {

   Settings set;
   std::vector<std::string> args(argv + 1, argv + argc);

   for (int i = 1; i < argc; i++) {
      std::string a = argv[i];
      auto next = [&]() -> std::string {
         if (i + 1 >= argc) { std::cerr << "missing value for " << a << "\n"; std::exit(2); }
         return argv[++i];
      };
      if (a == "--variant") set.variant = next();
      else if (a == "--out") set.out = next();
      else if (a == "--openings") set.openings = next();
      else if (a == "--games") set.games = std::atoi(next().c_str());
      else if (a == "--depth") set.depth = std::atoi(next().c_str());
      else if (a == "--seed") set.seed = (unsigned) std::atoi(next().c_str());
      else if (a == "--random-plies") set.random_plies = std::atoi(next().c_str());
      else if (a == "--random-prob") set.random_prob = std::atof(next().c_str());
      else if (a == "--tt") set.tt = std::atoi(next().c_str());
      else if (a == "--max-plies") set.max_plies = std::atoi(next().c_str());
      else if (a == "--adjudicate") set.adjudicate = std::atof(next().c_str());
      else if (a == "--processes") set.processes = std::atoi(next().c_str());
      else if (a == "--log") set.log = next();
      else { std::cerr << "unknown option " << a << "\n"; return 2; }
   }

   if (set.out.empty()) { std::cerr << "usage: datagen --variant V --out samples.bin [--games N] [--depth D] [--seed S] [--openings file] [--processes P]\n"; return 2; }
   if (set.variant != "frisian8" && set.variant != "frisian10" && set.variant != "maleys10") {
      std::cerr << "unknown variant " << set.variant << " (frisian8, frisian10, maleys10)\n";
      return 2;
   }

   if (set.processes > 1) return launch(set, args, argv[0]);

   if (!set.log.empty() && std::freopen(set.log.c_str(), "w", stderr) == nullptr) return 1;

   // openings

   std::vector<std::string> openings;
   if (!set.openings.empty()) {
      std::ifstream file(set.openings);
      if (!file) { std::cerr << "unable to open " << set.openings << "\n"; return 1; }
      std::string line;
      while (std::getline(file, line)) {
         while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
         if (!line.empty()) openings.push_back(line);
      }
      if (openings.empty()) { std::cerr << "no openings in " << set.openings << "\n"; return 1; }
   }

   // engine init (same order as main.cpp: variant first, then the tables)

   var::init();
   var::set("variant", set.variant);
   var::set("book", "false");
   var::set("threads", "1");
   var::set("bb-size", "0");
   var::set("tt-size", std::to_string(set.tt));
   var::update();

   bit::init();
   hash::init();
   pos::init();
   bb::index_init();
   bb::comp_init();
   ml::rand_init();

   eval_init();
   G_TT.set_size(var::TT_Size);

   std::FILE * out = std::fopen(set.out.c_str(), "ab");
   if (out == nullptr) { std::cerr << "unable to open " << set.out << "\n"; return 1; }

   std::mt19937 rng(set.seed);

   long long positions = 0;
   long long total_nodes = 0;
   int wins[3] = {0, 0, 0}; // white, black, draw
   auto t_start = std::chrono::steady_clock::now();

   for (int game = 0; game < set.games; game++) {

      // start position

      Pos start = pos::Start;
      if (!openings.empty()) {
         start = pos_from_fen(openings[rng() % openings.size()]);
      }

      // Node keeps a pointer to its parent (for repetitions), so the nodes must not move
      std::vector<Node> nodes;
      nodes.reserve(size_t(set.max_plies) + 2);
      nodes.push_back(Node(start));
      std::vector<Record> records;
      int winner = -1;
      int streak = 0, streak_side = -1;

      G_TT.clear();

      int random_left = openings.empty() ? set.random_plies : 0;

      for (int ply = 0; ply < set.max_plies; ply++) {

         const Node & node = nodes.back();
         const Pos & pos = node;

         if (pos::is_end(pos)) { // side to move has no move: it loses, but in Maleys it wins while it still has pieces
            bool stuck_wins = var::Variant == var::Maleys && pos.side(pos.turn()) != 0;
            int turn_side = (pos.turn() == White) ? 0 : 1;
            winner = stuck_wins ? turn_side : 1 - turn_side;
            break;
         }
         if (node.is_end()) { winner = -1; break; } // repetition

         List list;
         gen_moves(list, pos);

         Move mv;

         if (random_left > 0 || (ply < 30 && std::uniform_real_distribution<double>(0, 1)(rng) < set.random_prob)) {

            if (random_left > 0) random_left--;
            mv = list[rng() % list.size()];

         } else if (list.size() == 1) {

            mv = list[0];

         } else {

            Search_Input si;
            si.init();
            si.book = false;
            si.depth = Depth(set.depth);

            Search_Output so;
            search(so, node, si);

            mv = so.move;
            int sc = int(so.score);
            total_nodes += (long long) so.node;

            if (score::is_eval(Score(sc)) && !pos::is_capture(pos) && std::abs(sc) <= 3000) {

               Record r;
               r.turn = (pos.turn() == White) ? 0 : 1;
               r.sample.wm = sparse_bits(pos.wm());
               r.sample.bm = sparse_bits(pos.bm());
               r.sample.wk = sparse_bits(pos.wk());
               r.sample.bk = sparse_bits(pos.bk());
               r.sample.turn = (uint8_t) r.turn;
               r.sample.count[0] = (uint8_t) pos.count(White);
               r.sample.count[1] = (uint8_t) pos.count(Black);
               r.sample.score = (int16_t) sc;
               r.sample.result = 0;
               if (var::Variant == var::Maleys) mob::counts(pos, r.own, r.opp);
               records.push_back(r);
            }

            // adjudicate: a large score for the same side held for several plies
            if (score::is_eval(Score(sc)) && std::abs(sc) >= int(set.adjudicate * 100)) {
               int side = (sc > 0) == (pos.turn() == White) ? 0 : 1;
               if (side == streak_side) streak++; else { streak_side = side; streak = 1; }
               if (streak >= 5) { winner = side; break; }
            } else {
               streak = 0; streak_side = -1;
            }
         }

         nodes.push_back(node.succ(mv));
      }

      for (Record & r : records) r.sample.result = (int8_t) result_for(winner, r.turn);
      for (const Record & r : records) {
         if (var::Variant == var::Maleys) { // Maleys records carry the mobility counts (see nnet10.hpp, SampleM)
            nn10::SampleM m;
            m.s = r.sample;
            m.own = uint8_t(std::min(r.own, 255));
            m.opp = uint8_t(std::min(r.opp, 255));
            std::fwrite(&m, sizeof(nn10::SampleM), 1, out);
         } else {
            std::fwrite(&r.sample, sizeof(nn10::Sample), 1, out);
         }
      }
      std::fflush(out);

      positions += (long long) records.size();
      wins[winner < 0 ? 2 : winner]++;

      double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
      std::fprintf(stderr, "game %d/%d  %zu positions (total %lld)  W %d B %d D %d  %.0f s  %.0f knodes/s\n",
                   game + 1, set.games, records.size(), positions, wins[0], wins[1], wins[2], secs, secs > 0 ? total_nodes / secs / 1000.0 : 0.0);
   }

   std::fclose(out);
   return 0;
}
