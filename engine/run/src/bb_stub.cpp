// Endgame bitbases: not available for the 72-square port (they are built for 10x10).
// bb-size must stay 0 in scan.ini; these stubs only keep the callers compiling.

#include "bb_base.hpp"
#include "bb_comp.hpp"
#include "bb_index.hpp"
#include "pos.hpp"

namespace bb {

void init () {}
void index_init () {}
void comp_init () {}

bool pos_is_load   (const Pos &) { return false; }
bool pos_is_search (const Pos &, int) { return false; }

int probe     (const Pos &) { return Unknown; }
int probe_raw (const Pos &) { return Unknown; }

int value_update (int node, int) { return node; }
int value_age (int val) { return val; }
int value_max (int v0, int v1) { return v0 > v1 ? v0 : v1; }

int value_nega      (int val, Side) { return val; }
int value_from_nega (int val) { return val; }

std::string value_to_string (int) { return "unknown"; }

} // namespace bb
