"""These helpers register the menu checks, which port/menus/test.py runs, and compare the runner's memory offsets
with the game's source.
Start at check for registration and console_compile for the console's memory layout.
The other helpers read scripts, manage scratch files, run programs and temporarily replace parts of the runner."""
import contextlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

from measures.steps import DEEDS
from runner import MENUS, ROOT
from runner.loading import load_play_run
from runner.scripts import read_steps, script_paths
from runner.source_numbers import game_files
import source_tree


def written(path, text):
    """Write TEXT to the file PATH, in place of what it had, and return PATH."""
    with open(path, "w") as f:
        f.write(text)
    return path


def read_file(path):
    with open(path, errors="replace") as f:
        return f.read()


def read_source(name):
    """The text of the game's source or header with this name."""
    return read_file(game_files()[name])


def read_json(path):
    return json.loads(read_file(path))


def read_table(folder, name):
    """A path's table in FOLDER, as a program reads it."""
    return read_json(os.path.join(folder, name + ".json"))


def run_python(path, args, timeout, env=None):
    """Run a Python script from the repository root with any extra environment settings."""
    return subprocess.run([sys.executable, path, *args], cwd=ROOT, capture_output=True, text=True,
                          env={**os.environ, **(env or {})}, timeout=timeout)


def run_py(*args, env=None, timeout=120):
    """run.py with these words, and with ENV beside the environment."""
    return run_python(os.path.join(MENUS, "run.py"), args, timeout, env)


def run_on_watch_clock(*args, env=None, timeout=600):
    """Run run.py through watch_clock.py with a stand-in game that uses CLOCK_C.
    The runner advances the game's clock at each check and waits for the game to catch up.
    TIMEOUT limits the run in real seconds in case it stalls."""
    return run_python(os.path.join(MENUS, "tests", "watch_clock.py"), args, timeout, env)


def wait_for(event, most=300.0):
    """Call EVENT() until its result tests true and return that result.
    If MOST seconds pass, return the last result so a stalled check cannot wait forever."""
    until, got = time.monotonic() + most, event()
    while not got and time.monotonic() < until:
        time.sleep(0.02)
        got = event()
    return got


def dry_run(*args):
    """The command of each run that run.py would make with these words, a line each."""
    out = run_py("--dry-run", *args)
    assert out.returncode == 0, out.stdout + out.stderr
    return out.stdout.splitlines()


def parts():
    """Every loaded module of the runner's, the checks' own among them."""
    return [module for name, module in sorted(sys.modules.items())
            if name.split(".")[0] in ("runner", "measures", "tests")]


@contextlib.contextmanager
def replaced(**stand_ins):
    """Puts a stand-in for each of these names into every part of the runner that has the name, while the block runs."""
    before = [(part, name, getattr(part, name)) for part in parts() for name in stand_ins if hasattr(part, name)]
    assert set(name for _, name, _ in before) == set(stand_ins), ("no part of the runner has one of %s" %
                                                                  sorted(stand_ins))
    try:
        for part, name, _ in before:
            setattr(part, name, stand_ins[name])
        yield
    finally:
        for part, name, value in before:
            setattr(part, name, value)


@contextlib.contextmanager
def deed(verb, stand_in):
    """STAND_IN in place of the step {game VERB N}, while the block runs."""
    before, DEEDS[verb] = DEEDS[verb], stand_in
    try:
        yield
    finally:
        DEEDS[verb] = before


# port/play/run.py as a module: its reader of scripts, its caches and its locks
PLAY = load_play_run()
CHECKS = []


def check(fn):
    CHECKS.append(fn)
    return fn


class Skip(Exception):
    pass


def compile_stand_in(clang, image, text, defines=(), source=None):
    """Write and compile a 32-bit C program and return the compiler result, including diagnostics.
    DEFINES supplies (name, integer) pairs for the preprocessor. SOURCE is the path to write TEXT to, by default
    IMAGE's with the ending .c."""
    source = written(source or os.path.splitext(image)[0] + ".c", text)
    command = [clang, "-m32", "-no-pie", "-O0", "-o", image, source]
    command.extend("-D%s=%d" % pair for pair in defines)
    return subprocess.run(command, capture_output=True, text=True)


def raise_build_failure(clang, p):
    """Raise Skip if clang cannot build a minimal 32-bit program. Otherwise raise AssertionError.
    P is the failed compilation of the stand-in. The second compilation distinguishes a missing
    32-bit build environment from an error in the stand-in."""
    with tempfile.TemporaryDirectory() as d:
        source = "#include <unistd.h>\nint main(void) { return 0; }\n"
        least = compile_stand_in(clang, os.path.join(d, "least"), source)
    if least.returncode:
        raise Skip("clang cannot build a 32-bit program here: %s" % least.stderr.strip()[-200:])
    raise AssertionError("the stand-in does not build: %s" % p.stderr.strip()[-600:])


def build_stand_in(image, text, clang="clang"):
    """Compile C text as a 32-bit stand-in and return the executable path."""
    p = compile_stand_in(clang, image, text)
    if p.returncode:
        raise_build_failure(clang, p)
    return image


def scripts():
    paths = script_paths([])
    assert paths, "port/menus/scripts has no script"
    return paths


def presses(steps):
    """A script's presses and taps (a d-pad move is a tap)."""
    return [s for s in steps if s["action"] in ("press", "tap")]


def steps_of(path):
    """A script's steps as the runner reads them with port/play's reader."""
    steps, problems = read_steps(PLAY, path)
    assert not problems, "%s: %s" % (os.path.basename(path), problems)
    return steps


def script_header(path):
    """A script's opening comment as one line of words."""
    words = []
    with open(path) as f:
        for line in f:
            if not line.startswith("#"):
                break
            words.append(line[1:].strip())
    return " ".join(words)


def scratch_root():
    d = os.path.join(ROOT, "build", "menus")
    os.makedirs(d, exist_ok=True)
    return d


def processes_running(image, fake):
    """Return [(pid, state, command)] for the processes still alive (not defunct) whose program is the file IMAGE or
    whose command line has FAKE, the path of a stand-in harness."""
    real, found = os.path.realpath(image), []
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        try:
            with open("/proc/%s/stat" % entry) as f:
                state = f.read().rsplit(")", 1)[1].split()[0]
            with open("/proc/%s/cmdline" % entry, "rb") as f:
                command = f.read().replace(b"\0", b" ").decode("utf-8", "replace")
            try:
                exe = os.path.realpath("/proc/%s/exe" % entry)
            except OSError:
                exe = ""
        except (OSError, IndexError):
            continue
        if state != "Z" and (exe == real or fake in command):
            found.append((int(entry), state, command.strip()))
    return found


# clang++ as it reads the game's source with the console's layout of its records
CONSOLE_CLANG = """clang++ --target=i686-pc-windows-msvc-elf -std=gnu++98 -msse -msse2
    -fms-compatibility-version=13.10 -fms-extensions -fms-compatibility -fasm-blocks -Xclang -fno-wchar
    -fno-exceptions -fno-rtti -fmax-type-align=4 -w
    -include port/compat/msvc.h -Iport/compat -Iport/platform""".split() + [
        "-I" + folder for folder in source_tree.include_folders()]


def console_compile(text, *options):
    """The compiler's run on TEXT, with these options more; Skip without a compiler."""
    if not shutil.which(CONSOLE_CLANG[0]):
        raise Skip("no clang++")
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        return subprocess.run(CONSOLE_CLANG + list(options) + [written(os.path.join(d, "layout.cpp"), text)], cwd=ROOT,
                              capture_output=True, text=True)


def hold_places(files, holds):
    """Check the runner's numbers against the source and raise AssertionError with those that differ.
    Each of HOLDS is (a C expression on the source's records, its number), and FILES are the headers or source files
    that have these records. A wrong number makes an array of size -1, and clang's error names that array."""
    p = console_compile("".join('#include "%s"\n' % name for name in files) + "".join(
        "typedef char hold_%d[(%s == %d) ? 1 : -1];\n" % (i, words, number) for i, (words, number) in enumerate(holds)),
                        "-fsyntax-only")
    wrong = ["%s is not 0x%x" % holds[int(i)] for i in re.findall(r"error: 'hold_(\d+)' declared", p.stderr)]
    assert p.returncode == 0, "; ".join(wrong) or p.stderr[-2000:]


def field_places(header, record, names):
    """{name: its offset} of RECORD's fields (a.b for a field of a field), by the compiler under the console's
    layout."""
    p = console_compile('#include "%s"\n' % header + "".join(
        "extern unsigned const place_%d = offsetof(%s, %s);\n" % (i, record, name) for i, name in enumerate(names)),
                        "-S", "-o", "-")
    assert p.returncode == 0, p.stderr[-2000:]
    found = dict((int(i), int(at)) for i, at in re.findall(r"place_(\d+)[^\n]*:\n\s*\.long\s+(\d+)", p.stdout))
    assert len(found) == len(names), p.stdout[-2000:]
    return dict((name, found[i]) for i, name in enumerate(names))


def place_read(file, words, record=None):
    """Return the byte offset that WORDS, an expression in FILE, reads.
    For ((byte *)x)[N] and *((char *)x + N) that is N. For a field the compiler gives it, in the record that x is cast
    to or, without a cast, in RECORD."""
    raw = re.fullmatch(r"\(\((?:byte|char) \*\)\w+\)\[(\d+)\]|\*\(\((?:byte|char) \*\)\w+ \+ (\d+)\)", words)
    if raw:
        return int(raw.group(1) or raw.group(2))
    named = re.fullmatch(r"(?:\(\((\w+) \*\)\w+\)|\w+(?:\(\))?)(?:\[[^\]]*\])?(?:->|\.)(\w+)", words)
    assert named, "%s: what does %s read?" % (file, words)
    cast, field = named.groups()
    return field_places(file, cast or record, [field])[field]


def bit_place(file, record, name):
    """The place of the bit NAME in the bit-fields that FILE calls RECORD: the widths of the bits before it, summed."""
    text = read_source(file)
    fields = text[:text.index("} %s;" % record)]
    fields = fields[fields.rindex("{"):]
    before = fields[:re.search(r"\b%s : 1;" % name, fields).start()]
    return sum(int(width) for width in re.findall(r":\s*(\d+)\s*;", before))


def variant_setting_fields():
    """The place of each variant setting by number: (kind, offset, bit if needed), or None for an unused entry. The source names
    them (game_variant_fields.cpp, their bits in game_variant_validation.h), and the compiler says where they are under
    the console's layout."""
    text = re.sub(r"//[^\n]*", "", read_source("game_variant_fields.cpp"))
    constants = dict((name, int(number, 0)) for name, number in re.findall(
        r"\b(\w*variant_\w+) = (0x[0-9a-f]+|\d+)\b",
        read_source("game_variant_validation.h") + text))
    callbacks = re.findall(
        r"void __stdcall (\w+)\(long \*type, long \*offset, u_variant_field_parameter \*parameter\)\s*"
        r"\{\s*\*type = (\w+);\s*\*offset = offsetof\(s_game_variant, ([\w.]+)\);\s*"
        r"parameter->(?:scale = 1\.0f|bit = (\w+));", text)
    places = field_places("game_variant_validation.h", "s_game_variant", sorted({row[2] for row in callbacks}))
    # (in the order of e_variant_field_type: a bit of a word, a bit of a dword, a boolean, a byte, a short, a long)
    kinds = ("bit", "bit", "byte", "byte", "word", "long")
    fields = {}
    for name, kind, member, bit in callbacks:
        fields[name] = (kinds[constants[kind]], places[member]) + ((constants[bit],) if bit else ())
    table = re.search(r"g_game_variant_fields_table\[k_variant_setting_count\] =\s*\{(.*?)\};", text, re.S).group(1)
    table = [x.strip() for x in table.split(",") if x.strip()]
    assert len(table) == constants["k_variant_setting_count"] == 0x70, len(table)
    return [fields[name] if name != "0" else None for name in table]
