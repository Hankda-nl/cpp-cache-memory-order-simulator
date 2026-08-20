#!/usr/bin/env python3
"""Check selected key=value fields from one simulator output file."""

import sys
from pathlib import Path


def read_output(path: Path) -> dict[str, str]:
    values: dict[str, str] = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if "=" not in line:
            continue
        key, value = line.split("=", 1)
        values[key.strip()] = value.strip()
    return values


def main() -> int:
    if len(sys.argv) < 3:
        print("usage: check_output.py OUTPUT KEY=VALUE [KEY=VALUE ...]", file=sys.stderr)
        return 2

    output_path = Path(sys.argv[1])
    actual = read_output(output_path)
    failures: list[str] = []

    for expected_item in sys.argv[2:]:
        if "=" not in expected_item:
            print(f"invalid expectation: {expected_item}", file=sys.stderr)
            return 2
        key, expected = expected_item.split("=", 1)
        observed = actual.get(key)
        if observed != expected:
            failures.append(f"{key}: expected {expected}, observed {observed}")

    if failures:
        print(f"FAIL: {output_path.name}")
        for failure in failures:
            print(f"  {failure}")
        return 1

    print(f"PASS: {output_path.name}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
