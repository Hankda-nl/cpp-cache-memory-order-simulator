CXX ?= c++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror
LDFLAGS ?=

TARGET := bin/memory_model_sim
SANITIZER_TARGET := bin/memory_model_sim_san
SOURCE := src/main.cpp
SANITIZER_FLAGS := -std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror \
	-fsanitize=address,undefined -fno-omit-frame-pointer

.PHONY: all regression sanitizer sanitizer-regression clean

all: $(TARGET)

$(TARGET): $(SOURCE)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(SOURCE) $(LDFLAGS) -o $(TARGET)

regression: $(TARGET)
	bash scripts/run_regression.sh

sanitizer: $(SANITIZER_TARGET)

$(SANITIZER_TARGET): $(SOURCE)
	@mkdir -p $(dir $@)
	$(CXX) $(SANITIZER_FLAGS) $(SOURCE) $(LDFLAGS) -o $(SANITIZER_TARGET)

sanitizer-regression: $(SANITIZER_TARGET)
	ASAN_OPTIONS=detect_leaks=0 SIM_BINARY=./$(SANITIZER_TARGET) \
		REGRESSION_LABEL="AddressSanitizer/UBSan" \
		REGRESSION_SUMMARY_FILE=results/sanitizer_regression_summary.txt \
		bash scripts/run_regression.sh

clean:
	$(RM) -r bin results
