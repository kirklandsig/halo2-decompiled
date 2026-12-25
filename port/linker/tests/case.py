"""What the checks share: the names of the package under test, the compiler's commands and the test's folder."""

import contextlib
import functools
import importlib
import inspect
import os
import pkgutil
import shutil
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
    """An empty folder."""
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    return folder


def failed(words):
    """The line of a check that found a fault, and its number of failures."""
    print("FAIL " + words)
    return 1


def passed(words):
    print("ok   " + words)
    return 0


def verdict(name, faults, words):
    """One of the two: the faults a check found, or the words for what holds."""
    return failed("%s: %s" % (name, "; ".join(faults))) if faults else passed("%s: %s" % (name, words))


class Package:
    """Every name of the package's modules, whichever has it: link.read_symbols is linker/objects.py's."""

    def __init__(self):
        self.modules = [importlib.import_module("linker." + m.name) for m in pkgutil.iter_modules(linker.__path__) if m.name != "tests"]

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


def build_these(link, files, folder, compile_cmd=(), **values):
    """What build_port_sources says of these files of the port alone, built in this folder with these options."""
    with link.replaced(port_link_files=lambda root=None: files):
        return link.build_port_sources(options_with(link, **values), list(compile_cmd), folder)


def small_link(folder, built=(), port_built=(), args=None, **holds):
    """A Link that works in this folder and holds no more than one step reads: the objects of built and port_built as (object,
    source file), and whatever else is named."""
    link = linker.state.Link(args or linker.options.read_options([]))
    link.out = folder
    link.built, link.port_built = ([{"object": obj, "file": file} for obj, file in objects] for objects in (built, port_built))
    link.results = link.built
    link.settle()
    vars(link).update(holds)
    return link


class Case:
    """One compiler's test. compile_cmd builds an object as a game file's is built, drv links a program of objects, and asm
    assembles; ms_names: whether the names are Microsoft's."""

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
        """How many failures a check found, given what its parameters name. One that raises is one failure, and the others go
        on."""
        try:
            return check(*(getattr(self, name) for name in inspect.signature(check).parameters))
        except (Exception, SystemExit):
            print("FAIL %s: it raised\n%s" % (check.__name__, traceback.format_exc()))
            return 1

    def compiled(self, folder, name, text, flags=()):
        """The object of a text, built as a game file's; what the compiler says of a text it refuses ends the test."""
        file = folder / name
        file.write_text(text)
        obj = file.with_suffix(".o")
        p = self.link.run(self.compile_cmd + list(flags) + ["-c", "-o", rel(obj), rel(file)])
        if p.returncode:
            raise SystemExit("%s does not compile:\n%s" % (rel(file), p.stderr[-2000:]))
        return obj

    @functools.cached_property
    def calls(self):
        """The program that calls what nobody has written (faults.py)."""
        from .faults import Calls
        return Calls(self)

    @property
    def image(self):
        """calls' program whose first missing function ends it."""
        return self.calls.program("stop")

    @property
    def unlink(self):
        return self.calls.unlink
