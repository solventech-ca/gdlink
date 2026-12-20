"""Check GDLink's C++ (src/) with clang-format and clang-tidy, the same way CI does.

Setup (versions are pinned so everyone gets the same result):
    pip install clang-format==22.1.8 clang-tidy==22.1.8

Usage, from the repository root:
    python .github/scripts/check_cpp.py format          list files that are not formatted (changes nothing)
    python .github/scripts/check_cpp.py format --fix    format them in place
    python .github/scripts/check_cpp.py tidy            run clang-tidy on every source file

clang-tidy needs src/compile_commands.json, which SCons writes:
    cd src
    python -m SCons platform=linux target=template_debug godot_cpp=<path to godot-cpp>
    python -m SCons platform=linux target=template_debug godot_cpp=<path to godot-cpp> compiledb=yes compile_commands.json

The rules live in src/.clang-format and src/.clang-tidy. Exit code 0 means clean.
"""

import argparse
import json
import os
import pathlib
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

REPO = pathlib.Path(__file__).resolve().parents[2]
SRC = REPO / "src"  # --root changes both (the internal repository keeps this script under public/)
SOURCE_DIRS = ("core", "executors", "gates", "listeners")


def cpp_files():
    files = [SRC / "register_types.cpp", SRC / "register_types.h"]
    for folder in SOURCE_DIRS:
        files += sorted(p for p in (SRC / folder).rglob("*") if p.suffix in (".cpp", ".h"))
    return [f for f in files if f.is_file()]


def tool(name):
    path = shutil.which(name)
    if not path:
        sys.exit(f"{name} not found; install it with: pip install {name}==22.1.8")
    return path


def run_format(fix):
    exe = tool("clang-format")
    files = [str(f) for f in cpp_files()]
    if fix:
        subprocess.run([exe, "-i", *files], check=True)
        print(f"formatted {len(files)} files")
        return 0
    result = subprocess.run([exe, "--dry-run", "--Werror", *files], capture_output=True, text=True)
    bad = sorted({line.split(": error:", 1)[0].rsplit(":", 2)[0]
                  for line in result.stderr.splitlines() if ": error:" in line})
    for path in bad:
        print(f"not formatted: {pathlib.Path(path).resolve().relative_to(REPO)}")
    if result.returncode and not bad:
        print(result.stderr)
    print(f"clang-format: {len(files)} files, {len(bad)} not formatted")
    if bad:
        print("fix with: python .github/scripts/check_cpp.py format --fix")
    return 1 if result.returncode else 0


def run_tidy(jobs):
    exe = tool("clang-tidy")
    database = SRC / "compile_commands.json"
    if not database.is_file():
        sys.exit("src/compile_commands.json is missing; see the usage at the top of this script")
    entries = json.loads(database.read_text(encoding="utf-8"))
    units = []
    for entry in entries:
        path = pathlib.Path(entry["directory"], entry["file"]).resolve()
        if path.is_relative_to(SRC) and path.suffix == ".cpp":
            units.append(path)
    units = sorted(set(units))
    if not units:
        sys.exit("compile_commands.json lists no GDLink source files")

    def check(path):
        result = subprocess.run([exe, "-p", str(SRC), "--quiet", str(path)], capture_output=True, text=True)
        return path, result.returncode, result.stdout

    failed = 0
    seen = set()
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        for path, code, output in pool.map(check, units):
            if code:
                failed += 1
            for line in output.splitlines():
                # A header included by many files reports the same warning many times; print it once.
                if (": warning:" in line or ": error:" in line) and line not in seen:
                    seen.add(line)
                    print(line)
    print(f"clang-tidy: {len(units)} files, {failed} with findings, {len(seen)} distinct findings")
    return 1 if failed else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)
    fmt = sub.add_parser("format", help="check or apply clang-format")
    fmt.add_argument("--fix", action="store_true", help="format the files in place")
    tidy = sub.add_parser("tidy", help="run clang-tidy")
    tidy.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 2)
    parser.add_argument("--root", type=pathlib.Path, help="repository root (default: two folders above this script)")
    args = parser.parse_args()
    if args.root:
        global REPO, SRC
        REPO = args.root.resolve()
        SRC = REPO / "src"
    if args.command == "format":
        return run_format(args.fix)
    return run_tidy(args.jobs)


if __name__ == "__main__":
    sys.exit(main())
