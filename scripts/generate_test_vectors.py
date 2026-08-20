#!/usr/bin/env python3
"""Generate deterministic traces and independent expected results."""

from __future__ import annotations

import json
from collections import deque
from dataclasses import dataclass
from pathlib import Path
from typing import Deque, Iterable


ROOT = Path(__file__).resolve().parents[1]
TRACE_DIR = ROOT / "tests" / "traces"
EXPECTED_DIR = ROOT / "tests" / "expected"

TRACE: list[tuple[str, int, int | None]] = [
    ("R", 0x0000, None),
    ("R", 0x0004, None),
    ("W", 0x0008, 11),
    ("R", 0x0010, None),
    ("W", 0x0014, 22),
    ("R", 0x0020, None),
    ("R", 0x0030, None),
    ("R", 0x0040, None),
    ("R", 0x0044, None),
    ("W", 0x0048, 33),
    ("R", 0x0000, None),
    ("R", 0x0010, None),
    ("R", 0x0050, None),
    ("W", 0x0054, 44),
    ("R", 0x0060, None),
    ("R", 0x0070, None),
    ("W", 0x0080, 55),
    ("R", 0x0084, None),
    ("W", 0x0090, 66),
    ("R", 0x0094, None),
    ("R", 0x0020, None),
    ("R", 0x0024, None),
    ("W", 0x0030, 77),
    ("R", 0x0034, None),
]


def write_json(path: Path, payload: object) -> None:
    path.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")


def simulate_cache(write_policy: str) -> dict[str, object]:
    capacity = 64
    line_size = 16
    line_count = capacity // line_size
    lines = [{"valid": False, "dirty": False, "tag": 0} for _ in range(line_count)]
    stats = {
        "accesses": 0,
        "reads": 0,
        "writes": 0,
        "hits": 0,
        "misses": 0,
        "evictions": 0,
        "dirty_evictions": 0,
        "memory_reads": 0,
        "memory_writes": 0,
    }

    for operation, address, _value in TRACE:
        stats["accesses"] += 1
        stats["reads" if operation == "R" else "writes"] += 1
        block = address // line_size
        index = block % line_count
        tag = block // line_count
        line = lines[index]

        if line["valid"] and line["tag"] == tag:
            stats["hits"] += 1
        else:
            stats["misses"] += 1
            stats["memory_reads"] += 1
            if line["valid"]:
                stats["evictions"] += 1
                if write_policy == "write-back" and line["dirty"]:
                    stats["dirty_evictions"] += 1
                    stats["memory_writes"] += 1
            line.update(valid=True, dirty=False, tag=tag)

        if operation == "W":
            if write_policy == "write-back":
                line["dirty"] = True
            else:
                line["dirty"] = False
                stats["memory_writes"] += 1

    stats["hit_rate"] = round(stats["hits"] / stats["accesses"], 6)
    # Match the public JSON key order; equality checks are structural.
    ordered_stats = {
        key: stats[key]
        for key in (
            "accesses",
            "reads",
            "writes",
            "hits",
            "misses",
            "hit_rate",
            "evictions",
            "dirty_evictions",
            "memory_reads",
            "memory_writes",
        )
    }
    ordered_stats["dirty_lines_at_end"] = sum(
        1 for line in lines if line["valid"] and line["dirty"]
    )
    return {
        "schema_version": 1,
        "tool_version": "1.0.0",
        "mode": "cache",
        "configuration": {
            "mapping": "direct-mapped",
            "capacity_bytes": capacity,
            "line_size_bytes": line_size,
            "line_count": line_count,
            "write_policy": write_policy,
            "write_allocate": True,
            "fault_injection": "none",
        },
        "stats": ordered_stats,
    }


@dataclass(frozen=True)
class State:
    pc0: int = 0
    pc1: int = 0
    x: int = 0
    y: int = 0
    r0: int | None = None
    r1: int | None = None
    buffer0: tuple[tuple[str, int], ...] = ()
    buffer1: tuple[tuple[str, int], ...] = ()


def read_with_forwarding(state: State, thread: int, variable: str) -> int:
    buffer = state.buffer0 if thread == 0 else state.buffer1
    for buffered_variable, value in reversed(buffer):
        if buffered_variable == variable:
            return value
    return state.x if variable == "x" else state.y


def successors(state: State, model: str) -> Iterable[State]:
    values = state.__dict__
    if state.pc0 == 0:
        update = {"pc0": 1}
        update["x" if model == "sc" else "buffer0"] = (
            1 if model == "sc" else state.buffer0 + (("x", 1),)
        )
        yield State(**(values | update))
    elif state.pc0 == 1:
        value = state.y if model == "sc" else read_with_forwarding(state, 0, "y")
        yield State(**(values | {"pc0": 2, "r0": value}))

    if state.pc1 == 0:
        update = {"pc1": 1}
        update["y" if model == "sc" else "buffer1"] = (
            1 if model == "sc" else state.buffer1 + (("y", 1),)
        )
        yield State(**(values | update))
    elif state.pc1 == 1:
        value = state.x if model == "sc" else read_with_forwarding(state, 1, "x")
        yield State(**(values | {"pc1": 2, "r1": value}))

    if model == "tso":
        if state.buffer0:
            variable, value = state.buffer0[0]
            yield State(
                **(
                    values
                    | {
                        variable: value,
                        "buffer0": state.buffer0[1:],
                    }
                )
            )
        if state.buffer1:
            variable, value = state.buffer1[0]
            yield State(
                **(
                    values
                    | {
                        variable: value,
                        "buffer1": state.buffer1[1:],
                    }
                )
            )


def explore_litmus(model: str) -> dict[str, object]:
    worklist: Deque[State] = deque([State()])
    visited: set[State] = set()
    outcomes: set[tuple[int, int]] = set()
    while worklist:
        state = worklist.pop()
        if state in visited:
            continue
        visited.add(state)
        finished = (
            state.pc0 == 2
            and state.pc1 == 2
            and not state.buffer0
            and not state.buffer1
        )
        if finished:
            assert state.r0 is not None and state.r1 is not None
            outcomes.add((state.r0, state.r1))
        else:
            worklist.extend(successors(state, model))

    sorted_outcomes = sorted(outcomes)
    return {
        "schema_version": 1,
        "tool_version": "1.0.0",
        "mode": "litmus",
        "litmus_test": "store-buffering",
        "model": "sc" if model == "sc" else "tso-like",
        "states_explored": len(visited),
        "unique_outcomes": len(sorted_outcomes),
        "contains_r0_0_r1_0": (0, 0) in outcomes,
        "outcomes": [{"r0": r0, "r1": r1} for r0, r1 in sorted_outcomes],
    }


def main() -> None:
    TRACE_DIR.mkdir(parents=True, exist_ok=True)
    EXPECTED_DIR.mkdir(parents=True, exist_ok=True)

    trace_lines = [
        "# Deterministic 24-access cache trace.",
        "# Format: R <byte-address> | W <byte-address> <value>",
    ]
    for operation, address, value in TRACE:
        suffix = "" if value is None else f" {value}"
        trace_lines.append(f"{operation} 0x{address:04x}{suffix}")
    (TRACE_DIR / "cache_trace.txt").write_text(
        "\n".join(trace_lines) + "\n", encoding="utf-8"
    )
    (TRACE_DIR / "invalid_trace.txt").write_text(
        "# Used to verify input validation.\nX 0x0000\n", encoding="utf-8"
    )

    write_json(EXPECTED_DIR / "cache_write_back.json", simulate_cache("write-back"))
    write_json(
        EXPECTED_DIR / "cache_write_through.json", simulate_cache("write-through")
    )
    write_json(EXPECTED_DIR / "litmus_sc.json", explore_litmus("sc"))
    write_json(EXPECTED_DIR / "litmus_tso.json", explore_litmus("tso"))

    print("Generated 2 traces and 4 independent expected-result files.")


if __name__ == "__main__":
    main()
