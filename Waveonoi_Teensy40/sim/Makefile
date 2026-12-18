# Desktop tools for the wall:
#   make -C sim            build ./sim/sim (simulator) and ./sim/synth (piano sound)
CXX ?= g++
CXXFLAGS ?= -O2 -g -std=c++17 -Wall -Wextra -Wno-unused-parameter
ENGINE := $(wildcard ../src/engine/*.cpp ../src/engine/instruments/*.cpp ../src/engine/acts/*.cpp)
SRC := sim.cpp Smf.cpp $(ENGINE)
HDR := $(wildcard ../src/engine/*.h ../src/engine/instruments/*.h ../src/engine/acts/*.h ../src/*.h *.h)

all: sim synth

sim: $(SRC) $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ $(SRC)

synth: synth.cpp Smf.cpp Smf.h
	$(CXX) $(CXXFLAGS) -O3 -o $@ synth.cpp Smf.cpp

clean:
	rm -f sim synth

.PHONY: all clean
