# Tools for the unified Frisian engine.  Build with `make -C tools` and run them from the engine folder.
#
#   perft       move-generation counts and random-game walks (check_walk.py replays them in rules/)
#   parity      rules driver for the site's parity check (modules/draughtsjs/src/test-js/rules-parity.js)
#   difftest    engine rules against an independent array implementation (Frisian 10 x 10)
#   bookdump    balanced start positions from the 10 x 10 book
#   datagen     self-play data for training the 10 x 10 net (nnet10)
#   trainer     trains the 10 x 10 net
#   match72     matches for the 12 x 12 net (nnet12)

SRC = ../src
ENGINE = $(filter-out $(SRC)/main.cpp $(SRC)/bb_base.cpp $(SRC)/bb_comp.cpp $(SRC)/bb_index.cpp, $(wildcard $(SRC)/*.cpp))
CXXF = -std=c++14 -fno-rtti -O2 -mpopcnt -mbmi2 -pthread -I$(SRC)

all: perft parity difftest bookdump datagen trainer match72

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

clean:
	rm -f perft parity difftest bookdump datagen match72 trainer
