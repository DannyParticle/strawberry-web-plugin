#!/usr/bin/env python3
"""Privacy / credential scan before publishing.

Scans every text file in the repository (skipping build output) for personal
paths, user names, e-mail addresses, API tokens and private keys, and reports
large binary files. Exit code 1 when something needs attention.

Usage:
    python scripts/privacy_scan.py
    python scripts/privacy_scan.py --name "someusername,some-alias"
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys

SKIP_DIRS = {".git", "build", "dist", "temp", "node_modules", "__pycache__", ".idea", ".vscode"}
BINARY_EXT = {
    ".dll", ".exe", ".pdb", ".obj", ".lib", ".a", ".zip", ".7z",
    ".png", ".jpg", ".jpeg", ".webp", ".ico", ".gif", ".woff", ".woff2",
}
MAX_FILE_BYTES = 512 * 1024

PATTERNS = [
    ("Windows user path", re.compile(r"[A-Za-z]:[\\/]+Users[\\/]+(?!<user>)[^\s'\"`]+", re.IGNORECASE)),
    ("Personal music dir", re.compile(r"[A-Za-z]:[\\/]+音乐[\\/]*")),
    ("GitHub token", re.compile(r"\b(gh[pousr]_[A-Za-z0-9]{20,}|github_pat_[A-Za-z0-9_]{20,})\b")),
    ("Generic API key", re.compile(r"\b(sk-[A-Za-z0-9]{20,}|AKIA[0-9A-Z]{16})\b")),
    ("Private key", re.compile(r"-----BEGIN (RSA |EC |OPENSSH |PGP )?PRIVATE KEY-----")),
    ("E-mail", re.compile(r"\b[A-Za-z0-9._%+\-]+@[A-Za-z0-9.\-]+\.[A-Za-z]{2,}\b")),
]

ALLOWED_EMAIL_SUFFIX = "users.noreply.github.com"
# Public upstream copyright address in the GPL header (not personal data).
ALLOWED_EMAILS = {"jonas@jkvinge.net"}


def iter_files(root: str, tracked_only: bool = False):
    if tracked_only:
        try:
            output = subprocess.run(
                ["git", "ls-files", "-z"], cwd=root, capture_output=True, check=True
            ).stdout.decode("utf-8", "replace")
            for rel in output.split("\0"):
                if rel:
                    path = os.path.join(root, rel)
                    if os.path.isfile(path):
                        yield path, rel
            return
        except (OSError, subprocess.CalledProcessError):
            print("note: git ls-files unavailable, scanning the working tree")

    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d not in SKIP_DIRS]
        for name in filenames:
            path = os.path.join(dirpath, name)
            yield path, os.path.relpath(path, root).replace("\\", "/")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", default=os.path.join(os.path.dirname(__file__), ".."))
    parser.add_argument("--name", default="", help="extra literal names to flag (comma separated)")
    parser.add_argument("--max-kb", type=int, default=512)
    parser.add_argument("--tracked-only", action="store_true",
                        help="scan only files tracked by git (use after 'git add')")
    args = parser.parse_args()

    root = os.path.abspath(args.root)
    limit = args.max_kb * 1024
    names = [item.strip() for item in args.name.split(",") if item.strip()]

    findings: list[str] = []
    large: list[str] = []
    scanned = 0

    for path, rel in iter_files(root, args.tracked_only):
        size = os.path.getsize(path)
        if size > limit:
            large.append(f"  {rel}  {size / 1024:.0f} KB")

        ext = os.path.splitext(path)[1].lower()
        if ext in BINARY_EXT:
            continue

        try:
            with open(path, "r", encoding="utf-8") as handle:
                text = handle.read()
        except (UnicodeDecodeError, OSError):
            continue

        scanned += 1
        for lineno, line in enumerate(text.splitlines(), start=1):
            if "privacy_scan.py" in rel:
                continue
            for name in names:
                if name.lower() in line.lower():
                    findings.append(f"  {rel}:{lineno}  name: {name}")
            for label, pattern in PATTERNS:
                match = pattern.search(line)
                if not match:
                    continue
                if label == "E-mail" and match.group(0).endswith(ALLOWED_EMAIL_SUFFIX):
                    continue
                if label == "E-mail" and match.group(0) in ALLOWED_EMAILS:
                    continue
                findings.append(f"  {rel}:{lineno}  {label}: {match.group(0)}")

    print(f"root    : {root}")
    print(f"scanned : {scanned} text files")

    if findings:
        print("\nFINDINGS")
        for item in findings:
            print(item)
    else:
        print("\nOK: no personal paths, names, tokens or e-mail addresses")

    if large:
        print("\nLARGE FILES (commit only if intentional)")
        for item in large:
            print(item)

    return 1 if findings else 0


if __name__ == "__main__":
    sys.exit(main())
