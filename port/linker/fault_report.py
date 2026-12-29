"""Explain what the program touched when it failed, where it failed and who called it.
The program's fault handler in missing_code.s writes the signal, register and frame lines read here.
Start with fault_description for a signal report and frame_chain for the callers.
runtime_overflows reads the separate stack overflow reports from the port's runtime."""

import re
import subprocess

from .common import environment, find_tool, plural
from .run_endings import ABORT_SIGNAL, FRAME_SPAN, TIME_SIGNAL
from .source_index import split_top


# The report carries Linux x86 signal numbers even when read on another system.
ILLEGAL_INSTRUCTION, BUS_ERROR, SEGMENTATION_FAULT = 4, 7, 11
MEMORY_FAULTS = (SEGMENTATION_FAULT, BUS_ERROR)

PAGE_SIZE = 0x1000
PAGE_PRESENT, PAGE_WRITE, INSTRUCTION_FETCH = 1, 0x2, 0x10  # Bits in the x86 page fault error code.
PAGE_FAULT_TRAP = 14               # the processor's page fault; its error code says the access
PROTECTION_TRAP = 13               # a general protection fault: the processor gives no address
INVALID_OPCODE_TRAP = 6            # an instruction the processor does not run (ud2 among them)
LOW_ADDRESSES = 0x10000            # never mapped on the host: an address below is a null pointer's

# Look for alignment faults in these SSE moves and in the packed instructions matched below.
ALIGNED_SSE = ("movaps", "movapd", "movdqa", "movntps", "movntpd", "movntdq")
SSE_MEMORY_OPERAND = re.compile(r"\b(?:add|sub|mul|div|min|max|and|andn|or|xor|cmp|sqrt|rsqrt|rcp|unpck[hl]|"
                                r"shuf)p[sd]\b|\bp[a-z]+\b.*%xmm")
FAULT_RE = re.compile(r"port link: signal 0x([0-9a-f]{8}) at 0x([0-9a-f]{8}), address 0x([0-9a-f]{8})"
                      r"(?:, error 0x([0-9a-f]{8}), trap 0x([0-9a-f]{8}))?")

# the general registers as the handler writes them, each with its place in the interrupted context
FAULT_REGISTERS = (("eax", 64), ("ecx", 60), ("edx", 56), ("ebx", 52), ("esp", 48), ("ebp", 44),
                   ("esi", 40), ("edi", 36))
REGISTERS_RE = re.compile(r"port link: registers " +
                          " ".join(r"%s 0x([0-9a-f]{8})" % r for r, _ in FAULT_REGISTERS))

# a release the port's runtime refuses (port/compat/runtime/operators.h): the address, and the call's return address
RUNTIME_STOP_RE = re.compile(r"port runtime: ([\w ]+?) of 0x([0-9A-Fa-f]{8}), called from 0x([0-9A-Fa-f]{8})")

# The runtime's line for a stack overflow (port/runtime/fault_report_linux.h), which it writes before the program's own
# report: the thread, the instruction, the address, the stack pointer, the ends of the thread's stack and the callers.
RUNTIME_OVERFLOW_RE = re.compile(
    r"port runtime: stack overflow on thread (\d+) \((the main thread|not the main thread)\): at 0x([0-9a-f]{8}), "
    r"address 0x([0-9a-f]{8}), stack pointer 0x([0-9a-f]{8}); (?:the thread's stack 0x([0-9a-f]{8}) to "
    r"0x([0-9a-f]{8}) \((\d+) KB\), the address (\d+) bytes (below|above) its bottom|the thread's stack not kept)"
    r"[^;\n]*(?:; callers((?: 0x[0-9a-f]{8})*)(?: \(none found\))?)?")


def runtime_overflows(errs):
    """Parse one dict per runtime stack overflow, with thread, main, ip, address, esp and callers innermost first.
    low and high bound the stack, kb gives its size, and below is the signed distance from its bottom
    (positive below, negative above). All four are None when the runtime lacks the stack bounds."""
    got = []
    for m in RUNTIME_OVERFLOW_RE.finditer(errs):
        low = int(m.group(6), 16) if m.group(6) else None
        got.append({"thread": int(m.group(1)), "main": m.group(2) == "the main thread",
                    "ip": int(m.group(3), 16), "address": int(m.group(4), 16), "esp": int(m.group(5), 16),
                    "low": low, "high": int(m.group(7), 16) if m.group(7) else None,
                    "kb": int(m.group(8)) if m.group(8) else None,
                    "below": None if low is None else int(m.group(9)) * (1 if m.group(10) == "below" else -1),
                    "callers": [int(w, 16) for w in (m.group(11) or "").split()]})
    return got


def page_start(address):
    """Return the first address on the Linux x86 page containing address."""
    return address & ~(PAGE_SIZE - 1)


def stack_bounds_words(runtime, width):
    """Describe the stack and the fault's distance from its bottom, padding addresses to width hex digits."""
    below = runtime["below"]
    return "the thread's stack 0x%0*x to 0x%0*x (%d KB), the address %d bytes %s its bottom" % (
        width, runtime["low"], width, runtime["high"], runtime["kb"], abs(below), "below" if below >= 0 else "above")


def runtime_overflow_words(o, where=None):
    """One of runtime_overflows' rows in words. where: names an address."""
    at = where(o["ip"]) if where else "0x%08x" % o["ip"]
    side = "at or above" if o["address"] >= page_start(o["esp"]) else "%d bytes below" % (o["esp"] - o["address"])
    words = "thread %d (%s) at %s: address 0x%08x, %s the stack pointer 0x%08x" % (
        o["thread"], "the main thread" if o["main"] else "not the main thread", at, o["address"], side, o["esp"])
    if o["low"] is not None:
        words += "; " + stack_bounds_words(o, 8)
    else:
        words += "; the thread's stack not kept by the runtime"
    return words


def fault_access(sig, err, trap):
    """Return 'read', 'write' or 'call' for the access that caused a page fault.
    Return None when the report does not identify the access.
    'call' means an instruction fetch. The error code does not say how execution reached that address."""
    if sig not in MEMORY_FAULTS or err is None or trap != PAGE_FAULT_TRAP:
        return None
    if err & INSTRUCTION_FETCH:
        return "call"
    return "write" if err & PAGE_WRITE else "read"


def instruction_at(image, addr):
    """The instruction at an address, as objdump writes it (AT&T syntax), or None."""
    tool = find_tool("objdump") or "objdump"
    try:
        p = subprocess.run([tool, "-d", "--no-show-raw-insn", "--start-address=0x%x" % addr,
                            "--stop-address=0x%x" % (addr + 16), str(image)], capture_output=True,
                           text=True, errors="replace", env=environment())
    except OSError:
        return None
    for line in p.stdout.splitlines():
        m = re.match(r"\s*%x:\s+(.*)$" % addr, line)
        if m:
            return re.sub(r"\s+", " ", m.group(1).split("#")[0]).strip() or None
    return None


def has_memory_operand(insn):
    """Return true if the instruction seems to have an operand in memory.
    In AT&T syntax that is an operand that starts with neither % nor $.
    This test misses memory operands that start with a segment register such as %fs:."""
    parts = insn.split(None, 1)
    if len(parts) < 2:
        return False
    return any(o.strip() and not o.strip().startswith(("%", "$")) for o in split_top(parts[1]))


def stack_overflow_at(sig, addr, err, trap, esp):
    """Return true if a page fault looks like a stack overflow: the page is missing and lies at or just above the
    stack pointer's. A push or call writes at esp - 4 before esp moves, so the range starts at that page and ends
    FRAME_SPAN bytes above it. The handler in missing_code.s starts at esp's own page and misses such a push when
    it crosses into the page below."""
    if sig not in MEMORY_FAULTS or trap != PAGE_FAULT_TRAP or err is None or err & PAGE_PRESENT:
        return False
    if addr is None or esp is None:
        return False
    page, sp = page_start(addr), page_start(esp - 4)
    return sp <= page and page - sp <= FRAME_SPAN


TOUCHED = {"read": "a read of", "write": "a write to", "call": "a call or jump to"}


def fault_note(sig, ip, addr, err=None, trap=None, at_zero=0, insn=None, operand=None, said=None, overflow=None,
               runtime=None):
    """Describe the fault. at_zero counts names the final link leaves unresolved.
    insn and operand describe the instruction and its memory operand. said gives the reason for an abort.
    overflow is the stack pointer if stack_overflow_at recognises the fault.
    runtime is the matching dict from runtime_overflows, if any."""
    if sig == ABORT_SIGNAL:
        return "the run stopped itself (abort, signal 6)%s" % (": " + said if said else "")
    if trap == PROTECTION_TRAP and sig in MEMORY_FAULTS:
        return protection_words(insn) + ("; " + operand if operand else "")
    if sig == ILLEGAL_INSTRUCTION and (trap == INVALID_OPCODE_TRAP or trap is None):
        if insn and insn.split()[0] == "ud2":
            return "the compiler's trap for code it treats as unreachable (`ud2`): reached, for example a switch's " \
                "`__assume(0)` default with a value outside its cases, or the end of a function that returns no value"
        return "an instruction the processor does not run%s" % (" (`%s`)" % insn if insn else "")
    access = fault_access(sig, err, trap)
    if overflow is not None or runtime is not None:
        return overflow_words(TOUCHED.get(access, "an access to"), addr, overflow, runtime)
    if addr >= LOW_ADDRESSES:
        return "%s address 0x%x" % (TOUCHED[access], addr) if access else "address 0x%x" % addr
    return null_words(access, ip, addr) + ("; no missing global is at address 0 in this image" if not at_zero else
                                           "; or a missing global: %d %s at address 0 (globals.tsv)" % (
                                               at_zero, plural(at_zero, "is", "are")))


def protection_words(insn):
    """A general protection fault, for which the processor gives no address."""
    what = "a general protection fault (the processor gives no address)"
    if insn and has_memory_operand(insn) and (insn.split()[0] in ALIGNED_SSE or SSE_MEMORY_OPERAND.search(insn)):
        return what + " at an SSE instruction that needs its memory operand 16-byte aligned, `%s`: most likely the address is " \
            "not (a type or global the console build aligns, which this build does not)" % insn
    return what + (" at `%s`" % insn if insn else "")


def overflow_words(touch, addr, overflow, runtime):
    """Describe a stack overflow at addr in words. touch says what the access was.
    overflow is the stack pointer if stack_overflow_at accepts the fault, else None. runtime is the runtime's own line
    as a dict from runtime_overflows, or None. At least one of them must be given. The runtime can use the ends of the
    thread's stack to recognize a large frame's probe too, far below the stack pointer."""
    said = "" if runtime is None else "; the port runtime's line: stack overflow on %s; %s" % (
        "the main thread" if runtime["main"] else "thread %d, not the main thread" % runtime["thread"],
        "the runtime kept no ends of the thread's stack" if runtime["low"] is None else
        stack_bounds_words(runtime, 0))
    if overflow is not None:
        return "a stack overflow: %s address 0x%x, a missing page %s the stack pointer 0x%x (the thread's stack is used up); " \
            "the stack's words begin at the page past it, 0x%x%s" % (
                touch, addr, "at or above" if addr >= page_start(overflow) else "just below", overflow,
                page_start(addr) + PAGE_SIZE, said)
    if addr >= runtime["esp"]:
        return "a stack overflow: %s address 0x%x, above the stack pointer 0x%x%s" % (touch, addr, runtime["esp"], said)
    return "a stack overflow: %s address 0x%x, %d bytes below the stack pointer 0x%x (a large frame's probe, a page at a time " \
        "below the stack pointer, before the stack pointer moves; the stack's words from the stack pointer are there)%s" % (
            touch, addr, runtime["esp"] - addr, runtime["esp"], said)


def null_words(access, ip, addr):
    """An address so low that nothing is ever mapped there."""
    if access == "call":
        return "a call or jump to address 0x%x (a null function pointer%s)" % (
            addr, "" if ip == addr else ", or a table slot read as zero")
    if access:
        return "a %s at address 0x%x (%s)" % (access, addr, "through a null pointer" if addr == 0 else
                                              "0x%x bytes past a null pointer: a field of a null object" % addr)
    return "address 0x%x (a null pointer%s)" % (addr, "" if addr == 0 else " plus 0x%x" % addr)


def fault_description(names, errs, f, at_zero=0):
    """Return (signal, instruction pointer, description) for the FAULT_RE match f in errs.
    Use RunNames to identify addresses. For an abort, report the runtime's refusal or up to 200 characters
    of the last nonblank line before the signal that does not start with "port link: "."""
    sig, ip, addr, ferr, ftrap = (int(x, 16) if x else None for x in f.groups())
    rm = REGISTERS_RE.search(errs, f.end())
    regs = dict((r, int(v, 16)) for (r, _), v in zip(FAULT_REGISTERS, rm.groups())) if rm else {}
    insn = instruction_at(names.image, ip) if sig not in (TIME_SIGNAL, ABORT_SIGNAL) and (
        ftrap in (PROTECTION_TRAP, INVALID_OPCODE_TRAP) or sig == ILLEGAL_INSTRUCTION) else None

    # A protection fault gives no address. Recover it from the instruction and saved registers.
    operand = None
    if insn and regs and ftrap == PROTECTION_TRAP and has_memory_operand(insn):
        ea = memory_operand_address(insn, regs)
        if ea is not None:
            operand = "the operand's address is %s%s" % (names.data_where(ea), (
                ", %d bytes past a 16-byte boundary" % (ea % 16)) if ea % 16 else ", a multiple of 16")

    said = None
    if sig == ABORT_SIGNAL:
        before = [l for l in errs[:f.start()].splitlines() if l.strip() and not l.startswith("port link: ")]
        rs = list(RUNTIME_STOP_RE.finditer(errs[:f.start()]))
        if rs:
            r = rs[-1]
            said = "the port runtime refused %s of %s, called from %s (the return address in the function " \
                   "that released it)" % (r.group(1), names.data_where(int(r.group(2), 16)),
                                          names.where(int(r.group(3), 16) - 1))
        elif before:
            said = "its last words before the signal: %r" % before[-1][:200]

    # The runtime can recognise a large stack frame's probe even when it falls outside the handler's range.
    overflow = regs.get("esp") if stack_overflow_at(sig, addr, ferr, ftrap, regs.get("esp")) else None
    runtime = None
    if sig in MEMORY_FAULTS and addr is not None:
        runtime = next((o for o in reversed(runtime_overflows(errs[:f.start()]))
                        if o["ip"] == ip and o["address"] == addr), None)
    return sig, ip, fault_note(sig, ip, addr, ferr, ftrap, at_zero, insn, operand, said, overflow, runtime)


FRAME_RE = re.compile(r"port link: frame 0x([0-9a-f]{8})")


def frame_chain(names, errs):
    """Name callers from the handler's frame chain, innermost first.
    Look up the byte before each return address to stay inside the calling function.
    Stop at an unknown address, a port_link_ function or an address outside the executable segments."""
    chain = []
    for w in FRAME_RE.findall(errs):
        a = int(w, 16)
        name = names.caller_symbol(a)
        if name is None or name.startswith("port_link_"):
            break
        chain.append(names.where(a - 1))
    return chain


def short_place(place):
    """A place of RunNames as "name+0xN", for a line that lists many."""
    m = re.match(r"^(.*)\+0x([0-9a-f]+) \([^()]*\)$", place)
    if not m:
        return place
    head = m.group(1).split("(")[0].split()
    return "%s+0x%s" % (head[-1] if head else m.group(1), m.group(2))


def memory_operand_address(insn, regs):
    """Compute the memory operand's offset from an instruction in AT&T syntax and a register
    dictionary mapping names to values. Return None if the offset cannot be computed.
    A segment prefix is accepted, but the calculation does not add the segment's base address."""
    parts = insn.split(None, 1)
    if len(parts) < 2:
        return None
    for o in split_top(parts[1]):
        o = o.strip()
        if not o or o.startswith(("%", "$")) and ":" not in o.split("(")[0]:
            continue
        # AT&T addressing. The four groups are displacement, base register, index register and scale.
        m = re.match(r"^(?:%[a-z]s:)?(-?0x[0-9a-f]+|-?\d+)?(?:\((%e[a-z]{2})?(?:,(%e[a-z]{2})(?:,([1248]))?)?\))?$", o)
        if not m or not (m.group(1) or m.group(2) or m.group(3)):
            continue
        disp = int(m.group(1), 0) if m.group(1) else 0
        total = disp
        for reg, scale in ((m.group(2), 1), (m.group(3), int(m.group(4) or 1))):
            if reg:
                r = regs.get(reg[1:])
                if r is None:
                    return None
                total += r * scale
        return total & 0xffffffff
    return None
