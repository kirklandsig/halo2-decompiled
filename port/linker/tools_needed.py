"""The programs a link needs, looked for before it builds anything (--check-tools lists them)."""

import glob
import os
import shutil
import subprocess
import sys

from .commands import folder_c_command, load_probe, microsoft_names
from .common import ROOT, environment, find_tool, gnu_ld
from .host import HOST_LINK_FILES, HOST_LINK_PACKAGE, host_link_files
from .port_files import PORT_SOURCE_GLOBS, is_port_test


# the package that has each tool on Debian and Ubuntu
TOOL_PACKAGES = {
    "clang": "clang", "clang++": "clang", "gcc": "gcc", "g++": "g++",
    "ld.bfd": "binutils", "ld.lld": "lld", "nm": "binutils", "readelf": "binutils",
    "objcopy": "binutils", "objdump": "binutils", "c++filt": "binutils",
    "lld-link": "lld", "llvm-readobj": "llvm", "llvm-dlltool": "llvm", "llvm-nm": "llvm",
    "llvm-objcopy": "llvm", "llvm-undname": "llvm", "opt": "llvm", "strace": "strace",
    "wine": "wine",
}


def port_c_compilers(args):
    """{compiler: [the port's folders whose C files it builds]}."""
    seen = {}
    for pat in PORT_SOURCE_GLOBS:
        for h in sorted(glob.glob(str(ROOT / pat))):
            rel = os.path.relpath(h, ROOT)
            if rel.endswith(".c") and not is_port_test(rel):
                folder = os.path.dirname(rel)
                if any(folder in folders for folders in seen.values()):
                    continue
                cc = (folder_c_command(folder) or ["gcc" if args.compiler == "gcc" else "clang"])[0]
                seen.setdefault(cc, []).append(folder)
    return seen


def link_tools(args, probe):
    """[(name, its path or None, what it does here, whether the link needs it)] of the tools this link uses. LLVM's own are
    found by their versioned names too; the compilers and GNU's by their plain names, by which they are run."""
    rows = []

    def add(name, what, needed=True, path=None):
        if all(r[0] != name for r in rows):
            if path is None:
                path = find_tool(name) if name.startswith(("llvm-", "lld-link")) else shutil.which(name)
            rows.append((name, path, what, needed))

    game = "clang++" if args.compiler == "clang" else "g++"
    add(game, "compiles the game's files" + (" (the port's compiler)" if microsoft_names(args) else ""))
    add("g++", "finds the host's 32-bit libraries (g++ -m32)")
    for cc, folders in sorted(port_c_compilers(args).items()):
        add(cc, "compiles the port's C files (%s)" % ", ".join(folders[:4] + (["..."] if len(folders) > 4 else [])))
    add("gcc" if args.compiler == "gcc" else "clang", "assembles the run image's stand-ins")
    if microsoft_names(args):
        add("ld.bfd", "links the objects: GNU ld (ld itself when it is GNU ld), as the objects carry "
            "Microsoft names, which ld.lld cannot link", path=gnu_ld() or "")
    else:
        add("ld.lld", "links the objects (ld.lld, or ld)", path=shutil.which("ld.lld") or shutil.which("ld") or "")
    add("nm", "reads the objects' names")
    add("readelf", "reads the objects' groups and the image")
    add("objcopy", "makes the link's copies of the objects (names renamed)")
    add("c++filt", "writes the names in the lists readably")
    loops = bool(getattr(args, "loops", False) or getattr(args, "game_opt", None))
    add("objdump", "reads the objects' loops (--loops, --game-opt)" if loops else
        "names the instruction a run stopped at", needed=loops)
    if getattr(args, "reach", False):
        opt = ""
        if shutil.which(game):
            p = subprocess.run([game, "-print-prog-name=opt"], capture_output=True, text=True, env=environment())
            opt = p.stdout.strip()
        add("opt", "LLVM's optimiser: --reach reads the objects' text form with it",
            path=(opt if os.path.isabs(opt) and os.path.exists(opt) else find_tool(opt or "opt")) or "")
    if getattr(args, "windows", False) or getattr(args, "windows_run", None) is not None:
        for name in ("lld-link", "llvm-readobj", "llvm-dlltool"):
            add(name, "the Windows link (--windows)")
        # the probe's own choice of the tool that reads COFF objects' names
        nm = probe.nm_tool()
        add("llvm-nm", "the Windows link (--windows): reads the COFF objects' names (llvm-nm, or nm)",
            path=(shutil.which(nm) or nm if nm else "") or "")
        add("llvm-objcopy", "the Windows link (--windows): copies the game objects that call the sound work call, "
            "with the call pointed at its counting entry (without it the work call is not counted)", needed=False)
        folder = probe.windows_dll_dir(args)
        rows.append(("Windows DLLs", folder or "", "a folder of 32-bit Windows DLLs, whose export lists make the "
                     "Windows link's import libraries (--windows-dlls DIR; the default is Wine's, which on "
                     "Debian and Ubuntu the package libwine:i386 has)", True))
    if getattr(args, "windows_run", None) is not None:
        add("wine", "runs the Windows image (--windows-run%s)" % (
            "; with --windows-desktop on a desktop of its own, through its explorer and cmd"
            if getattr(args, "windows_desktop", None) else ""))
    if getattr(args, "trace_files", False):
        add("strace", "records the files a run opens (--trace-files; without it the run goes untraced)",
            needed=False)
    if microsoft_names(args):
        # not for the lists alone: the inline functions that other files call are found by their demangled names, and a run
        # without them stops at the first
        add("llvm-undname", "reads the Microsoft names: the keep units of inline-only functions are found by "
            "them, and the lists write them readably")
    return rows


def tool_report(args, probe):
    """(--check-tools' lines, those of what is missing): a line a tool, then the PC's 32-bit files."""
    rows = link_tools(args, probe)
    width = max(len(r[0]) for r in rows + [("32-bit libraries",)])
    lines, missing = [], []
    for name, path, what, needed in rows:
        lines.append("  %-*s  %s: %s%s" % (width, name, path or "MISSING", what, "" if needed else " (optional)"))
        if needed and not path:
            package = TOOL_PACKAGES.get(name)
            missing.append("  %s: %s%s" % (name, what, "; on Debian and Ubuntu the package %s" % package
                                           if package else ""))
    files = host_link_files(args)
    lines.append("  %-*s  %s" % (width, "32-bit libraries", "MISSING: g++ -m32 does not find " + ", ".join(files)
                                 if files else "found: " + ", ".join(HOST_LINK_FILES)))
    if files:
        missing.append("  the host's 32-bit C and C++ libraries: g++ -m32 does not find %s; on Debian and "
                       "Ubuntu the package %s" % (", ".join(files), HOST_LINK_PACKAGE))
    return lines, missing


def link_options_text(args):
    """This link's options as --check-tools names them."""
    text = "--compiler %s" % args.compiler
    if args.compiler == "clang":
        text += " --target %s" % args.target
    for flag in ("windows", "loops", "reach", "trace_files"):
        if getattr(args, flag, False):
            text += " --" + flag.replace("_", "-")
    if getattr(args, "game_opt", None):
        text += " --game-opt " + args.game_opt
    if getattr(args, "windows_run", None) is not None:
        text += " --windows-run"
    if getattr(args, "windows_desktop", None):
        text += " --windows-desktop"
    return text


def list_tools(args):
    """--check-tools: prints every tool this link uses; 1 when one it needs is missing, else 0."""
    lines, missing = tool_report(args, load_probe())
    print("port/link.py --check-tools (%s): the tools this link uses" % link_options_text(args))
    print("\n".join(lines))
    print("missing: %d (each MISSING line above that is not optional)" % len(missing) if missing else
          "every tool this link needs is installed")
    return 1 if missing else 0


def stop_without_tools(args, probe):
    """Ends link.py with a line for each tool this link needs and the system lacks, which would otherwise end it later in a
    long error."""
    missing = tool_report(args, probe)[1]
    if missing:
        sys.exit("port/link.py: stopped before building anything: this link (%s) needs what is not installed:\n%s\n"
                 "port/link/README.md (\"Building and running the port\") lists what each step needs; --check-tools with the "
                 "same options lists every tool." % (link_options_text(args), "\n".join(missing)))
