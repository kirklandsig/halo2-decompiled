#!/usr/bin/env python3
"""The test of port/link.py: small programs built, linked and run by its own functions, and made-up files for its lists.

    python3 port/link/link_test.py                      # as the port's compiler builds the game
    python3 port/link/link_test.py --compiler gcc       # as GCC does, with Linux names
    python3 port/link/link_test.py --only reuse samples check_exit      # some modules' checks, or single ones
    python3 port/link/link_test.py --list

Each module in port/linker/tests/ covers one subject. The checks print ok, FAIL or skip.
A run ends with the failure count. Failures give status 1. --list skips the run."""

import argparse
import importlib
import inspect
import sys
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "port"))

import test_settings  # noqa: E402
from linker.tests.case import Case  # noqa: E402

SUBJECTS = ("faults", "samples", "endings", "linux_names", "agreement", "code_lists", "link_steps",
            "records", "port_files", "runs", "link_needs", "windows", "windows_run", "reuse", "data_folder", "player_command")
# --only also runs the subjects listed for each of these names.
WITH_SUBJECT = {"agreement": ("code_lists", "link_steps"), "runs": ("link_needs",), "data_folder": ("player_command",)}


def checks():
    """Yield (subject, function name, function) for checks defined in each module, in SUBJECTS order."""
    for subject in SUBJECTS:
        module = importlib.import_module("linker.tests." + subject)
        for name, check in vars(module).items():
            if name.startswith("check_") and inspect.isfunction(check) and check.__module__ == module.__name__:
                yield subject, name, check


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--compiler", choices=("gcc", "clang"), default="clang")
    ap.add_argument("--target", choices=("msvc-elf", "linux"), default="msvc-elf", help="clang's, as port/link.py's")
    ap.add_argument("--jobs", type=int, default=8, help="files compiled at once where a check compiles many (default: 8)")
    ap.add_argument("--no-game-reach", action="store_true", help="leave out the check that reads every game file (about a minute)")
    ap.add_argument("--only", nargs="+", metavar="NAME", help="these modules' checks, or checks by name")
    ap.add_argument("--list", action="store_true", help="name every check and stop")
    ap.add_argument("--folder", default=None, help="the test's folder under build/port (default: link-test, and the target's "
                    "name after it; two tests at once need two)")
    args = ap.parse_args()
    if args.list:
        print("\n".join("%-12s %-28s %s" % (subject, name, (check.__doc__ or "").split("\n")[0])
                        for subject, name, check in checks()))
        return 0
    for subject in set(args.only or ()) & set(WITH_SUBJECT):
        args.only.extend(WITH_SUBJECT[subject])
    available = list(checks())
    unknown = set(args.only or ()) - {word for subject, name, _ in available for word in (subject, name)}
    if unknown:
        ap.error("--only: unknown modules or checks: " + ", ".join(sorted(unknown)))
    chosen = [c for c in available if not args.only or c[0] in args.only or c[1] in args.only]
    folder = args.folder or "link-test" + ("" if args.compiler == "clang" and args.target == "msvc-elf" else
                                           "-gcc" if args.compiler == "gcc" else "-linux")
    out = ROOT / "build" / "port" / folder
    out.mkdir(parents=True, exist_ok=True)
    test_settings.own(out / "root")                 # keep the caller's port settings out of the checks
    case = Case(args, out)
    print("compiled as a game file (%s)" % case.command_source)
    failures = sum(case.run(check) for _, _, check in chosen)
    print("%d failures" % failures)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
