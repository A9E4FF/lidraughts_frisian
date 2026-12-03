# Endgame database tool for the vendored rún engine (lidraughts_frisian).  `make` builds ./egdb.
# It links rún's position and move generation code unchanged (src/, without main.cpp and the 10x10 bitbase files).

SRC = ../src
ENGINE = $(filter-out $(SRC)/main.cpp $(SRC)/bb_base.cpp $(SRC)/bb_comp.cpp $(SRC)/bb_index.cpp, $(wildcard $(SRC)/*.cpp))
CXXFLAGS = -std=c++14 -fno-rtti -O2 -mpopcnt -mbmi2 -pthread -fopenmp -I$(SRC)
# `make DEBUG=1` keeps rún's asserts on
ifndef DEBUG
CXXFLAGS += -DNDEBUG
endif

egdb: main.cpp egdb.cpp egdb.hpp $(ENGINE)
	g++ $(CXXFLAGS) -o $@ main.cpp egdb.cpp $(ENGINE)

clean:
	$(RM) egdb
