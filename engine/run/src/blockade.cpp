// Proof-number search for forced Maleys wins (self-blockade and capture of all opposing pieces).  See blockade.hpp.
//
// Classic proof-number search over an AND/OR tree.  Entries hold a proof number pn (the effort to prove a win
// for the attacker) and a disproof number dn.  Leaves are expanded at the most proving node, and the numbers
// are backed up:  OR (attacker to move): pn = min, dn = sum;  AND (opponent to move): pn = sum, dn = min.
//
// Decided entries: pn == 0 (a proven win for the attacker) or dn == 0 (no win within the depth limit, a
// loss, or a repetition).  Their pn is Inf when dn == 0 and vice versa, so the selection never enters them.
// The tree is not a transposition table: positions reached twice are searched twice.

#include <algorithm>
#include <deque>
#include <vector>

#include "blockade.hpp"
#include "gen.hpp"
#include "list.hpp"
#include "pos.hpp"

namespace blockade {

namespace {

const uint64_t Inf = uint64_t(1) << 30;

struct Entry {
   int      node;        // index into the node store
   int      parent;      // index of the parent entry, -1 for the root
   int      first;       // first child entry (children are added together), valid when expanded
   int      count;       // number of children
   uint64_t pn, dn;      // proof and disproof numbers
   Move     move;        // move from the parent
   int      ply;         // plies from the root
   int      key;         // ordering of the children of an attacker node: fewer replies first
   bool     expanded;
   bool     or_node;     // the attacker is to move
};

// +1 if the attacker wins, -1 if it loses or the game is a draw by repetition, 0 if the game goes on.
// A side that has no legal move wins if it still has pieces (Maleys), and loses otherwise.
int outcome (const Node & n, Side att) {

   if (n.is_draw(3)) return -1;

   if (!pos::is_end(n)) return 0;

   const Pos & p = n;
   Side t = p.turn();

   bool to_move_wins = p.side(t) != 0;
   bool att_to_move  = (t == att);

   return (att_to_move == to_move_wins) ? +1 : -1;
}

class Search {

private:

   std::deque<Node>  m_nodes;    // stable addresses: Node keeps a pointer to its parent
   std::vector<Entry> m_entries;
   Side    m_att;
   int     m_max_plies;
   int64_t m_max_nodes;
   bool    m_budget {false};

public:

   Search (const Node & root, int max_plies, int64_t max_nodes) : m_max_plies(max_plies), m_max_nodes(max_nodes) {

      const Pos & p = root;
      m_att = p.turn();

      m_nodes.push_back(root);

      Entry e;
      e.node = 0; e.parent = -1; e.first = -1; e.count = 0;
      e.pn = e.dn = 1;
      e.move = move::None; e.ply = 0; e.key = 0; e.expanded = false; e.or_node = true;
      init(e);
      m_entries.push_back(e);
   }

   Result run () {

      Result r;

      std::vector<int> path;

      while (m_entries[0].pn != 0 && m_entries[0].dn != 0) {

         if (int64_t(m_entries.size()) >= m_max_nodes) { m_budget = true; break; }

         // select: from the root, the most proving child at each step, down to an unexpanded entry

         path.clear();
         int idx = 0;
         path.push_back(idx);

         while (m_entries[idx].expanded) {

            const Entry & e = m_entries[idx];
            int best = e.first;

            for (int k = e.first + 1; k < e.first + e.count; k++) {
               const Entry & c = m_entries[k];
               const Entry & b = m_entries[best];
               if (e.or_node ? (c.pn < b.pn) : (c.dn < b.dn)) best = k;
            }

            idx = best;
            path.push_back(idx);
         }

         if (!expand(idx)) break;

         for (int i = int(path.size()) - 1; i >= 0; i--) update(path[i]);
      }

      r.budget = m_budget && m_entries[0].pn != 0 && m_entries[0].dn != 0;
      r.nodes  = int64_t(m_entries.size());

      if (m_entries[0].pn == 0) {
         const Entry & root = m_entries[0];
         r.found = true;
         for (int k = root.first; k < root.first + root.count; k++) {
            if (m_entries[k].pn == 0) { r.move = m_entries[k].move; break; }
         }
      }

      return r;
   }

private:

   // the numbers of a new entry: decided by the rules or the depth limit, else unknown
   void init (Entry & e) const {

      int o = outcome(m_nodes[e.node], m_att);

      if (o > 0) {
         e.pn = 0; e.dn = Inf;
      } else if (o < 0 || e.ply >= m_max_plies) {
         e.pn = Inf; e.dn = 0;
      } else {
         e.pn = 1; e.dn = 1;
      }
   }

   // expand an unknown leaf; false when the node budget would be exceeded
   bool expand (int idx) {

      List list;
      Entry e = m_entries[idx];
      gen_moves(list, m_nodes[e.node]);

      if (list.size() == 0) { // cannot happen for an undecided node (is_end says the side can move); decide it anyway
         m_entries[idx].pn = Inf;
         m_entries[idx].dn = 0;
         return true;
      }

      if (int64_t(m_entries.size()) + int64_t(list.size()) > m_max_nodes) { m_budget = true; return false; }

      int first = int(m_entries.size());

      for (Move mv : list) {

         m_nodes.push_back(m_nodes[e.node].succ(mv));

         Entry c;
         c.node = int(m_nodes.size()) - 1;
         c.parent = idx;
         c.first = -1; c.count = 0;
         c.move = mv;
         c.ply = e.ply + 1;
         c.key = 0;
         c.expanded = false;
         c.or_node = !e.or_node;
         init(c);

         // attacker's moves: try first the ones that leave the opponent fewest replies
         if (e.or_node && c.pn > 0 && c.dn > 0) {
            List replies;
            gen_moves(replies, m_nodes[c.node]);
            c.key = replies.size();
         }

         m_entries.push_back(c);
      }

      if (e.or_node) {
         std::stable_sort(m_entries.begin() + first, m_entries.end(),
                          [](const Entry & a, const Entry & b) { return a.key < b.key; });
      }

      m_entries[idx].first = first;
      m_entries[idx].count = int(list.size());
      m_entries[idx].expanded = true;

      for (int k = first; k < int(m_entries.size()); k++) m_entries[k].parent = idx;

      return true;
   }

   // back up the numbers of an expanded entry from its children
   void update (int idx) {

      Entry & e = m_entries[idx];
      if (!e.expanded) return;

      uint64_t pn, dn;

      if (e.or_node) {
         pn = Inf; dn = 0;
         for (int k = e.first; k < e.first + e.count; k++) {
            pn = std::min(pn, m_entries[k].pn);
            dn = std::min(Inf, dn + m_entries[k].dn);
         }
      } else {
         pn = 0; dn = Inf;
         for (int k = e.first; k < e.first + e.count; k++) {
            pn = std::min(Inf, pn + m_entries[k].pn);
            dn = std::min(dn, m_entries[k].dn);
         }
      }

      e.pn = pn;
      e.dn = dn;
   }
};

} // namespace

Result find_win (const Node & root, int max_plies, int64_t max_nodes) {
   Search s(root, max_plies, max_nodes);
   return s.run();
}

} // namespace blockade
