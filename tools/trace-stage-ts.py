#!/usr/bin/env python3
"""Print the monotonic timestamp of a trace stage once it exists.

Usage: trace-stage-ts.py <trace.jsonl> <stage> [minimum-occurrence]

Prints the monotonic ts (microseconds) of the nth occurrence of the
stage (default 1) and exits 0 once the trace holds that many
occurrences; exits 1 while it does not.
"""
import json
import sys
from pathlib import Path


def main():
    if len(sys.argv) < 3:
        print(__doc__, file=sys.stderr)
        return 2
    path = Path(sys.argv[1])
    stage = sys.argv[2]
    minimum = int(sys.argv[3]) if len(sys.argv) > 3 else 1
    if not path.exists():
        return 1
    seen = 0
    ts = None
    with path.open(encoding="utf-8") as handle:
        for line in handle:
            line = line.strip()
            if not line.startswith("{"):
                continue
            try:
                event = json.loads(line)
            except json.JSONDecodeError:
                continue
            if event.get("stage") == stage:
                seen += 1
                if seen == minimum:
                    ts = event["ts"]
                    break
    if seen < minimum or ts is None:
        return 1
    print(ts)
    return 0


if __name__ == "__main__":
    sys.exit(main())
