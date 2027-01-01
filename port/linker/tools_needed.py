"""The programs a link needs, looked for before it builds anything (--check-tools lists them)."""

import os
import shutil
import subprocess
import sys

from .commands import folder_c_command, load_probe, microsoft_names
from .common import environment, find_tool, gnu_ld
from .host import HOST_LINK_FILES, HOST_LINK_PACKAGE, host_link_files
from .port_files import port_link_files


# Debian and Ubuntu packages to suggest when a tool is missing.
TOOL_PACKAGES = {
    "clang": "clang", "clang++": "clang", "gcc": "gcc", "g++": HOST_LINK_PACKAGE,
    "ld.bfd": "binutils", "ld.lld": "lld", "nm": "binutils", "readelf": "binutils",
    "objcopy": "binutils", "objdump": "binutils", "c++filt": "binutils",
    "lld-link": "lld", "llvm-readobj": "llvm", "llvm-dlltool": "llvm", "llvm-nm": "llvm",
    "llvm-undname": "llvm", "llvm-objcopy": "llvm", "opt": "llvm", "wine": "wine", "strace": "strace",
}


def port_c_compilers(args):
    """{compiler: [the port's folders whose C files it builds]}."""
    seen = {}
    folders = dict.fromkeys(os.path.dirname(file) for file in port_link_files() if file.endswith(".c"))
    for folder in folders:
        command = folder_c_command(folder)
        cc = command[0] if command else args.compiler
        seen.setdefault(cc, []).append(folder)
    return seen


class Tools:
    """One row per tool, in the order first added, as (name, path, purpose, required).
    A missing tool has an empty path or None. By default only llvm-* and lld-link get a versioned lookup."""

    def __init__(self):
        self.rows = []

    def add(self, name, what, needed=True, path=None):
        """Keep the first row for each name. Pass None to search for the tool or "" if a lookup already failed."""
        if any(row[0] == name for row in self.rows):
            return
        if path is None:
            path = find_tool(name) if name.startswith(("llvm-", "lld-link")) else shutil.which(name)
        self.rows.append((name, path, what, needed))


def add_linux_tools(tools, args, game):
    """Tools checked for every link. game compiles the game's files."""
    tools.add(game, "compiles the game's files" + (" (the port's compiler)" if microsoft_names(args) else ""))
    tools.add("g++", "finds the host's 32-bit libraries (g++ -m32)")
    for cc, folders in sorted(port_c_compilers(args).items()):
        tools.add(cc, "compiles the port's C files (%s)" % ", ".join(folders[:4] + (["..."] if len(folders) > 4 else [])))
    tools.add(args.compiler, "assembles the run image's stand-ins")
    if microsoft_names(args):
        tools.add("ld.bfd", "links the objects: GNU ld (ld itself when it is GNU ld), as the objects carry "
                  "Microsoft names, which ld.lld cannot link", path=gnu_ld() or "")
    else:
        tools.add("ld.lld", "links the objects (ld.lld, or ld)", path=shutil.which("ld.lld") or shutil.which("ld") or "")
    tools.add("nm", "reads the objects' names")
    tools.add("readelf", "reads the objects' groups and the image")
    tools.add("objcopy", "makes the link's copies of the objects (names renamed)")
    tools.add("c++filt", "writes the names in the lists readably")


def add_list_tools(tools, args, game):
    """What the lists of the game's code are read with."""
    optimized = bool(getattr(args, "game_opt", None))
    loops = getattr(args, "loops", False) or (optimized and not getattr(args, "no_loops", False))
    tools.add("objdump", "reads the objects' loops (--loops, --game-opt)" if loops else
              "names the instruction a run stopped at", needed=loops)
    if getattr(args, "reach", False):
        opt = ""
        if shutil.which(game):
            p = subprocess.run([game, "-print-prog-name=opt"], capture_output=True, text=True, env=environment())
            opt = p.stdout.strip()
        tools.add("opt", "LLVM's optimizer: --reach reads the objects' text form with it",
                  path=(opt if os.path.isabs(opt) and os.path.exists(opt) else find_tool(opt or "opt")) or "")


def add_windows_tools(tools, args, probe):
    """What the Windows link uses."""
    for name in ("lld-link", "llvm-readobj", "llvm-dlltool"):
        tools.add(name, "the Windows link (--windows)")
    nm = probe.nm_tool()                # the probe's own choice of the tool that reads COFF objects' names
    tools.add("llvm-nm", "the Windows link (--windows): reads the COFF objects' names (llvm-nm, or nm)",
              path=(shutil.which(nm) or nm) if nm else "")
    tools.add("llvm-objcopy", "the Windows link (--windows): copies the game objects that call the sound work call, "
              "with the call pointed at its counting entry (without it the work call is not counted)", needed=False)
    tools.add("Windows DLLs", "a folder of 32-bit Windows DLLs, whose export lists make the Windows link's import libraries "
              "(--windows-dlls DIR; the default is Wine's, which on Debian and Ubuntu the package libwine:i386 has)",
              path=probe.windows_dll_dir(args) or "")


def link_tools(args, probe):
    """The rows of the Tools this link uses."""
    tools, game = Tools(), "clang++" if args.compiler == "clang" else "g++"
    windows_run = getattr(args, "windows_run", None) is not None
    add_linux_tools(tools, args, game)
    add_list_tools(tools, args, game)
    if getattr(args, "windows", False) or windows_run:
        add_windows_tools(tools, args, probe)
    if windows_run:
        tools.add("wine", "runs the Windows image (--windows-run%s)" % (
            "; with --windows-desktop on a desktop of its own, through its explorer and cmd"
            if getattr(args, "windows_desktop", None) else ""))
    if getattr(args, "trace_files", False):
        tools.add("strace", "records the files a run opens (--trace-files; without it the run goes untraced)", needed=False)
    if microsoft_names(args):
        # inline_units uses demangled names to find inline functions that need out-of-line copies for other callers.
        tools.add("llvm-undname", "reads the Microsoft names: the keep units of inline-only functions are found by "
                  "them, and the lists write them readably")
    return tools.rows


def tool_report(args, probe):
    """Return the full --check-tools report and a separate list of missing requirements.
    Optional tools appear only in the full report. Skip the 32-bit library check with --no-host-link
    or without g++."""
    rows = link_tools(args, probe)
    width = max(len(r[0]) for r in rows + [("32-bit libraries",)])
    lines, missing = [], []
    for name, path, what, needed in rows:
        if not path and name in TOOL_PACKAGES:
            what += " (Debian and Ubuntu package %s)" % TOOL_PACKAGES[name]
        lines.append("  %-*s  %s: %s%s" % (width, name, path or "MISSING", what, "" if needed else " (optional)"))
        if needed and not path:
            missing.append("  %s: %s" % (name, what))
    compiler = any(name == "g++" and path for name, path, _, _ in rows)
    if getattr(args, "no_host_link", False) or not compiler:
        reason = "--no-host-link" if compiler else "g++ is missing"
        lines.append("  %-*s  not checked (%s)" % (width, "32-bit libraries", reason))
        return lines, missing
    files = host_link_files(args)
    if files:
        why = "g++ -m32 does not find %s (Debian and Ubuntu package %s)" % (", ".join(files), HOST_LINK_PACKAGE)
        lines.append("  %-*s  MISSING: %s" % (width, "32-bit libraries", why))
        missing.append("  the host's 32-bit C and C++ libraries: " + why)
    else:
        lines.append("  %-*s  found: %s" % (width, "32-bit libraries", ", ".join(HOST_LINK_FILES)))
    return lines, missing


def link_options_text(args):
    """This link's options as --check-tools names them."""
    text = "--compiler %s" % args.compiler
    if args.compiler == "clang":
        text += " --target %s" % args.target
    for flag in ("windows", "loops", "no_loops", "no_host_link", "reach", "trace_files"):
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
    """--check-tools: prints the tools checked for this link; 1 when a requirement is missing, else 0."""
    lines, missing = tool_report(args, load_probe())
    print("port/link.py --check-tools (%s): the tools this link uses" % link_options_text(args))
    print("\n".join(lines))
    print("missing: %d (each MISSING line above that is not optional)" % len(missing) if missing else
          "every tool this link needs is installed")
    return 1 if missing else 0


def stop_without_tools(args, probe):
    """Stop before compiling and list all missing requirements, if any."""
    missing = tool_report(args, probe)[1]
    if missing:
        sys.exit("port/link.py: stopped before building anything: this link (%s) needs what is not installed:\n%s\n"
                 "port/link/README.md (\"Building and running the port\") lists what each step needs; --check-tools with the "
                 "same options lists every tool." % (link_options_text(args), "\n".join(missing)))
