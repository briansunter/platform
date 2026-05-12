#!/usr/bin/env python3
import re
import sys
from pathlib import Path


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: coverage_gate.py COVERAGE_REPORT MIN_LINE_PERCENT", file=sys.stderr)
        return 2

    report_path = Path(sys.argv[1])
    minimum = float(sys.argv[2])
    text = report_path.read_text()
    line_percent = None
    branch_percent = None

    for line in text.splitlines():
        stripped = line.strip()
        if "src/game_core.c" in stripped:
            parts = re.split(r"\s+", stripped)
            if len(parts) >= 13 and parts[9].endswith("%") and parts[12].endswith("%"):
                line_percent = float(parts[9].rstrip("%"))
                branch_percent = float(parts[12].rstrip("%"))
                break

    if line_percent is None or branch_percent is None:
        print("could not find src/game_core.c line coverage in report", file=sys.stderr)
        return 1

    if line_percent < minimum:
        print(f"line coverage {line_percent:.2f}% is below required {minimum:.2f}%", file=sys.stderr)
        return 1

    if branch_percent < minimum:
        print(f"branch coverage {branch_percent:.2f}% is below required {minimum:.2f}%", file=sys.stderr)
        return 1

    print(
        f"line coverage {line_percent:.2f}% and branch coverage {branch_percent:.2f}% "
        f"meet required {minimum:.2f}%"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
