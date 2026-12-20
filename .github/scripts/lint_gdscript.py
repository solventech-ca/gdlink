#!/usr/bin/env python3
"""Run gdlint on the addon with the repository's gdlintrc.

Every rule fails the check, except the size rules below: they report as warnings until the large files listed in
docs/DESIGN.md ("Known debt") are split.
"""
import re
import subprocess
import sys

WARN_ONLY = {"max-file-lines", "max-returns", "max-public-methods"}
PATHS = ["addons/gdlink"]


def main() -> int:
    result = subprocess.run(["gdlint", *PATHS], capture_output=True, text=True)
    errors, warnings = [], []
    for line in (result.stdout + result.stderr).splitlines():
        match = re.search(r"^(.+?):(\d+): Error: (.*) \(([a-z-]+)\)$", line)
        if not match:
            continue
        path, line_no, message, rule = match.groups()
        (warnings if rule in WARN_ONLY else errors).append((path, line_no, message, rule))
    for path, line_no, message, rule in warnings:
        print(f"::warning file={path},line={line_no}::{message} ({rule})")
    for path, line_no, message, rule in errors:
        print(f"::error file={path},line={line_no}::{message} ({rule})")
    print(f"gdlint: {len(errors)} error(s), {len(warnings)} size warning(s)")
    if result.returncode not in (0, 1):
        print(result.stdout + result.stderr)
        return result.returncode
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
