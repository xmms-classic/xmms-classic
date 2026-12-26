#!/bin/sh
# Opt-in Preferences responsiveness harness, menu-driven edition.
#
# The driver (tools/measure-prefs.py) opens Options -> Preferences with
# real input: a right-click press-and-release on the skinned menurow and
# keyboard navigation inside the flyout grab, so the core records
# interaction.begin origin=menu. Isolation, scenario sequence and trace
# format match the 2026-12-25 baseline harness; the remote-command
# trigger seam is replaced by the menu path. This wrapper only provides
# the private Xvfb display and the sanitized environment.
#
# Usage: sh tools/measure-prefs.sh [iterations]
#   XMMS_MEASURE_BUILD   build root relative to the repo (default build/debug)
#   XMMS_MEASURE_OUT     output directory
#                        (default docs/measurements/data/prefs-<timestamp>)
set -eu
cd "$(dirname "$0")/.."
exec env -i PATH=/usr/bin:/bin sh tests/meson/run-test.sh --xvfb -- \
	python3 tools/measure-prefs.py "${XMMS_MEASURE_BUILD:-build/debug}" \
	"${XMMS_MEASURE_OUT:-docs/measurements/data/prefs-$(date +%Y%m%d-%H%M%S)}" \
	"${1:-10}"
