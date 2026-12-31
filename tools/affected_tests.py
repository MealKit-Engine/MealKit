#!/usr/bin/env python3
"""Which ctest tests of a built Ninja tree a set of changed files can affect (tools/prepush.ps1 runs only those).

  python3 tools/affected_tests.py <build folder> <repository folder> < changed-files.txt

Prints "all", "none" or a regular expression for ctest -R; why, on stderr. Ninja knows every source and header behind each executable, so a
test runs when a changed file is among them. A file Ninja doesn't know (a scene, a reference picture, a script, a CMakeLists.txt) could matter
to any test: then all of them run. Text (*.md, docs/) matters to none.
"""
import json
import os
import re
import subprocess
import sys


def main():
    build, repo = (os.path.realpath(p) for p in sys.argv[1:3])
    changed = [line.strip() for line in sys.stdin if line.strip()]
    changed = {os.path.realpath(os.path.join(repo, f)): f for f in changed if not re.search(r"\.md$|^docs/", f)}
    if not changed:
        return "none", "only text changed"

    def ninja(*args):
        return subprocess.run(["ninja", "-C", build, "-t", *args], capture_output=True, text=True, check=True).stdout

    def full(path):
        return os.path.realpath(os.path.join(build, path))

    # Objects (and other outputs with a dependency file) made from a changed file
    known, affected, output = set(), set(), None
    for line in ninja("deps").splitlines():
        if not line.startswith(" "):
            output = line.rsplit(": #deps", 1)[0] if ": #deps" in line else None
            if output and "(VALID)" not in line:
                return "all", f"{output} has no valid dependencies"
        elif output and full(line.strip()) in changed:
            known.add(full(line.strip()))
            affected.add(full(output))

    tests = json.loads(subprocess.run(["ctest", "--test-dir", build, "--show-only=json-v1"], capture_output=True, text=True, check=True).stdout)["tests"]
    targets = {full(line.split(": ")[0]) for line in ninja("targets", "all").splitlines() if ": " in line and not line.startswith("ninja:")}
    picked, inputs_of = [], {}
    for test in tests:
        # Built files the test runs or is given, and files of the repository it is given
        paths = [full(arg) for arg in test.get("command", [])]
        built = [p for p in paths if p in targets]
        run = not built or any(p in changed for p in paths)
        known.update(p for p in paths if p in changed)
        for exe in built:
            if exe not in inputs_of:
                inputs_of[exe] = {full(p) for p in ninja("inputs", os.path.relpath(exe, build)).splitlines() if p}
            known.update(inputs_of[exe] & changed.keys())
            run = run or bool(inputs_of[exe] & affected) or bool(inputs_of[exe] & changed.keys())
        if run:
            picked.append(test["name"])
    unknown = sorted(changed[p] for p in changed.keys() - known)
    if unknown:
        return "all", "can matter to any test: " + ", ".join(unknown[:5]) + (" ..." if len(unknown) > 5 else "")
    if len(picked) == len(tests):
        return "all", "every test uses a changed file"
    if not picked:
        return "none", "no test uses a changed file"
    return "^(" + "|".join(re.escape(name) for name in picked) + ")$", f"{len(picked)} of {len(tests)} tests use a changed file"


answer, why = main()
print(why, file=sys.stderr)
print(answer)
