"""One link: what was asked for, the folder it works in, and what its steps have found so far."""

import collections
import sys
import time

from .commands import game_command, load_probe, microsoft_names, object_flags
from .common import ROOT, expand_files, from_root, say, write_table
from .leftovers import delete_lists
from .link_copies import Renames
from .names import c_name, demangle_all
from .port_files import one_object_twice, port_link_files
from .tag_folder import HELD, hold_tag
from .tools_needed import stop_without_tools


class Link:
    """The settings and results of one link, shared by the steps of port/link.py.
    Each step reads what the ones before it left here and adds its own:

    asked for       args; probe, port/probe.py; out, the tag's folder; files, the game's source files
    commands        syntax_cmd, the probe's; compile_cmd, the objects'; flags, in words where they come from; microsoft, whether
                    the objects carry Microsoft names
    objects         results holds one dict per game file. built holds the entries with an object.
                    port_results and port_built cover the port. Generated objects also join port_built.
                    source_of maps objects to source files. port_objects holds the port's object names.
                    symbols_of_file maps each compiled game source file to the symbols in its original object.
    what is read    index, a SourceIndex of the source's text; host, a Host of the PC's libraries
    for the linkers tables, {object: its symbols}; paths, the files they take, one for each of keys(); renames, a Renames;
                    link_names and unlink, {a name: the one the linkers read} and back; runtime_calls and replaced, rows
    two definitions doubles, choices, taken, starts, doubled_known, doubled_sizes and doubled_wrong (doubled.py); joined, gone,
                    not_joined and past (joined_names.py); program, a whole.Program
    missing names   host_missing, what the PC's libraries leave undefined except main; image_defines, the linker's own names;
                    image_sizes, symbol sizes in image.elf;
                    symbols, plain, rows and grouping (undefined.py); lacks, lacking, missing_known, must_be_whole and
                    lack_refused (doubled.py). functions and stand_in_globals list the stand-ins.
                    unanswered holds names still unresolved after the final link.
    the program     program_file names image-run.elf. linked records success of the plain link (image.elf).
                    made records success of a fresh link of image-run.elf.
    for Windows     windows_lacks, windows_lacking, windows_missing, windows_holds, needed_left_out, differ; windows_not_made, why
                    a program that was asked for is not there
    a player's start    early, the EarlyRun; started, whether a Linux start was attempted; start_key; changed, files changed
                        during the build
    the end         left_out, port-left-out.tsv's rows; interrupted, Ctrl+C during a run or its report; compiled_after,
                    seconds; lines, the summary's by their subject; record, for results.json"""

    def __init__(self, args):
        self.args, self.probe, self.began = args, load_probe(), time.monotonic()
        self.out = ROOT / "build" / "port" / args.tag
        self.results, self.built, self.port_results, self.port_built = [], [], [], []
        self.tables, self.paths, self.link_names, self.unlink = {}, [], {}, {}
        self.renames, self.runtime_calls, self.replaced = Renames(), [], []
        self.doubles, self.choices, self.taken, self.program = {}, [], {}, None
        self.doubled_wrong, self.joined, self.gone, self.not_joined, self.past = [], [], [], [], []
        self.host_missing, self.image_defines, self.image_sizes = None, set(), {}
        self.lacks, self.lacking, self.must_be_whole, self.lack_refused = [], [], False, False
        self.rows, self.functions, self.stand_in_globals, self.unanswered = [], [], [], set()
        self.linked, self.made, self.early, self.started = False, False, None, False
        self.link_note, self.host_note, self.groups_note, self.run_note, self.debug_note = "no objects", "", "", "", ""
        self.windows_lacks, self.windows_lacking, self.windows_missing, self.windows_holds, self.differ = [], [], [], None, []
        self.windows_not_made = ""
        self.left_out, self.needed_left_out, self.interrupted, self.changed = [], [], [], []
        self.lines = collections.defaultdict(list)
        self.record = {"compiler": args.compiler, "target": args.target if args.compiler == "clang" else None}

    def tell(self, subject, *lines):
        """Lines for the summary, which report.py puts in its own order by their subject."""
        self.lines[subject].extend(line for line in lines if line)

    def seconds(self):
        return time.monotonic() - self.began

    def list(self, name, columns, rows):
        """One of the link's lists, in its folder."""
        write_table(self.out / name, columns, rows)

    # ---- the objects

    @property
    def everything(self):
        """The results of every object of the link, in the linkers' order: the game's, then the port's."""
        return self.built + self.port_built

    def keys(self):
        """Return the original object names in the same order as paths, even when paths points to copies."""
        return [r["object"] for r in self.everything]

    def settle(self):
        """Once the objects are made, or some of them made anew: which file each comes from, and which are the port's."""
        self.source_of = dict((r["object"], r["file"]) for r in self.everything)
        self.port_objects = set(r["object"] for r in self.port_built)

    def file_of(self, obj):
        return self.source_of.get(obj, obj)

    def add_object(self, source, path, symbols):
        """An object the link made for itself, which joins the port's."""
        name = from_root(path)
        self.port_built.append({"file": from_root(source), "status": "built", "object": name})
        self.tables[name] = symbols
        self.paths.append(path)
        self.settle()

    def readable(self, names):
        """{name: the name a person reads}. A C name of a Microsoft target loses its decoration."""
        plain = demangle_all(sorted(names))
        if self.microsoft:
            plain.update((n, c_name(n)) for n in names if not n.startswith("?"))
        return plain

    @property
    def whole_game(self):
        """Whether results covers every src/*.cpp file, including files that failed to compile."""
        return set(expand_files(["src/*.cpp"])) <= set(r["file"] for r in self.results)


def stop(why):
    sys.exit("port/link.py: stopped before building anything: %s" % why)


def open_link(args):
    """Check the tools and source selection, prepare the compiler commands and reserve the tag folder
    where locking is available. Delete old lists and run reports. Return the Link ready for compilation."""
    link = Link(args)
    stop_without_tools(args, link.probe)
    clash = one_object_twice(port_link_files())
    if clash:
        stop(clash)
    link.files = expand_files(args.files)
    if not link.files:
        stop("no file matches %s" % " ".join(args.files))
    link.probe.ensure_shims()
    link.syntax_cmd, link.flags = game_command(args, link.probe)
    link.microsoft = microsoft_names(args)
    link.compile_cmd = [word for word in link.syntax_cmd if word != "-fsyntax-only"]
    added = object_flags(args, link.compile_cmd)
    if added:
        link.compile_cmd += added
        link.flags += ", the objects with %s (GCC_OBJECT_FLAGS)" % " ".join(added)
    (link.out / "obj").mkdir(parents=True, exist_ok=True)
    held = hold_tag(link.out)                          # the game inherits the lock and can outlive link.py
    if held is None:
        stop("another link.py builds in, or plays from, %s. Wait until it has ended, or name a folder of your own with --tag" %
             from_root(link.out))
    HELD[:] = [held] if held >= 0 else []
    delete_lists(link.out)
    say("port link: %d files, %s (flags: %s), tag %s" % (len(link.files), args.compiler, link.flags, args.tag))
    return link
