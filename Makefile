CXX ?= clang++
CXXFLAGS ?= -std=c++17 -O3 -Wall -Wextra -Isrc
LDFLAGS ?= -lz

CORE_SRCS = src/textures.cpp src/maps.cpp src/game.cpp src/renderer3d.cpp src/terminal.cpp src/display.cpp
TARGET = doomterm
TEST_BIN = build/test_doomterm

.PHONY: all clean test bench run run-kitty run-ansi run-quad

all: $(TARGET)

$(TARGET): src/main.cpp $(CORE_SRCS) src/*.hpp
	$(CXX) $(CXXFLAGS) src/main.cpp $(CORE_SRCS) -o $(TARGET) $(LDFLAGS)

test: $(CORE_SRCS) tests/test_doomterm.cpp src/*.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) tests/test_doomterm.cpp $(CORE_SRCS) -o $(TEST_BIN) $(LDFLAGS)
	./$(TEST_BIN)

bench: $(TARGET)
	./$(TARGET) --benchmark

run: $(TARGET)
	./$(TARGET)

run-kitty: $(TARGET)
	./$(TARGET) --renderer=kitty

run-ansi: $(TARGET)
	./$(TARGET) --renderer=ansi

run-quad: $(TARGET)
	./$(TARGET) --renderer=quad

clean:
	rm -rf $(TARGET) build
