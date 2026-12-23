#!/usr/bin/env python3
"""port/runtime/settings_test.py: every setting the port reads has a word in a
README, and every setting a README's table offers is read by something.

    python3 port/runtime/settings_test.py

A setting is an environment variable whose name begins with one of BEGINNINGS.
The code reads one where its name stands as a text of its own in a C file
(outside a comment), where a script expands it, or where a Python program asks
the environment for it. What only sets one (a test, a program that starts the
game) does not count, and neither does a test program's own reading.

It must be named in port/README.md or in the README of a folder whose code
reads it; the tests' own names (TESTS_OWN) need neither. The other way round,
each name in the table of port/README.md, "Settings", must be read in the tree,
but for those in TO_COME: their rows are there before their code. When the
code has come, the last line says so, which is no fault: the name can go out of
that list.

Exit status 0 when all of that holds, 1 when not."""

import collections
import pathlib
import re
import sys

PORT = pathlib.Path(__file__).resolve().parent.parent
BEGINNINGS = r"(?:HALO2_PORT|PORT_ONLINE|PORT_PC_CHECK)_"
NAME = re.compile(BEGINNINGS + r"[A-Z0-9_]*[A-Z0-9]")
# names for one test program each, explained where they are used
TESTS_OWN = ("HALO2_PORT_TEST_",)
# rows whose code is on its way into the tree
TO_COME = (
    "HALO2_PORT_OWN_SHAPES", "HALO2_PORT_PIXEL_SPREAD", "HALO2_PORT_RASTER_COARSE", "HALO2_PORT_RASTER_COUNTS",
    "HALO2_PORT_RASTER_JOIN", "HALO2_PORT_RASTER_LATE", "HALO2_PORT_RASTER_STILL", "HALO2_PORT_SOUND_DEEP",
    "HALO2_PORT_VULKAN_CARD_WRITES", "HALO2_PORT_VULKAN_OPEN_SHAPES", "HALO2_PORT_VULKAN_WAIT", "HALO2_PORT_WINDOW_CLOSE",
    "HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW", "HALO2_PORT_WINDOW_ROOM")

READS = {
    ".c": re.compile(r'"(%s[A-Z0-9_]+)(?:%%c)?"' % BEGINNINGS),   # not a bare beginning, which code compares names with
    ".sh": re.compile(r"\$\{?(%s[A-Z0-9_]+)" % BEGINNINGS),
    ".py": re.compile(r"""\benv(?:iron)?(?:\.get\(|\[|\.pop\()\s*["'](%s[A-Z0-9_]+)["'](?!\]\s*=[^=])""" % BEGINNINGS),
}
# a Python program that has the name in a constant: the constant, then its use
CONSTANT = re.compile(r"""^([A-Z_]+) = ["'](%s[A-Z0-9_]+)["']""" % BEGINNINGS, re.M)
CONSTANT_READ = re.compile(r"\benv(?:iron)?(?:\.get\(|\[|\.pop\()\s*([A-Z_]+)\b(?!\]\s*=[^=])")
READS[".h"] = READS[".cpp"] = READS[".c"]
COMMENT = re.compile(r'//[^\n]*|/\*.*?\*/|("(?:\\.|[^"\\\n])*")', re.S)


def one_name(name):
    """the drives' settings are one, with a letter at its end (paths.c)"""
    return re.sub(r"^(HALO2_PORT_DRIVE_)[A-Z]?$", r"\1X", name)


def is_test(path):
    """a test's file, or a helper of one: what it reads is its own"""
    return re.search(r"(^|_)test(_|\.|s\.)|^strict_system\.", path.name) is not None


def read_names(files):
    """{name: the folders whose code reads it}"""
    names = collections.defaultdict(set)
    for path, text in files:
        if path.suffix not in READS or is_test(path):
            continue
        if path.suffix in (".c", ".h", ".cpp"):
            text = COMMENT.sub(lambda m: m.group(1) or " ", text)
        found = READS[path.suffix].findall(text)
        if path.suffix == ".py":
            used = set(CONSTANT_READ.findall(text))
            found += [name for constant, name in CONSTANT.findall(text) if constant in used]
        for name in found:
            names[one_name(name)].add(path.parts[0] if len(path.parts) > 1 else "")
    return names


def table_names(readme):
    """the names in the table under "Settings\""""
    part = re.search(r"^## Settings\n(.*?)^## ", readme, re.M | re.S)
    rows = [line.split("|")[1] for line in part.group(1).splitlines() if line.startswith("|")] if part else []
    return {one_name(name) for row in rows for name in NAME.findall(row)}


def faults(files, to_come=TO_COME):
    """what is wrong, a line each; FILES: (path below port/, text)"""
    files = list(files)
    read = read_names(files)
    said = {path.parent.as_posix(): {one_name(name) for name in NAME.findall(text)}
            for path, text in files if path.name == "README.md"}
    offered = table_names("".join(text for path, text in files if path.as_posix() == "README.md"))
    found = [] if offered else ["port/README.md has no table under \"Settings\""]
    for name, folders in sorted(read.items()):
        if not name.startswith(TESTS_OWN) and not any(name in said.get(folder or ".", ()) for folder in {""} | folders):
            found.append("%s is read in port/%s, and neither port/README.md nor that folder's README names it" % (
                name, ", port/".join(sorted(folders))))
    found += ["%s has a row in port/README.md and nothing reads it" % name
              for name in sorted(offered) if name not in to_come and name not in read]
    return found + ["%s is in TO_COME and has no row in port/README.md" % name for name in to_come if name not in offered]


def came(read, to_come=TO_COME):
    """words for the names of TO_COME whose code is there"""
    names = [name for name in to_come if name in read]
    return "; read by now, so no longer for TO_COME: " + ", ".join(names) if names else ""


def own_check():
    """faults put into a made-up tree are found, each by its line, and
    nothing else is: whether the check still looks"""
    path = pathlib.PurePath
    table = "## Settings\n| `HALO2_PORT_A`, `HALO2_PORT_DRIVE_U` | words |\n| `HALO2_PORT_%s` | words |\n## Next\n`HALO2_PORT_LATER`\n"
    code = '/* "HALO2_PORT_COMMENT" */ a = getenv("HALO2_PORT_A"); b = "HALO2_PORT_DRIVE_%%c"; c = getenv("HALO2_PORT_%s"); // "HALO2_PORT_C"'
    more = [(path("x/y_test.c"), 'getenv("HALO2_PORT_OF_A_TEST")'), (path("x/z.c"), 'getenv("HALO2_PORT_TEST_MODE")'),
            (path("x/run.py"), 'S = "HALO2_PORT_SET"\nenv["HALO2_PORT_PUT"] = "1"\nenv[S] = "2"\n')]

    def of(row, name, readme="", to_come=()):
        return faults([(path("README.md"), table % row), (path("x/a.c"), code % name), (path("x/README.md"), readme)] + more, to_come)

    return [what for what, good in (
        ("a tree in order", of("B", "B") == []),
        ("a name in its folder's README", of("A", "B", "`HALO2_PORT_B`") == []),
        ("a name nobody explains", [line.split()[0] for line in of("A", "B")] == ["HALO2_PORT_B"]),
        ("a row for a name nothing reads", [line.split()[0] for line in of("B", "A")] == ["HALO2_PORT_B"]),
        ("a row before its code", of("B", "A", "", ("HALO2_PORT_B",)) == []),
        ("a row whose code has come", of("B", "B", "", ("HALO2_PORT_B",)) == [] and
         "HALO2_PORT_B" in came({"HALO2_PORT_B": {"x"}}, ("HALO2_PORT_B",)) and not came({}, ("HALO2_PORT_B",))),
        ("a list with a name that has no row", len(of("A", "A", "", ("HALO2_PORT_B",))) == 1)) if not good]


def tree_files():
    for path in sorted(PORT.rglob("*")):
        if (path.suffix in READS or path.name == "README.md") and path.is_file():
            yield path.relative_to(PORT), path.read_text(encoding="utf-8", errors="replace")


def check():
    """(the faults found, one line on all of them)"""
    files = list(tree_files())
    found = ["the check itself no longer sees %s" % what for what in own_check()] + faults(files)
    readme = "".join(text for path, text in files if path.as_posix() == "README.md")
    read = read_names(files)
    return found, "settings: %d are read, %d have a row in port/README.md (%d before their code): %s%s" % (
        len(read), len(table_names(readme)), sum(name not in read for name in TO_COME),
        "%d faults" % len(found) if found else "all in order", came(read))


def main():
    found, line = check()
    for fault in found:
        print("FAIL " + fault)
    print(line)
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
