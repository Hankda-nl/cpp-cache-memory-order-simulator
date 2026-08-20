# C++ Cache and Memory-Ordering Simulator

A small, reproducible C++17 project for learning two computer-architecture ideas:

1. how a direct-mapped cache converts an address into a block, index, and tag; and
2. why a store buffer can permit an outcome that sequential consistency forbids.

The project intentionally stays at the educational software-model level and makes
no claim of production hardware-verification experience.

## What problem does it solve?

Cache and memory-ordering behavior is easy to describe informally but difficult to
debug without a repeatable model. This CLI accepts a deterministic memory trace,
reports cache hit/miss and eviction statistics, and explores every reachable state
of the classic two-thread Store Buffering litmus test.

An independent Python reference model generates the expected results. A Bash
regression then builds the C++ program with warnings treated as errors, runs both
cache policies and both memory models, compares all JSON outputs, and checks that a
malformed trace is rejected. It also injects a missing-dirty-writeback fault to prove
that the independent oracle catches a real result mismatch.

## Cache model

The default test uses a 64-byte, direct-mapped cache with four 16-byte lines.
Addresses are interpreted as byte addresses:

```text
block = address / line_size
index = block % line_count
tag   = block / line_count
```

The model supports two explicit write policies. Both use write allocation:

- **Write-back:** a write marks the cache line dirty; memory is updated when a dirty
  line is evicted.
- **Write-through:** every write updates memory immediately; cache lines do not
  become dirty.

The output includes accesses, reads, writes, hits, misses, hit rate, evictions,
dirty evictions, memory reads/writes, and dirty lines remaining at the end.

## Memory-ordering model

The built-in Store Buffering test starts with `x = y = 0`:

```text
Thread 0                 Thread 1
x = 1                    y = 1
r0 = y                   r1 = x
```

- Under **sequential consistency (SC)**, each operation appears in one global order
  while each thread's program order is preserved. The `(r0=0, r1=0)` outcome is
  forbidden.
- In the educational **TSO-like** model, each thread first places a store in a FIFO
  store buffer. A later load to a different address can read memory before that
  store is flushed, so `(0,0)` becomes reachable.

The TSO-like explorer illustrates one mechanism only; it is not a complete formal
specification of x86 TSO.

## Build and run

Requirements: a C++17 compiler, GNU Make, Python 3.9+, and Bash.

```bash
make
make regression
make sanitizer-regression
```

The build uses:

```text
-std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror
```

Run individual scenarios:

```bash
./bin/memory_model_sim cache \
  --trace tests/traces/cache_trace.txt \
  --capacity 64 \
  --line-size 16 \
  --write-policy write-back \
  --output results/cache_write_back.json

./bin/memory_model_sim litmus --model sc
./bin/memory_model_sim litmus --model tso
```

Trace format:

```text
# R <byte-address>
R 0x0000

# W <byte-address> <value>
W 0x0008 11
```

The current cache model uses the write value only for input validation because the
reported behavior depends on addresses and access types, not stored data.

## Reproducible regression

`make regression` performs seven checks:

1. strict C++17 compilation with `-Werror`;
2. write-back cache JSON versus the independent Python expectation;
3. write-through cache JSON versus the independent Python expectation;
4. SC Store Buffering outcome set versus the Python expectation;
5. TSO-like Store Buffering outcome set versus the Python expectation; and
6. malformed-trace rejection with a specific parser error; and
7. detection of an injected missing-dirty-writeback fault.

`make sanitizer-regression` repeats the seven checks with AddressSanitizer and
UndefinedBehaviorSanitizer enabled. Leak detection is disabled in this target so the
same command also works in restricted/ptrace-based CI containers.

Generated results are written to `results/`. The deterministic test trace contains
24 accesses designed to exercise hits, conflict misses, clean evictions, and dirty
evictions.

### Verified results

The checked-in test vectors produce these reproducible results:

| Scenario | Result |
| --- | --- |
| 64 B cache, 16 B lines, write-back | 24 accesses; 11 hits; 13 misses; 9 evictions; 4 dirty evictions |
| Same cache, write-through | same hit/miss pattern; 7 immediate memory writes; 0 dirty lines |
| SC Store Buffering | 13 reachable states; 3 outcomes; `(0,0)` forbidden |
| TSO-like Store Buffering | 34 reachable states; 4 outcomes; `(0,0)` reachable |
| Standard and sanitizer regressions | 7/7 checks passed in each run |

These are results from the supplied deterministic trace and litmus test, not
performance benchmarks.

## Project structure

```text
.
├── src/main.cpp                    # C++ CLI, cache model, state explorer
├── scripts/generate_test_vectors.py # trace + independent expected results
├── scripts/check_results.py         # structural JSON comparison
├── scripts/check_fault_detection.py # validates the injected-fault signature
├── scripts/run_regression.sh        # one-command regression
├── tests/traces/                     # valid and invalid input traces
├── tests/expected/                   # generated reference JSON
├── results/                          # actual outputs (generated)
├── Makefile
└── README.md
```

## Scope and limitations

- one cache level, direct mapping, byte addresses, and write allocation;
- no timing, replacement-policy comparison, or multicore cache hierarchy;
- a state-space explorer for one Store Buffering test, not a production memory-model
  checker;
- no claim beyond the software behaviors explicitly implemented and tested here.

These boundaries keep the project small enough to understand line by line while
still demonstrating C++ implementation, scripting, automated checking, debugging,
and fundamental computer-architecture reasoning.

## License

MIT
