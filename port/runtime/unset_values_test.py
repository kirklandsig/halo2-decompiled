"""port/runtime/unset_values_test.py: finds a variable of the runtime's that is read before anything set it.

Such a variable holds what other code left on the stack, so a test program can pass by luck where the game crashes.
clang's static analyzer follows the ways through each C file of this folder, and through the headers that are its parts,
without running them. This test reads its answers for the Linux and the Windows program and fails at each place that
KNOWN does not explain. It takes a minute or two, and longer on a busy PC.

    python3 port/runtime/unset_values_test.py
"""

import concurrent.futures
import re
import subprocess
import sys

import test as suite
import test_tools as tools

# how the names of the analyzer's checkers for such values begin; it has other checkers too, which are not this test's
CHECKERS = ("core.CallAndMessage", "core.UndefinedBinaryOperatorResult", "core.uninitialized")
JOBS = 6
WARNING = re.compile(r"^(.+?):(\d+):\d+: warning: (.*) \[(\S+)\]$", re.M)
FUNCTION = re.compile(r"^\w[^;={}]*?\b(\w+)\([^;{}]*\)\s*\{", re.M)

# the places where the analyzer is wrong, by file and function: what it cannot know. Every answer there is passed over
KNOWN = {
    ("host_windows_threads.c", "port_time_left_ms"): "the clocks that the callers wait by always give a time",
}


def analyze(source, compiler):
    """The analyzer's answers for one C file and its parts as (file, line, text), and the compiler's errors."""
    options = [word for word in compiler if not word.startswith(("-W", "-O", "-g"))]
    # (without the word on headers it begins at no function of theirs)
    options += ["--analyze", "-Xclang", "-analyzer-opt-analyze-headers", "--analyzer-output", "text", "-w"]
    done = subprocess.run([*options, str(source)], cwd=tools.ROOT, capture_output=True, text=True, errors="replace")
    answers = [(tools.ROOT / file, int(line), what) for file, line, what, checker in WARNING.findall(done.stderr)
               if checker.startswith(CHECKERS)]
    errors = [line for line in done.stderr.splitlines() if "error: " in line]
    if done.returncode and not errors:
        errors.append("analyzer exited with status %d" % done.returncode)
    return answers, errors


def function_at(text, line):
    """Return the last function name the pattern finds at or before LINE in TEXT.
    Return an empty string if it finds none. This estimates which function
    contains the line without checking where the function ends."""
    offset = sum(len(row) + 1 for row in text.split("\n")[:line - 1])
    names = [found.group(1) for found in FUNCTION.finditer(text) if found.start() <= offset]
    return names[-1] if names else ""


def main():
    files = sorted(tools.RUNTIME.glob("*.c"))
    windows = [source for source in files if source.name in suite.WINDOWS_RUNTIME]
    jobs = [(source, suite.RUNTIME_CC) for source in files] + [(source, suite.WINDOWS_CC) for source in windows]
    missing = set(suite.WINDOWS_RUNTIME) - {source.name for source in windows}
    wrong = ["missing Windows source: " + name for name in sorted(missing)]
    if not files or not windows:
        wrong.append("no sources for one or both targets")
    with concurrent.futures.ThreadPoolExecutor(JOBS) as pool:
        for (source, _), (answers, errors) in zip(jobs, pool.map(lambda job: analyze(*job), jobs)):
            wrong += ["%s: %s" % (source.name, error) for error in errors]
            wrong += ["%s:%d: %s" % (file.name, line, what) for file, line, what in answers
                      if (file.name, function_at(file.read_text(), line)) not in KNOWN]
    wrong = list(dict.fromkeys(wrong))      # Count identical messages from both builds once.
    for line in wrong:
        print("FAIL " + line)
    print("%d files read for Linux, %d for Windows: %s" % (
        len(files), len(windows), "%d faults" % len(wrong) if wrong else "no value is read that nothing set"))
    return 1 if wrong else 0


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    sys.exit(main())
