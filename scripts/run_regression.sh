#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$project_root"

python3 scripts/generate_test_vectors.py
mkdir -p results
sim_binary="${SIM_BINARY:-./bin/memory_model_sim}"
regression_label="${REGRESSION_LABEL:-strict C++17}"
summary_file="${REGRESSION_SUMMARY_FILE:-results/regression_summary.txt}"

"$sim_binary" cache \
  --trace tests/traces/cache_trace.txt \
  --capacity 64 \
  --line-size 16 \
  --write-policy write-back \
  --output results/cache_write_back.json

"$sim_binary" cache \
  --trace tests/traces/cache_trace.txt \
  --capacity 64 \
  --line-size 16 \
  --write-policy write-through \
  --output results/cache_write_through.json

"$sim_binary" litmus --model sc --output results/litmus_sc.json
"$sim_binary" litmus --model tso --output results/litmus_tso.json

python3 scripts/check_results.py \
  tests/expected/cache_write_back.json results/cache_write_back.json \
  tests/expected/cache_write_through.json results/cache_write_through.json \
  tests/expected/litmus_sc.json results/litmus_sc.json \
  tests/expected/litmus_tso.json results/litmus_tso.json

negative_log="results/invalid_trace_stderr.txt"
if "$sim_binary" cache \
  --trace tests/traces/invalid_trace.txt \
  --output results/invalid_trace.json 2>"$negative_log"; then
  echo "FAIL: invalid trace was accepted" >&2
  exit 1
fi
if ! grep -q "operation must be R or W" "$negative_log"; then
  echo "FAIL: invalid-trace error message was not specific" >&2
  exit 1
fi
echo "PASS: malformed trace rejected with a specific error"

"$sim_binary" cache \
  --trace tests/traces/cache_trace.txt \
  --capacity 64 \
  --line-size 16 \
  --write-policy write-back \
  --fault-inject skip-dirty-writeback \
  --output results/cache_write_back_faulty.json
if python3 scripts/check_results.py \
  tests/expected/cache_write_back.json results/cache_write_back_faulty.json \
  >results/fault_comparison.txt 2>&1; then
  echo "FAIL: independent oracle did not detect the injected fault" >&2
  exit 1
fi
python3 scripts/check_fault_detection.py \
  tests/expected/cache_write_back.json results/cache_write_back_faulty.json

cat >"$summary_file" <<EOF
PASS: ${regression_label} build/run
PASS: write-back cache result matched independent Python expectation
PASS: write-through cache result matched independent Python expectation
PASS: SC Store Buffering outcome set matched independent Python expectation
PASS: TSO-like Store Buffering outcome set matched independent Python expectation
PASS: malformed trace was rejected with a specific parser error
PASS: independent oracle detected an injected missing-dirty-writeback fault
TOTAL: 7/7 checks passed
EOF

echo "Regression complete: 7/7 checks passed."
