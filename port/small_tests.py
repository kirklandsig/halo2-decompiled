#!/usr/bin/env python3
"""Run the small tests outside the port's other suites, from the repository root on Linux.

For a C or C++ test put a command like this in its opening comment, on a line
of its own (continue long lines with a backslash).

    clang port/example/one_test.c -o build/one_test && build/one_test

A build alone means run the resulting program with no arguments. Python tests
run as scripts, each in its own process. Give the command in the module's
docstring if it needs arguments. Look under build/port/small for the logs.
"""

# Start at main for test selection and the final counts. It uses discover
# to find tests outside the other suites. For each test, run_one asks
# commands for the build and run steps, checks host support and runs them.

import argparse
import ast
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import platform
import re
import shlex
import shutil
import subprocess
import sys

if __name__ == "__main__":
    sys.dont_write_bytecode = True
import test_settings  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
PORT = ROOT / "port"
OUT = ROOT / "build/port/small"
STEP_TIMEOUT_SECONDS = 120


def in_scope(name):
    return name.parts[0] not in ("checks", "macos") and name.parts[:2] != ("compat", "not_x86")


def candidates(port):
    """Paths relative to port, including the Python helpers that share the test names."""
    for path in sorted(port.rglob("*")):
        name = path.name
        if not (name.endswith(("_test.c", "_test.cpp", "_test.py")) or path.match("test_*.py")):
            continue
        relative = path.relative_to(port)
        if in_scope(relative) and path.is_file():
            yield relative


def python_suites(port):
    """Return the set of script paths to exclude from discovery.
    Include commands that the compatibility and online test tables abbreviate."""
    suites = set()
    for page in [*port.glob("*/README.md"), *port.glob("*/docs/*.md"), *port.glob("docs/*.md")]:
        if not in_scope(page.relative_to(port)):
            continue
        text = page.read_text()
        for match in re.finditer(r"python3 (?:-B )?port/([\w/]+\.py)", text):
            suites.add(Path(match[1]))
        if page == port / "compat/README.md":
            # This table gives the folder only for the first script of a group.
            for line in text.splitlines():
                if line.startswith("| `python3 port/compat/"):
                    suites.update(Path("compat", name) for name in re.findall(r"`(\w+_test\.py)`", line))
        if page == port / "online/README.md":
            table = text.partition("## Testing a change")[2]
            suites.update(Path("online", name) for name in re.findall(r"(?m)^\| `(\w+\.py)` \|", table))
    return {name for name in suites if in_scope(name)}


def first_comment(path):
    text = path.read_text().lstrip()
    if path.suffix == ".py":
        doc = ast.get_docstring(ast.parse(text))
        if doc:
            return doc
        marker = "#"
    elif text.startswith("/*"):
        block = text[2:].partition("*/")[0]
        return re.sub(r"(?m)^[ \t]*\* ?", "", block).replace("\\\n", " ")
    else:
        marker = "//"
    lines = []
    for line in text.splitlines():
        if not line.lstrip().startswith(marker):
            break
        lines.append(line.lstrip()[len(marker):])
    return "\n".join(lines).replace("\\\n", " ")


def python_command(comment):
    """Return the arguments after python or python3 on the command line, or None."""
    match = re.search(r"(?m)^[ \t]*python3?[ \t]+(\S.*)", comment)
    return match[1] if match else None


def discover(port):
    """Yield tests outside the suites that give a command in their opening comment.
    Also include Python scripts with a main guard and those with syntax errors so the runner reports them."""
    suites = python_suites(port)
    # Two suites start Python scripts by path. The network suite also builds
    # programs whose opening comments tell how to compile them separately.
    for script in (port / "graphics/alone_tests.py", port / "library/test.py"):
        if script.exists():
            names = re.findall(r'"([\w/]+_test\.py)"', script.read_text())
            suites.update(Path(script.parent.name, name) for name in names)
    online = port / "online/build_test.py"
    if online.exists():
        names = re.findall(r'standalone_test\([^)]*?"(\w+_test)"', online.read_text())
        suites.update(Path("online", name + ".c") for name in names)

    for name in candidates(port):
        if name in suites:
            continue
        path = port / name
        if name.suffix == ".py":
            try:
                command = python_command(first_comment(path))
            except SyntaxError:
                yield name  # report this file's error alongside the other results
                continue
            if command or re.search(r"""(?m)^if __name__\s*==\s*['"]__main__['"]""", path.read_text()):
                yield name
        elif re.search(r"(?m)^\s*(?:clang|gcc|g\+\+|cc |c\+\+)|\s-o\s|command in \w+_test\.cpp", first_comment(path)):
            yield name


def commands(path, folder):
    """Return build and run argument lists. Python tests use the current interpreter and no build step.
    Use the test folder for the compiled program in both commands. For pixel tests, generate the headers
    there and point the compiler's include paths there too."""
    comment = first_comment(path)
    source = path.relative_to(ROOT).as_posix()
    if path.suffix == ".py":
        command = python_command(comment)
        args = shlex.split(command) if command else [source]
        if source not in args:
            raise ValueError("the Python command must run " + source)
        return [], [sys.executable, *args]

    # A second test can refer to the first one's command with a change of name.
    other = re.search(r"command in (\w+_test\.cpp), replacing (\w+)\s+with (\w+)", comment)
    if other:
        if Path(other[1]).stem != other[2] or other[3] != path.stem:
            raise ValueError("wrong names in the build instructions")
        comment = first_comment(path.with_name(other[1])).replace(other[2], other[3])

    lines = [line.strip() for line in comment.splitlines() if line.strip()]
    if "out=build/port/graphics" in lines:
        from graphics.test import write_pixel_headers
        write_pixel_headers(folder)
        lines = [line.replace("$out", shlex.quote(str(folder))) for line in lines]
    line = next((i for i, text in enumerate(lines) if "-o" in text.split()), None)
    if line is None:
        raise ValueError("expected a compiler command with -o")
    build, run_separator, run = lines[line].partition("&&")
    compile_args = shlex.split(build)
    output = compile_args.index("-o") + 1
    if source not in compile_args or output >= len(compile_args):
        raise ValueError("expected " + source + " and an output file")
    original = compile_args[output]
    if not run_separator:
        run = lines[line + 1] if line + 1 < len(lines) else shlex.quote(original)
    args = shlex.split(run)
    index = 1 if args and args[0] in ("wine", "wine64") else 0
    if len(args) <= index or Path(args[index]) != Path(original):
        raise ValueError("expected a run of " + original)
    program = folder / Path(original).name
    compile_args[output] = args[index] = str(program)
    return compile_args, args


def unavailable(path, build, run, env):
    """Return a reason for run_one to mark the test 'not run', or None to proceed.
    Probe the host separately so a failed test build counts as a failure."""
    if not build:
        return None
    machine = platform.machine().lower()
    comment = first_comment(path)
    arm = machine.startswith("arm") or machine == "aarch64"
    if "ARM Linux" in comment and (not arm or sys.platform != "linux"):
        return "needs ARM Linux"
    for word in build:
        if word.startswith("--target="):
            cpu = word.split("=")[1].split("-")[0]
            if cpu in ("aarch64", "x86_64") and cpu != machine:
                return "needs " + cpu
            if cpu.startswith("arm") and not arm:
                return "needs ARM"
    if "64-bit Linux" in comment and (sys.platform != "linux" or sys.maxsize <= 2**32):
        return "needs 64-bit Linux"
    if run[0] in ("wine", "wine64") and not shutil.which(run[0]):
        return "needs " + run[0]
    if "-m32" in build or any(w.startswith("--target=i686-linux") for w in build):
        if machine not in ("i386", "i686", "x86_64", "amd64"):
            return "needs x86"
        language = "c++" if path.suffix == ".cpp" else "c"
        probe = [build[0], "-m32", "-x", language, "-", "-o", os.devnull]
        result = subprocess.run(probe, input=b"int main(void) { return 0; }", capture_output=True, env=env,
                                timeout=STEP_TIMEOUT_SECONDS)
        if result.returncode:
            return "no 32-bit build libraries"
    return None


def run_one(name):
    path = PORT / name
    folder = OUT / name
    log = folder / "test.log"
    try:
        folder.mkdir(parents=True, exist_ok=True)
        env = test_settings.fresh(TMPDIR=str(folder), PYTHONDONTWRITEBYTECODE="1")
        build, run = commands(path, folder)
        reason = unavailable(path, build, run, env)
        if reason:
            return "not run", reason
        with log.open("w") as output:
            if build:
                # A command that no longer produces a program must not leave us running yesterday's.
                Path(build[build.index("-o") + 1]).unlink(missing_ok=True)
            for step, command in (("build", build), ("run", run)):
                if not command:
                    continue
                result = subprocess.run(command, cwd=ROOT, env=env, stdout=output, stderr=subprocess.STDOUT,
                                        timeout=STEP_TIMEOUT_SECONDS)
                if result.returncode:
                    return "FAIL", f"{step} exited {result.returncode}, see {log.relative_to(ROOT)}"
    except subprocess.TimeoutExpired:
        return "FAIL", f"exceeded {STEP_TIMEOUT_SECONDS} seconds, see {log.relative_to(ROOT)}"
    except (OSError, ValueError, SyntaxError, ImportError) as error:
        return "FAIL", str(error)
    return "PASS", ""


def main(arguments=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("words", nargs="*", metavar="WORD", help="run only the tests whose path has one of these words")
    words = parser.parse_args(arguments).words
    test_settings.own(OUT / "root")
    tests = [name for name in discover(PORT) if not words or any(word in f"port/{name}" for word in words)]
    counts = {"PASS": 0, "FAIL": 0, "not run": 0}
    with ThreadPoolExecutor(max_workers=4) as pool:
        for name, (status, reason) in zip(tests, pool.map(run_one, tests)):
            counts[status] += 1
            print(f"{status} {name}" + (f" ({reason})" if reason else ""), flush=True)
    print("{PASS} passed, {FAIL} failed, {not run} not run".format_map(counts))
    return int(bool(counts["FAIL"]))


if __name__ == "__main__":
    sys.exit(main())
