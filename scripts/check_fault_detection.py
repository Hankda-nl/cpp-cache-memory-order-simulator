#!/usr/bin/env python3
"""Confirm that the deliberate dirty-writeback fault has the expected signature."""

from __future__ import annotations

import json
import sys
from pathlib import Path


def load(path: str) -> dict[str, object]:
    with Path(path).open("r", encoding="utf-8") as handle:
        return json.load(handle)


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: check_fault_detection.py EXPECTED FAULTY", file=sys.stderr)
        return 2
    expected = load(sys.argv[1])
    faulty = load(sys.argv[2])
    expected_config = expected["configuration"]
    faulty_config = faulty["configuration"]
    expected_stats = expected["stats"]
    faulty_stats = faulty["stats"]
    assert isinstance(expected_config, dict) and isinstance(faulty_config, dict)
    assert isinstance(expected_stats, dict) and isinstance(faulty_stats, dict)

    checks = [
        expected_config["fault_injection"] == "none",
        faulty_config["fault_injection"] == "skip-dirty-writeback",
        faulty_stats["dirty_evictions"] == expected_stats["dirty_evictions"],
        faulty_stats["memory_writes"] < expected_stats["memory_writes"],
        faulty_stats["accesses"] == expected_stats["accesses"],
    ]
    if not all(checks):
        print("FAIL: injected fault did not produce the expected signature", file=sys.stderr)
        return 1
    print(
        "PASS: regression detected the injected missing-dirty-writeback fault "
        f"({expected_stats['memory_writes']} expected vs "
        f"{faulty_stats['memory_writes']} observed memory writes)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
