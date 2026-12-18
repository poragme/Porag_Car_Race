CXX ?= g++
CXXFLAGS ?= -O2 -std=c++17 -Wall
porag-car-race: src/main.cpp
	$(CXX) $(CXXFLAGS) -o $@ src/main.cpp $(shell pkg-config --cflags --libs sdl2) -lGL -lm
clean:
	rm -f porag-car-race
