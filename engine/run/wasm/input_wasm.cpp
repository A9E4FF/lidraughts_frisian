// lidraughts_frisian: input for the WebAssembly build of rún (engine/run/wasm).  Replaces src/thread.cpp there.
//
// The browser has no stdin and no second thread (the build is single-threaded), so Hub lines arrive through the
// exported function scan_command(line), which the Web Worker calls for every message.  The unchanged Hub loop in
// main.cpp still reads them with get_line(): when the queue is empty it suspends (Asyncify) until the next line.
// During a search, has_input() gives the worker's event loop a turn every few milliseconds, so that a "stop"
// (or any other command) sent while the engine thinks aborts the search, exactly as on stdin.

#include <deque>
#include <string>

#include <emscripten.h>

#include "thread.hpp"

// variables

static std::deque<std::string> G_Lines;
static bool G_Waiting {false}; // the Hub loop is suspended in get_line()
static double G_Last_Yield {0.0};

static constexpr double Yield_Interval {20.0}; // milliseconds of search between two turns of the event loop

// prototypes

EM_ASYNC_JS(void, wait_line, (), {
   await new Promise(function (resolve) { Module['runWake'] = resolve; });
});

EM_JS(void, wake_line, (), {
   var wake = Module['runWake'];
   if (wake) { Module['runWake'] = null; wake(); }
});

// functions

extern "C" EMSCRIPTEN_KEEPALIVE int scan_command(const char * line) {

   G_Lines.emplace_back(line);
   if (G_Waiting) wake_line();

   return 0;
}

void listen_input() {
   // no-op: lines come from scan_command()
}

bool has_input() {

   if (G_Lines.empty()) {

      double now = emscripten_get_now();

      if (now - G_Last_Yield >= Yield_Interval) {
         emscripten_sleep(0); // lets onmessage run, which may call scan_command()
         G_Last_Yield = emscripten_get_now();
      }
   }

   return !G_Lines.empty();
}

bool peek_line(std::string & line) {
   line = G_Lines.front();
   return true;
}

bool get_line(std::string & line) {

   while (G_Lines.empty()) {
      G_Waiting = true;
      wait_line();
      G_Waiting = false;
   }

   line = G_Lines.front();
   G_Lines.pop_front();
   G_Last_Yield = emscripten_get_now();

   return true;
}
