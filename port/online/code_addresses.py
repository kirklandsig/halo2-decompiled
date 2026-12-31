"""Name the code addresses that a copy of the game or a test program reports.

Start with symbolize, which names those of a fault report (system_link_test_host.c). symbolize_fixups names the places where
the runtime did an SSE instruction itself. The reports and menu_screens.py use image_symbols and CodeSymbols to look up
functions in nm output on Linux and in the linker's map on Windows."""
import bisect
import os
import re
import shutil
import subprocess

# the beginning of the runtime's lines on SSE instructions that it did itself
FIXUP_LINE_START = "port runtime: sse fix-up: "


MAP_ROW_RE = re.compile(r"^\s*([0-9a-fA-F]{4}):([0-9a-fA-F]{8})\s+(\S+)\s+([0-9a-fA-F]{8,16})\s+\S")
MAP_SECTION_RE = re.compile(r"^\s*([0-9a-fA-F]{4}):([0-9a-fA-F]{8})\s+([0-9a-fA-F]+)H\s+(\S+)\s+(CODE|DATA)\s*$")
MAP_BASE_RE = re.compile(r"^\s*Preferred load address is ([0-9a-fA-F]+)")


def map_symbols(map_file, *, keep_underscores=False):
    """Return the symbol rows and preferred load address from a Windows
    linker map file (/MAP).

    Each public or static symbol outside section 0000 gives one row (address, kind, name).
    Addresses assume the preferred load address. Rows are in address order.

    The kind uses nm's letters. T means code, D means .data or .bss,
    and R means any other or unknown section.

    Remove the 32-bit COFF underscore on C names to match ELF unless
    keep_underscores is set. Leave import names beginning with '__imp_',
    C++ names beginning with '?' and fast-call names beginning with '@'
    unchanged."""
    sections = {}                 # number -> [(start, end, letter)]
    rows = []
    base = 0
    with open(map_file, errors="replace") as f:
        for line in f:
            m = MAP_SECTION_RE.match(line)
            if m:
                start = int(m.group(2), 16)
                name = m.group(4)
                letter = "T" if m.group(5) == "CODE" else "D" if name.split("$")[0] in (".data", ".bss") else "R"
                sections.setdefault(m.group(1), []).append((start, start + int(m.group(3), 16), letter))
                continue
            m = MAP_BASE_RE.match(line)
            if m:
                base = int(m.group(1), 16)
                continue
            m = MAP_ROW_RE.match(line)
            if not m or m.group(1) == "0000":
                continue
            offset = int(m.group(2), 16)
            letter = next((k for a, b, k in sections.get(m.group(1), ()) if a <= offset < b), "R")
            name = m.group(3)
            if not keep_underscores and name.startswith("_") and not name.startswith("__imp_"):
                name = name[1:]
            rows.append((int(m.group(4), 16), letter, name))
    rows.sort(key=lambda r: r[0])
    return rows, base


def image_symbols(image, *, for_report=False):
    """Return (rows, preferred load address) from a Windows map or nm (base 0 for ELF).
    Each row is (address, kind, name), in address order. Reports keep Windows C
    prefixes and ask nm to spell out C++ names, which can contain spaces."""
    if image.endswith(".exe"):
        return map_symbols(os.path.splitext(image)[0] + ".map", keep_underscores=for_report)
    options = ["-C"] if for_report else []
    nm = subprocess.run(["nm", "-n", "--defined-only", *options, image], capture_output=True, text=True,
                        env=dict(os.environ, LC_ALL="C"))
    rows = []
    for line in nm.stdout.splitlines():
        parts = line.split(None, 2) if for_report else line.split()
        if len(parts) == 3:
            rows.append((int(parts[0], 16), parts[1], parts[2]))
    return rows, 0


class CodeSymbols:
    """Look up code addresses in the ordered rows from image_symbols."""

    def __init__(self, rows, *, undname=False):
        # nm uses t and T for local and global code symbols, and w and W for weak symbols.
        self.syms = [(address, name) for address, kind, name in rows if kind in "tTwW"]
        if undname:
            self.syms = readable_symbols(self.syms)
        self.addrs = [address for address, _ in self.syms]

    def find(self, address):
        """Return the last (start, name) at or before address, or None before the first."""
        index = bisect.bisect_right(self.addrs, address) - 1
        return self.syms[index] if index >= 0 else None


def readable_symbols(symbols):
    """Expand Microsoft C++ names if llvm-undname is installed. Sort ties by the displayed name."""
    mangled = sorted({name for _, name in symbols if name.startswith("?")})
    readable = {}
    tool = shutil.which("llvm-undname") or shutil.which("llvm-undname-18")
    if tool and mangled:
        undname = subprocess.run([tool], input="\n".join(mangled) + "\n", capture_output=True, text=True,
                                 env=dict(os.environ, LC_ALL="C"))
        lines = [line for line in undname.stdout.splitlines() if line.strip()]
        # llvm-undname echoes each name, then gives its readable form
        readable = {name: form for name, form in zip(lines[::2], lines[1::2]) if name.startswith("?")}
    return sorted((address, readable.get(name, name)) for address, name in symbols)


def namer(exe, base=None):
    """Return a function that formats the address, function name and offset for a fault report.
    Translate Windows addresses from the copy's base to the map's preferred load address.
    A missing map leaves every address unnamed."""
    windows = exe.endswith(".exe")
    try:
        rows, preferred = image_symbols(exe, for_report=True)
    except OSError:
        if not windows:
            raise
        rows, preferred = [], 0
    symbols = CodeSymbols(rows, undname=windows)
    shift = preferred - base if windows and base is not None else 0

    def name(address):
        found = symbols.find(address + shift)
        if found is None:
            return "0x%08x ? +0x0" % address
        start, function = found
        return "0x%08x %s +0x%x" % (address, function, address + shift - start)
    return name


def image_base(text):
    """Where a Windows copy had its image, from its fault report or the
    start-up's crash report; None when neither says."""
    for line in text.splitlines():
        # "fault: image base 0x00700000" or
        # "port windows: crash: exception 0xc0000005 at 0x00701020 (image base 0x00700000)"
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
