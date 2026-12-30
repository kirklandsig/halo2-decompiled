"""Compile the game, the port and the startup code for Windows.
Also compile the source files that the Linux link generates to make the compiler emit
copies of inline functions that other files call. These files are the inline units.
Start at WindowsFiles.make for the build order. WindowsFiles.kept checks whether an earlier
object can be used again with --reuse."""

import argparse
import hashlib
import os
import re
import shutil

import app_icon
import version_resource

from .commands import ONLINE_NATIVE_DEFINE, game_command, with_port_opt
from .common import LEFT_OUT_FLAG, ROOT, file_size, from_root, plural, run, stem_of, write_table
from .compiler_errors import first_error
from .compiles import kept_or_built
from .leftovers import delete_leftovers, game_names, port_names
from .port_files import (
    LEFT_OUT_COMPILE, LeftOut, files_left_out_by_rule, left_out_failing, left_out_named, left_out_rules, port_link_files,
    port_object_stem, source_built
)
from .reuse import command_key, headers_state, made_of, reusable, reuse_record, tools_state, write_record
from .windows_commands import NotMade, windows_port_c_commands
from .windows_objects import coff_symbols_of

OBJECT_FOLDERS = ("obj", "port", "keep")        # what --reuse keeps of windows/: the objects and their records
COMPILER_LAYER = "port/compat/msvc_runtime.c"
NO_HEADER_RE = re.compile(r"'([\w./]+)' file not found")
# The ways a port file is built. The code compares these words, and port-files.tsv has them as a built file's note.
# A file that needed the runtime's stand-in headers gets another note (compile_port_file).
LAYER, RUNTIME, PORT, CPP = "the compiler layer", "the runtime's Windows list", "C, the compiler's own headers", "C++, as a game file"
PORT_LINK_ORDER = (RUNTIME, LAYER, PORT, CPP)


class WindowsFiles:
    """The objects for a Windows build. --reuse checks the records beside the game, inline and port objects.
    The start-up code is always compiled.

    game        [(source file, object)] for the game. A generated unit can replace the original object
                if it defines all the original object's external symbols.
    port        [(source file, object)] of the port's, in the linker's order: the runtime's first
    start       {"start" or a C library's name: object} of the start-up
    source_of   {an object's file name: its source file}"""

    def __init__(self, link):
        self.link, self.args, self.probe, self.out = link, link.args, link.probe, link.out / "windows"
        self.runtime = self.probe.load_runtime_test()
        self.tools = self.probe.windows_tools()
        self.log, self.reused, self.source_of = [], [], {}
        self.how, self.not_built, self.failed = {}, {}, {}      # by port file: how it was built, why not, (where, error)
        if not self.tools:
            raise NotMade("it needs lld-link, llvm-readobj, llvm-dlltool and llvm-nm")
        self.scratch = self.scratch_forms()

    def scratch_forms(self):
        """Map each port file to the replacement requested by --windows-source.
        The compiler layer uses its own command with a fixed source file."""
        forms = {}
        for pair in self.args.windows_source:
            port_file, _, other = pair.partition("=")
            if not other or not (ROOT / port_file).exists() or not os.path.exists(other):
                raise NotMade("--windows-source wants PORTFILE=FILE, both existing (%s)" % pair)
            forms[port_file] = other
        return forms

    def make(self):
        self.empty_folder()
        tools_state(), headers_state()          # read before the first compile, on one thread
        args = argparse.Namespace(**dict(vars(self.args), target="msvc"))
        command, self.flags = game_command(args, self.probe)
        self.command = [word for word in command if word != "-fsyntax-only"]
        self.c_commands = windows_port_c_commands(args, self.probe, self.runtime, self.port_object(COMPILER_LAYER))
        self.compile_game()
        self.compile_units()
        self.compile_port()
        self.refuse_without()
        self.compile_start()

    def empty_folder(self):
        """windows/ without what an earlier link left, but with --reuse for the objects of today's files."""
        for path in self.out.iterdir() if self.out.exists() else ():
            if path.is_dir() and not path.is_symlink():
                if not self.args.reuse or path.name not in OBJECT_FOLDERS:
                    shutil.rmtree(path)
            else:
                path.unlink()
        units = [unit.stem for unit in self.unit_sources()]
        for name, today in zip(OBJECT_FOLDERS, (game_names(self.link.files), port_names(), units)):
            (self.out / name).mkdir(parents=True, exist_ok=True)
            delete_leftovers(self.out / name, today)

    def run(self, command, **more):
        """A tool, its command and words kept for windows/link.log."""
        p = run([str(word) for word in command], **more)
        self.log.append("$ " + " ".join(str(word) for word in command) + "\n" + p.stdout + p.stderr)
        return p

    def write_log(self):
        (self.out / "link.log").write_text("\n".join(self.log))

    def kept(self, obj, commands, made):
        """Return the object's record if --reuse is on, its inputs match made and a (command, digest)
        pair in commands matches the record. Otherwise return None."""
        record = reusable(obj, commands, made, self.link.out) if self.args.reuse else None
        if record is not None:
            self.reused.append(obj)
        return record

    # ---- the game's files

    def compile_game(self):
        def keep(result):
            obj, command = self.game_object(result["file"])
            return (result["file"], obj, "") if self.kept(obj, [(command, "")], made_of(result["file"])) is not None else None

        done = list(kept_or_built(self.link.built, keep, self.compile_game_file, self.args.jobs))
        self.game = [(file, obj) for file, obj, _ in done if obj is not None]
        # Save the original Linux and Windows object pairs for comparison after the link.
        self.pairs = [(self.link.out / "obj" / (stem_of(file) + ".o"), obj) for file, obj in self.game]
        refused = [(file, why) for file, obj, why in done if obj is None]
        (self.out / "codegen-fail.txt").write_text("".join("%s\t%s\n" % row for row in refused))
        self.game_refused = len(refused)
        self.source_of.update((obj.name, file) for file, obj in self.game)

    def game_object(self, file):
        obj = self.out / "obj" / (stem_of(file) + ".obj")
        return obj, self.command + ["-c", "-o", str(obj), file]

    def compile_game_file(self, result):
        file = result["file"]
        obj, command = self.game_object(file)
        log, record, made = obj.with_suffix(".log"), obj.with_suffix(".cmd"), made_of(file)
        record.unlink(missing_ok=True)
        p = run(command)
        if p.returncode:
            obj.unlink(missing_ok=True)
            log.write_text(p.stderr)
            return file, None, first_error(p.stderr)[2]
        log.unlink(missing_ok=True)
        write_record(record, reuse_record(command, self.link.out, made=made), file)
        return file, obj, ""

    def unit_sources(self):
        """List the generated inline source files in compile order."""
        return sorted((self.link.out / "keep").glob("*.cpp"))

    def compile_units(self):
        """Compile the inline units generated by the Linux link.
        Every link rewrites them, so --reuse checks a digest of each unit's contents."""
        command = self.command + ["-fmacro-prefix-map=%s/=" % ROOT, "-fno-file-reproducible"]

        def places(unit):
            obj = self.out / "keep" / (unit.stem + ".obj")
            return obj, command + ["-c", "-o", str(obj), str(unit)], hashlib.sha1(unit.read_bytes()).hexdigest()

        def keep(unit):
            obj, words, digest = places(unit)
            return (obj, True) if self.kept(obj, [(words, digest)], made_of(unit, own=False)) is not None else None

        def build(unit):
            obj, words, digest = places(unit)
            made, record = made_of(unit, own=False), obj.with_suffix(".cmd")
            record.unlink(missing_ok=True)
            if run(words).returncode:
                obj.unlink(missing_ok=True)
                return obj, False
            write_record(record, reuse_record(words, self.link.out, digest=digest, made=made), unit, own=False)
            return obj, True

        units = self.unit_sources()
        done = dict(zip(units, kept_or_built(units, keep, build, self.args.jobs)))
        self.put_units_in(done)

    def put_units_in(self, done):
        """Replace a game object only if its unit compiled and defines every external symbol the original defines.
        done maps each unit to (object, whether it compiled)."""
        place = dict((obj.stem, number) for number, (_, obj) in enumerate(self.game))
        good = [(unit, obj, self.game[place[unit.stem]][1]) for unit, (obj, ok) in done.items() if ok and unit.stem in place]
        names = coff_symbols_of(self.tools["nm"], [o for _, *objects in good for o in objects])
        self.units_refused = ["%s (%s)" % (unit.name, "no such game object" if ok else "does not compile")
                              for unit, (obj, ok) in done.items() if not ok or unit.stem not in place]
        for unit, obj, own in good:
            lost = names[own][0] - names[obj][0]
            if lost:
                self.units_refused.append("%s (lacks %d of its file's names)" % (unit.name, len(lost)))
                continue
            file = self.game[place[unit.stem]][0]
            self.game[place[unit.stem]] = file, obj
            self.source_of[obj.name] = file
        self.units_used = len(done) - len(self.units_refused)

    # ---- the port's own files

    def port_object(self, file):
        return self.out / "port" / (port_object_stem(file) + ".obj")

    def source_words(self, file, obj):
        """Name the source and output, keeping the original include directory for a replacement source."""
        flags, source = source_built(file, self.scratch)
        return flags + ["-c", source, "-o", str(obj)]

    def c_command(self, kind, file, obj, headers=()):
        """Build the C command with any fallback headers before the source's own include flags."""
        command = with_port_opt(self.c_commands[kind], self.args.port_opt)
        command.extend("-D" + define for define in self.args.define)
        return command + self.online(file) + list(headers) + self.source_words(file, obj)

    def online(self, file):
        return [ONLINE_NATIVE_DEFINE] if self.args.online_native and file.startswith("port/online/") else []

    def port_jobs(self):
        """[(file, object, command, how it is built)]. The runtime's own Linux files have no part in a Windows program.
        Its C++ files are built as game files are, for both systems."""
        self.runtime_files, jobs = ["port/runtime/" + f for f in self.runtime.WINDOWS_RUNTIME], []
        for file in port_link_files():
            obj = self.port_object(file)
            if file == COMPILER_LAYER:
                jobs.append((file, obj, self.c_commands["layer"], LAYER))
            elif file in self.runtime_files:
                jobs.append((file, obj, self.c_command("runtime", file, obj), RUNTIME))
            elif file.startswith("port/runtime/") and file.endswith(".c"):
                self.not_built[file] = "a Linux backend (not in the runtime's Windows list)"
            elif file.endswith(".cpp"):
                jobs.append((file, obj, self.command + self.online(file) + self.source_words(file, obj), CPP))
            else:
                jobs.append((file, obj, self.c_command("port", file, obj), PORT))
        return jobs

    def with_stand_in_headers(self, job):
        """Return a fallback command that adds the runtime's stand-in headers, or None for jobs other than PORT."""
        file, obj, _, how = job
        if how != PORT:
            return None
        return self.c_command("port", file, obj, ["-I" + self.probe.WINDOWS_HOST_HEADERS])

    def keep_port_file(self, job):
        """Return an earlier object in the form compile_port_file gives, or None if the file has to be compiled.
        Reuse the object if either header search matches its record, logging the command that built it."""
        file, obj, command, how = job
        second = self.with_stand_in_headers(job)
        record = self.kept(obj, [(command, "")] + ([(second, "")] if second else []), made_of(self.scratch.get(file, file)))
        if record is None:
            return None
        # the log has the command that built it: port/online's tests compile their own file with it
        built_by = second if second and record["command"] != command_key(command, self.link.out) else command
        self.log.append("$ %s\n# kept from an earlier build (--reuse): %s" % (" ".join(str(word) for word in built_by), obj))
        return file, obj, record["kind"] or how, None

    def compile_port_file(self, job):
        """Compile one file and return (file, object, how it was built, errors).
        errors is None on success and the compiler's standard error on failure.
        Retry with the runtime's stand-in headers only if the compiler reports a missing header."""
        file, obj, command, how = job
        source, record = self.scratch.get(file, file), obj.with_suffix(".cmd")
        made, second = made_of(source), self.with_stand_in_headers(job)
        record.unlink(missing_ok=True)
        p = self.run(command)
        if p.returncode and second and NO_HEADER_RE.search(p.stderr):
            command, how = second, "C, over the runtime's stand-in headers (%s)" % self.probe.WINDOWS_HOST_HEADERS
            p = self.run(command)
        if p.returncode:
            obj.unlink(missing_ok=True)
            return file, obj, how, p.stderr
        write_record(record, reuse_record(command, self.link.out, how, made=made), source)
        return file, obj, how, None

    def compile_port(self):
        self.port = []
        jobs = self.port_jobs()
        # A retry with stand-in headers changes the description but keeps the original link order.
        rank = {file: PORT_LINK_ORDER.index(kind) for file, _, _, kind in jobs}
        for file, obj, how, errors in kept_or_built(
                jobs, self.keep_port_file, self.compile_port_file, self.args.jobs,
                None, lambda job: file_size(job[0])):
            log = obj.with_suffix(".log")
            if errors is None:
                self.how[file] = how
                self.port.append((file, obj))
                self.source_of[obj.name] = file
                log.unlink(missing_ok=True)
                continue
            at, line, words = first_error(errors)
            header = NO_HEADER_RE.search(errors)
            self.failed[file] = "%s:%d" % (at, line) if at else "", words or "?"
            self.not_built[file] = "needs <%s>" % header.group(1) if header else "does not compile: %s" % (words or "?")[:160]
            log.write_text(errors)
        self.port.sort(key=lambda p: (rank[p[0]], p[1].name))
        self.list_port_files()

    def start_sources(self):
        """Yield the startup entry point and each library's source in compile order."""
        for key, name in [("start", self.runtime.WINDOWS_START)] + sorted(self.runtime.WINDOWS_START_LIBRARY.items()):
            yield key, name if name.startswith("port/") else "port/runtime/" + name

    def list_port_files(self):
        """windows/port-files.tsv, and this link's rows of port-left-out.tsv."""
        rows = []
        for file in sorted(set(self.how) | set(self.not_built)):
            note = self.how.get(file) or self.not_built[file]
            note += " (%s)" % self.failed[file][0] if self.failed.get(file, ("",))[0] else ""
            if file in self.scratch:
                note = "from %s in its place (--windows-source); %s" % (self.scratch[file], note)
            rows.append((file, "built" if file in self.how else "none", note))
        write_table(self.out / "port-files.tsv", ("file", "Windows build", "note"), rows)
        left_out = self.link.left_out
        for file, why in sorted(self.not_built.items()):
            if file in self.failed:
                left_out.append(LeftOut("windows", file, LEFT_OUT_COMPILE + " for Windows", "yes", *self.failed[file],
                                        from_root(self.port_object(file).with_suffix(".log"))))
            else:
                left_out.append(LeftOut("windows", file, why, fails="no"))
        start = {file for _, file in self.start_sources()}
        left_out.extend(LeftOut("windows", file, why, fails="no") for file, why in files_left_out_by_rule(start))

    def refuse_without(self):
        """Stop if any port file fails to compile. With --allow-left-out, only failures in the compiler layer
        or the Windows runtime stop the build."""
        failing = left_out_failing(self.link.left_out, "windows")
        needed = [r for r in failing if r[1] in [COMPILER_LAYER] + self.runtime_files]
        self.link.needed_left_out += [r[1] for r in needed]
        rows = needed or (failing if not self.args.allow_left_out else [])
        if not rows:
            return
        them = plural(len(rows), "it", "them")
        raise NotMade("%d port file%s not compile for Windows%s: %s (%s; windows/port-files.tsv, "
                      "windows/link.log, port-left-out.tsv)" % (
                          len(rows), plural(len(rows), " does", "s do"), ", and the image cannot do without %s" % them if needed
                          else " and would be left out of the image", left_out_named(rows),
                          "the compiler layer's file and the runtime's own are needed by every Windows image" if needed else
                          "%s links the image without %s" % (LEFT_OUT_FLAG, them)),
                      "port files left out of the Windows link by rule: %s (port-left-out.tsv)" % left_out_rules(
                          self.link.left_out, "windows"), how="failed, not linked")

    # ---- the start-up

    def icon_words(self):
        """Write the icon's images and their list, and name them to the start-up (start_image.h)."""
        listed, images = app_icon.windows_icon()
        files = {"list": listed, **{str(number): data for number, data in enumerate(images, 1)}}
        for name, data in files.items():
            (self.out / ("icon-" + name)).write_bytes(data)
        numbers = ", ".join(str(number) for number in range(1, len(images) + 1))
        return ['-DPORT_ICON_FILES="%s"' % (self.out / "icon-").as_posix(), '-DPORT_ICON_NUMBERS="%s"' % numbers,
                '-DPORT_ICON_COUNT="%d"' % len(images)]

    def compile_start(self):
        """The start-up's entry file and its part for each C library. It carries the program's icon.
        A build with a name (link/player_folder.py --build-name) says it under Properties, Details."""
        names = [d.split("=", 1)[1].strip('"') for d in self.args.define if d.startswith("PORT_BUILD_NAME=")]
        details = self.icon_words()
        if names:
            version = self.out / "version.bin"
            version.write_bytes(version_resource.version_info(names[-1], "halo2-port.exe"))
            details.append('-DPORT_VERSION_FILE="%s"' % version.as_posix())
        self.start = {}
        for key, file in self.start_sources():
            obj = self.out / ("start_%s.obj" % key)
            command = self.c_commands["runtime"] + (details if key == "start" else []) + self.source_words(file, obj)
            if self.run(command).returncode:
                raise NotMade("the start-up's %s does not compile (windows/link.log)" % file)
            self.start[key] = obj
            self.source_of[obj.name] = file
