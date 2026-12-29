"""The game's files compiled into objects, and beside them the port's own."""

import collections
import concurrent.futures

from .commands import port_c_note
from .common import from_root, run, say, stem_of
from .compiler_errors import first_error
from .compiles import Compiles, kept_or_built
from .leftovers import delete_leftovers, game_names, port_names
from .port_files import build_port_sources, scratch_lines
from .reuse import (
    MADE_LINE, PROBE_LINE, REFUSED_LINE, command_key, headers_state, made_before, made_of, refused_before,
    refused_for_source, tools_state, write_record
)
from .source_index import SOURCE_RECORD, SourceIndex


def game_compile(objdir, syntax_cmd, compile_cmd, reuse):
    """Return two functions for kept_or_built. keep_one looks up an earlier result or returns None.
    build_one compiles the file. Each result is a dictionary with the file name, a status and the object or errors.
    'built' means the object compiled. 'codegen' means compilation failed but the syntax probe passed.
    'probe' means the syntax probe failed too.

    With reuse, keep an object or a rejection due to the source if the command matches and made_of
    finds the same source, headers and compilers. A timestamp cannot establish this. A file unpacked
    from an archive can be older than an object compiled from different text."""
    tools_state(), headers_state()                # read before the first compile, on one thread

    def places(src):
        obj = objdir / (stem_of(src) + ".o")
        return obj, objdir / (obj.stem + ".log"), compile_cmd + ["-c", "-o", from_root(obj), src]

    def keep_one(src):
        obj, log, cmd = places(src)
        if reuse and log.exists():
            # the log's first line is the command, compared without the object's own path, so a copy of another tag's obj/
            # counts; without an object the log is the answer where it says that the source was refused
            try:
                text, made = made_before(log.read_text(errors="replace"))
                same = command_key(text.split("\n", 1)[0].split(" ")) == command_key(" ".join(cmd).split(" "))
                refused = None if obj.exists() else refused_before(text)
                fresh = (refused is not None or obj.exists()) and made is not None and made == made_of(src)
            except OSError:
                same = fresh = False
            if same and fresh and refused is not None:
                return {"file": src, "status": "probe", "log": refused, "reused": True}
            if same and fresh:
                return {"file": src, "status": "built", "object": from_root(obj), "reused": True}
        return None

    def build_one(src):
        obj, log, cmd = places(src)
        made = made_of(src)
        log.unlink(missing_ok=True)               # a compile that is cut off leaves no word on its object
        p = run(cmd)
        text = " ".join(cmd) + "\n" + p.stderr
        res = {"file": src}
        if p.returncode == 0:
            res.update(status="built", object=from_root(obj))
        else:
            if obj.exists():
                obj.unlink()
            q = run(syntax_cmd + [src])
            text += PROBE_LINE + " ".join(syntax_cmd + [src]) + "\n" + q.stderr
            if q.returncode == 0:
                f, ln, msg = first_error(p.stderr)
                res.update(status="codegen", error=msg, where="%s:%d" % (f, ln) if f else "")
            else:
                res.update(status="probe", log=q.stderr)
                if refused_for_source((p.returncode, q.returncode), (p.stderr, q.stderr)):
                    text += ("" if text.endswith("\n") else "\n") + REFUSED_LINE + "\n"
        write_record(log, text + ("" if text.endswith("\n") else "\n") + MADE_LINE + str(made) + "\n", src)
        return res
    return keep_one, build_one


def compile_files(link):
    """Compile the requested game files and the port's own files.
    Start the port build alongside the game compilers at the first newly built game object in input order.
    The largest port files take as long as many small game files. If all available game objects come from
    an earlier build, build the port files afterward. Skip them if there are no game objects.
    Unless reuse is on and the saved source index matches the scanner, start a separate process to
    read the source names before starting any compiler threads."""
    args, record = link.args, link.out / SOURCE_RECORD
    delete_leftovers(link.out / "obj", game_names(link.files))
    delete_leftovers(link.out / "obj" / "port", port_names())
    reading = None if args.reuse and SourceIndex.record_matches_scanner(record) else SourceIndex.scan_beside(record)
    keep, build = game_compile(link.out / "obj", link.syntax_cmd, link.compile_cmd, args.reuse)
    port = None
    with concurrent.futures.ThreadPoolExecutor(1) as beside, Compiles(args.jobs) as compiles:
        for done, result in enumerate(kept_or_built(link.files, keep, build, args.jobs, compiles), 1):
            link.results.append(result)
            if port is None and result["status"] == "built" and not result.get("reused"):
                port = beside.submit(build_port_sources, args, link.compile_cmd, link.out / "obj", compiles)
            if done % 200 == 0 and not result.get("reused"):
                say("  %d/%d compiled, %.0f s" % (done, len(link.files), link.seconds()))
        if port is not None:
            port.result()
    link.compiled_after = link.seconds()
    if port is not None:
        say("  %d/%d compiled and the port's own files, %.0f s; now the names, then the link" % (
            len(link.files), len(link.files), link.compiled_after))
    elif all(r.get("reused") for r in link.results):
        say("  %d files as an earlier build left them, %.0f s" % (len(link.files), link.compiled_after))
    link.built = [r for r in link.results if r["status"] == "built"]
    link.port_results = port.result() if port is not None else \
        build_port_sources(args, link.compile_cmd, link.out / "obj") if link.built else []
    link.port_built = [r for r in link.port_results if r["status"] == "built"]
    link.settle()
    read_source(link, reading)
    say_what_was_built(link)


def read_source(link, reading):
    """Index the names the game's source defines, in link.index.
    reading is the process ID of the scan that compile_files started, or None. If that scan succeeds, its record is new,
    so scan can use it even without --reuse."""
    read = reading is not None and SourceIndex.beside_done(reading)
    link.index = SourceIndex().scan(link.out / SOURCE_RECORD, link.args.reuse or read)
    if link.index.kept_files and not read:
        say("source text: %d of %d files as an earlier build read them (--reuse)" % (
            link.index.kept_files, len(link.index.includes)))


def say_what_was_built(link):
    """The summary's lines on the objects, and codegen-fail.txt: the files the probe takes whose object does not compile."""
    failed = sorted((r for r in link.results if r["status"] == "codegen"), key=lambda r: r["file"])
    (link.out / "codegen-fail.txt").write_text(
        "".join("%s\t%s\t%s\n" % (r["file"], r.get("where", ""), r["error"]) for r in failed))
    refused = [r for r in link.results if r["status"] == "probe"]
    again = sum(1 for r in refused if r.get("reused"))
    link.tell("files", "files: %d; the probe accepts %d; objects built %d; codegen failures %d%s%s" % (
        len(link.results), len(link.built) + len(failed), len(link.built), len(failed),
        "; objects kept from an earlier build (--reuse): %d" % sum(1 for r in link.built if r.get("reused"))
        if link.args.reuse else "",
        "; refused files not tried again (--reuse; the same source, headers and command): %d" % again if again else ""))
    say_refused(link, refused)
    if not link.port_results:
        return
    kept = sum(1 for r in link.port_built if r.get("reused"))
    say("port sources: %d built of %d%s%s (%s)" % (
        len(link.port_built), len(link.port_results),
        ", %d of them kept from an earlier build (--reuse)" % kept if kept else "", port_c_note(link.args),
        ", ".join(r["file"] for r in link.port_results)))
    say(*scratch_lines(link.port_results))


def say_refused(link, refused):
    """The files the probe refuses, by the kind of their first error, as port/probe.py names it.
    Replace each result's log with the first error's details."""
    if not refused:
        return
    for r in refused:
        r.update(link.probe.first_error(r.pop("log")))
    kinds = collections.Counter(r["kind"] for r in refused)
    link.tell("files", "probe failures by first error's kind:",
              *("  %-30s %d" % kind for kind in sorted(kinds.items(), key=lambda kv: (-kv[1], kv[0]))))
