#!/usr/bin/env python3
"""Create the small, repeatable input traces used by the test script."""

from pathlib import Path


TRACE_DIR = Path(__file__).resolve().parents[1] / "tests"


def write_trace(name: str, lines: list[str]) -> None:
    TRACE_DIR.mkdir(exist_ok=True)
    path = TRACE_DIR / name
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main() -> None:
    write_trace(
        "cache_trace.txt",
        [
            "# R means read; W means write.",
            "R 0x0000",
            "R 0x0004",
            "W 0x0008",
            "R 0x0010",
            "W 0x0014",
            "R 0x0020",
            "R 0x0030",
            "R 0x0040",
            "R 0x0044",
            "W 0x0048",
            "R 0x0000",
            "R 0x0010",
            "R 0x0050",
            "W 0x0054",
            "R 0x0060",
            "R 0x0070",
            "W 0x0080",
            "R 0x0084",
            "W 0x0090",
            "R 0x0094",
            "R 0x0020",
            "R 0x0024",
            "W 0x0030",
            "R 0x0034",
        ],
    )
    write_trace("same_line_trace.txt", ["R 0x0000", "R 0x0004"])
    write_trace("conflict_trace.txt", ["R 0x0000", "R 0x0040"])
    write_trace("invalid_trace.txt", ["X 0x0000"])
    print(f"Generated four traces in {TRACE_DIR}")


if __name__ == "__main__":
    main()
