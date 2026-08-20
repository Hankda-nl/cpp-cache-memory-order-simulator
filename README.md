# C++ Cache Simulator and Test Automation

I built this small project to practise C++ and to automate repeatable tests with
Python and Bash. The program reads a text file of memory-access operations and
simulates a direct-mapped cache.

For each trace, it reports the number of cache hits, misses, evictions, and memory
reads or writes. It supports write-back and write-through policies.

## How it works

For every memory address, the C++ program calculates:

```text
block = address / line_size
index = block % line_count
tag   = block / line_count
```

If the selected cache line already contains the same tag, the access is a hit.
Otherwise, it is a miss and the old line may be evicted.

The default configuration is a 64-byte cache with four 16-byte lines. The values
can also be changed from the command line.

## Build and run

Requirements: a C++17 compiler, Python 3, Bash, and Make.

```bash
make
python3 scripts/generate_traces.py
./bin/cache_sim tests/cache_trace.txt --write-policy write-back
./bin/cache_sim tests/cache_trace.txt --write-policy write-through
```

Example output:

```text
policy=write-back
accesses=24
hits=11
misses=13
evictions=9
memory_writes=4
```

## Automated tests

The Python scripts generate fixed input traces and check selected fields in the
program output. The Bash script compiles the C++ program, runs the test cases, and
stops if an output does not match the expected value.

```bash
make test
```

The tests cover:

- write-back and write-through behavior;
- a hit within the same cache line;
- a conflict eviction at the same cache index; and
- rejection of an invalid trace operation.

## Project structure

```text
src/main.cpp               C++ cache simulator and trace parser
scripts/generate_traces.py Python test-data generation
scripts/check_output.py    Python output checker
scripts/run_tests.sh       Bash build-and-test workflow
tests/                     Small generated memory traces
Makefile                   Build and test commands
```

This is a learning project for software simulation and scripting. It does not
implement RTL or production GPU verification.
