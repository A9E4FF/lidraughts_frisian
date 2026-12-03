# 72-square port: checks

perft against the reference (from the start position, depths 1 to 6):

    g++ -std=c++14 -O2 -mpopcnt -mbmi2 -pthread -I../src -o perft72 tools/perft72.cpp $(ls ../src/*.cpp | grep -v 'bb_base\|bb_comp\|bb_index\|/book.cpp\|nnet\|main.cpp')
    ./perft72 6        # N=12 depth 6 nodes 372511

random games, replayed move by move in the Python reference (run from scan72/):

    ./perft72 walk 400 7 walk72.txt
    python3 tools/check_walk.py walk72.txt
    # games 400 plies 48023 mismatches 0
