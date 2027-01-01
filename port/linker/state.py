"""One link: what was asked for, the folder it works in, and what its steps have found so far."""

import collections
import sys
import time

import source_tree

from .commands import game_command, load_probe, microsoft_names, object_flags
from .common import ROOT, SAID_MOST, SHORT_LINE, expand_files, from_root, say, write_table
from .leftovers import delete_lists
from .link_copies import Renames
from .names import c_name, demangle_all
from .objects import source_by_object
from .port_files import one_object_twice, port_link_files
from .tag_folder import HELD, hold_tag
from .tools_needed import stop_without_tools


class Link:
    """The settings and results of one link, shared by the steps of port/link.py.
    Each step reads what the ones before it left here and adds its own. An attribute that __init__ does not set exists
    only after its step has run:

    asked for       args; probe, port/probe.py; out, the tag's folder; files, the game's source files
    commands        syntax_cmd checks syntax and compile_cmd builds objects. flags_source describes where the flags
                    come from. microsoft tells whether the objects carry Microsoft names.
    objects         results holds one dict per game file. built holds the entries with an object.
                    port_results and port_built cover the port. The bridge and sound counter can join port_built.
                    source_of maps objects to source files. port_objects holds the port's object names.
                    symbols_of_file maps each compiled game source file to the symbols in its original object.
    what is read    index, a SourceIndex of the source's text; host, a Host of the PC's libraries
    for the linkers tables, {object: its symbols}; paths, the files they take, one for each of keys(); renames, a Renames;
                    link_names maps original names to the names the linkers read. unlink reverses that mapping
                    for reports, except that reports keep Linux data names. runtime_calls and replaced hold rows.
    two definitions from doubled.py: program, a whole.Program; starts, the names where the reachability check begins;
                    doubles, {a name both sides define: (game object, port object, whether the port's is weak)};
                    choices, the rows of whole.choose; taken, {a name: the object whose definition is kept};
                    doubled_known, the rows of doubled_known.tsv. Without Microsoft names, it holds only matching rows
                    under this link's names. doubled_sizes, {a name: (the game's size, the port's)};
                    doubled_wrong, the programs' mismatches with the choices, in words.
                    From joined_names.py: joined, the rows of inside_plan; gone, the known pairs that are absent now;
                    not_joined, the failures in words; past, the references outside a variable
    missing names   host_missing, what the PC's libraries leave undefined except main; image_defines, the linker's own names;
                    image_sizes, symbol sizes in image.elf;
                    From undefined.py: symbols, a Symbols; plain, {a name: the name a person reads}; grouping, a Grouping;
                    rows, a Missing for each name no object defines.
                    From doubled.py: lacks, the rows of whole.lacking; lacking, those the program can come to and nobody has
                    accepted; missing_known, the rows of missing_known.tsv; must_be_whole, whether this is a whole game with
                    Microsoft names; lack_refused, whether lacking fails the link.
                    functions and stand_in_globals list the stand-ins.
                    unanswered holds names still unresolved after the final link.
    the program     program_file names image-run.elf. linked records success of the plain link (image.elf).
                    made records success of a fresh link of image-run.elf.
                    link_note, host_note, groups_note, run_note and debug_note are the summary's words on the links and the run.
    for Windows     windows_lacks and windows_lacking, as lacks and lacking, with one list for all Windows programs
                    together when there are entries;
                    windows_missing, the missing names that the port's own files refer to;
                    windows_holds, {a name in the Windows choices: the files the programs have it from}.
                    An empty string means the map has no entry for that name. The attribute is None
                    before a program is checked;
                    needed_left_out, the files that do not compile and that every Windows program needs;
                    differ, the differences from the Linux program, in words;
                    windows_not_made, why a requested program is absent. It stays empty when the Windows link
                    removes the programs because of missing names.
    a player's start    early, the EarlyRun; start_attempted, for a Linux start; start_key; changed, files changed
                        during the build (unchecked on an early start)
    the end         left_out, port-left-out.tsv's rows; interrupted, Ctrl+C during a run or its report; compiled_after,
                    seconds; lines, the summary's by their subject; record, for results.json"""

    def __init__(self, args):
        self.args = args
        self.probe = load_probe()
        self.began = time.monotonic()
        self.out = ROOT / "build" / "port" / args.tag

        self.results = []
        self.built = []
        self.port_results = []
        self.port_built = []

        self.tables = {}
        self.paths = []
        self.link_names = {}
        self.unlink = {}
        self.renames = Renames()
        self.runtime_calls = []
        self.replaced = []

        self.doubles = {}
        self.choices = []
        self.taken = {}
        self.program = None
        self.doubled_wrong = []
        self.joined = []
        self.gone = []
        self.not_joined = []
        self.past = []

        self.host_missing = None
        self.image_defines = set()
        self.image_sizes = {}
        self.lacks = []
        self.lacking = []
        self.must_be_whole = False
        self.lack_refused = False
        self.rows = []
        self.functions = []
        self.stand_in_globals = []
        self.unanswered = set()

        self.linked = False
        self.made = False
        self.early = None
        self.start_attempted = False
        self.link_note = "no objects"
        self.host_note = ""
        self.groups_note = ""
        self.run_note = ""
        self.debug_note = ""

        self.windows_lacks = []
        self.windows_lacking = []
        self.windows_missing = []
        self.windows_holds = None
        self.differ = []
        self.windows_not_made = ""

        self.left_out = []
        self.needed_left_out = []
        self.interrupted = []
        self.changed = []
        self.lines = collections.defaultdict(list)
        self.record = {"compiler": args.compiler, "target": args.target if args.compiler == "clang" else None}

    def tell(self, subject, *lines):
        """Lines for the summary, which report.py puts in its own order by their subject."""
        self.lines[subject].extend(line for line in lines if line)

    def seconds(self):
        return time.monotonic() - self.began

    def write_list(self, name, columns, rows):
        """Write a tab-separated list in the link folder."""
        write_table(self.out / name, columns, rows)

    # ---- the objects

    @property
    def everything(self):
        """The results for the Linux object list, the game's first, then the port's."""
        return self.built + self.port_built

    def keys(self):
        """Return the original object names in the same order as paths, even when paths points to copies."""
        return [r["object"] for r in self.everything]

    def settle(self):
        """Set source_of, the source name recorded for each object, and port_objects, the names of the port's objects.
        With --source, source_of keeps the original file name. The result's built_from names the replacement.
        Call it again whenever objects are added or made anew."""
        self.source_of = source_by_object(self.everything)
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
        """Whether results covers every game file, including files that failed to compile."""
        return set(source_tree.sources()) <= set(r["file"] for r in self.results)


def stop(why):
    sys.exit("port/link.py: stopped before building anything: %s" % why)


def open_link(args):
    """Check the tools and source selection, prepare the compiler commands and reserve the tag folder
    where locking is available. Delete old lists and run reports. Return the Link ready for compilation."""
    SAID_MOST[0] = SHORT_LINE if args.short else None
    link = Link(args)
    stop_without_tools(args, link.probe)
    clash = one_object_twice(port_link_files())
    if clash:
        stop(clash)
    link.files = expand_files(args.files) if args.files else source_tree.sources()
    if not link.files:
        stop("no file matches %s" % " ".join(args.files))
    link.probe.ensure_shims()
    link.syntax_cmd, link.flags_source = game_command(args, link.probe)
    link.microsoft = microsoft_names(args)
    link.compile_cmd = [word for word in link.syntax_cmd if word != "-fsyntax-only"]
    added = object_flags(args, link.compile_cmd)
    if added:
        link.compile_cmd += added
        link.flags_source += ", the objects with %s (GCC_OBJECT_FLAGS)" % " ".join(added)
    (link.out / "obj").mkdir(parents=True, exist_ok=True)
    held = hold_tag(link.out)                          # the game inherits the lock and can outlive link.py
    if held is None:
        stop("another link.py builds in, or plays from, %s. Wait until it has ended, or name a folder of your own with --tag" %
             from_root(link.out))
    HELD[:] = [held] if held >= 0 else []
    delete_lists(link.out)
    say("port link: %d files, %s (flags: %s), tag %s" % (len(link.files), args.compiler, link.flags_source, args.tag))
    return link
