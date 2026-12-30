"""Name the code addresses that a copy of the game or a test program reports.

Start with symbolize, which names those of a fault report (system_link_test_host.c). symbolize_fixups names the places where
the runtime did an SSE instruction itself. namer finds the names: by nm for a Linux program, by the link's map for a Windows
one."""
import bisect
import os
import shutil
import subprocess

# the address a Windows image asks to be loaded at (lld-link's map gives
# every name's address there)
WINDOWS_PREFERRED_BASE = 0x400000
# the beginning of the runtime's lines on SSE instructions that it did itself
FIXUP_LINE_START = "port runtime: sse fix-up: "


def windows_symbols(exe):
    """Return [(address, name)] of a Windows program's code, in the order of the addresses.
    They come from lld-link's map beside it (exe with .map) and go by the preferred load address. The list is empty when
    the map cannot be read. llvm-undname makes Microsoft's C++ names readable when it is there."""
    symbols = []
    try:
        with open(os.path.splitext(exe)[0] + ".map", errors="replace") as f:
            for line in f:
                parts = line.split()
                # "0001:00005830  NAME  0000000000406830  OBJECT": 0001 is the first section, the code
                if len(parts) >= 4 and parts[0].startswith("0001:") and len(parts[0]) == 13:
                    try:
                        symbols.append((int(parts[2], 16), parts[1]))
                    except ValueError:
                        pass        # a row of the section itself, with its name in the address's place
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
        readable = {name: form for name, form in zip(lines[::2], lines[1::2]) if name.startswith("?")}
    symbols = [(a, readable.get(n, n)) for a, n in symbols]
    symbols.sort()
    return symbols


def namer(exe, base=None):
    """Return a function that names a code address of the program. It gives the address, the function it is in and the
    offset into it.
    The names come from nm, or for a Windows program from its link's map (windows_symbols). base is where the copy had the
    Windows image, or None for the preferred base. The search moves the address from there to the preferred base."""
    if exe.endswith(".exe"):
        symbols = windows_symbols(exe)
        shift = WINDOWS_PREFERRED_BASE - (base if base is not None else WINDOWS_PREFERRED_BASE)
    else:
        nm = subprocess.run(["nm", "-n", "-C", exe], capture_output=True, text=True,
                            env=dict(os.environ, LC_ALL="C")).stdout
        symbols = []
        for line in nm.splitlines():
            parts = line.split(" ", 2)
            # nm uses t and T for local and global code symbols, and w and W for weak symbols.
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
    """Name the code addresses of a copy's fault report (system_link_test_host.c), one a line, each with its function.
    The place of the fault comes first. The addresses found on the stack follow, innermost first. Those are possible return
    addresses, so not each one is a caller. Return "" when the text has no fault report."""
    addresses = []
    for line in text.splitlines():
        if line.startswith("fault: stack ") or line.startswith("fault: signal ") or \
                line.startswith("fault: exception "):
            # "fault: stack +0x00010 0x08051234", "fault: signal 11 at 0x08051234, address ..." or
            # "fault: exception 0xc0000005 at 0x00401234, address ..."
            word = line.split()[3 if line.startswith("fault: stack ") else 4].rstrip(",")
            addresses.append(int(word, 16))
    if not addresses:
        return ""
    name = namer(exe, image_base(text))
    return "\n".join(name(a) for a in addresses) + "\n"


def symbolize_fixups(exe, text):
    """Name the places in a copy's code where the runtime did an SSE instruction itself, each with its callers.
    Such an instruction faults when its memory operand is not on a 16-byte boundary, and the runtime then does it
    (port/runtime/sse_fixup.c). The reports call this a move made unaligned.
    Return the places and the copy's count as lines, or "" when there were none."""
    out = []
    name = None
    for line in text.splitlines():
        if line.startswith(FIXUP_LINE_START + "0x") and "; callers" in line:
            name = name or namer(exe, image_base(text))
            head, callers = line[len(FIXUP_LINE_START):].split("; callers", 1)
            at, what = head.split(" ", 1)
            out.append("place %s (%s)" % (name(int(at, 16)), what))
            out += ["    called from %s" % name(int(c, 16)) for c in callers.split() if c.startswith("0x")]
        elif line.startswith("sse fix-up: ") and " aligned moves made unaligned" in line:
            out.append(line[len("sse fix-up: "):])
    return "\n".join(out) + "\n" if out else ""
