"""Name the code addresses that a copy of the game or a test program reports.

Start with symbolize, which names those of a fault report (system_link_test_host.c). symbolize_fixups names those of the
runtime's fix-up of aligned SSE moves. namer finds the names: by nm for a Linux program, by the link's map for a Windows
one."""
import bisect
import os
import shutil
import subprocess

# the address a Windows image asks to be loaded at (lld-link's map gives
# every name's address there)
WINDOWS_PREFERRED_BASE = 0x400000


def windows_symbols(exe):
    """[(address, name)] of a Windows program's code, from lld-link's map
    beside it (exe with .map): the public names of the first section, at
    the preferred load address, Microsoft's C++ names made readable by
    llvm-undname when it is there."""
    symbols = []
    try:
        with open(os.path.splitext(exe)[0] + ".map", errors="replace") as f:
            for line in f:
                parts = line.split()
                if len(parts) >= 4 and parts[0].startswith("0001:") and len(parts[0]) == 13:
                    try:
                        symbols.append((int(parts[2], 16), parts[1]))
                    except ValueError:
                        pass
    except OSError:
        return []
    mangled = sorted(set(n for a, n in symbols if n.startswith("?")))
    readable = {}
    tool = shutil.which("llvm-undname") or shutil.which("llvm-undname-18")
    if tool and mangled:
        p = subprocess.run([tool], input="\n".join(mangled) + "\n", capture_output=True, text=True,
                           env=dict(os.environ, LC_ALL="C"))
        lines = [l for l in p.stdout.splitlines() if l.strip()]
        # llvm-undname echoes each name, then gives its readable form
        for i in range(0, len(lines) - 1, 2):
            if lines[i] in readable or not lines[i].startswith("?"):
                continue
            readable[lines[i]] = lines[i + 1]
    symbols = [(a, readable.get(n, n)) for a, n in symbols]
    symbols.sort()
    return symbols


def namer(exe, base=None):
    """A function that names a code address of the program: the function it
    is in (by nm, or for a Windows program by its link map, with the
    address moved from base, where the copy had the image, to the map's
    preferred base) and the offset into it."""
    if exe.endswith(".exe"):
        symbols = windows_symbols(exe)
        shift = WINDOWS_PREFERRED_BASE - (base if base is not None else WINDOWS_PREFERRED_BASE)
    else:
        nm = subprocess.run(["nm", "-n", "-C", exe], capture_output=True, text=True,
                            env=dict(os.environ, LC_ALL="C")).stdout
        symbols = []
        for line in nm.splitlines():
            parts = line.split(" ", 2)
            if len(parts) == 3 and parts[0] and parts[1] in "tTwW":
                symbols.append((int(parts[0], 16), parts[2]))
        shift = 0
    starts = [s[0] for s in symbols]

    def name(a):
        i = bisect.bisect_right(starts, a + shift) - 1
        if i < 0:
            return "0x%08x ? +0x0" % a
        return "0x%08x %s +0x%x" % (a, symbols[i][1], a + shift - symbols[i][0])
    return name


def image_base(text):
    """Where a Windows copy had its image, from its fault report or the
    start-up's crash report; None when neither says."""
    for line in text.splitlines():
        if line.startswith("fault: image base "):
            return int(line.split()[3], 16)
        if "(image base 0x" in line:
            return int(line.split("(image base ")[1].split(")")[0], 16)
    return None


def symbolize(exe, text):
    """The code addresses of a copy's fault report (system_link_test_host.c),
    each with the function it is in (by nm, or the Windows link's map),
    innermost first."""
    addresses = []
    for line in text.splitlines():
        if line.startswith("fault: stack ") or line.startswith("fault: signal ") or \
                line.startswith("fault: exception "):
            word = line.split()[3 if line.startswith("fault: stack ") else 4].rstrip(",")
            addresses.append(int(word, 16))
    if not addresses:
        return ""
    name = namer(exe, image_base(text))
    return "\n".join(name(a) for a in addresses) + "\n"


def symbolize_fixups(exe, text):
    """The places where the runtime's fix-up of aligned SSE moves
    (port/runtime/sse_fixup.c) made a move unaligned in a copy, each with its
    callers, named by nm or the Windows link's map, and the copy's count; ""
    when there were none."""
    out = []
    name = None
    runtime = "port runtime: sse fix-up: 0x"
    for line in text.splitlines():
        if line.startswith(runtime) and "; callers" in line:
            name = name or namer(exe, image_base(text))
            head, callers = line[len("port runtime: sse fix-up: "):].split("; callers", 1)
            at, what = head.split(" ", 1)
            out.append("place %s (%s)" % (name(int(at, 16)), what))
            out += ["    called from %s" % name(int(c, 16)) for c in callers.split() if c.startswith("0x")]
        elif line.startswith("sse fix-up: ") and " aligned moves made unaligned" in line:
            out.append(line[len("sse fix-up: "):])
    return "\n".join(out) + "\n" if out else ""
