#!/usr/bin/env python3
"""Track verification duration, slow tests, failure signatures, reruns,
quarantine and overnight regressions from local result files and GitHub data.

Inputs are local verification logs (Meson JSON test logs, test-report JSON or
text reports, phases.log), GitHub run/attempt/job metadata exported with gh,
optional quarantine and baseline files, and optional nightly reports. Wall
clock time is measured from workflow creation to the last required result;
parallel worker durations are listed but never summed. Missing measurements
stay explicit as unknown.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import re
import sys
from datetime import date, datetime, timezone
from pathlib import Path

FAIL_RESULTS = {"FAIL", "TIMEOUT", "INTERRUPT", "UNEXPECTEDPASS", "ERROR"}
OK_CONCLUSIONS = {"success", "neutral", "skipped"}
CANCEL_CONCLUSIONS = {"cancelled"}
FAIL_CONCLUSIONS = {
    "failure", "timed_out", "startup_failure", "action_required", "stale",
}
DEFAULT_REQUIRED_WORKFLOWS = ["CI", "Release gates"]
PLAYER_JOB_RE = re.compile(
    r"(?i)(meson|ffmpeg|offline archive|c lint|clang|gcc|build-test)"
)
COORDINATION_JOB_RE = re.compile(r"(?i)(classify|evaluate gates|^gates\b)")
ANSI_RE = re.compile(r"\x1b\[[0-9;]*m")
TAP_RE = re.compile(
    r"^(ok|not ok)\s+(?:(\d+)\s+)?(.*?)(?:\s+#\s*(SKIP|TODO)\b\s*(.*))?$"
)


def parse_ts(value):
    if not value:
        return None
    if isinstance(value, (int, float)):
        return float(value)
    text = str(value).strip()
    if not text:
        return None
    try:
        return datetime.fromisoformat(text.replace("Z", "+00:00")).timestamp()
    except ValueError:
        return None


def iso(value):
    if value is None:
        return None
    return datetime.fromtimestamp(value, tz=timezone.utc).strftime(
        "%Y-%m-%dT%H:%M:%SZ")


def fmt_seconds(value):
    if value is None:
        return "unknown"
    seconds = float(value)
    if seconds >= 3600:
        return f"{seconds:.1f}s ({seconds / 3600:.2f}h)"
    if seconds >= 60:
        return f"{seconds:.1f}s ({int(seconds // 60)}m{seconds % 60:.0f}s)"
    return f"{seconds:.1f}s"


def nearest_rank(values, percent):
    if not values:
        return None
    ordered = sorted(float(v) for v in values)
    rank = max(1, math.ceil(percent / 100.0 * len(ordered)))
    return ordered[min(rank - 1, len(ordered) - 1)]


def short_test(name):
    value = str(name or "")
    if " - " in value:
        value = value.split(" - ", 1)[1]
    if ":" in value:
        value = value.split(":", 1)[1]
    if " / " in value:
        value = value.rsplit(" / ", 1)[1]
    return value.strip()


def normalize_text(text):
    value = ANSI_RE.sub("", str(text or ""))
    value = re.sub(
        r"\d{4}-\d{2}-\d{2}[T ]\d{2}:\d{2}:\d{2}(?:\.\d+)?Z?", "<ts>", value)
    value = re.sub(r"(?<![0-9A-Za-z])0x[0-9a-fA-F]+", "<addr>", value)
    value = re.sub(r"\b\d+(?:\.\d+)?s\b", "<dur>", value)
    value = re.sub(
        r"\b(?:pid|tid|process(?:es)?)[:= ]*\d+", "<proc>", value,
        flags=re.IGNORECASE)
    value = re.sub(r"\s+", " ", value).strip()
    return value.lower()


def signature_for(kind, phase, test, case, detail):
    normalized = normalize_text(detail or "")
    key = "|".join([
        str(kind or ""), str(phase or ""), str(test or ""),
        str(case or ""), normalized,
    ])
    digest = hashlib.sha256(key.encode("utf-8")).hexdigest()[:12]
    label = " ".join(part for part in [
        test or "", case or "", kind or "",
    ] if part)
    if detail:
        detail_text = normalize_text(detail)
        if len(detail_text) > 160:
            detail_text = detail_text[:157] + "..."
        label = f"{label}: {detail_text}" if label else detail_text
    return digest, label or kind or "unknown failure"


def extract_assertion(text):
    expected = observed = assertion = None
    for raw in (text or "").splitlines():
        line = raw.strip()
        got = re.search(r"\bgot\s+(.+?)\s+want\s+(.+?)$", line)
        if got:
            observed, expected = got.group(1).strip(), got.group(2).strip()
        if "assertion failed" in line:
            assertion = line
    if assertion is None:
        for raw in (text or "").splitlines():
            if "assertion failed" in raw or re.search(r"\bgot\s+.+\bwant\s+", raw):
                assertion = raw.strip()
                break
    return expected, observed, assertion


def parse_tap_failures(text):
    failures = []
    for raw in (text or "").splitlines():
        line = raw.strip()
        match = TAP_RE.match(line)
        if not match:
            if line.startswith("Bail out!"):
                failures.append({"case": line, "detail": line})
            continue
        status, _num, case, directive, reason = match.groups()
        if status == "not ok" and directive != "SKIP":
            case = case.strip()
            if case.startswith("- "):
                case = case[2:].strip()
            failures.append({"case": case, "detail": line})
    return failures


def observation_signature(obs):
    kind = obs.get("kind") or "failure"
    phase = obs.get("phase") or "unknown"
    test = obs.get("test")
    case = obs.get("case")
    detail = (
        obs.get("assertion") or obs.get("detail") or
        (f"observed {obs.get('observed')} expected {obs.get('expected')}"
         if obs.get("observed") or obs.get("expected") else None) or
        obs.get("status") or kind
    )
    return signature_for(kind, phase, test, case, detail)


def add_occurrence(occurrences, obs, source, occurred_at=None, revision=None):
    sig_id, label = observation_signature(obs)
    occurrence = {
        "id": sig_id,
        "signature": label,
        "kind": obs.get("kind") or "failure",
        "phase": obs.get("phase"),
        "test": obs.get("test"),
        "case": obs.get("case"),
        "detail": obs.get("detail") or obs.get("assertion"),
        "source": source,
        "previous": bool(obs.get("previous")),
        "revision": revision,
        "occurred_at": iso(occurred_at),
        "raw": obs,
    }
    occurrences.append(occurrence)
    return occurrence


def aggregate_signatures(occurrences):
    grouped = {}
    for item in occurrences:
        bucket = grouped.setdefault(item["id"], {
            "id": item["id"],
            "signature": item["signature"],
            "kind": item["kind"],
            "phase": item["phase"],
            "test": item["test"],
            "case": item["case"],
            "detail": item["detail"],
            "count": 0,
            "sources": [],
            "revisions": [],
            "quarantined": False,
        })
        bucket["count"] += 1
        if item["source"] and item["source"] not in bucket["sources"]:
            bucket["sources"].append(item["source"])
        if item["revision"] and item["revision"] not in bucket["revisions"]:
            bucket["revisions"].append(item["revision"])
        if not bucket.get("detail") and item.get("detail"):
            bucket["detail"] = item["detail"]
    result = []
    for bucket in grouped.values():
        bucket["sources"] = bucket["sources"][:20]
        bucket["revisions"] = bucket["revisions"][:20]
        result.append(bucket)
    result.sort(key=lambda item: (-item["count"], item["id"]))
    return result


def read_json(path):
    try:
        return json.loads(Path(path).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None


def parse_meson_json(path, source_label):
    try:
        text = Path(path).read_text(encoding="utf-8", errors="replace")
    except OSError:
        return None
    entries = []
    stripped = text.strip()
    if not stripped:
        return []
    if stripped.startswith("["):
        data = read_json(path)
        if isinstance(data, list):
            entries = data
    else:
        for raw in text.splitlines():
            line = raw.strip()
            if not line:
                continue
            try:
                entry = json.loads(line)
            except ValueError:
                continue
            if isinstance(entry, dict) and entry.get("name"):
                entries.append(entry)
    if not any(isinstance(entry, dict) and entry.get("name") and
               "result" in entry for entry in entries):
        return None
    tests = []
    failures = []
    for entry in entries:
        if not isinstance(entry, dict) or not entry.get("name"):
            continue
        name = short_test(entry.get("name"))
        result = str(entry.get("result", "")).upper()
        duration = entry.get("duration")
        if not isinstance(duration, (int, float)):
            duration = None
        tests.append({
            "name": name,
            "full_name": entry.get("name"),
            "result": result or "UNKNOWN",
            "duration": duration,
            "source": source_label,
        })
        combined = (entry.get("stdout") or "") + "\n" + (entry.get("stderr") or "")
        tap_failures = parse_tap_failures(combined)
        is_fail = (
            bool(entry.get("is_fail")) if "is_fail" in entry
            else result in FAIL_RESULTS
        )
        if is_fail or tap_failures:
            expected, observed, assertion = extract_assertion(combined)
            kind = "timeout" if result == "TIMEOUT" else (
                "cancellation" if result == "INTERRUPT" else "assertion")
            detail = (
                (tap_failures[0]["detail"] if tap_failures else None) or
                assertion or result or "failed"
            )
            failures.append({
                "kind": kind,
                "phase": "tests",
                "test": name,
                "full_name": entry.get("name"),
                "case": tap_failures[0]["case"] if tap_failures else None,
                "detail": detail,
                "assertion": assertion,
                "expected": expected,
                "observed": observed,
                "status": result or "FAIL",
                "duration": duration,
                "source": source_label,
            })
    return {"tests": tests, "failures": failures}


def parse_report_json(data, source_label):
    if not isinstance(data, dict):
        return None
    if "current_failures" not in data and "previous_failures" not in data:
        return None
    failures = []
    for key, previous in (("current_failures", False),
                          ("previous_failures", True)):
        for obs in data.get(key) or []:
            if not isinstance(obs, dict):
                continue
            item = dict(obs)
            item["previous"] = previous
            item["source"] = source_label
            failures.append(item)
    return {
        "status": data.get("status") or "UNKNOWN",
        "label": data.get("label") or source_label,
        "elapsed": data.get("elapsed"),
        "phase": data.get("phase"),
        "failures": failures,
        "previous_count": len(data.get("previous_failures") or []),
        "source": source_label,
    }


def parse_report_text(text, source_label):
    status = None
    elapsed = None
    failures = []
    current = None
    previous_section = False
    for raw in text.splitlines():
        if raw.startswith("status:"):
            status = raw.split(":", 1)[1].strip()
            continue
        if raw.startswith("elapsed:"):
            match = re.search(r"([0-9.]+)s", raw)
            if match:
                elapsed = float(match.group(1))
            continue
        if raw.startswith("previous failures preserved:"):
            previous_section = True
            current = None
            continue
        if raw.startswith("failure:") or raw.startswith("previous failure preserved:"):
            previous = raw.startswith("previous")
            current = {
                "previous": previous,
                "source": source_label,
            }
            failures.append(current)
            continue
        if raw.startswith("later attempt:") and current is not None:
            current["later_result"] = raw.split(":", 1)[1].strip()
            continue
        if current is not None and raw.startswith("  "):
            line = raw.strip()
            if ":" in line:
                key, value = line.split(":", 1)
                key = key.strip()
                value = value.strip()
                if key in ("kind", "phase", "test", "case", "detail",
                           "assertion", "expected", "observed", "status"):
                    current[key] = value
        elif raw and not raw.startswith(" "):
            current = None
    if status is None and not failures:
        return None
    if status == "PASS" and not failures:
        pass
    return {
        "status": status or "UNKNOWN",
        "label": source_label,
        "elapsed": elapsed,
        "failures": failures,
        "previous_count": sum(1 for item in failures if item.get("previous")),
        "source": source_label,
        "previous_section": previous_section,
    }


def parse_phases(text):
    entries = []
    for raw in (text or "").splitlines():
        match = re.match(
            r"^(\S+)\s+phase=(\S+)\s+status=(\S+)\s+elapsed=([0-9.]+)s",
            raw.strip())
        if not match:
            continue
        entries.append({
            "timestamp": match.group(1),
            "phase": match.group(2),
            "status": match.group(3),
            "elapsed": float(match.group(4)),
        })
    return entries


def discover_local_dir(path):
    root = Path(path)
    if root.is_file():
        return [root]
    if not root.is_dir():
        return []
    if (root / "verification-logs").is_dir():
        root = root / "verification-logs"
    elif (root / "archive-verification-logs").is_dir():
        root = root / "archive-verification-logs"
    files = []
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = sorted(
            name for name in dirnames if name != "failures")
        for name in sorted(filenames):
            files.append(Path(dirpath) / name)
    return files


def collect_local(paths, nightly_paths, occurrences):
    local = {
        "sources": [],
        "phases": [],
        "phase_total_seconds": None,
        "tests": [],
        "failures": [],
        "reports": [],
        "reruns": {"status": "unknown", "count": 0,
                   "first_failures": [], "later_success": 0},
    }
    all_tests = []
    all_failures = []
    reports = []
    phase_entries = []
    seen_files = set()

    def ingest(path, nightly=False):
        key = str(Path(path).resolve())
        if key in seen_files:
            return
        seen_files.add(key)
        p = Path(path)
        label = str(path)
        if p.name == "phases.log":
            phase_entries.extend(parse_phases(
                p.read_text(encoding="utf-8", errors="replace")))
            return
        if p.suffix == ".json":
            data = read_json(p)
            if isinstance(data, dict):
                report = parse_report_json(data, label)
                if report:
                    report["nightly"] = nightly
                    reports.append(report)
                    return
            parsed = parse_meson_json(p, label)
            if parsed is not None:
                all_tests.extend(parsed["tests"])
                for obs in parsed["failures"]:
                    obs["nightly"] = nightly
                    all_failures.append(obs)
            return
        if p.name == "report.txt":
            report = parse_report_text(
                p.read_text(encoding="utf-8", errors="replace"), label)
            if report:
                report["nightly"] = nightly
                reports.append(report)
            return
        if p.name.startswith("runner-") and p.suffix == ".log":
            text = p.read_text(encoding="utf-8", errors="replace")
            fields = {}
            for raw in text.splitlines():
                if raw.startswith("---"):
                    break
                if "=" in raw:
                    k, v = raw.split("=", 1)
                    fields[k.strip()] = v.strip()
            result = fields.get("result", "").upper()
            if result and result not in ("OK", "SKIP"):
                test = Path(fields.get("command", p.stem)).name
                obs = {
                    "kind": "timeout" if result == "TIMEOUT" else (
                        "cancellation" if result in ("SIGINT", "SIGTERM")
                        else "failure"),
                    "phase": fields.get("phase") or "tests",
                    "test": test,
                    "detail": f"runner result={result} status="
                              f"{fields.get('status', 'unknown')}",
                    "status": result,
                    "source": label,
                    "nightly": nightly,
                }
                all_failures.append(obs)

    for directory in paths:
        for path in discover_local_dir(directory):
            ingest(path, nightly=False)
    for directory in nightly_paths:
        for path in discover_local_dir(directory):
            ingest(path, nightly=True)

    for spec in nightly_paths:
        p = Path(spec)
        if p.is_file():
            ingest(p, nightly=True)

    for report in reports:
        for obs in report["failures"]:
            obs = dict(obs)
            obs.setdefault("phase", report.get("phase") or "tests")
            obs["nightly"] = report.get("nightly", False)
            all_failures.append(obs)
    # Deduplicate observations that came from both report and raw results.
    deduped = []
    seen_obs = set()
    for obs in all_failures:
        key = (
            obs.get("test"), obs.get("case"), obs.get("kind"),
            normalize_text(obs.get("detail") or obs.get("assertion")),
            obs.get("previous", False), obs.get("nightly", False),
        )
        if key in seen_obs:
            continue
        seen_obs.add(key)
        deduped.append(obs)
    all_failures = deduped
    for obs in all_failures:
        add_occurrence(occurrences, obs, obs.get("source"), revision=None)

    latest_phases = {}
    for entry in phase_entries:
        latest_phases[entry["phase"]] = entry
    local["phases"] = phase_entries
    if latest_phases:
        total = 0.0
        complete = True
        for entry in latest_phases.values():
            if entry["status"] not in ("done", "failed"):
                complete = False
                continue
            total += entry["elapsed"]
        local["phase_total_seconds"] = total if complete else None
    local["sources"] = [
        {
            "label": report["label"],
            "source": report["source"],
            "status": report["status"],
            "elapsed": report.get("elapsed"),
            "failures": len([f for f in report["failures"]
                             if not f.get("previous")]),
            "previous_failures": report.get("previous_count", 0),
            "nightly": report.get("nightly", False),
        }
        for report in reports
    ]
    local["tests"] = all_tests
    local["failures"] = [
        {
            "kind": obs.get("kind"),
            "phase": obs.get("phase"),
            "test": obs.get("test"),
            "case": obs.get("case"),
            "detail": obs.get("detail"),
            "previous": bool(obs.get("previous")),
            "source": obs.get("source"),
            "nightly": bool(obs.get("nightly")),
        }
        for obs in all_failures
    ]

    if reports:
        first_failures = []
        later_success = 0
        rerun_count = 0
        for report in reports:
            previous = [f for f in report["failures"] if f.get("previous")]
            if previous:
                rerun_count += 1
                for item in previous:
                    sig_id, label_text = observation_signature(item)
                    entry = {
                        "id": sig_id,
                        "signature": label_text,
                        "test": item.get("test"),
                        "case": item.get("case"),
                        "detail": item.get("detail"),
                        "report": report["label"],
                        "later_result": item.get("later_result"),
                    }
                    if report["status"] == "PASS":
                        entry["later_result"] = entry["later_result"] or "PASS"
                        later_success += 1
                    first_failures.append(entry)
        local["reruns"] = {
            "status": "known",
            "count": rerun_count,
            "first_failures": first_failures,
            "later_success": later_success,
        }

    local["slow_tests"] = aggregate_slow_tests(all_tests)
    local["failure_signatures"] = aggregate_signatures(list(occurrences))
    return local


def aggregate_slow_tests(tests, limit=10):
    grouped = {}
    missing_duration = 0
    for test in tests:
        if test.get("duration") is None:
            missing_duration += 1
            continue
        bucket = grouped.setdefault(test["name"], {
            "name": test["name"],
            "samples": [],
            "results": set(),
            "sources": [],
        })
        bucket["samples"].append(float(test["duration"]))
        bucket["results"].add(str(test.get("result", "UNKNOWN")))
        if test.get("source") and test["source"] not in bucket["sources"]:
            bucket["sources"].append(test["source"])
    rows = []
    for bucket in grouped.values():
        samples = bucket["samples"]
        rows.append({
            "name": bucket["name"],
            "samples": len(samples),
            "results": sorted(bucket["results"]),
            "median": nearest_rank(samples, 50),
            "p95": nearest_rank(samples, 95),
            "max": max(samples),
            "min": min(samples),
            "sources": bucket.get("sources", [])[:10],
        })
    rows.sort(key=lambda item: (-item["max"], item["name"]))
    return {
        "tests": rows[:limit],
        "total_tests": len(rows),
        "missing_duration_tests": missing_duration,
    }


def parse_quarantine(path, now_date):
    if not path:
        return {
            "status": "unknown",
            "reason": "no quarantine manifest supplied",
            "manifest": None,
            "entries": [],
            "active_failures": [],
            "expired_failures": [],
        }
    data = read_json(path)
    if data is None:
        return {
            "status": "unknown",
            "reason": f"quarantine manifest unreadable: {path}",
            "manifest": str(path),
            "entries": [],
            "active_failures": [],
            "expired_failures": [],
        }
    if isinstance(data, dict):
        manifest = data.get("quarantine")
        if isinstance(manifest, dict):
            entries = manifest.get("entries")
        elif isinstance(manifest, list):
            entries = manifest
        else:
            entries = data.get("quarantined")
    else:
        entries = data
    if not isinstance(entries, list):
        return {
            "status": "unknown",
            "reason": "quarantine manifest has no entry list",
            "manifest": str(path),
            "entries": [],
            "active_failures": [],
            "expired_failures": [],
        }
    parsed = []
    for index, entry in enumerate(entries):
        if not isinstance(entry, dict):
            continue
        item = {
            "test": entry.get("test"),
            "case": entry.get("case"),
            "owner": entry.get("owner"),
            "issue": entry.get("issue"),
            "reason": entry.get("reason") or entry.get("assessment"),
            "expires": entry.get("expires"),
            "status": "unknown",
            "index": index,
        }
        expires = item["expires"]
        if not item["test"]:
            item["status"] = "invalid: missing test"
        elif not expires:
            item["status"] = "invalid: missing expiry"
        else:
            try:
                expiry = date.fromisoformat(str(expires))
            except ValueError:
                item["status"] = "invalid: bad expiry"
            else:
                if expiry < now_date:
                    item["status"] = "expired"
                else:
                    item["status"] = "active"
        parsed.append(item)
    return {
        "status": "known",
        "manifest": str(path),
        "entries": parsed,
        "active_failures": [],
        "expired_failures": [],
    }


def applies_quarantine(failure, quarantine):
    test = failure.get("test")
    case = failure.get("case")
    matches = []
    for entry in quarantine.get("entries", []):
        if not entry.get("test") or entry.get("test") != test:
            continue
        if entry.get("case") and entry.get("case") != case:
            continue
        matches.append(entry)
    return matches


def match_quarantine(quarantine, occurrences):
    if quarantine.get("status") == "unknown":
        return
    for occurrence in occurrences:
        failure = occurrence.get("raw") or {}
        if failure.get("previous"):
            continue
        matches = applies_quarantine(occurrence, quarantine)
        for entry in matches:
            record = {
                "kind": occurrence.get("kind"),
                "phase": occurrence.get("phase"),
                "test": occurrence.get("test"),
                "case": occurrence.get("case"),
                "detail": occurrence.get("detail"),
                "source": occurrence.get("source"),
                "nightly": bool(failure.get("nightly")),
                "quarantine_status": entry["status"],
                "quarantine_issue": entry.get("issue"),
                "quarantine_expires": entry.get("expires"),
                "quarantine_owner": entry.get("owner"),
            }
            failure["quarantine_status"] = entry["status"]
            failure["quarantine_issue"] = entry.get("issue")
            if entry["status"] == "active":
                failure["quarantined"] = True
                quarantine["active_failures"].append(record)
            else:
                failure["quarantine_expired"] = True
                quarantine["expired_failures"].append(record)
    if any(entry.get("status") == "expired"
           for entry in quarantine.get("entries", [])):
        quarantine["status"] = "expired"
    elif quarantine.get("status") == "known":
        quarantine["status"] = "active" if any(
            entry.get("status") == "active"
            for entry in quarantine.get("entries", [])) else "none"


def normalize_run(obj, default_attempt=1):
    run_id = obj.get("id")
    if run_id is None:
        run_id = obj.get("databaseId")
    attempt = obj.get("run_attempt")
    if attempt is None:
        attempt = obj.get("attempt", default_attempt)
    try:
        attempt = int(attempt)
    except (TypeError, ValueError):
        attempt = default_attempt
    created_raw = obj.get("created_at") or obj.get("createdAt")
    started_raw = obj.get("run_started_at") or obj.get("startedAt")
    created = parse_ts(created_raw)
    started = parse_ts(started_raw)
    created_source = "created_at" if parse_ts(created_raw) is not None else (
        "run_started_at" if started is not None else None)
    if created is None:
        created = started
    run = {
        "run_id": str(run_id) if run_id is not None else None,
        "attempt": attempt,
        "workflow": (obj.get("name") or obj.get("workflowName") or
                     obj.get("workflow_name") or "unknown"),
        "event": obj.get("event") or "",
        "revision": obj.get("head_sha") or obj.get("headSha") or "",
        "branch": obj.get("head_branch") or obj.get("headBranch") or "",
        "status": obj.get("status") or "",
        "conclusion": (obj.get("conclusion") or "").lower() or None,
        "created_at": created,
        "created_at_source": created_source,
        "created_raw": created_raw,
        "started_at": started,
        "updated_at": parse_ts(obj.get("updated_at") or obj.get("updatedAt")),
        "url": obj.get("html_url") or obj.get("url"),
        "jobs": [],
    }
    for job in obj.get("jobs") or []:
        norm = normalize_job(job, run_id=run["run_id"],
                             attempt=attempt)
        if norm:
            run["jobs"].append(norm)
    return run


def normalize_job(obj, run_id=None, attempt=1):
    if not isinstance(obj, dict):
        return None
    job_id = obj.get("id")
    if job_id is None:
        job_id = obj.get("databaseId")
    j_attempt = obj.get("run_attempt") or obj.get("runAttempt") or attempt
    try:
        j_attempt = int(j_attempt)
    except (TypeError, ValueError):
        j_attempt = attempt
    steps = []
    for step in obj.get("steps") or []:
        if not isinstance(step, dict):
            continue
        steps.append({
            "name": step.get("name"),
            "status": step.get("status"),
            "conclusion": (step.get("conclusion") or "").lower() or None,
            "started_at": parse_ts(step.get("started_at") or
                                   step.get("startedAt")),
            "completed_at": parse_ts(step.get("completed_at") or
                                     step.get("completedAt")),
        })
    return {
        "job_id": str(job_id) if job_id is not None else None,
        "run_id": str(obj.get("run_id") or run_id or ""),
        "attempt": j_attempt,
        "name": obj.get("name") or "unknown job",
        "status": obj.get("status") or "",
        "conclusion": (obj.get("conclusion") or "").lower() or None,
        "started_at": parse_ts(obj.get("started_at") or obj.get("startedAt")),
        "completed_at": parse_ts(obj.get("completed_at") or
                                 obj.get("completedAt")),
        "steps": steps,
    }


def load_github(paths):
    attempts = {}
    pending_jobs = []
    file_missing = []

    def merge_run(run):
        key = (run["run_id"], run["attempt"])
        existing = attempts.get(key)
        if existing is None:
            attempts[key] = run
            return
        for job in run["jobs"]:
            if all(j["job_id"] != job["job_id"] for j in existing["jobs"]):
                existing["jobs"].append(job)
        for field in ("workflow", "event", "revision", "branch", "status",
                      "conclusion", "created_at", "started_at", "updated_at",
                      "url", "created_raw", "created_at_source"):
            if not existing.get(field) and run.get(field):
                existing[field] = run[field]

    def consume(obj):
        if isinstance(obj, list):
            for item in obj:
                consume(item)
            return
        if not isinstance(obj, dict):
            return
        if isinstance(obj.get("workflow_runs"), list):
            for item in obj["workflow_runs"]:
                consume(item)
            return
        if isinstance(obj.get("jobs"), list) and not (
                obj.get("id") is not None or obj.get("databaseId") is not None
                or obj.get("head_sha") or obj.get("headSha")):
            for job in obj["jobs"]:
                pending_jobs.append(job)
            return
        if "run_id" in obj and not (obj.get("head_sha") or obj.get("headSha")):
            pending_jobs.append(obj)
            return
        if (obj.get("id") is not None or obj.get("databaseId") is not None
                or obj.get("head_sha") or obj.get("headSha")):
            merge_run(normalize_run(obj))
            return

    for path in paths:
        data = read_json(path)
        if data is None:
            file_missing.append(str(path))
            continue
        consume(data)
    for job in pending_jobs:
        norm = normalize_job(job)
        if not norm:
            continue
        key = (norm["run_id"], norm["attempt"])
        if key in attempts:
            if all(j["job_id"] != norm["job_id"]
                   for j in attempts[key]["jobs"]):
                attempts[key]["jobs"].append(norm)
        else:
            # Job arrived without run metadata: create a partial placeholder.
            attempts[key] = {
                "run_id": norm["run_id"], "attempt": norm["attempt"],
                "workflow": job.get("workflow_name") or "unknown",
                "event": job.get("event") or "",
                "revision": job.get("head_sha") or "",
                "branch": job.get("head_branch") or "",
                "status": job.get("status") or "",
                "conclusion": None, "created_at": None,
                "created_at_source": None, "created_raw": None,
                "started_at": None, "updated_at": None, "url": None,
                "jobs": [norm],
            }
    return list(attempts.values()), file_missing


def job_failed_steps(job):
    steps = job.get("steps") or []
    failed = []
    for step in steps:
        conclusion = step.get("conclusion")
        if conclusion in FAIL_CONCLUSIONS:
            failed.append(step.get("name") or "unknown step")
    return failed


def job_is_ok(job):
    return (job.get("conclusion") or "") in OK_CONCLUSIONS


def compute_attempt(attempt):
    missing = []
    jobs = attempt.get("jobs") or []
    attempt["missing"] = missing
    attempt["jobs_missing"] = not jobs
    attempt["required_jobs"] = [
        job for job in jobs if (job.get("conclusion") or "") != "skipped"
    ]
    if not jobs:
        missing.append(
            f"jobs missing for {attempt['workflow']} run "
            f"{attempt['run_id']} attempt {attempt['attempt']}")
    concluded_jobs = attempt["required_jobs"]
    any_cancelled = any(
        (job.get("conclusion") or "") in CANCEL_CONCLUSIONS
        for job in jobs)
    run_conclusion = attempt.get("conclusion")
    job_failures = [
        job for job in concluded_jobs
        if (job.get("conclusion") or "") in FAIL_CONCLUSIONS
    ]
    if run_conclusion in CANCEL_CONCLUSIONS:
        outcome = "cancelled"
    elif any_cancelled and not job_failures:
        outcome = "cancelled"
    elif run_conclusion in FAIL_CONCLUSIONS or job_failures:
        outcome = "failure"
    elif run_conclusion in ("success", "neutral", "skipped"):
        if jobs and all(job_is_ok(job) for job in concluded_jobs):
            outcome = "success"
        else:
            outcome = "incomplete"
    elif run_conclusion is None:
        outcome = "incomplete"
    else:
        outcome = "failure" if run_conclusion not in (
            "success", "neutral", "skipped") else "success"
    attempt["outcome"] = outcome
    attempt["cancelled"] = outcome == "cancelled" or any_cancelled
    attempt["cancelled_jobs"] = [
        {"workflow": attempt["workflow"], "run_id": attempt["run_id"],
         "attempt": attempt["attempt"], "job_id": job.get("job_id"),
         "job": job.get("name"), "conclusion": job.get("conclusion")}
        for job in jobs
        if (job.get("conclusion") or "") in CANCEL_CONCLUSIONS
    ]
    created = attempt.get("created_at")
    started = [
        job["started_at"] for job in concluded_jobs
        if job.get("started_at") is not None
    ]
    completed = [
        job["completed_at"] for job in concluded_jobs
        if job.get("completed_at") is not None
    ]
    attempt["first_started_at"] = min(started) if started else None
    attempt["last_result_at"] = max(completed) if completed else None
    if created is None:
        missing.append(
            f"workflow creation timestamp missing for {attempt['workflow']} "
            f"run {attempt['run_id']} attempt {attempt['attempt']}")
    if not started:
        missing.append(
            f"job start timestamps missing for {attempt['workflow']} run "
            f"{attempt['run_id']} attempt {attempt['attempt']}")
    if not completed and concluded_jobs:
        missing.append(
            f"job completion timestamps missing for {attempt['workflow']} run "
            f"{attempt['run_id']} attempt {attempt['attempt']}")
    if (created is not None and attempt["first_started_at"] is not None):
        attempt["queue_seconds"] = max(
            0.0, attempt["first_started_at"] - created)
    else:
        attempt["queue_seconds"] = None
    all_completed = bool(concluded_jobs) and all(
        job.get("conclusion") is not None and
        job.get("status") in ("completed", "", None)
        for job in concluded_jobs)
    if (created is not None and attempt["last_result_at"] is not None
            and all_completed):
        attempt["elapsed_seconds"] = max(
            0.0, attempt["last_result_at"] - created)
    else:
        attempt["elapsed_seconds"] = None
    attempt["complete"] = all_completed and attempt["elapsed_seconds"] is not None
    workers = []
    for job in concluded_jobs:
        start = job.get("started_at")
        end = job.get("completed_at")
        seconds = None
        if start is not None and end is not None:
            seconds = max(0.0, end - start)
        workers.append({
            "workflow": attempt["workflow"],
            "attempt": attempt["attempt"],
            "job_id": job.get("job_id"),
            "job": job.get("name"),
            "conclusion": job.get("conclusion"),
            "seconds": seconds,
            "coordination": bool(COORDINATION_JOB_RE.search(
                job.get("name") or "")),
        })
    attempt["workers"] = workers
    attempt["worker_job_count"] = len(workers)
    attempt["parallel_workers"] = [
        item for item in workers if not item["coordination"]
    ]
    attempt["max_concurrency"] = max_concurrency(concluded_jobs)
    failures = []
    for job in job_failures:
        steps = job_failed_steps(job)
        if steps:
            for step in steps:
                sig_id, label = signature_for(
                    "job-failure", "ci",
                    f"{attempt['workflow']} / {job.get('name')}",
                    step, f"{job.get('conclusion')} step {step}")
                failures.append({
                    "workflow": attempt["workflow"],
                    "attempt": attempt["attempt"],
                    "run_id": attempt["run_id"],
                    "job_id": job.get("job_id"),
                    "job": job.get("name"),
                    "step": step,
                    "conclusion": job.get("conclusion"),
                    "signature_id": sig_id,
                    "signature": label,
                })
        else:
            sig_id, label = signature_for(
                "job-failure", "ci",
                f"{attempt['workflow']} / {job.get('name')}",
                None, f"{job.get('conclusion')} job")
            failures.append({
                "workflow": attempt["workflow"],
                "attempt": attempt["attempt"],
                "run_id": attempt["run_id"],
                "job_id": job.get("job_id"),
                "job": job.get("name"),
                "step": None,
                "conclusion": job.get("conclusion"),
                "signature_id": sig_id,
                "signature": label,
            })
    if outcome == "failure" and not failures:
        sig_id, label = signature_for(
            "workflow-failure", "ci", attempt["workflow"], None,
            str(run_conclusion or "failure"))
        failures.append({
            "workflow": attempt["workflow"],
            "attempt": attempt["attempt"],
            "run_id": attempt["run_id"],
            "job_id": None,
            "job": None,
            "step": None,
            "conclusion": run_conclusion or "failure",
            "signature_id": sig_id,
            "signature": label,
        })
    attempt["failures"] = failures
    return attempt


def max_concurrency(jobs):
    events = []
    for job in jobs:
        start = job.get("started_at")
        end = job.get("completed_at")
        if start is None or end is None:
            continue
        events.append((start, 1))
        events.append((end, -1))
    events.sort(key=lambda item: (item[0], item[1]))
    current = peak = 0
    for _time, delta in events:
        current += delta
        peak = max(peak, current)
    return peak


def is_nightly(attempt):
    return (attempt.get("event") == "schedule" or
            "nightly" in (attempt.get("workflow") or "").lower())


def build_revisions(attempts, required_workflows):
    by_revision = {}
    for attempt in attempts:
        if attempt.get("workflow") not in required_workflows:
            continue
        sha = attempt.get("revision") or f"unknown-{attempt.get('run_id')}"
        by_revision.setdefault(sha, {}).setdefault(
            attempt["workflow"], []).append(attempt)
    revisions = []
    for sha in sorted(by_revision):
        workflows = by_revision[sha]
        revision_attempts = []
        branch = ""
        event = ""
        for name in sorted(workflows):
            ordered = sorted(
                workflows[name],
                key=lambda a: (a["attempt"], a.get("created_at") or 0,
                               a["run_id"] or ""))
            workflows[name] = ordered
            revision_attempts.extend(ordered)
            if not branch:
                branch = ordered[0].get("branch") or ""
            if not event:
                event = ordered[0].get("event") or ""
        all_jobs = [job for att in revision_attempts for job in att.get("jobs", [])]
        player_tier = any(
            (job.get("conclusion") or "") != "skipped" and
            PLAYER_JOB_RE.search(job.get("name") or "")
            for job in all_jobs)
        missing = []
        first_attempts = {}
        for workflow in required_workflows:
            if workflow not in workflows:
                missing.append(f"required workflow missing: {workflow}")
                continue
            first_attempts[workflow] = workflows[workflow][0]
        for workflow, ordered in workflows.items():
            for attempt in ordered:
                for item in attempt.get("missing") or []:
                    missing.append(item)
        first_failures = []
        first_outcome = "success"
        for workflow in required_workflows:
            att = first_attempts.get(workflow)
            if att is None:
                first_outcome = "incomplete"
                continue
            if att["outcome"] == "failure":
                first_outcome = "failure"
                for failure in att.get("failures") or []:
                    entry = dict(failure)
                    entry["workflow"] = workflow
                    first_failures.append(entry)
            elif att["outcome"] == "cancelled":
                if first_outcome == "success":
                    first_outcome = "cancelled"
            elif att["outcome"] == "incomplete":
                if first_outcome == "success":
                    first_outcome = "incomplete"
        first_complete = (
            len(first_attempts) == len(required_workflows) and
            all(att.get("complete") for att in first_attempts.values()) and
            all(att["outcome"] != "cancelled"
                for att in first_attempts.values()))
        first_seconds = None
        queue_seconds = None
        if first_attempts:
            created = [att.get("created_at") for att in first_attempts.values()
                       if att.get("created_at") is not None]
            starts = [att.get("first_started_at") for att in first_attempts.values()
                      if att.get("first_started_at") is not None]
            ends = [att.get("last_result_at") for att in first_attempts.values()
                    if att.get("last_result_at") is not None]
            if created and starts:
                queue_seconds = max(0.0, min(starts) - min(created))
            if (first_complete and created and ends):
                first_seconds = max(0.0, max(ends) - min(created))
        cancelled_events = [
            item for att in revision_attempts
            for item in (att.get("cancelled_jobs") or [])
        ]
        if any(att["outcome"] == "cancelled" for att in revision_attempts):
            for att in revision_attempts:
                if att["outcome"] == "cancelled" and not att.get("cancelled_jobs"):
                    cancelled_events.append({
                        "workflow": att["workflow"],
                        "run_id": att["run_id"],
                        "attempt": att["attempt"],
                        "job_id": None,
                        "job": None,
                        "conclusion": "cancelled",
                    })
        retry_count = sum(max(0, len(ordered) - 1)
                          for ordered in workflows.values())
        final_attempts = {
            name: ordered[-1] for name, ordered in workflows.items()
            if ordered
        }
        green = (
            len(final_attempts) == len(required_workflows) and
            all(att["outcome"] == "success"
                for att in final_attempts.values()))
        time_to_green = None
        if green:
            created = [workflows[name][0].get("created_at")
                       for name in required_workflows
                       if workflows.get(name) and
                       workflows[name][0].get("created_at") is not None]
            ends = [final_attempts[name].get("last_result_at")
                    for name in required_workflows
                    if name in final_attempts and
                    final_attempts[name].get("last_result_at") is not None]
            if created and ends:
                time_to_green = max(0.0, max(ends) - min(created))
            else:
                missing.append("green revision missing creation or completion timestamp")
        workers = []
        max_conc = 0
        for att in revision_attempts:
            workers.extend(att.get("parallel_workers") or [])
            max_conc = max(max_conc, att.get("max_concurrency") or 0)
        first_cancelled = any(
            first_attempts[name]["outcome"] == "cancelled"
            for name in first_attempts)
        revision = {
            "revision": sha,
            "branch": branch,
            "event": event,
            "player_tier": player_tier,
            "first_attempt_outcome": first_outcome,
            "first_attempt_complete": first_complete,
            "first_attempt_seconds": first_seconds,
            "queue_seconds": queue_seconds,
            "first_failures": first_failures,
            "retries": retry_count,
            "retried": retry_count > 0,
            "green": green,
            "time_to_green_seconds": time_to_green,
            "cancelled": first_cancelled or bool(cancelled_events),
            "cancellations": cancelled_events,
            "parallel_workers": workers,
            "max_concurrency": max_conc,
            "missing": missing,
            "workflow_attempts": [
                {
                    "workflow": att["workflow"],
                    "run_id": att["run_id"],
                    "attempt": att["attempt"],
                    "outcome": att["outcome"],
                    "cancelled": att["cancelled"],
                    "complete": att["complete"],
                    "created_at": iso(att.get("created_at")),
                    "queue_seconds": att.get("queue_seconds"),
                    "elapsed_seconds": att.get("elapsed_seconds"),
                    "max_concurrency": att.get("max_concurrency") or 0,
                    "workers": att.get("workers") or [],
                    "failures": att.get("failures") or [],
                    "cancelled_jobs": att.get("cancelled_jobs") or [],
                }
                for att in revision_attempts
            ],
        }
        revisions.append(revision)
    return revisions


def aggregate_revisions(revisions):
    player = [rev for rev in revisions if rev["player_tier"]]
    completed = [
        rev for rev in player
        if rev["first_attempt_complete"] and
        rev["first_attempt_seconds"] is not None and
        rev["first_attempt_outcome"] != "cancelled" and
        not any(att["cancelled"] and att["attempt"] == 1
                for att in rev["workflow_attempts"])
    ]
    first_values = [rev["first_attempt_seconds"] for rev in completed]
    queue_values = [
        rev["queue_seconds"] for rev in completed
        if rev["queue_seconds"] is not None
    ]
    green = [
        rev for rev in player
        if rev["green"] and rev["time_to_green_seconds"] is not None
    ]
    green_values = [rev["time_to_green_seconds"] for rev in green]
    failure_revisions = [
        rev for rev in player
        if rev["first_attempt_outcome"] == "failure"
    ]
    known_first = [
        rev for rev in player
        if rev["first_attempt_outcome"] in ("success", "failure")
    ]
    cancellations = [
        {
            "revision": rev["revision"],
            "workflow": event.get("workflow"),
            "attempt": event.get("attempt"),
            "job": event.get("job"),
            "conclusion": event.get("conclusion"),
        }
        for rev in revisions
        for event in rev.get("cancellations") or []
    ]
    cancelled_revisions = sorted({
        rev["revision"] for rev in revisions
        if rev.get("cancelled") or rev.get("cancellations")
    })
    missing_data = []
    for rev in revisions:
        for item in rev.get("missing") or []:
            missing_data.append(f"{rev['revision'][:12]}: {item}")
    return {
        "sample_size_revisions": len(revisions),
        "player_revision_count": len(player),
        "non_player_revision_count": len(revisions) - len(player),
        "player_sample_size": len(completed),
        "player_first_attempt_median_seconds": nearest_rank(first_values, 50),
        "player_first_attempt_p95_seconds": nearest_rank(first_values, 95),
        "queue_sample_size": len(queue_values),
        "queue_median_seconds": nearest_rank(queue_values, 50),
        "queue_p95_seconds": nearest_rank(queue_values, 95),
        "green_sample_size": len(green),
        "time_to_green_median_seconds": nearest_rank(green_values, 50),
        "time_to_green_p95_seconds": nearest_rank(green_values, 95),
        "first_attempt_failure_count": len(failure_revisions),
        "first_attempt_failure_revisions": [
            {
                "revision": rev["revision"],
                "branch": rev["branch"],
                "first_failures": rev["first_failures"],
            }
            for rev in failure_revisions
        ],
        "first_attempt_failure_denominator": len(known_first),
        "first_attempt_failure_rate": (
            len(failure_revisions) / len(known_first) if known_first else None),
        "retry_count": sum(rev["retries"] for rev in player),
        "retried_revisions": [
            rev["revision"] for rev in player if rev["retried"]
        ],
        "cancelled_revision_count": len(cancelled_revisions),
        "cancelled_revisions": cancelled_revisions,
        "cancellation_count": len(cancellations),
        "cancellations": cancellations,
        "missing_data": missing_data,
    }


def github_occurrences(revisions, attempts, occurrences):
    del revisions
    for attempt in attempts:
        if is_nightly(attempt) or attempt.get("outcome") != "failure":
            continue
        for failure in attempt.get("failures") or []:
            obs = {
                "kind": "job-failure",
                "phase": "ci",
                "test": f"{attempt['workflow']} / {failure.get('job')}",
                "case": failure.get("step"),
                "detail": failure.get("signature"),
                "status": failure.get("conclusion"),
                "source": f"github:{attempt.get('revision')}",
            }
            add_occurrence(
                occurrences, obs,
                f"github:{attempt.get('revision')}",
                occurred_at=attempt.get("created_at"),
                revision=attempt.get("revision"))


def build_overnight(attempts, occurrences, pr_signature_ids, baseline):
    failures = []
    missing = []
    latest_green = None
    nightly_attempts = [att for att in attempts if is_nightly(att)]
    for attempt in nightly_attempts:
        if attempt.get("outcome") == "success":
            if (attempt.get("last_result_at") is not None and
                    (latest_green is None or
                     attempt["last_result_at"] > latest_green["completed"])):
                latest_green = {
                    "revision": attempt.get("revision"),
                    "workflow": attempt.get("workflow"),
                    "completed": attempt["last_result_at"],
                    "completed_at": iso(attempt["last_result_at"]),
                }
        if attempt.get("jobs_missing"):
            missing.append(
                f"nightly run {attempt.get('run_id')} has no job metadata")
        for failure in attempt.get("failures") or []:
            entry = {
                "source": "github",
                "revision": attempt.get("revision"),
                "workflow": attempt.get("workflow"),
                "run_id": attempt.get("run_id"),
                "attempt": attempt.get("attempt"),
                "job": failure.get("job"),
                "step": failure.get("step"),
                "conclusion": failure.get("conclusion"),
                "signature_id": failure.get("signature_id"),
                "signature": failure.get("signature"),
                "test": None,
                "case": None,
                "quarantined": False,
                "expired_quarantine": False,
            }
            failures.append(entry)
    baseline_nightly = set()
    if baseline:
        for entry in (baseline.get("overnight_regressions") or {}).get(
                "failures", []):
            if entry.get("signature_id"):
                baseline_nightly.add(entry["signature_id"])
    for item in occurrences:
        obs = item.get("raw") or {}
        if not obs.get("nightly"):
            continue
        entry = {
            "source": item["source"],
            "revision": item.get("revision"),
            "workflow": "nightly",
            "run_id": None,
            "attempt": None,
            "job": None,
            "step": None,
            "conclusion": obs.get("status"),
            "signature_id": item["id"],
            "signature": item["signature"],
            "test": item.get("test"),
            "case": item.get("case"),
            "detail": item.get("detail"),
            "quarantined": bool(obs.get("quarantine_status") == "active"),
            "expired_quarantine": bool(obs.get("quarantine_expired")),
        }
        failures.append(entry)
    for entry in failures:
        entry["seen_in_pr_sample"] = entry["signature_id"] in pr_signature_ids
        entry["in_baseline"] = (
            entry["signature_id"] in baseline_nightly
            if baseline is not None else None)
        entry["overnight_regression"] = (
            not entry["seen_in_pr_sample"] and
            not entry["quarantined"])
        entry["new_vs_baseline"] = (
            entry["signature_id"] not in baseline_nightly
            if baseline is not None else None)
    status = "unknown" if not nightly_attempts and not failures else "known"
    if status == "unknown":
        missing.append(
            "no nightly run metadata or nightly reports supplied; "
            "overnight regressions unknown")
    return {
        "status": status,
        "nightly_attempt_count": len(nightly_attempts),
        "latest_nightly_green": latest_green,
        "failures": failures,
        "new_overnight_regressions": [
            entry for entry in failures if entry["overnight_regression"]
        ],
        "missing": missing,
    }


def compare_metric(current, baseline):
    if baseline is None:
        return {"current": current, "baseline": None, "delta": None,
                "status": "missing_baseline"}
    if current is None:
        return {"current": None, "baseline": baseline, "delta": None,
                "status": "missing_current"}
    if isinstance(current, (int, float)) and isinstance(baseline, (int, float)):
        return {"current": current, "baseline": baseline,
                "delta": current - baseline, "status": "known"}
    return {"current": current, "baseline": baseline,
            "delta": None,
            "status": "known" if current == baseline else "changed"}


def baseline_comparison(report, baseline):
    if baseline is None:
        return None
    cur = report["github"]["aggregate"]
    base = baseline.get("github", {}).get("aggregate", {})
    metrics = {}
    fields = [
        "sample_size_revisions", "player_sample_size",
        "player_first_attempt_median_seconds",
        "player_first_attempt_p95_seconds",
        "queue_sample_size", "queue_median_seconds", "queue_p95_seconds",
        "green_sample_size", "time_to_green_median_seconds",
        "time_to_green_p95_seconds", "first_attempt_failure_count",
        "first_attempt_failure_rate", "retry_count",
        "cancelled_revision_count", "cancellation_count",
    ]
    for field in fields:
        metrics[field] = compare_metric(cur.get(field), base.get(field))
    current_sigs = {item["id"] for item in report.get("signatures", [])}
    baseline_sigs = {
        item.get("id") for item in baseline.get("signatures", [])
        if isinstance(item, dict)
    }
    current_nightly = {
        item.get("signature_id")
        for item in report["overnight_regressions"].get("failures", [])
        if item.get("signature_id")
    }
    baseline_nightly = {
        item.get("signature_id")
        for item in (baseline.get("overnight_regressions") or {}).get(
            "failures", [])
        if item.get("signature_id")
    }
    return {
        "baseline_schema": baseline.get("schema"),
        "metrics": metrics,
        "new_failure_signatures": sorted(current_sigs - baseline_sigs),
        "resolved_failure_signatures": sorted(baseline_sigs - current_sigs),
        "new_overnight_signatures": sorted(
            current_nightly - baseline_nightly),
        "resolved_overnight_signatures": sorted(
            baseline_nightly - current_nightly),
        "missing_data_count": compare_metric(
            len(report.get("missing_data", [])),
            len(baseline.get("missing_data", []))),
    }


def render_text(report):
    lines = []
    lines.append("verification metrics")
    lines.append(f"generated: {report['generated_at']}")
    lines.append("")
    lines.append("local results")
    if not report["local"]["sources"]:
        lines.append("  sources: none (local result data unknown)")
    else:
        for source in report["local"]["sources"]:
            tag = "nightly" if source.get("nightly") else "local"
            lines.append(
                f"  {tag}: {source['label']} status={source['status']} "
                f"elapsed={fmt_seconds(source.get('elapsed'))} "
                f"failures={source.get('failures')} "
                f"previous_failures={source.get('previous_failures')}")
    phases = report["local"].get("phases") or []
    if phases:
        lines.append("  phases:")
        for entry in phases:
            lines.append(
                f"    {entry['phase']} {entry['status']} "
                f"{fmt_seconds(entry['elapsed'])}")
        lines.append(
            f"  local phase total: "
            f"{fmt_seconds(report['local'].get('phase_total_seconds'))}")
    else:
        lines.append("  phases: unknown (no phases.log supplied)")
    slow = report["local"]["slow_tests"]
    lines.append(f"  slow tests (top {len(slow['tests'])} of "
                 f"{slow['total_tests']}; parallel durations not summed):")
    if not slow["tests"]:
        lines.append("    unknown (no Meson result durations supplied)")
    for item in slow["tests"]:
        lines.append(
            f"    {item['name']}: median={fmt_seconds(item['median'])} "
            f"p95={fmt_seconds(item['p95'])} max={fmt_seconds(item['max'])} "
            f"samples={item['samples']}")
    if slow.get("missing_duration_tests"):
        lines.append(
            f"    missing duration entries: {slow['missing_duration_tests']}")
    reruns = report["local"]["reruns"]
    if reruns["status"] == "unknown":
        lines.append("  reruns: unknown (no local report supplied)")
    else:
        lines.append(
            f"  reruns: {reruns['count']} reports preserved first failures; "
            f"later_success={reruns['later_success']}")
        for item in reruns.get("first_failures") or []:
            lines.append(
                f"    first failure: {item['signature']} "
                f"later={item.get('later_result') or 'unknown'}")
    quarantine = report["quarantine"]
    lines.append(f"  quarantine: {quarantine['status']}")
    if quarantine.get("reason"):
        lines.append(f"    {quarantine['reason']}")
    for entry in quarantine.get("entries", []):
        lines.append(
            f"    {entry.get('test')} case={entry.get('case') or '*'} "
            f"expires={entry.get('expires')} status={entry['status']} "
            f"issue={entry.get('issue') or 'unknown'}")
    lines.append(
        f"  quarantined active failures: "
        f"{len(quarantine.get('active_failures', []))}")
    lines.append(
        f"  expired quarantine failures: "
        f"{len(quarantine.get('expired_failures', []))}")
    sigs = report.get("signatures") or []
    lines.append(f"failure signatures: {len(sigs)}")
    if not sigs:
        lines.append("  none recorded (missing data may remain)")
    for item in sigs[:20]:
        lines.append(
            f"  [{item['id']}] count={item['count']} {item['signature']}")
    lines.append("")
    lines.append("GitHub revisions")
    revisions = report["github"]["revisions"]
    if not revisions:
        lines.append("  none (no required workflow metadata supplied)")
    for rev in revisions:
        lines.append(
            f"  {rev['revision'][:12]} branch={rev['branch'] or 'unknown'} "
            f"event={rev['event'] or 'unknown'} "
            f"player_tier={rev['player_tier']} "
            f"first_attempt={rev['first_attempt_outcome']} "
            f"retries={rev['retries']} green={rev['green']}")
        lines.append(
            f"    first_attempt_seconds="
            f"{fmt_seconds(rev['first_attempt_seconds'])} "
            f"queue_seconds={fmt_seconds(rev['queue_seconds'])} "
            f"time_to_green_seconds="
            f"{fmt_seconds(rev['time_to_green_seconds'])}")
        lines.append(
            f"    parallel_workers={len(rev['parallel_workers'])} "
            f"max_concurrency={rev['max_concurrency']} "
            f"(worker times listed, not summed)")
        for worker in rev["parallel_workers"]:
            lines.append(
                f"      {worker['workflow']} attempt={worker['attempt']} "
                f"{worker['job']}: {fmt_seconds(worker['seconds'])} "
                f"{worker['conclusion'] or 'unknown'}")
        for failure in rev.get("first_failures") or []:
            lines.append(
                f"    first failure: {failure.get('workflow')} / "
                f"{failure.get('job')}"
                + (f" / {failure.get('step')}" if failure.get("step") else "")
                + f" ({failure.get('conclusion')})")
        for event in rev.get("cancellations") or []:
            lines.append(
                f"    cancellation: {event.get('workflow')} "
                f"attempt={event.get('attempt')} "
                f"job={event.get('job') or 'run'} "
                f"{event.get('conclusion')}")
        for item in rev.get("missing") or []:
            lines.append(f"    missing: {item}")
        lines.append("    workflow attempts:")
        for att in rev["workflow_attempts"]:
            lines.append(
                f"      {att['workflow']} attempt={att['attempt']} "
                f"outcome={att['outcome']} "
                f"elapsed={fmt_seconds(att['elapsed_seconds'])} "
                f"queue={fmt_seconds(att['queue_seconds'])} "
                f"workers={len(att['workers'])}")
    agg = report["github"]["aggregate"]
    lines.append("")
    lines.append("aggregate")
    lines.append(f"  sample size revisions: {agg['sample_size_revisions']} "
                 f"(player {agg['player_revision_count']}, "
                 f"non-player {agg['non_player_revision_count']})")
    lines.append(
        f"  player-only sample size (completed first attempts): "
        f"{agg['player_sample_size']}")
    lines.append(
        f"  player-only median first-attempt required-result time: "
        f"{fmt_seconds(agg['player_first_attempt_median_seconds'])}")
    lines.append(
        f"  player-only p95 first-attempt required-result time: "
        f"{fmt_seconds(agg['player_first_attempt_p95_seconds'])}")
    lines.append(
        f"  queue time sample={agg['queue_sample_size']} "
        f"median={fmt_seconds(agg['queue_median_seconds'])} "
        f"p95={fmt_seconds(agg['queue_p95_seconds'])}")
    lines.append(
        f"  time to green sample={agg['green_sample_size']} "
        f"median={fmt_seconds(agg['time_to_green_median_seconds'])} "
        f"p95={fmt_seconds(agg['time_to_green_p95_seconds'])}")
    lines.append(
        f"  first attempt failures: {agg['first_attempt_failure_count']} "
        f"of {agg['first_attempt_failure_denominator']} known "
        f"(rate={agg['first_attempt_failure_rate'] if agg['first_attempt_failure_rate'] is not None else 'unknown'})")
    for item in agg["first_attempt_failure_revisions"]:
        names = [
            f"{f.get('workflow')}/{f.get('job')}"
            + (f"/{f.get('step')}" if f.get("step") else "")
            for f in item["first_failures"]
        ]
        lines.append(
            f"    {item['revision'][:12]}: "
            f"{', '.join(names) or 'unknown failure'}")
    lines.append(
        f"  retries: {agg['retry_count']} across "
        f"{len(agg['retried_revisions'])} revisions")
    lines.append(
        f"  cancellations separately: {agg['cancellation_count']} events in "
        f"{agg['cancelled_revision_count']} revisions")
    for event in agg["cancellations"]:
        lines.append(
            f"    {event['revision'][:12]} {event.get('workflow')} "
            f"attempt={event.get('attempt')} "
            f"job={event.get('job') or 'run'} {event.get('conclusion')}")
    lines.append("")
    overnight = report["overnight_regressions"]
    lines.append(f"overnight regressions: {overnight['status']}")
    if overnight.get("latest_nightly_green"):
        green = overnight["latest_nightly_green"]
        lines.append(
            f"  latest nightly green: {str(green.get('revision'))[:12]} "
            f"{green.get('completed_at')}")
    if not overnight["failures"]:
        lines.append("  failures: none recorded")
    for item in overnight["failures"]:
        lines.append(
            f"  {item['signature']} regression="
            f"{item['overnight_regression']} "
            f"seen_in_pr={item['seen_in_pr_sample']} "
            f"quarantined={item['quarantined']}")
    for item in overnight.get("missing") or []:
        lines.append(f"  missing: {item}")
    comparison = report.get("baseline_comparison")
    lines.append("")
    lines.append("baseline comparison")
    if comparison is None:
        lines.append("  unknown (no baseline supplied)")
    else:
        for name, item in comparison["metrics"].items():
            lines.append(
                f"  {name}: current={item['current']} "
                f"baseline={item['baseline']} delta={item['delta']} "
                f"status={item['status']}")
        lines.append(
            f"  new failure signatures: "
            f"{comparison['new_failure_signatures'] or 'none'}")
        lines.append(
            f"  resolved failure signatures: "
            f"{comparison['resolved_failure_signatures'] or 'none'}")
        lines.append(
            f"  new overnight signatures: "
            f"{comparison['new_overnight_signatures'] or 'none'}")
        lines.append(
            f"  resolved overnight signatures: "
            f"{comparison['resolved_overnight_signatures'] or 'none'}")
    lines.append("")
    lines.append("missing data")
    missing = report.get("missing_data") or []
    if not missing:
        lines.append("  none (all requested measurements present)")
    for item in missing:
        lines.append(f"  {item}")
    return "\n".join(lines) + "\n"


def render_markdown(report):
    text = render_text(report)
    lines = ["## Verification metrics", ""]
    for line in text.splitlines():
        if line.startswith("verification metrics") or line.startswith("generated:"):
            continue
        if not line:
            lines.append("")
            continue
        if line.startswith("  "):
            lines.append("  " + line)
        else:
            lines.append(f"### {line}")
            lines.append("")
    return "\n".join(lines).rstrip() + "\n"


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--github", action="append", default=[],
                        help="GitHub run/attempt/job metadata JSON")
    parser.add_argument("--local-dir", action="append", default=[],
                        help="local verification-logs or archive log directory")
    parser.add_argument("--nightly-dir", action="append", default=[],
                        help="local nightly report or result directory")
    parser.add_argument("--nightly-report", action="append", default=[],
                        help="nightly report.json/report.txt file")
    parser.add_argument("--quarantine",
                        help="JSON quarantine manifest with test/case/expires")
    parser.add_argument("--baseline",
                        help="previous verification-metrics --json output")
    parser.add_argument("--required-workflow", action="append", default=[],
                        help="required workflow name (default CI and Release gates)")
    parser.add_argument("--now", help="override current UTC date (YYYY-MM-DD)")
    parser.add_argument("--slow-limit", type=int, default=10)
    parser.add_argument("--format", choices=("text", "json", "markdown"),
                        default="text")
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--json-output")
    parser.add_argument("--strict", action="store_true",
                        help="exit 1 when missing data is recorded")
    args = parser.parse_args(argv)
    if args.format == "text" and args.json:
        args.format = "json"
    required_workflows = args.required_workflow or list(DEFAULT_REQUIRED_WORKFLOWS)
    now_date = date.fromisoformat(args.now) if args.now else datetime.now(
        timezone.utc).date()

    occurrences = []
    nightly_paths = list(args.nightly_dir) + list(args.nightly_report)
    local = collect_local(args.local_dir, nightly_paths, occurrences)
    local["slow_tests"] = aggregate_slow_tests(local["tests"], args.slow_limit)
    attempts_raw, missing_github_files = load_github(args.github)
    attempts = [compute_attempt(attempt) for attempt in attempts_raw]
    for path in missing_github_files:
        local["failures"].append({
            "kind": "missing-input", "phase": "ci", "test": None,
            "case": None, "detail": f"cannot read GitHub metadata: {path}",
            "previous": False, "source": path, "nightly": False,
        })
    revisions = build_revisions(attempts, required_workflows)
    aggregate = aggregate_revisions(revisions)
    github_occurrences(revisions, attempts, occurrences)
    quarantine = parse_quarantine(args.quarantine, now_date)
    match_quarantine(quarantine, occurrences)

    signatures = aggregate_signatures(occurrences)
    pr_signature_ids = {
        occ["id"] for occ in occurrences
        if not (occ.get("raw") or {}).get("nightly")
    }
    baseline = read_json(args.baseline) if args.baseline else None
    if args.baseline and baseline is None:
        missing_baseline = f"cannot read baseline: {args.baseline}"
    else:
        missing_baseline = None
    overnight = build_overnight(attempts, occurrences, pr_signature_ids,
                                baseline)
    missing_data = []
    missing_data.extend(aggregate.get("missing_data") or [])
    missing_data.extend(overnight.get("missing") or [])
    missing_data.extend(
        f"cannot read github metadata: {path}"
        for path in missing_github_files)
    if missing_baseline:
        missing_data.append(missing_baseline)
    if quarantine["status"] == "unknown":
        missing_data.append(
            f"quarantine unknown: {quarantine.get('reason', 'no manifest')}")
    if not args.github:
        missing_data.append("no GitHub run metadata supplied")
    elif not revisions:
        missing_data.append(
            "no completed required workflow revisions found for: "
            + ", ".join(required_workflows))
    if not args.local_dir and not args.nightly_dir and not args.nightly_report:
        missing_data.append("no local result directory supplied")
    for report in local["sources"]:
        if report.get("elapsed") is None:
            missing_data.append(
                f"local report elapsed unknown: {report['label']}")
    if local.get("phase_total_seconds") is None and not local.get("phases"):
        missing_data.append("local phase durations unknown (no phases.log)")
    if local["slow_tests"]["missing_duration_tests"]:
        missing_data.append(
            f"{local['slow_tests']['missing_duration_tests']} test results "
            f"lack duration")
    if args.quarantine:
        for entry in quarantine.get("entries", []):
            if entry["status"].startswith("invalid"):
                missing_data.append(
                    f"quarantine entry {entry.get('test')}: {entry['status']}")
    report = {
        "schema": 1,
        "generated_at": datetime.now(timezone.utc).strftime(
            "%Y-%m-%dT%H:%M:%SZ"),
        "required_workflows": required_workflows,
        "local": local,
        "github": {
            "revisions": revisions,
            "aggregate": aggregate,
        },
        "quarantine": quarantine,
        "signatures": signatures,
        "overnight_regressions": overnight,
        "baseline_comparison": None,
        "missing_data": missing_data,
    }
    report["baseline_comparison"] = baseline_comparison(report, baseline)
    if args.format == "json":
        print(json.dumps(report, indent=2, sort_keys=True))
    elif args.format == "markdown":
        print(render_markdown(report), end="")
    else:
        print(render_text(report), end="")
    if args.json_output:
        try:
            output = Path(args.json_output)
            output.parent.mkdir(parents=True, exist_ok=True)
            output.write_text(
                json.dumps(report, indent=2, sort_keys=True) + "\n",
                encoding="utf-8")
        except OSError as exc:
            print(f"error: cannot write JSON metrics {args.json_output}: {exc}",
                  file=sys.stderr)
            return 1
    if args.strict and missing_data:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
