CXX ?= c++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic

TARGET := bin/cache_sim
SOURCE := src/main.cpp

.PHONY: all test clean

all: $(TARGET)

$(TARGET): $(SOURCE)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(SOURCE) -o $(TARGET)

test:
	bash scripts/run_tests.sh

clean:
	$(RM) -r bin results
