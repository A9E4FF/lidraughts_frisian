# Tools for the unified Frisian engine.  Build with `make -C tools` and run them from the engine folder.
#
#   perft       move-generation counts and random-game walks (check_walk.py replays them in rules/)
#   parity      rules driver for the site's parity check (modules/draughtsjs/src/test-js/rules-parity.js)
#   difftest    engine rules against an independent array implementation (Frisian 10 x 10)
#   bookdump    balanced start positions from the 10 x 10 book
#   datagen     self-play data for training the nets (--variant frisian8, frisian10 or maleys10)
#   trainer     trains the 10 x 10 nets (nnet10: Frisian and Maleys)
#   trainer8    trains the 8 x 8 net (nnet8)
#   match72     matches for the 12 x 12 net (nnet12)

SRC = ../src
ENGINE = $(filter-out $(SRC)/main.cpp $(SRC)/bb_base.cpp $(SRC)/bb_comp.cpp $(SRC)/bb_index.cpp, $(wildcard $(SRC)/*.cpp))
CXXF = -std=c++14 -fno-rtti -O2 -mpopcnt -mbmi2 -pthread -I$(SRC)

all: perft parity difftest bookdump datagen trainer trainer8 match72 check_nnet8 check_blockade match8 match10

perft: perft.cpp $(ENGINE)
	g++ $(CXXF) -o $@ $^
parity: parity.cpp $(ENGINE)
	g++ $(CXXF) -o $@ $^
difftest: difftest.cpp $(ENGINE)
	g++ $(CXXF) -o $@ $^
bookdump: bookdump.cpp $(ENGINE)
	g++ $(CXXF) -o $@ $^
datagen: datagen.cpp $(ENGINE)
	g++ $(CXXF) -o $@ $^
# match72 has its own evaluation (both nets, for matches): it replaces src/eval.cpp
match72: match72.cpp $(filter-out $(SRC)/eval.cpp,$(ENGINE))
	g++ $(CXXF) -o $@ $^
trainer: trainer.cpp $(SRC)/nnet10.cpp
	g++ -std=c++14 -O3 -pthread -I$(SRC) -o $@ $^
trainer8: trainer.cpp $(SRC)/nnet8.cpp
	g++ -std=c++14 -O3 -pthread -I$(SRC) -DNN_HEADER='"nnet8.hpp"' -DNN_NAME=nn8 -o $@ $^

clean:
	rm -f perft parity difftest bookdump datagen match72 trainer trainer8 check_nnet8 check_blockade match8 match10

# 8 x 8 feature checks (window indices against a direct computation; colour-swap symmetry)
check_nnet8: check_nnet8.cpp $(ENGINE) $(SRC)/nnet8.cpp
	g++ $(CXXF) -o $@ $^

# self-blockade prover against an exhaustive search (Maleys)
check_blockade: check_blockade.cpp $(ENGINE)
	g++ $(CXXF) -o $@ $^

# 8 x 8 strength check: two evaluations play each other (adapted from match72)
match8: match8.cpp $(filter-out $(SRC)/eval.cpp,$(ENGINE))
	g++ $(CXXF) -o $@ $^

# 10 x 10 strength check (Frisian or Maleys), two evaluations play each other
match10: match10.cpp $(filter-out $(SRC)/eval.cpp,$(ENGINE))
	g++ $(CXXF) -o $@ $^

# 10 x 10 strength check (Frisian or Maleys), two evaluations play each other
match10: match10.cpp $(filter-out $(SRC)/eval.cpp,$(ENGINE))
	g++ $(CXXF) -o $@ $^
