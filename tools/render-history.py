#!/usr/bin/env python3
"""Reassemble the linked Persephone notes without editing the archived files."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import posixpath
import re
import subprocess


ROOT = Path(__file__).resolve().parents[1]
MIGRATION = ROOT / "validation/migration"
SNAPSHOT = MIGRATION / "source-snapshot"


def links(path):
    # These archived pages use inline links with plain relative paths.
    for link in re.findall(r"\]\(([^ #?)]+)", path.read_text(encoding="utf-8")):
        if ":" not in link:
            yield link


def render(destination):
    manifest = json.loads((MIGRATION / "pre-split-manifest.json").read_text(encoding="utf-8"))
    mapping = (MIGRATION / "original-to-filtered-commits.txt").read_text().splitlines()
    commit = dict(line.split() for line in mapping)[manifest["source_commit"]]
    notes = {p.name: p for p in (MIGRATION / "pre-split-notes").glob("*.md")}
    pages = dict(notes)
    pages["IMPLEMENTATION_STATUS.md"] = ROOT / "docs/history/persephone-implementation-baseline.md"
    for path in (SNAPSHOT / "tools/reference").glob("*.md"):
        pages[path.relative_to(SNAPSHOT).as_posix()] = path

    targets, moved = set(), []
    for name, source in pages.items():
        for link in links(source):
            target = posixpath.normpath(posixpath.join(posixpath.dirname(name), link))
            if target.startswith(("/", "../")):
                raise ValueError(f"Outside the archived project: {link}")
            targets.add(target)
            if not (source.parent / link).exists():
                moved.append(target)
    if (len(moved), len(set(moved))) != (28, 22):
        raise ValueError("Expected 28 relocated references to 22 distinct targets")

    files = {name: path.read_bytes() for name, path in pages.items()}
    files["LICENSE.md"] = (ROOT / "LICENSE.md").read_bytes()
    for name in sorted(targets - files.keys()):
        if name.startswith("tools/native-tests/"):
            # Current contracts have evolved since the split. Never fetch missing objects.
            blob = f"{commit}:docs/contracts/{posixpath.basename(name)}"
            files[name] = subprocess.check_output(
                ["git", "-c", "protocol.allow=never", "show", blob], cwd=ROOT,
                env=dict(os.environ, GIT_NO_LAZY_FETCH="1"))
        elif name.startswith(("tools/reference/timings/", "tools/reference/information/")):
            path = ROOT / "validation" / name[len("tools/"):]
            for entry in path.iterdir() if path.is_dir() else [path]:
                files["tools/" + entry.relative_to(ROOT / "validation").as_posix()] = entry.read_bytes()
        elif name.startswith("inst/tinytest/"):
            files[name] = (ROOT / "validation" / name[len("inst/tinytest/"):]).read_bytes()
        else:
            files[name] = (SNAPSHOT / name).read_bytes()

    for name, data in files.items():
        if name not in notes and hashlib.sha256(data).hexdigest() != manifest["files"][name]:
            raise ValueError(f"Original SHA-256 mismatch for {name}")
    destination.mkdir(parents=True)
    for name, data in files.items():
        target = destination / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    index = ["# Persephone history", "",
             f"Selected documents from Persephone3 {manifest['source_commit']} and two planning notes.",
             "This is a reading copy. The scripts need the original project to run.", ""]
    for name in sorted(files):
        if name.endswith(".md"):
            index.append(f"- [{name}]({name})")
    (destination / "README.md").write_text("\n".join(index) + "\n", encoding="utf-8")
    checked = 0
    for page in destination.rglob("*.md"):
        for link in links(page):
            path = (page.parent / link).resolve()
            path.relative_to(destination.resolve())
            if not path.exists():
                raise ValueError(f"Broken link from {page} to {link}")
            checked += 1
    print(f"Restored 28 references to 22 targets. Verified {checked} local links in {destination}.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path, help="new directory for the linked copy")
    render(parser.parse_args().destination)
