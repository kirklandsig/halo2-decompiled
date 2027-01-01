"""The host tests of the drawing: C programs in host/, built with the drawing's files. Run up to JOBS forms at once."""
import collections
import concurrent.futures
import os
import re
import subprocess

from measure.folders import HOST as SOURCES
from measure.folders import ROOT
from tests.common import check, have, read, scratch

GRAPHICS = os.path.join(ROOT, "port", "graphics")
# the software drawing's files
DRAWING_FILES = ["graphics_%s.c" % name for name in (
    "triangles", "triangles_cut", "triangles_named", "planes", "raster", "raster_plain", "raster_list", "raster_hidden",
    "queue", "queue_triangles", "queue_state", "queue_rows", "queue_visibility", "bands", "meets", "threads", "census",
    "pixel", "samplers", "texel_reads", "pixel_colors", "plan", "plan_color", "plan_levels", "plan_unchanged", "wide",
    "combiners", "combiners_eight", "kept", "texels")]
# and the one of the device's other files that it takes a hash from
SHARED_FILES = ["graphics_files.c"]
# what four of those files take in: the steps for several pixels at once, the wide file's texels and passes, and the
# ways a color program for eight is written and kept
DRAWING_LANES = ["graphics_%s.h" % name for name in (
    "raster_lanes", "raster_lanes_finish", "raster_lanes_spans", "pixel_lanes", "pixel_lanes_reads", "pixel_lanes_flat",
    "pixel_lanes_levels", "pixel_lanes_dots", "pixel_lanes_dark", "pixel_lanes_passes", "wide_texels", "wide_passes",
    "combiners_eight_code", "combiners_eight_list", "combiners_eight_kept")]
STAND_INS = "stand_ins.c"       # in place of the rest of the port
CFLAGS = ["-std=c99", "-w", "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64", "-ffunction-sections", "-fdata-sections",
          "-I" + os.path.join(ROOT, "port", "platform")]
ARM_HEADERS = "/usr/aarch64-linux-gnu/include"
ARM_FILES = os.path.join(ROOT, "port", "compat", "not_x86")

Host = collections.namedtuple("Host", "name cc link start settings")      # how a test is built and started; start(number) gives the words before the program of that run
Run = collections.namedtuple("Run", "form code line numbers text")        # one run: its last line beginning with the test's name, and the numbers in it


def emulated(number):
    """Return a command that runs the ARM emulator on one processor allowed to this process.
    Use the process ID and run number to spread runs across the available processors.
    The drawing threads rely on a store becoming visible before the thread's next
    read when they sleep and wake. The emulator can break that ordering across
    processors. Keeping each run on one processor avoids the problem."""
    allowed = sorted(os.sched_getaffinity(0))
    return ["taskset", "-c", str(allowed[(os.getpid() + number) % len(allowed)]), "qemu-aarch64", "-L", "/usr/aarch64-linux-gnu"]


PC = Host("pc", ["clang", "--target=i686-linux-gnu", "-O1", "-mstackrealign", "-msse2", "-mfpmath=sse"],
          ["clang", "--target=i686-linux-gnu", "-no-pie"], lambda number: [], {})
# Ask for four drawing threads unless a form sets its own count.
ARM = Host("arm", ["clang", "--target=aarch64-linux-gnu", "-O2", "-fsigned-char", "-ffp-contract=off", "-isystem", ARM_HEADERS,
                   "-I" + ARM_FILES, "-include", os.path.join(ARM_FILES, "x86_names.h")],
           ["clang", "--target=aarch64-linux-gnu", "-fuse-ld=lld", "-no-pie"], emulated, {"HALO2_PORT_RASTER_THREADS": "4"})
CHOSEN = [PC]                   # the host the tests are for

# the drawing's settings by the words the checks use (port/docs/settings.md has each setting). Columns are pixels of a
# row worked out at once. "by halves": eight as two groups of four if supported, otherwise four.
# "one": walk one column at a time. The plain walk can still shade four pixels together.
# "each band both ways": draw each eligible band with the plain walk and then the wide walk, and compare the two.
# It skips the comparison if it cannot save the rows. "no level kept":
# texture levels are not kept unpacked.
FORMS = {
    "as set": {},
    "eight or four columns at a time": {"HALO2_PORT_PIXEL_WIDE": "1"},
    "four": {"HALO2_PORT_PIXEL_WIDE": "4"},
    "eight by halves": {"HALO2_PORT_PIXEL_WIDE": "halves"},
    "one": {"HALO2_PORT_PIXEL_WIDE": "0"},
    "each band both ways": {"HALO2_PORT_PIXEL_WIDE": "check"},
    "by halves, each band both ways": {"HALO2_PORT_PIXEL_WIDE": "checkhalves"},
    "one thread": {"HALO2_PORT_RASTER_THREADS": "1"},
    "no queue": {"HALO2_PORT_RASTER_QUEUE": "0"},
    "no plan": {"HALO2_PORT_PIXEL_PLAN": "0"},
    "no level kept": {"HALO2_PORT_PIXEL_KEPT": "0"},
    "every second row": {"HALO2_PORT_RASTER_HALF": "1"},
    "every second row and column": {"HALO2_PORT_RASTER_HALF": "2"},
}
JOBS = 8
OBJECTS = {}        # {host name: (the drawing's objects, what the compiler said)}


def lacks_arm():
    """What building and running an ARM program needs and is not here, or None."""
    missing = [tool for tool in ("clang", "ld.lld", "qemu-aarch64", "taskset") if not have(tool)]
    missing += [ARM_HEADERS] if not os.path.isdir(ARM_HEADERS) else []
    return "missing: " + ", ".join(missing) if missing else None


def compile_all(host, sources, folder, words=()):
    """Compile up to JOBS files at once. Return objects (None on failure) and diagnostics in source order."""
    def compile_one(source, obj):
        return subprocess.run(host.cc + CFLAGS + list(words) + ["-c", source, "-o", obj],
                              stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)

    objects = [os.path.join(folder, os.path.basename(source)[:-2] + ".o") for source in sources]
    with concurrent.futures.ThreadPoolExecutor(JOBS) as pool:
        results = list(pool.map(compile_one, sources, objects))
    diagnostics = "".join(p.stderr for p in results)
    return (None if any(p.returncode for p in results) else objects), diagnostics


def drawing_objects(host):
    """Return the object paths and compiler messages for the drawing files and stand-ins.
    Compile each file once per host. Tests link the objects they need."""
    if host.name not in OBJECTS:
        sources = [os.path.join(GRAPHICS, name) for name in DRAWING_FILES + SHARED_FILES]
        sources.append(os.path.join(SOURCES, STAND_INS))
        OBJECTS[host.name] = compile_all(host, sources, scratch("objects-" + host.name))
    return OBJECTS[host.name]


def taken_whole(source):
    """The drawing's files that a test takes in whole, itself or through a header beside it."""
    text = read(os.path.join(SOURCES, source))
    own = re.findall(r'^#include "\.\./\.\./graphics/(\w+\.c)"', text, re.M)
    return own + [name for header in re.findall(r'^#include "(\w+\.h)"', text, re.M) for name in taken_whole(header)]


def built(host, source, name, words, without):
    """A host test's program: (its path or None, what the tools said)."""
    folder = scratch("%s-%s" % (name, host.name))
    left_out = [os.path.splitext(x)[0] + ".o" for x in list(without) + taken_whole(source)]
    drawing, said = drawing_objects(host)
    own, more = compile_all(host, [os.path.join(SOURCES, source)], folder, words)
    if drawing is None or own is None:
        return None, said + more
    program = os.path.join(folder, name)
    p = subprocess.run(host.link + ["-Wl,--gc-sections"] + own + [o for o in drawing if os.path.basename(o) not in left_out] +
                       ["-lpthread", "-lm", "-o", program], capture_output=True, text=True)
    return (None if p.returncode else program), said + more + p.stderr


def numbers_in(line):
    return [int(word) for word in line.replace(",", " ").replace(";", " ").split() if word.isdigit()]


def host_test(what, source, forms, name=None, words=(), host=None, without=()):
    """Build the test with the selected host's compiler settings and run up to JOBS forms at once.
    WORDS adds compiler options. WITHOUT names drawing files to leave out of the link.
    Each entry in forms contains the program arguments followed by a key in the FORMS settings
    table or a (name, settings) pair.
    Return a list of Run records in input order. Each uses the last output line that starts
    with the test's name and a colon, or an empty string if no line matches.
    If the build fails, record a failed check for WHAT and return an empty list."""
    host, title = host or CHOSEN[0], source[:-len("_test.c")]
    program, said = built(host, source, name or title, words, without)
    if not program or not os.path.exists(program):
        check(what + ": the test builds", False, said[-300:] or ("build exited with an error" if not program else "no program"))
        return []

    def run_form(numbered):
        number, (*arguments, form) = numbered
        label, settings = (form, FORMS[form]) if isinstance(form, str) else form
        p = subprocess.run(host.start(number) + [program] + [str(x) for x in arguments],
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                           env={**os.environ, **host.settings, **settings})
        line = next((line for line in reversed(p.stdout.splitlines()) if line.startswith(title + ":")), "")
        return Run(label, p.returncode, line, numbers_in(line), p.stdout)

    with concurrent.futures.ThreadPoolExecutor(JOBS) as pool:
        return list(pool.map(run_form, enumerate(forms)))


def compared_wrong(run):
    """Return what was wrong with the drawing's own comparison in a run, or an empty string.
    That is its last line that tells of a difference, or "no band was compared" for a form that draws each band both
    ways. The test's own last line does not count these."""
    compared = [line for line in run.text.splitlines() if re.match(r"graphics: .* \d+ different\b", line)]
    # A pixel plan reports differences before packing and again for the packed bytes.
    differ = [line for line in compared if re.search(r" [1-9]\d* different\b", line)]
    if not differ and "each band both ways" in run.form and not any(
            re.search(r" [1-9]\d* bands drawn both ways", line) for line in compared):
        return "no band was compared"
    return "".join(differ[-1:])


def right(runs, begins, size=None):
    """Return (whether every run drew all right, the text of those that did not).
    A run is right when it exits with 0, its line goes on with BEGINS after the test's name and says 0 wrong, the line
    has SIZE numbers if SIZE is given, and compared_wrong finds nothing."""
    if not runs:
        return False, "no runs"
    bad = ["%s: %s" % (r.form, compared_wrong(r) or r.line) for r in runs if r.code != 0 or " 0 wrong" not in r.line or
           not r.line.partition(": ")[2].startswith(begins) or (size and len(r.numbers) != size) or compared_wrong(r)]
    return not bad, "; ".join(bad)


def told(runs, size, least):
    """Return whether every run detects its deliberate fault, together with the runs' result lines as text.
    Each run must exit with the test program's mismatch status 1, report SIZE numbers and end with
    an error count greater than LEAST."""
    ok = runs and all(r.code == 1 and len(r.numbers) == size and r.numbers[-1] > least and
                      r.line.endswith(" %d wrong" % r.numbers[-1]) for r in runs)
    return bool(ok), str([(r.code, r.line) for r in runs])
