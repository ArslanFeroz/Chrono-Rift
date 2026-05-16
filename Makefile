CXX      = g++
CXXFLAGS = -Wall -Wextra -std=c++17 -pthread

COMMON_LIBS = -lncurses -lrt
SFML_LIBS   = -lsfml-graphics -lsfml-window -lsfml-system

TARGETS = bin/arbiter bin/hip bin/asp

all: bin $(TARGETS)
	@echo Build complete.

bin:
	mkdir -p bin

bin/arbiter: arbiter/arbiter.cpp
	$(CXX) $(CXXFLAGS) arbiter/*.cpp -o $@ $(COMMON_LIBS) $(SFML_LIBS)

bin/hip: hip/hip.cpp
	$(CXX) $(CXXFLAGS) hip/*.cpp -o $@ $(COMMON_LIBS)

bin/asp: asp/asp.cpp
	$(CXX) $(CXXFLAGS) asp/*.cpp -o $@ $(COMMON_LIBS)

run: all
	@echo "Killing any previous instances..."
	-pkill -f "bin/arbiter" 2>/dev/null || true
	-pkill -f "bin/hip" 2>/dev/null || true
	-pkill -f "bin/asp" 2>/dev/null || true
	@sleep 0.2
	@echo "Starting Chrono Rift..."
	./bin/arbiter 240763 2

clean:
	rm -rf bin

.PHONY: all clean run
