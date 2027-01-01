"""Link three Linux images. Start with link_plain, which makes image.elf to show what the objects define.
Unless --no-host-link is set, link_with_libraries adds the host libraries to make image-host.elf
and find unresolved names. If the build is allowed, link_program adds stand-ins to make image-run.elf.

link.early is set when start_again.py starts the last link's program from a matching record.
The three steps then skip relinking. They use link.early.kept unless link_program refuses the build."""

import collections
import os
import re
import shutil
import subprocess

from .commands import cdecl_default_of
from .common import APART_FLAG, LEFT_OUT_FLAG, MISSING_FLAG, delete, environment, find_tool, from_root, gnu_ld, plural, run
from .doubled import lacks_line
from .host import host_file
from .joined_names import inside_failing, join_refused
from .link_copies import assemble_command, assembled
from .missing_code import callee_pops, standins_text
from .missing_globals import stand_in_globals
from .names import C_DECORATED_RE, MS_DATA_RE, demangle_all, split_signature
from .objects import called_names
from .port_files import left_out_failing, left_out_named
from .run_threads import THREAD_EXPORT_FLAG, THREAD_WRAP, image_exports, thread_library_on, thread_wrap_on

UNRESOLVED_RE = re.compile(r"undefined references? to `(.+?)'(?: follow)?$", re.M)


def host_unresolved(log, unlink):
    """Return the set of names a link leaves undefined, read from GNU ld's warnings in log.
    The link must use --no-demangle. unlink maps the linker's spelling of a name back to the original one.
    The program itself keeps no trace of these names."""
    return {unlink.get(name, name) for name in UNRESOLVED_RE.findall(log)}


def own_library_flags():
    """Request static copies of the compiler support and C++ libraries when available.
    If the static C++ library is absent, use --as-needed so only programs that use the shared library require it."""
    return (["-static-libgcc"] if host_file("libgcc_eh.a") else []) + \
        (["-static-libstdc++"] if host_file("libstdc++.a") else ["-Wl,--as-needed"])


def asked_libraries(image):
    """The shared libraries a program asks the system for as it starts (readelf -d): [names], or None when they cannot be
    read."""
    p = subprocess.run(["readelf", "-d", "-W", str(image)], capture_output=True, text=True, env=environment())
    return None if p.returncode else re.findall(r"\(NEEDED\)[^\[]*\[([^\]]+)\]", p.stdout)


DEBUG_FILE_SUFFIX = ".debug"


def debug_bytes(image):
    """The bytes of an ELF file's debug information sections (.debug_*)."""
    p = run([find_tool("readelf") or "readelf", "-SW", from_root(image)])
    return sum(int(m.group(1), 16) for m in re.finditer(
        r"^\s*\[\s*\d+\]\s+\.debug_\S+\s+\S+\s+[0-9a-f]+\s+[0-9a-f]+\s+([0-9a-f]+)", p.stdout, re.M))


def split_debug(image):
    """Move debug sections to a neighboring .debug file and link the image to it so the debugger can find it.
    Delete old .debug and .slim files first. Replace the image only if both objcopy commands succeed,
    keeping the loadable contents and symbol names. Return a line for the summary."""
    aside = image.with_name(image.name + DEBUG_FILE_SUFFIX)
    slim = image.with_name(image.name + ".slim")

    def remove_debug_outputs():
        """Remove existing outputs, leaving dangling links alone."""
        for path in (aside, slim):
            if path.exists():
                path.unlink()

    remove_debug_outputs()
    size = debug_bytes(image)
    if not size:
        return "no debug information"
    tool = find_tool("objcopy")
    if not tool:
        return "its debug information (%d bytes) stays in it: objcopy is not installed" % size
    name = from_root
    for cmd in ([tool, "--only-keep-debug", name(image), name(aside)],
                [tool, "--strip-debug", "--add-gnu-debuglink=" + name(aside), name(image), name(slim)]):
        p = run(cmd)
        if p.returncode != 0:
            remove_debug_outputs()
            return "its debug information (%d bytes) stays in it: objcopy: %s" % (
                size, (p.stderr.strip().splitlines() or ["exit %d" % p.returncode])[-1][-200:])
    before = image.stat().st_size
    slim.replace(image)
    return "%d bytes without its debug information, which is in %s (%d bytes less)" % (
        image.stat().st_size, aside.name, before - image.stat().st_size)


def write_object_list(link):
    """Write every object path to objects.rsp and return the linker's @file argument.
    Listing objects individually includes even those that only satisfy weak references.
    GNU ld would leave those members in an archive."""
    path = link.out / "objects.rsp"
    path.write_text("\n".join(from_root(o) for o in link.paths) + "\n")
    return "@" + from_root(path)


def run_logged_link(command, log, assembly=None):
    """Run the link and log its command, standard output and diagnostics, even on failure.
    The assembly command comes first in run-link.log. The tests in port/online use its second
    line to link a program of their own."""
    result = run(command)
    prefix = " ".join(assembly) + "\n" if assembly is not None else ""
    log.write_text(prefix + " ".join(command) + "\n" + result.stdout + result.stderr)
    return result


def link_plain(link):
    """image.elf: the objects alone, every missing name left unresolved. What a name's definition is in the program, and what
    the linker itself defines, is read from it."""
    objects, image = write_object_list(link), link.out / "image.elf"
    if link.early is not None:
        link.link_note, link.linked = link.early.kept["link_note"], True
        return
    linker = gnu_ld() if link.microsoft else shutil.which("ld.lld") or shutil.which("ld")
    # This image never runs. The later links supply the host's startup code.
    command = [linker] + (["--error-limit=0"] if os.path.basename(linker) == "ld.lld" else []) + \
        ["-m", "elf_i386", "--entry=0", "--unresolved-symbols=ignore-all", "--allow-multiple-definition", "--noinhibit-exec",
         "-o", from_root(image), objects]
    p = run_logged_link(command, link.out / "link.log")
    link.linked = p.returncode == 0 and image.exists()
    said = collections.Counter(re.sub(r"^\S+: (error|warning): ([^:]*?)(:.*)?$", r"\2", line)
                               for line in p.stderr.splitlines() if re.search(r"\b(error|warning)\b", line))
    link.link_note = "%s%s: %s, %d bytes%s" % (
        os.path.basename(linker), " (GNU ld: Microsoft names)" if link.microsoft and image.exists() else "",
        "linked" if link.linked else "failed", image.stat().st_size if image.exists() else 0,
        " (%s; see link.log)" % ", ".join("%d %s" % (n, words) for words, n in said.most_common()) if said else "")


def host_link_command(link, image, more=()):
    """Build the command to link image at a fixed address with the host's 32-bit libraries and start-up code.
    Insert more before the object list and report unresolved names as warnings.
    Wrap pthread_create if the objects define its wrapper. Export pthread_create if they define it directly."""
    driver = ["g++", "-m32"] if link.args.compiler == "gcc" else \
        ["clang++", "--target=i686-linux-gnu"] + (["-fuse-ld=bfd"] if link.microsoft else [])
    return driver + ["-no-pie", "-pthread", "-o", from_root(image)] + list(more) + [
        "@" + from_root(link.out / "objects.rsp"), "-Wl,--warn-unresolved-symbols", "-Wl,--no-demangle",
        "-Wl,--allow-multiple-definition", "-Wl,--noinhibit-exec"] + own_library_flags() + \
        (["-Wl,--wrap=" + THREAD_WRAP] if thread_wrap_on(link.tables) else []) + \
        ([THREAD_EXPORT_FLAG] if thread_library_on(link.tables) else [])


def link_with_libraries(link):
    """image-host.elf: the same objects with the PC's libraries. Its undefined reference warnings name what it still lacks."""
    if link.early is not None:
        link.host_note, link.host_missing = link.early.kept["host_note"], set(link.early.kept["host_missing"])
        return
    if link.args.no_host_link:
        link.host_note = ""
        return
    image = link.out / "image-host.elf"
    image.unlink(missing_ok=True)
    command = host_link_command(link, image)
    p = run_logged_link(command, link.out / "host-link.log")
    link.host_missing = host_unresolved(p.stderr, link.unlink)
    no_main = "main" in link.host_missing               # the PC's start-up code calls it
    link.host_missing.discard("main")
    other = [line for line in p.stderr.splitlines()
             if re.search(r"\b(error|warning)\b", line) and "undefined reference" not in line]
    link.host_note = "%s, %d bytes; %d names left undefined%s%s%s" % (
        "linked" if image.exists() else "failed (exit %d)" % p.returncode, image.stat().st_size if image.exists() else 0,
        len(link.host_missing), "; %d other messages (host-link.log)" % len(other) if other else "",
        "; no main yet (the host's start-up code calls it)" if no_main else "", thread_words(link, image))


def thread_words(link, image):
    """What becomes of the threads' alternate signal stacks in the program, for the summary."""
    words = ""
    if thread_wrap_on(link.tables):
        words = "; the threads the port's code starts get the runtime's alternate signal stack (port/link/thread_start.c wraps " \
            "their start)"
    if thread_library_on(link.tables) and image.exists():
        words += "; so do the threads a host library starts inside itself (the image exports its own %s, which the dynamic " \
            "loader gives the libraries)" % THREAD_WRAP if image_exports(image, THREAD_WRAP) else \
            "; the image defines %s but does not export it: a host library's threads get no alternate stack" % THREAD_WRAP
    return words


def check_groups(link):
    """Write disagreements between undefined.tsv and the host link to host-check.tsv.
    The host link should resolve the runtime and compiler-helper groups and leave the other groups unresolved."""
    if link.host_missing is None:
        return
    groups, theirs, rows = dict((r.mangled, r.group) for r in link.rows), ("runtime", "compiler-helper"), []
    for name in sorted(link.host_missing):
        if groups.get(name, theirs[0]) in theirs:
            rows.append((name, link.plain.get(name, name), groups.get(name, "(not in undefined.tsv)"),
                         "still missing after the host link"))
    rows += [(name, link.plain.get(name, name), group, "resolved by the host link") for name, group in sorted(groups.items())
             if group not in theirs and name not in link.host_missing]
    link.write_list("host-check.tsv", ("mangled", "symbol", "group", "host link"), rows)
    link.record["host_check"] = len(rows)
    resolved = sum(1 for r in rows if r[3].startswith("resolved"))
    link.groups_note = "agrees" if not rows else "%d grouped as missing are resolved, %d grouped runtime/helper are still " \
        "missing (host-check.tsv)" % (resolved, len(rows) - resolved)


def program_refused(link):
    """Why no program is made, in words, or None: a port file does not compile, a global could not be joined to its record, or
    the program can come to a name nobody defines."""
    failing = left_out_failing(link.left_out, "linux")
    if failing and not link.args.allow_left_out:
        return "%d port file%s left out of the link, which FAILS it: %s (%s links and runs the image without %s)" % (
            len(failing), plural(len(failing), " is", "s are"), left_out_named(failing), LEFT_OUT_FLAG,
            plural(len(failing), "it", "them"))
    if join_refused(link):
        return "%s, which FAILS it (%s links and runs the image with each apart)" % ("; ".join(
            ["%s cannot be joined to %s: %s" % (r.ident, r.record, r.why) for r in inside_failing(link.joined)] +
            link.not_joined), APART_FLAG)
    if link.lack_refused:
        plain = demangle_all(set(n for l in link.lacking for n in (l.name,) + l.way))
        return "%s, which FAILS it (%s links and runs the image with a stand-in for each)" % (
            lacks_line("the program", link.lacking, plain, link.file_of), MISSING_FLAG)
    return None


def missing_functions(link):
    """Return a map from missing names to function flags and a list of function records for standins_text.
    Use the symbol spelling or signature where possible. For plain C names, take PC-relative relocations as calls."""
    kinds, unsure = {}, []
    for name in sorted(link.host_missing):
        plain = link.plain.get(name, name)
        if name.startswith("?"):
            kinds[name] = not MS_DATA_RE.match(name) and "`" not in plain
        elif name.startswith("_Z"):
            kinds[name] = split_signature(plain) is not None
        elif C_DECORATED_RE.match(name):
            kinds[name] = True
        else:
            unsure.append(name)
    called = called_names(set(o for n in unsure for o in link.symbols.asked_by[n]), unsure) if unsure else set()
    kinds.update((name, name in called) for name in unsure)
    groups, cdecl_default = dict((r.mangled, r.group) for r in link.rows), cdecl_default_of(link.compile_cmd)
    return kinds, [(name, link.plain.get(name, name), groups.get(name, "unknown")) +
                   callee_pops(name, link.plain.get(name, name), link.microsoft, cdecl_default)
                   for name in sorted(kinds) if kinds[name]]


def link_program(link):
    """Link image-run.elf with the host libraries and stand-ins for missing functions and eligible globals.
    If a step refuses the build, remove any previous executable and its debug file."""
    image = link.program_file = link.out / "image-run.elf"
    refused = program_refused(link)
    if refused:
        delete(image, link.out / (image.name + DEBUG_FILE_SUFFIX))
        link.run_note = "not linked%s: %s" % (" and not run" if link.args.run is not None else "", refused)
        return
    if link.early is not None:
        link.run_note = link.early.kept["run_note"] + \
            "; started at once, as the last link of the same files left it (--relink links it again)"
        link.debug_note = link.early.kept["debug_note"]
        return
    if link.host_missing is None:
        return
    kinds, link.functions = missing_functions(link)
    link.stand_in_globals = stand_in_globals(link, [name for name in sorted(kinds) if not kinds[name]])
    text = standins_text(link.functions, link.args.run_through, link.stand_in_globals, link.link_names,
                         max(1, link.args.stack_words))
    image.unlink(missing_ok=True)
    source = link.out / "stand-ins.s"
    stand_ins = assembled(link, source, text)
    if stand_ins is None:
        link.run_note = "the stand-ins do not assemble (stand-ins.s)"
        return
    command = host_link_command(link, image, [from_root(stand_ins)])
    p = run_logged_link(command, link.out / "run-link.log", assemble_command(link, source))
    link.unanswered = host_unresolved(p.stderr, link.unlink)
    link.debug_note = split_debug(image) if image.exists() else ""
    returning = sum(1 for f in link.functions if f[3] is not None)
    link.run_note = "image-run.elf %s, %d bytes; stand-ins for %d missing functions%s; %d missing globals given zero-filled " \
        "stand-ins (globals.tsv), %d left at address 0" % (
            "linked" if image.exists() else "failed (exit %d)" % p.returncode, image.stat().st_size if image.exists() else 0,
            len(link.functions), " (%d return when the run goes through)" % returning if link.args.run_through else "",
            len(link.stand_in_globals), len(link.unanswered))
    if image.exists():
        asks = asked_libraries(image)
        link.run_note += "" if asks is None else "; it asks the system for %s" % (", ".join(asks) or "no library")
    link.made = p.returncode == 0 and image.exists()


def say_links(link):
    """The summary's lines on the links."""
    link.tell("links", "link: %s" % link.link_note,
              "host link (-no-pie, host libraries): %s; check against the groups: %s" % (link.host_note, link.groups_note)
              if link.host_note else "",
              "run image (host link with stand-ins): %s" % link.run_note if link.run_note else "",
              "the program's file (image-run.elf): " + link.debug_note if link.debug_note else "")
    link.record.update(link=link.link_note, host_link=link.host_note, run=link.run_note)
