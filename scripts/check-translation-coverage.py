#!/usr/bin/env python3
"""Check that every translatable string in the sources exists in storyboard_zh.ts.

`lupdate` is only used to enumerate source strings; it always writes to a temp
file, so the hand-maintained translations/storyboard_zh.ts is never touched.

Usage:
  python3 scripts/check-translation-coverage.py [--lupdate PATH]

Exit code 0 when nothing is missing, 1 otherwise (missing entries are listed).
"""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PROJECT_TS = os.path.join(ROOT, "translations", "storyboard_zh.ts")


def parse_ts(path: str) -> tuple[set[tuple[str, str]], set[str]]:
    pairs: set[tuple[str, str]] = set()
    sources: set[str] = set()
    tree = ET.parse(path)
    for context in tree.getroot().findall("context"):
        name_el = context.find("name")
        context_name = name_el.text if name_el is not None and name_el.text else ""
        for message in context.findall("message"):
            source_el = message.find("source")
            if source_el is None or not source_el.text:
                continue
            pairs.add((context_name, source_el.text))
            sources.add(source_el.text)
    return pairs, sources


def find_lupdate(explicit: str | None) -> str:
    if explicit:
        return explicit
    found = shutil.which("lupdate")
    if found:
        return found
    for root in ("D:/Qt", "D:\\Qt", "/opt/Qt"):
        if not os.path.isdir(root):
            continue
        for name in sorted(os.listdir(root), reverse=True):
            for suffix in ("mingw_64", "gcc_64", "macos"):
                candidate = os.path.join(root, name, suffix, "bin", "lupdate.exe" if os.name == "nt" else "lupdate")
                if os.path.isfile(candidate):
                    return candidate
    sys.exit("lupdate not found; pass --lupdate <path>")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--lupdate", default=None)
    args = parser.parse_args()

    lupdate = find_lupdate(args.lupdate)
    with tempfile.TemporaryDirectory() as tmp:
        probe = os.path.join(tmp, "probe.ts")
        subprocess.run(
            [lupdate, os.path.join(ROOT, "src"), "-ts", probe, "-no-obsolete"],
            cwd=ROOT,
            check=True,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        probe_pairs, probe_sources = parse_ts(probe)

    project_pairs, _ = parse_ts(PROJECT_TS)
    project_sources = {source for _, source in project_pairs}

    missing = sorted(pair for pair in probe_pairs if pair not in project_pairs)
    wrong_context = [(context, source) for context, source in missing if source in project_sources]
    absent = [(context, source) for context, source in missing if source not in project_sources]

    print(f"probe strings: {len(probe_sources)}  project strings: {len(project_sources)}")
    print(f"missing pairs: {len(missing)}  absent: {len(absent)}  context mismatch: {len(wrong_context)}")
    for context, source in absent:
        print(f"ABSENT   [{context}] {source}")
    for context, source in wrong_context:
        print(f"CONTEXT  [{context}] {source}")

    return 0 if not missing else 1


if __name__ == "__main__":
    sys.exit(main())
