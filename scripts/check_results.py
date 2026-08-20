#!/usr/bin/env python3
"""Compare actual JSON outputs with independent expected JSON files."""

from __future__ import annotations

import json
import sys
from pathlib import Path


def load_json(path: Path) -> object:
    with path.open("r", encoding="utf-8") as handle:
        return json.load(handle)


def main() -> int:
    if len(sys.argv) < 3 or (len(sys.argv) - 1) % 2 != 0:
        print("usage: check_results.py EXPECTED ACTUAL [EXPECTED ACTUAL ...]", file=sys.stderr)
        return 2

    failures = 0
    pairs = list(zip(sys.argv[1::2], sys.argv[2::2]))
    for expected_name, actual_name in pairs:
        expected_path = Path(expected_name)
        actual_path = Path(actual_name)
        expected = load_json(expected_path)
        actual = load_json(actual_path)
        if expected != actual:
            failures += 1
            print(f"FAIL: {actual_path.name}")
            print("Expected:")
            print(json.dumps(expected, indent=2, sort_keys=True))
            print("Actual:")
            print(json.dumps(actual, indent=2, sort_keys=True))
        else:
            print(f"PASS: {actual_path.name}")

    if failures:
        print(f"{failures} of {len(pairs)} JSON comparisons failed.", file=sys.stderr)
        return 1
    print(f"All {len(pairs)} JSON comparisons passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
