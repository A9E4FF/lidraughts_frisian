#!/usr/bin/env python3
"""Cross-check the endgame databases against rún's own search (the native engine/run/scan over the Hub protocol).

For random positions of each piece count (egdb sample), rún searches to a fixed depth with no database.  A search
score above +80 (rún's "win in p plies" is 100 - p/100) or below -80 is a proven result; it must agree with the
database: same winner, and a distance no shorter than the database's (the database is exact, the search may find a
slower win).  Any proven result that contradicts the database fails the check; positions the search does not solve
at that depth are counted but not failed.

    python3 egdb/search_check.py [DIR] [COUNT_PER_PIECE_COUNT] [DEPTH] [MAX_PIECES]   (from engine/run)
    defaults: egdb/data 200 20 4
"""

import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


class Engine:
    def __init__(self, variant):
        self.p = subprocess.Popen(["./scan", "hub"], cwd=ROOT, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  text=True, bufsize=1)
        self.send("hub")
        self.wait("wait")
        self.send("set-param name=variant value=%s" % variant)
        self.send("init")
        self.wait("ready")

    def send(self, line):
        self.p.stdin.write(line + "\n")
        self.p.stdin.flush()

    def wait(self, word):
        lines = []
        while True:
            line = self.p.stdout.readline()
            if not line:
                raise RuntimeError("engine stopped")
            lines.append(line.strip())
            if line.split()[0] == word:
                return lines

    def search(self, hub_pos, depth):
        self.send("new-game")
        self.send("pos pos=%s" % hub_pos)
        self.send("level depth=%d" % depth)
        self.send("go analyze")
        score = None
        for line in self.wait("done"):
            for tok in line.split():
                if tok.startswith("score="):
                    score = float(tok[6:])
        return score

    def close(self):
        self.p.stdin.close()  # the engine quits when its input ends
        try:
            self.p.wait(timeout=10)
        except subprocess.TimeoutExpired:
            self.p.kill()


def main(argv):
    data = argv[1] if len(argv) > 1 else os.path.join(HERE, "data")
    count = int(argv[2]) if len(argv) > 2 else 200
    depth = int(argv[3]) if len(argv) > 3 else 20
    max_pieces = int(argv[4]) if len(argv) > 4 else 4
    variant = "frisian8"

    eng = Engine(variant)
    fail = 0
    for pieces in range(2, max_pieces + 1):
        out = subprocess.run([os.path.join(HERE, "egdb"), "sample", variant, data, str(pieces), str(count), str(pieces)],
                             check=True, capture_output=True, text=True).stdout
        stats = {"agree": 0, "exact": 0, "unsolved": 0, "draw_ok": 0}
        for line in out.splitlines():
            hub_pos, fen, res, dist = line.split("\t")
            dist = int(dist)
            score = eng.search(hub_pos, depth)
            if score is None:
                print("FAIL  %s: no score" % fen)
                fail += 1
                continue
            proven = None
            if score > 80:
                proven = ("win", round((100 - score) * 100))
            elif score < -80:
                proven = ("loss", round((100 + score) * 100))
            if proven is None:
                if res == "draw":
                    stats["draw_ok"] += 1
                else:
                    stats["unsolved"] += 1
                continue
            if proven[0] != res or proven[1] < dist:
                print("FAIL  %s: database %s in %d, rún %s in %d (score %.2f)" % (fen, res, dist, proven[0], proven[1], score))
                fail += 1
                continue
            stats["agree"] += 1
            if proven[1] == dist:
                stats["exact"] += 1
        print("%d pieces: %d positions; rún proves %d results, all agree (%d with the same distance); "
              "%d draws not contradicted; %d wins/losses beyond the search" %
              (pieces, count, stats["agree"], stats["exact"], stats["draw_ok"], stats["unsolved"]))
    eng.close()
    print("search cross-check %s" % ("FAILED" if fail else "passed"))
    return 1 if fail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
