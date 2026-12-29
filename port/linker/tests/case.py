"""Provide the shared tools and test folder for checks of port/link.py.

Case holds one compiler's commands. Case.run supplies each check with the Case attributes
named by its parameters and returns the failure count. Package lets checks look up names
across linker modules and temporarily replace them in every module that uses them."""

import contextlib
import functools
import importlib
import inspect
import os
import pkgutil
import shutil
import signal
import subprocess
import sys
import traceback
from pathlib import Path

import linker.options
import linker.state
from linker import ROOT

SOURCES = Path(__file__).with_name("sources")


def rel(path):
    """A path from the tree's root, where the tools run."""
    return os.path.relpath(path, ROOT)


def source(name):
    """The text of a file of sources/."""
    return (SOURCES / name).read_text()


def fresh(folder):
    """Remove the folder and its contents if it exists, then create and return the empty folder."""
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    return folder


@contextlib.contextmanager
def default_interrupt():
    """Install Python's default Ctrl+C handler for the test and restore the previous handler on exit."""
    before = signal.signal(signal.SIGINT, signal.default_int_handler)
    try:
        yield
    finally:
        signal.signal(signal.SIGINT, before if before is not None else signal.SIG_DFL)


def failed(words):
    """Print the line of a check that found a fault and return 1, its number of failures."""
    print("FAIL " + words)
    return 1


def passed(words):
    print("ok   " + words)
    return 0


def verdict(name, faults, words):
    """Print the check's faults and return 1, or print its success message and return 0."""
    return failed("%s: %s" % (name, "; ".join(faults))) if faults else passed("%s: %s" % (name, words))


class Package:
    """Let checks access all linker modules through one object. A lookup returns the first module's matching name."""

    def __init__(self):
        self.modules = [importlib.import_module("linker." + m.name)
                        for m in pkgutil.iter_modules(linker.__path__) if m.name != "tests"]

    def __getattr__(self, name):
        for module in self.modules:
            if name in vars(module):
                return vars(module)[name]
        raise AttributeError("no module of port/linker has %s" % name)

    @contextlib.contextmanager
    def replaced(self, **names):
        """These names stand for something else in every module that uses them, until the end of the block."""
        before = [(module, name, vars(module)[name]) for module in self.modules for name in names if name in vars(module)]
        try:
            for module, name, _ in before:
                setattr(module, name, names[name])
            yield
        finally:
            for module, name, value in before:
                setattr(module, name, value)


def options_with(link, **values):
    """port/link.py's options as they are when none is given, but for these."""
    options = link.read_options([])
    vars(options).update(values)
    return options


def plain_c_command(link, folder, compiler=("clang", "--target=i686-linux-gnu")):
    """Use the folder's own C command if present, otherwise give the compiler the port's default C flags."""
    return link.folder_c_command(folder) or list(compiler) + link.PORT_C_FLAGS


def compile_test_object(link, command, obj, file, diagnostic, limit):
    """Compile one test object or stop the check with the requested tail of the compiler's diagnostic."""
    result = link.run(list(command) + ["-c", "-o", rel(obj), rel(file)])
    if result.returncode:
        raise SystemExit(diagnostic + result.stderr[-limit:])
    return obj


def built_files(link, folder, files):
    """Write and compile each (name, text, compile command) in folder. Return the linker's build records."""
    results = []
    for name, text, command in files:
        file = folder / name
        file.write_text(text)
        obj = compile_test_object(link, command, file.with_suffix(".o"), file, "%s does not compile: " % name, 500)
        results.append({"file": rel(file), "status": "built", "object": rel(obj)})
    return results


def read_test_symbols(link, keys):
    """Read each object's symbol table under the same repository-relative path the linker uses as its key."""
    return {key: link.read_symbols(ROOT / key) for key in keys}


def link_test_image(link, drv, image, objects, flags):
    """Link the objects and return None on success or the linker's full diagnostic, possibly empty, on failure."""
    result = link.run(drv + ["-no-pie", "-o", rel(image)] + [rel(obj) for obj in objects] + list(flags))
    if result.returncode or not image.exists():
        return result.stderr
    return None


def linked_program(link, drv, image, objects, *more):
    """Link the objects into image, allowing unresolved symbols. Run it and return (exit status, stripped stdout)."""
    error = link_test_image(link, drv, image, objects, ["-Wl,--unresolved-symbols=ignore-all", *more])
    if error is not None:
        raise SystemExit("%s does not link: %s" % (image.name, error[-500:]))
    ran = subprocess.run([str(image)], capture_output=True, timeout=30, stdin=subprocess.DEVNULL)
    return ran.returncode, ran.stdout.decode("latin-1").strip()


def build_these(link, files, folder, compile_cmd=(), **values):
    """What build_port_sources says of these files of the port alone, built in this folder with these options."""
    with link.replaced(port_link_files=lambda root=None: files):
        return link.build_port_sources(options_with(link, **values), list(compile_cmd), folder)


def small_link(folder, built=(), port_built=(), args=None, **holds):
    """Make a Link for testing one step in folder. built and port_built contain (object, source file) pairs.
    The remaining keyword arguments set attributes on the Link."""
    link = linker.state.Link(args or linker.options.read_options([]))
    link.out = folder
    link.built, link.port_built = ([{"object": obj, "file": file} for obj, file in objects] for objects in (built, port_built))
    link.results, link.files = link.built, [file for _, file in built]
    link.settle()
    vars(link).update(holds)
    return link


def refusals_missed(tag, cases):
    """Returns what went wrong when port/link.py was given options it must refuse.
    Each (options, expected error text) in cases must give exit status 1, the expected text on stderr and no tag folder."""
    missed = []
    for words, line in cases:
        p = subprocess.run([sys.executable, "-B", str(ROOT / "port" / "link.py"), "--tag", tag] + words,
                           capture_output=True, text=True, cwd=str(ROOT), timeout=120)
        if p.returncode != 1 or line not in p.stderr or (ROOT / "build" / "port" / tag).exists():
            missed.append("port/link.py %s: exit %s, %r" % (" ".join(words[-2:]), p.returncode, p.stderr.strip()[-200:]))
    return missed


class Case:
    """One compiler's test. A check gets these attributes by naming them as its parameters (run).
    link is the Package, through which a check reaches the functions of every linker module. case is this object and out
    the test's folder. compile_cmd builds an object as a game file's is built, drv links a program of objects, asm
    assembles and cc compiles C. ms_names: whether the names are Microsoft's."""

    def __init__(self, args, out):
        self.args, self.out, self.jobs, self.compiler = args, out, args.jobs, args.compiler
        self.link, self.case = Package(), self
        self.probe = self.link.load_probe()
        self.probe.ensure_shims()
        command, self.command_source = self.link.base_command(args, self.probe)
        added = self.link.object_flags(args, command)
        self.command_source += ", the objects with " + " ".join(added) if added else ""
        self.compile_cmd = [word for word in command if word != "-fsyntax-only"] + added
        self.ms_names = self.link.microsoft_names(args)
        self.drv = ["g++", "-m32"] if args.compiler == "gcc" else \
            ["clang++", "--target=i686-linux-gnu"] + (["-fuse-ld=bfd"] if self.ms_names else [])
        self.asm = self.cc = ["gcc", "-m32"] if args.compiler == "gcc" else ["clang", "--target=i686-linux-gnu"]

    def run(self, check):
        """Pass the Case attributes named by the check's parameters and return its failure count.
        Count an exception or SystemExit as one failure so the remaining checks can run."""
        try:
            return check(*(getattr(self, name) for name in inspect.signature(check).parameters))
        except (Exception, SystemExit):
            print("FAIL %s: it raised\n%s" % (check.__name__, traceback.format_exc()))
            return 1

    def built(self, command, obj, file):
        """obj, made of a file by a compiler's or an assembler's command; what the tool says of a file it refuses ends the check."""
        return compile_test_object(self.link, command, obj, file, "%s does not compile:\n" % rel(file), 2000)

    def compiled(self, folder, name, text, flags=()):
        """The object of a text, built as a game file's."""
        file = folder / name
        file.write_text(text)
        return self.built(self.compile_cmd + list(flags), file.with_suffix(".o"), file)

    def host_built(self, folder, file, owner="port/link"):
        """The object of a C file, built with the owner's base C command or the port's default C flags."""
        command = plain_c_command(self.link, owner, self.cc)
        return self.built(command, folder / (file.stem + ".o"), file)

    def handler(self, folder):
        """The object with the Linux run image's handler for its faults and its time limit."""
        text = folder / "stand-ins.s"
        text.write_text(self.link.standins_text([]))
        return self.built(self.asm, text.with_suffix(".o"), text)

    def with_start(self, folder, *objects):
        """port/link/start.cpp's object and these, as the linkers take them."""
        start = self.built(self.compile_cmd, folder / "start.o", ROOT / "port" / "link" / "start.cpp")
        return self.for_linker(folder / "objects", [start, *objects])

    def for_linker(self, folder, objects):
        """Return objects for the linker. For Microsoft names, try to replace '@' because it marks a version.
        Use the first of '.', '~' and '#' absent from all names read by read_symbols. If none is free, keep the originals.
        If objcopy fails for an object, keep that original too.
        Renaming deletes folder and everything in it, then creates an empty folder for the new copies."""
        keys = [rel(obj) for obj in objects]
        tables = read_test_symbols(self.link, keys)
        names = self.link.link_name_map(tables)[0] if self.ms_names else {}
        return self.link.rename_objects(objects, keys, tables, names, folder, 1)[0] if names else objects

    def linked(self, image, objects, flags=()):
        """A program of these objects; a linker that makes none ends the check."""
        error = link_test_image(self.link, self.drv, image, objects, flags)
        if error is not None:
            raise SystemExit("%s does not link:\n%s" % (rel(image), error[-2000:]))
        return image

    @functools.cached_property
    def calls(self):
        """The program that calls what nobody has written (faults.py)."""
        from .faults import Calls
        return Calls(self)

    @functools.cached_property
    def thread_stacks(self):
        """The programs whose threads use their stacks up (endings.py)."""
        from .endings import ThreadStacks
        return ThreadStacks(self)

    @property
    def image(self):
        """calls' program whose first missing function ends it."""
        return self.calls.program("stop")

    @property
    def unlink(self):
        """{a name as the linker reads it: the original name} for calls' program."""
        return self.calls.unlink
