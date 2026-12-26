CXX ?= c++
CXXFLAGS ?= -O2
PYTHON ?= python3
BUILD ?= build
COMPILE = $(CXX) $(CPPFLAGS) -Iinclude $(CXXFLAGS) -std=c++17 -Wall -Wextra -Wpedantic -MMD -MP
CORE = $(BUILD)/cache.o $(BUILD)/matrix.o $(BUILD)/trace.o
CLI = $(BUILD)/cachelens
TEST = $(BUILD)/tests

.PHONY: all unit test experiment verify report clean
all: $(CLI)

$(BUILD):
	mkdir -p $@

$(BUILD)/%.o: src/%.cpp | $(BUILD)
	$(COMPILE) -c $< -o $@

$(BUILD)/tests.o: tests/tests.cpp | $(BUILD)
	$(COMPILE) -c $< -o $@

$(CLI): $(CORE) $(BUILD)/main.o
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(TEST): $(CORE) $(BUILD)/tests.o
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@

unit: $(TEST)
	$(TEST)

test: $(CLI) unit
	$(PYTHON) tests/cli_test.py $(CLI)

experiment: $(CLI)
	$(PYTHON) tools/study.py $(CLI) results

verify: test
	$(PYTHON) tools/study.py $(CLI) $(BUILD)/reproduced
	cmp results/sweep.csv $(BUILD)/reproduced/sweep.csv
	cmp results/first_column.csv $(BUILD)/reproduced/first_column.csv
	cmp results/blocked.csv $(BUILD)/reproduced/blocked.csv
	cmp results/miss_rates.svg $(BUILD)/reproduced/miss_rates.svg

report: experiment
	$(PYTHON) tools/report.py results output/pdf/CacheLens.pdf

DEPS = $(CORE:.o=.d) $(BUILD)/main.d $(BUILD)/tests.d
clean:
	$(RM) $(CORE) $(BUILD)/main.o $(BUILD)/tests.o $(DEPS) $(CLI) $(TEST)

-include $(DEPS)
