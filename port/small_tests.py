#!/usr/bin/env python3
"""Run the small tests outside the port's other suites, from the repository root on Linux.

With no words, run them all. For example, use runtime window for paths containing runtime or window.
No match gives exit status 1. Each test's log is in build/port/small/<path below port>/test.log.

For a C or C++ test put a command like this in its opening comment, on a line
of its own (continue long lines with a backslash).

    clang port/example/one_test.c -o build/one_test && build/one_test

A build alone means run the resulting program with no arguments. Python tests
run as scripts, each in its own process. Give the command in the module's
docstring if it needs arguments. Include "needs x86_64" in the docstring or opening
comment for tests that build only on that host. Look under build/port/small for the logs.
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


# These two check the tools of the ARM build and need no ARM. The other tests of that folder have runners of their own.
ARM_TOOL_TESTS = ("made_of_test.py", "source_test.py")


def in_scope(name):
    if name.parts[:2] == ("compat", "not_x86"):
        return name.name in ARM_TOOL_TESTS
    return name.parts[0] not in ("checks", "macos")


def candidates(port):
    """Paths relative to port, including the Python helpers that share the test names."""
    for path in sorted(port.rglob("*")):
        name = path.name
        if not (name.endswith(("_test.c", "_test.cpp", "_test.py")) or path.match("test_*.py")):
            continue
        relative = path.relative_to(port)
        if in_scope(relative) and path.is_file():
            yield relative


# Independent suites run by their own commands. Name each one so adding
# a script or documenting how to run it cannot take it out of this runner.
# The names below omit the common _test.py ending.
SEPARATE_SUITES = {
    # The app builder's compiler, packaging and library checks.
    "android": "build_app",
    # Each compiler pass, source check or comparison has its own driver.
    "compat": """assembly_carry campaign_players compat_tools console_code console_code_helpers
                 console_code_registers console_code_runner console_results evaluation_order failures
                 file_limits float_rules float_unit host_differences kept_objects level_limits
                 msvc_runtime network_limits print_io reciprocal replaced_names start_order tools
                 two_forms update_rate x86_in_c""",
    # Separate build, packaging and diagnostic suites for the two PC targets.
    "link": """first_start library_windows link loops name_report player_folder same_objects
               saved_state start two_programs whole""",
    # The simulated player's tests run separately from the long game sessions.
    "longrun": "evening",
    # Each network scenario and its stand-in checks run apart from the others.
    "online": """build changing_network fault_report full_house full_house_compare full_house_plans
                 headset_server home_network menu_run network_away online_host online_service
                 poor_network stranger system_link system_link_game system_link_game_parts""",
    # Other targets, Windows programs, compiler checks and tests of the runners themselves.
    "runtime": "arm output_checks pc_check runner_checks settings_window unset_values",
    # Checks the sound test harness without building the device.
    "sound": "sound_checks",
}

# Each folder's test.py runs these scripts (graphics uses alone_tests.py
# for Vulkan). The runtime calls settings_test.check() directly.
FOLDER_TESTS = {
    Path("android/host/direct_test.py"),
    Path("graphics/host/corners_test.py"),
    Path("graphics/host/model_detail_test.py"),
    Path("graphics/host/vulkan_test.py"),
    Path("library/movie_index_test.py"),
    Path("runtime/settings_test.py"),
}


def separate_suites():
    return {Path(folder, name + "_test.py") for folder, names in SEPARATE_SUITES.items() for name in names.split()}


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
    """Yield tests outside the suites whose opening comment looks like a build or run command.
    Also include Python scripts with a main guard and those with syntax errors so the runner reports them."""
    suites = separate_suites() | FOLDER_TESTS
    # The network suite also builds programs with standalone commands.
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
        # The script must be the interpreter's input, not an argument to a different program.
        if source not in args or any(not re.fullmatch(r"-(?:[bBdEIPqsSuv]+|[WX].+|-)", arg) for arg in args[:args.index(source)]):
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
    if platform.machine().lower() == "aarch64" and path.parent == PORT / "graphics/host":
        compile_args[1:1] = ["-Iport/compat/not_x86", "-include", "port/compat/not_x86/x86_names.h"]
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
    machine = platform.machine().lower()
    comment = first_comment(path)
    if machine != "x86_64" and "needs x86_64" in comment:
        return "needs x86_64"
    if not build:
        return None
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
        env.pop("PYTHONOPTIMIZE", None)  # Python checks use assert.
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
    if not tests:
        print("no test has this name", file=sys.stderr)
        return 1
    counts = {"PASS": 0, "FAIL": 0, "not run": 0}
    with ThreadPoolExecutor(max_workers=4) as pool:
        for name, (status, reason) in zip(tests, pool.map(run_one, tests)):
            counts[status] += 1
            print(f"{status} {name}" + (f" ({reason})" if reason else ""), flush=True)
    print("{PASS} passed, {FAIL} failed, {not run} not run".format_map(counts))
    return int(bool(counts["FAIL"]))


if __name__ == "__main__":
    sys.exit(main())
