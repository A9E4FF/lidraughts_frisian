// Windows launcher for the self-play data generator: starts N datagen processes, shows combined
// progress and stops them when the target number of positions is reached.  Replaces
// run_datagen.py / a batch file; double-click it or run it from a console.
//
//   gen_launcher.exe [--processes 9] [--target 5000000] [--depth 8] [--tt 22] [--seed 100]
//                    [--out-dir <dir>] [--openings <file>] [--legacy] [--games-per-process N]
//
// Looks for datagen.exe (or, with --legacy, datagen_legacy.exe) in its own folder, in the scan
// folder (parent) and in scan\tools.  Default working folder of datagen is the scan folder
// (data\eval_frisian.net); with --legacy it is tools\legacy (data\eval_frisian).
// Default output: <scan>\gen_data\gen_<seed>.bin; existing files are appended to and count
// towards the target, so a stopped run can simply be restarted.
// Build: see tools/Makefile.win (MinGW) -- needs only the Win32 API.

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static const int SAMPLE_BYTES = 38; // sizeof(nn::Sample), packed

static bool exists(const std::string & p) { return GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

static std::string dir_of(const std::string & p) {
   size_t i = p.find_last_of("\\/");
   return i == std::string::npos ? "." : p.substr(0, i);
}

static std::string abs_path(const std::string & p) {
   char buf[MAX_PATH * 2];
   DWORD n = GetFullPathNameA(p.c_str(), sizeof(buf), buf, nullptr);
   return n ? std::string(buf) : p;
}

static long long file_size(const std::string & p) {
   WIN32_FILE_ATTRIBUTE_DATA d;
   if (!GetFileAttributesExA(p.c_str(), GetFileExInfoStandard, &d)) return 0;
   return ((long long) d.nFileSizeHigh << 32) | d.nFileSizeLow;
}

static void fail(const std::string & msg) {
   std::fprintf(stderr, "ERROR: %s\n", msg.c_str());
   std::fprintf(stderr, "Press Enter to close.\n");
   std::getchar();
   std::exit(1);
}

int main(int argc, char ** argv) {

   int processes = 9, depth = 8, tt = 22, seed = 100, games = 100000;
   long long target = 5000000;
   bool legacy = false;
   std::string out_dir, openings;

   for (int i = 1; i < argc; i++) {
      std::string a = argv[i];
      auto next = [&]() -> std::string { if (i + 1 >= argc) fail("missing value after " + a); return argv[++i]; };
      if      (a == "--processes")        processes = std::atoi(next().c_str());
      else if (a == "--target")           target = std::atoll(next().c_str());
      else if (a == "--depth")            depth = std::atoi(next().c_str());
      else if (a == "--tt")               tt = std::atoi(next().c_str());
      else if (a == "--seed")             seed = std::atoi(next().c_str());
      else if (a == "--games-per-process") games = std::atoi(next().c_str());
      else if (a == "--out-dir")          out_dir = next();
      else if (a == "--openings")         openings = next();
      else if (a == "--legacy")           legacy = true;
      else fail("unknown option " + a);
   }

   char self[MAX_PATH];
   GetModuleFileNameA(nullptr, self, MAX_PATH);
   std::string here = dir_of(self);
   std::string exe_name = legacy ? "datagen_legacy.exe" : "datagen.exe";

   std::string exe;
   for (const char * rel : {"\\", "\\..\\", "\\..\\tools\\", "\\tools\\"}) {
      std::string c = here + rel + exe_name;
      if (exists(c)) { exe = abs_path(c); break; }
   }
   if (exe.empty()) fail("cannot find " + exe_name + " next to gen_launcher.exe or in the scan folder");

   // scan folder = the one that contains "data"
   std::string scan = abs_path(here + (exists(here + "\\data") ? "" : "\\.."));
   if (!exists(scan + "\\data")) scan = abs_path(dir_of(exe) + (exists(dir_of(exe) + "\\data") ? "" : "\\.."));
   std::string cwd = legacy ? scan + "\\tools\\legacy" : scan;
   if (!exists(cwd)) fail("working folder not found: " + cwd);

   if (openings.empty()) {
      for (const char * c : {"\\tools\\frisian_book_6-14_60.txt", "\\frisian_book_6-14_60.txt"})
         if (exists(scan + c)) { openings = scan + c; break; }
   }
   if (!openings.empty()) openings = abs_path(openings);
   if (out_dir.empty()) out_dir = scan + "\\gen_data";
   out_dir = abs_path(out_dir);
   CreateDirectoryA(out_dir.c_str(), nullptr);

   std::printf("datagen   : %s\nworking in: %s\nopenings  : %s\noutput    : %s\n"
               "processes : %d   depth %d   target %lld positions\n\n",
               exe.c_str(), cwd.c_str(), openings.empty() ? "(none)" : openings.c_str(), out_dir.c_str(),
               processes, depth, target);

   // all children die with this process
   HANDLE job = CreateJobObjectA(nullptr, nullptr);
   JOBOBJECT_EXTENDED_LIMIT_INFORMATION jl;
   std::memset(&jl, 0, sizeof(jl));
   jl.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
   SetInformationJobObject(job, JobObjectExtendedLimitInformation, &jl, sizeof(jl));

   std::vector<HANDLE> procs;
   std::vector<std::string> bins;
   for (int i = 1; i <= processes; i++) {
      int s = seed + i;
      std::string base = out_dir + "\\gen_" + std::to_string(s);
      bins.push_back(base + ".bin");
      std::string cmd = "\"" + exe + "\" --out \"" + base + ".bin\" --games " + std::to_string(games) +
                        " --depth " + std::to_string(depth) + " --seed " + std::to_string(s) +
                        " --tt " + std::to_string(tt);
      if (!openings.empty()) cmd += " --openings \"" + openings + "\"";

      SECURITY_ATTRIBUTES sa = {sizeof(sa), nullptr, TRUE};
      HANDLE log = CreateFileA((base + ".log").c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
      STARTUPINFOA si;
      std::memset(&si, 0, sizeof(si));
      si.cb = sizeof(si);
      si.dwFlags = STARTF_USESTDHANDLES;
      si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
      si.hStdOutput = log;
      si.hStdError = log;
      PROCESS_INFORMATION pi;
      std::vector<char> c(cmd.begin(), cmd.end());
      c.push_back(0);
      if (!CreateProcessA(nullptr, c.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                          nullptr, cwd.c_str(), &si, &pi))
         fail("cannot start " + cmd);
      AssignProcessToJobObject(job, pi.hProcess);
      ResumeThread(pi.hThread);
      CloseHandle(pi.hThread);
      CloseHandle(log);
      procs.push_back(pi.hProcess);
   }
   std::printf("started %d processes (progress per process in %s\\gen_*.log). Close this window or press Ctrl+C to stop; "
               "run again to continue.\n\n", processes, out_dir.c_str());

   DWORD t0 = GetTickCount();
   long long start_total = 0;
   for (auto & b : bins) start_total += file_size(b) / SAMPLE_BYTES;
   int code = 0;

   for (;;) {
      long long total = 0;
      for (auto & b : bins) total += file_size(b) / SAMPLE_BYTES;
      int alive = 0;
      for (HANDLE h : procs) if (WaitForSingleObject(h, 0) == WAIT_TIMEOUT) alive++;
      double secs = (GetTickCount() - t0) / 1000.0;
      double rate = secs > 0 ? (total - start_total) / secs : 0;
      std::printf("\r%lld / %lld positions (%.1f%%)  %.0f pos/s  %d running  %.0f min   ",
                  total, target, 100.0 * total / target, rate, alive, secs / 60);
      std::fflush(stdout);
      if (total >= target) { std::printf("\nTarget reached, stopping.\n"); break; }
      if (alive == 0) { std::printf("\nAll processes finished early (see .log files).\n"); code = 1; break; }
      Sleep(5000);
   }

   TerminateJobObject(job, 0);
   CloseHandle(job);
   // the last game of each process may be cut off in the middle of a record only if killed during
   // fwrite; datagen writes whole games and flushes, so trim any partial record
   for (auto & b : bins) {
      long long sz = file_size(b), ok = sz / SAMPLE_BYTES * SAMPLE_BYTES;
      if (sz != ok) {
         HANDLE f = CreateFileA(b.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
         if (f != INVALID_HANDLE_VALUE) {
            LARGE_INTEGER p; p.QuadPart = ok;
            SetFilePointerEx(f, p, nullptr, FILE_BEGIN);
            SetEndOfFile(f);
            CloseHandle(f);
         }
      }
   }
   if (code) { std::printf("Press Enter to close.\n"); std::getchar(); }
   return code;
}
