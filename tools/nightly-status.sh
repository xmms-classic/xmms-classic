#!/bin/sh
# Record one nightly check status JSON for the aggregate coverage report.
# Usage: nightly-status.sh <output-file> <check-id> <job-name> <artifact> <status>
set -eu

[ "$#" -eq 5 ] || {
	echo "usage: nightly-status.sh <out> <id> <job> <artifact> <status>" >&2
	exit 2
}
out=$1
id=$2
job=$3
artifact=$4
status=$5
mkdir -p "$(dirname "$out")"
python3 - "$out" "$id" "$job" "$artifact" "$status" <<'PY'
import json
import os
import sys
from pathlib import Path

out, check_id, job, artifact, status = sys.argv[1:6]
server = os.environ.get("GITHUB_SERVER_URL", "")
repo = os.environ.get("GITHUB_REPOSITORY", "")
run_id = os.environ.get("GITHUB_RUN_ID", "")
run = f"{server}/{repo}/actions/runs/{run_id}" if server and repo and run_id else ""
data = {
    "id": check_id,
    "status": status,
    "job": job,
    "artifact": artifact,
    "revision": os.environ.get("GITHUB_SHA", ""),
    "run": run,
}
Path(out).write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
PY
