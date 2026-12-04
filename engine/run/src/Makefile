# Unified Frisian draughts engine: 8x8, 10x10 and 12x12 (variant chosen in scan.ini)
#
#   make            builds ../scan
#   make -C ../tools  builds the test and training tools (run them from the engine folder)

EXE = scan

OBJS = bb_stub.o bit.o blockade.o book.o common.o dxp.o eval.o mobility.o nnet8.o nnet10.o nnet12.o \
       fen.o game.o gen.o gen_malays.o hash.o hub.o libmy.o list.o main.o move.o pos.o \
       score.o search.o socket.o sort.o terms.o thread.o tt.o util.o var.o

all: $(EXE)

clean:
	$(RM) $(OBJS) .depend

CXX      = g++ # or clang++
CXXFLAGS = -pthread
LDFLAGS  = -pthread

CXXFLAGS += -std=c++14 -fno-rtti

# optimisation (-mbmi2 for the _pext_u64 window extraction; remove it on CPUs without BMI2)
CXXFLAGS += -O2 -mpopcnt -mbmi2
LDFLAGS  += -O2

CXXFLAGS += -flto
LDFLAGS  += -flto

CXXFLAGS += -DNDEBUG

$(EXE): $(OBJS)
	$(CXX) $(LDFLAGS) -o ../$@ $(OBJS) $(LIBS)

.depend:
	$(CXX) $(CXXFLAGS) -MM $(OBJS:.o=.cpp) > $@

include .depend
