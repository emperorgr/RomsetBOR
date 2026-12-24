#!/usr/bin/env python3
"""Generate docs/TESTED-GAMES.md from the read-only RomsetBOR test results.

The input is the sanitized RomsetStudio.testresults.json database (names,
engines, gameplay verdicts, log scores and direct-cheat checks).  The script
never writes to its inputs and never emits file-system paths.

An optional convenience argument, --sweep-results, accepts a read-only
results.jsonl from a full-library cheat sweep so the start-as column can be
filled where the test-results database itself has no start_as entry.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import sys
from collections import Counter
from pathlib import Path

CHEATS = [
    ("lives", "lives"),
    ("credits", "credits"),
    ("health", "health"),
    ("onehit", "one-hit"),
    ("unlock", "unlock"),
    ("start_as", "start-as"),
]
CORE_CHECKS = ("lives", "credits", "health", "onehit")


def load_results(path: Path):
    with path.open("r", encoding="utf-8-sig") as f:
        data = json.load(f)
    records = data.get("records", {})
    if not isinstance(records, dict):
        records = {str(i): r for i, r in enumerate(records)}
    items = []
    for key in sorted(records.keys()):
        rec = records[key]
        name = rec.get("name") or key
        sha = (rec.get("sha256") or "").strip().lower()
        result = rec.get("result") or {}
        items.append({"name": name, "sha256": sha, "result": result})
    return data, items


def load_sweep(path: Path):
    """Map normalized game names to the sweep's start_as status."""
    statuses = {}
    if not path or not path.is_file():
        return statuses
    with path.open("r", encoding="utf-8-sig") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            try:
                row = json.loads(line)
            except json.JSONDecodeError:
                continue
            cheats = row.get("cheats") or {}
            start = cheats.get("start_as") or cheats.get("start-as") or {}
            status = start.get("status")
            name = row.get("name") or ""
            if not name or not status:
                continue
            for key in match_keys(name):
                statuses.setdefault(key, status)
    return statuses


def _base_name(name: str) -> str:
    name = name.replace("\\", "/").split("/")[-1]
    name = re.sub(r"\.pak$", "", name, flags=re.IGNORECASE).strip()
    return name


def match_keys(name: str):
    base = _base_name(name).lower()
    exact = re.sub(r"[^a-z0-9]+", "", base)
    keys = []
    if exact:
        keys.append("e:" + exact)
    # Remove bracketed version/build tags, version tokens and punctuation.
    core = re.sub(r"\[[^\]]*(?:v(?:er)?\.?\s*\d|build\s*\d|x{2,}\d*)[^\]]*\]", " ", base)
    core = re.sub(r"\[[^\]]*\]", " ", core)
    core = re.sub(r"\b(?:ver(?:sion)?\.?|v\.?)\s*\d+(?:[._-]\d+)*\b", " ", core)
    core = re.sub(r"\bbuild\s*\d+\b", " ", core)
    core = re.sub(r"[^a-z0-9]+", "", core)
    if core:
        keys.append("c:" + core)
    return keys


def extract_pak_version(name: str) -> str:
    base = _base_name(name)
    # Prefer a bracketed OpenBOR build tag, for example [V.3.0 Build 4086].
    brackets = [m.group(1).strip() for m in re.finditer(r"\[([^\]]+)\]", base)]
    for text in brackets:
        low = text.lower()
        if "build" in low and re.search(r"\d", low):
            return re.sub(r"\s+", " ", text)
    # Otherwise use the first bracketed version tag, for example [Ver. 0.9] or [V2.1933].
    for text in brackets:
        low = text.lower()
        if re.search(r"\bv(?:er)?\.?\s*\d", low):
            return re.sub(r"\s+", " ", text)

    # Strip bracket punctuation from malformed names like "... Build 4086]".
    scan = base.replace("]", " ").replace("[", " ")
    patterns = [
        r"\b(V\.?\s*\d+\.\d+(?:\s*Build\s*\d+)?)",
        r"\b(V\d{1,2}(?:\.\d+)*)",
        r"\b(Ver(?:sion)?\.?\s*\d+(?:\.\d+)*)",
        r"\b(Build\s*\d+)",
    ]
    for pattern in patterns:
        m = re.search(pattern, scan, flags=re.IGNORECASE)
        if m:
            return re.sub(r"\s+", " ", m.group(1)).strip()

    m = re.search(r"(?:^|[\s._-])v(\d+(?:[._]\d+)*)\b", base, flags=re.IGNORECASE)
    if m:
        return "v" + m.group(1)
    return "—"


def escape_cell(text: str) -> str:
    text = str(text).replace("\\", "\\\\").replace("|", "\\|")
    text = re.sub(r"\s+", " ", text).strip()
    return text


def gameplay_ok(result) -> bool:
    gameplay = result.get("gameplay") or {}
    return result.get("tag") == "Working" and gameplay.get("tag") == "Gameplay OK"


def cheat_statuses(result):
    out = {}
    for check in result.get("cheat_checks") or []:
        name = (check.get("cheat") or "").strip().lower().replace("-", "_")
        if not name:
            continue
        out[name] = {
            "status": (check.get("status") or "").strip().upper(),
            "detail": (check.get("detail") or "").strip(),
        }
    return out


def start_as_status(result, start_map, name):
    checks = cheat_statuses(result)
    for key in ("start_as", "startas", "start-as"):
        if key in checks:
            return checks[key]["status"], checks[key].get("detail", "")
    for key in match_keys(name):
        if key in start_map:
            return start_map[key], ""
    return None, ""


def passes_all_tests(result, start_status) -> bool:
    if not gameplay_ok(result):
        return False
    if start_status in ("FAIL", "CRASH"):
        return False
    checks = cheat_statuses(result)
    for name in CORE_CHECKS:
        if checks.get(name, {}).get("status") != "PASS":
            return False
    unlock = checks.get("unlock", {}).get("status")
    if unlock not in ("PASS", "N/A"):
        return False
    for entry in checks.values():
        if entry["status"] in ("FAIL", "CRASH"):
            return False
    return True


def cheat_tokens(result, start_status) -> str:
    checks = cheat_statuses(result)
    passed = []
    for key, label in CHEATS:
        if key == "start_as":
            if start_status == "PASS":
                passed.append(label)
        elif checks.get(key, {}).get("status") == "PASS":
            passed.append(label)
    return ", ".join(passed) if passed else "—"


def failure_note(result, start_status) -> str:
    notes = []
    if not gameplay_ok(result):
        gameplay = result.get("gameplay") or {}
        failure = gameplay.get("failure") or gameplay.get("tag") or result.get("tag") or "not verified"
        notes.append(f"gameplay: {failure}")
        tries = result.get("tries") or []
        by_tag = {}
        for t in tries:
            tag = t.get("tag") or "?"
            eng = str(t.get("engine") or "?")
            by_tag.setdefault(tag, [])
            if eng not in by_tag[tag]:
                by_tag[tag].append(eng)
        if by_tag:
            bits = [f"{tag}: {', '.join(engs)}" for tag, engs in by_tag.items()]
            notes.append("engines tried: " + "; ".join(bits))
    else:
        checks = cheat_statuses(result)
        for key, label in CHEATS:
            if key == "start_as":
                status, detail = start_status, ""
            else:
                entry = checks.get(key)
                if not entry:
                    continue
                status, detail = entry["status"], entry.get("detail", "")
            if status in ("PASS", "N/A") or status is None:
                continue
            if status == "FAIL" or status == "CRASH":
                notes.append(f"{label}: {status}" + (f" ({detail})" if detail else ""))
        # Explain why the row is not in "Passes all tests".
        for key, label in CHEATS:
            if key == "start_as":
                if start_status in ("FAIL", "CRASH"):
                    notes.append(f"start-as: {start_status}")
                continue
            entry = checks.get(key)
            if not entry:
                continue
            status = entry["status"]
            if status == "N/A" and (key in CORE_CHECKS or key == "unlock"):
                detail = entry.get("detail", "")
                notes.append(f"{label}: N/A" + (f" ({detail})" if detail else ""))
        # De-duplicate while keeping order.
        deduped = []
        for n in notes:
            if n not in deduped:
                deduped.append(n)
        notes = deduped
    return "; ".join(notes) if notes else "—"


def render(data, items, start_map):
    # Add disambiguation suffix only for duplicate game names.
    name_counts = Counter(item["name"].lower() for item in items)
    rows = []
    cheat_pass = Counter()
    for item in items:
        result = item["result"]
        name = item["name"]
        start_status, _ = start_as_status(result, start_map, name)
        checks = cheat_statuses(result)
        for key, _label in CHEATS:
            if key == "start_as":
                if start_status == "PASS":
                    cheat_pass[key] += 1
            elif checks.get(key, {}).get("status") == "PASS":
                cheat_pass[key] += 1
        display_name = name
        if name_counts[name.lower()] > 1 and item["sha256"]:
            display_name = f"{name} [{item['sha256'][:8]}]"
        rows.append(
            {
                "name": display_name,
                "raw_name": name,
                "pak_version": extract_pak_version(name),
                "engine": result.get("engine") or "—",
                "gameplay": "Yes" if gameplay_ok(result) else "No",
                "log_score": (result.get("log_score") or {}).get("score"),
                "cheats": cheat_tokens(result, start_status),
                "all_pass": passes_all_tests(result, start_status),
                "start_status": start_status,
                "note": failure_note(result, start_status),
            }
        )

    rows.sort(key=lambda r: (r["raw_name"].lower(), r["name"].lower()))
    passing = [r for r in rows if r["all_pass"]]
    other = [r for r in rows if not r["all_pass"]]
    gameplay_passes = sum(1 for r in rows if r["gameplay"] == "Yes")

    lines = []
    lines.append("# Tested games — RomsetBOR 1.0 beta 7")
    lines.append("")
    lines.append(
        "Compatibility results recorded by RomsetBOR test runs and exported to the "
        "sanitized Romset Studio test-results database. No file paths are included."
    )
    lines.append("")
    version = data.get("version") or "unknown"
    generated = data.get("generated") or "unknown"
    lines.append(f"- Test-results version: **{version}** (generated {generated})")
    lines.append("- Release label: **RomsetBOR 1.0 beta 7**")
    lines.append("- The results were recorded with earlier builds; the games were not all run again for beta 7.")
    lines.append("- Columns: game name, pak version from the file name, engine used, gameplay pass, log score, cheats passed.")
    lines.append("")
    lines.append("## Summary")
    lines.append("")
    lines.append("| Metric | Count |")
    lines.append("|---|---:|")
    lines.append(f"| Games in the test results | {len(rows)} |")
    lines.append(f"| Gameplay passes (`Gameplay OK`) | {gameplay_passes} |")
    lines.append(f"| Passes all tests | {len(passing)} |")
    lines.append(f"| Other results | {len(other)} |")
    lines.append("")
    lines.append("| Cheat | PASS |")
    lines.append("|---|---:|")
    for key, label in CHEATS:
        lines.append(f"| {label} | {cheat_pass[key]} |")
    lines.append("")
    lines.append(
        "\"Passes all tests\" means gameplay reached `Gameplay OK` with the lives, credits, "
        "health and one-hit cheats passing, no FAIL/CRASH cheat result, and unlock either "
        "passing or not applicable (no secret characters). Cheats shown as — are not recorded "
        "as passing. A cheat marked N/A is explained in the notes of the other-results section. "
        "Start-as is filled where the cheat sweep recorded it."
    )
    lines.append("")
    lines.append(f"## Passes all tests ({len(passing)})")
    lines.append("")
    lines.append("| Game | Pak version | Engine | Gameplay | Log score | Cheats passed |")
    lines.append("|---|---|---|---|---:|---|")
    for r in passing:
        score = "—" if r["log_score"] is None else str(r["log_score"])
        lines.append(
            "| "
            + " | ".join(
                escape_cell(x)
                for x in (
                    r["name"],
                    r["pak_version"],
                    r["engine"],
                    r["gameplay"],
                    score,
                    r["cheats"],
                )
            )
            + " |"
        )
    lines.append("")
    lines.append(f"## Other results ({len(other)})")
    lines.append("")
    lines.append("| Game | Pak version | Engine | Gameplay | Log score | Cheats passed | Notes |")
    lines.append("|---|---|---|---|---:|---|---|")
    for r in other:
        score = "—" if r["log_score"] is None else str(r["log_score"])
        lines.append(
            "| "
            + " | ".join(
                escape_cell(x)
                for x in (
                    r["name"],
                    r["pak_version"],
                    r["engine"],
                    r["gameplay"],
                    score,
                    r["cheats"],
                    r["note"],
                )
            )
            + " |"
        )
    lines.append("")
    return "\n".join(lines)


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Generate docs/TESTED-GAMES.md from read-only RomsetBOR test results."
    )
    parser.add_argument(
        "--results",
        default="data/RomsetStudio.testresults.json",
        help="Path to the read-only test-results JSON (default: data/RomsetStudio.testresults.json)",
    )
    parser.add_argument(
        "--sweep-results",
        default="",
        help="Optional read-only cheat-sweep results.jsonl supplying start-as results",
    )
    parser.add_argument(
        "--out",
        default="docs/TESTED-GAMES.md",
        help="Output Markdown file (default: docs/TESTED-GAMES.md)",
    )
    args = parser.parse_args(argv)
    results_path = Path(args.results)
    if not results_path.is_file():
        parser.error(f"test results not found: {results_path}")
    data, items = load_results(results_path)
    start_map = load_sweep(Path(args.sweep_results)) if args.sweep_results else {}
    text = render(data, items, start_map)
    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(text, encoding="utf-8", newline="\n")

    # Brief console summary (also useful in CI logs).
    rows = text.count("\n| ")
    passing_count = 0
    in_passes = False
    for line in text.splitlines():
        if line.startswith("## Passes all tests"):
            in_passes = True
            continue
        if line.startswith("## Other results"):
            in_passes = False
        if in_passes and line.startswith("| ") and not line.startswith("| Game") and not line.startswith("|---"):
            passing_count += 1
    print(
        f"wrote {out_path}: {len(items)} games, {passing_count} pass all tests, "
        f"{len(items) - passing_count} other"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
