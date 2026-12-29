#!/usr/bin/env python3
"""port/online/system_link_game_parts_test.py: checks the parts of the system
link game test, its headers system_link_game_test_*.h, without the game. Two things:

- frame_is_the_games compares the names of calls in the tests' frame (frame in
  system_link_game_test_run.h) with those in the game's main loop
  (main_loop_run_frame in src/main/main_loop_frame.cpp). They must appear in the same
  order in the source. It skips the game's drawing call and the tests' call to
  look_at_streams.
- failure_tests_pass builds and runs system_link_game_parts_test.cpp, which calls
  the headers in a made-up world. When something goes wrong round a test, the test
  must say so and not pass. The program also checks how the tests measure walks,
  places, seats, aim and voice.

    python3 port/online/system_link_game_parts_test.py                # needs no game data, some seconds
    python3 port/online/system_link_game_parts_test.py --online DIR   # the game test's files from DIR

Needs Linux and the port's compiler. Output: build/port/system-link-game-parts/. Exit status 0 when every check passes."""
import argparse
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path += [os.path.join(ROOT, "port"), os.path.join(ROOT, "tools")]
import build_test  # noqa: E402
import source_tree  # noqa: E402  (tools/source_tree.py)
NAME = "system_link_game_parts_test"
# the game's drawing, which the tests leave out, and the look at the message streams that they add
GAMES_ALONE, TESTS_ALONE = "render_draw_and_present_frame", "look_at_streams"
KEYWORDS = ("if", "while", "for", "switch", "sizeof", "return")


def calls_of(path, function):
    """Returns the apparent call names in source order, or None if the function
    definition does not match. Looks for void NAME(void), optionally static,
    with the opening brace on the next line and the closing brace in column one.
    For simple #if GAME_BUILD blocks it keeps the branch for GAME_BUILD equal to 1."""
    with open(path) as f:
        text = f.read()
    text = re.sub(r"//[^\n]*", "", re.sub(r"/\*.*?\*/", "", text, flags=re.S))
    text = re.sub(r"^#if GAME_BUILD\n(.*?)(?:^#else\n.*?)?^#endif\n", r"\1", text, flags=re.S | re.M)
    # PORT_OR_CONSOLE(the port's form, the console's), include/base/port_differences.h
    text = re.sub(r"\bPORT_OR_CONSOLE\((\w+\([^()]*\)), \w+\([^()]*\)\)", r"\1", text)
    body = re.search(r"^(?:static )?void %s\(void\)\n\{\n(.*?)^\}" % function, text, flags=re.S | re.M)
    if body is None:
        return None
    return [name for name in re.findall(r"\b([A-Za-z_]\w*)\(", body.group(1)) if name not in KEYWORDS]


def frame_is_the_games(online):
    games = calls_of(os.path.join(ROOT, source_tree.path_of("main_loop_frame.cpp")), "main_loop_run_frame")
    header = os.path.join(online, "system_link_game_test_run.h")
    tests = calls_of(header, "frame")
    if not games or not tests:
        print("FAIL: the frame of the %s is not found" % ("tests" if games else "game"))
        return False
    games = [name for name in games if name != GAMES_ALONE]
    # Expand the three sections at their call sites so moving one changes the order too.
    sections = ("process_main_loop_requests", "update_input_and_storage", "advance_network_and_game")
    calls = []
    for name in tests:
        if name in sections:
            calls.extend(calls_of(header, name) or [name])
        else:
            calls.append(name)
    tests = [name for name in calls if name != TESTS_ALONE]
    if games == tests:
        print("the tests' frame makes the game's %d calls in the game's order" % len(games), flush=True)
        return True
    k = next((k for k, pair in enumerate(zip(games, tests)) if pair[0] != pair[1]), min(len(games), len(tests)))
    print("FAIL: the tests' frame is not the game's: call %d is %s in the game and %s in the tests" % (
        k + 1, (games + ["the end"])[k], (tests + ["the end"])[k]), flush=True)
    return False


def failure_tests_pass(online, out):
    """Builds and runs the failure tests with headers from online, using this
    folder for any missing headers. Returns true if the build succeeds and the
    test program exits with status 0."""
    os.makedirs(out, exist_ok=True)
    # built from a copy: a file finds those beside it before any folder it is given
    source = shutil.copy(os.path.join(HERE, NAME + ".cpp"), out)
    like = argparse.Namespace(compiler="clang", target="msvc-elf", std="gnu++11", cc="fastcall", host_headers=False)
    command = build_test.compile_command(build_test.load_probe(ROOT), like, source)
    made, program = os.path.join(out, NAME + ".o"), os.path.join(out, NAME)
    # DIR first, and this folder for what DIR lacks. No warnings: the parts hold more than the checks use
    for step in (command[:-1] + [build_test.NATIVE_FLAG, "-iquote", online, "-iquote", HERE, "-w", command[-1], "-o", made],
                 ["clang++", "--target=i686-linux-gnu", "-fuse-ld=bfd", "-no-pie", made, "-o", program, "-lm"]):
        p = subprocess.run(step, cwd=ROOT, capture_output=True, text=True)
        if p.returncode:
            print(p.stderr[-3000:])
            return False
    return subprocess.run([program], timeout=60).returncode == 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--online", default=HERE, metavar="DIR", help="the folder whose files are tested (default: this one)")
    ap.add_argument("--tag", default="system-link-game-parts",
                    help="output folder under build/port (default: system-link-game-parts)")
    args = ap.parse_args()
    online = os.path.abspath(args.online)
    same = frame_is_the_games(online)
    failures_tested_ok = failure_tests_pass(online, os.path.join(ROOT, "build", "port", args.tag))
    return 0 if same and failures_tested_ok else 1


if __name__ == "__main__":
    sys.exit(main())
