#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$project_root"

python3 scripts/generate_traces.py
make
mkdir -p results

./bin/cache_sim tests/cache_trace.txt --write-policy write-back \
  > results/write_back.txt
python3 scripts/check_output.py results/write_back.txt \
  accesses=24 hits=11 misses=13 evictions=9 memory_writes=4

./bin/cache_sim tests/cache_trace.txt --write-policy write-through \
  > results/write_through.txt
python3 scripts/check_output.py results/write_through.txt \
  accesses=24 hits=11 misses=13 evictions=9 memory_writes=7

./bin/cache_sim tests/same_line_trace.txt > results/same_line.txt
python3 scripts/check_output.py results/same_line.txt hits=1 misses=1 evictions=0

./bin/cache_sim tests/conflict_trace.txt > results/conflict.txt
python3 scripts/check_output.py results/conflict.txt hits=0 misses=2 evictions=1

if ./bin/cache_sim tests/invalid_trace.txt > results/invalid.txt 2>&1; then
  echo "FAIL: invalid operation was accepted"
  exit 1
fi
grep -q "operation must be R or W" results/invalid.txt
echo "PASS: invalid operation was rejected"

echo "All 5 test cases passed."
