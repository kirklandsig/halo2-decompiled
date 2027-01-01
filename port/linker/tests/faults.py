"""Check stand-ins for missing functions and globals, fault reports, stack limits, timeouts and ELF object data for port/link/link_test.py.

Start with Calls for the three ways to link and run sources/calls_test.cpp.
check_calls tests returning stand-ins. check_first_missing tests a stand-in that stops the program.
check_fault starts the fault cases. check_time_limit tests a running thread and a waiting one.
check_runtime_overflow and check_run_order use sample reports. check_stack_limit runs a shell.
For ELF, the Linux object format, start with check_elf_sections for section indexes, alignment and offsets.
check_rela_offsets tests offsets stored in relocation entries."""

import functools
import re
import resource
import shutil
import signal
import struct
import subprocess
import sys
import types

import whole

from .case import ROOT, failed, fresh, passed, read_test_symbols, rel, source, verdict

# Link port_test_right::same separately from port_test_left::same in calls_test.cpp. The two must return different values.
SECOND = """
struct port_test_right { long same(); };
long port_test_right::same() { return 3; }
"""

# a global whose type the first file that uses it leaves incomplete and the second completes
SHAPE_FIRST = """
struct port_test_shape;
extern port_test_shape port_test_shaped;
void *port_test_shape_address() { return &port_test_shaped; }
"""
SHAPE_SECOND = """
struct port_test_shape { long words[5]; };
extern port_test_shape port_test_shaped;
long port_test_shape_word() { return port_test_shaped.words[4]; }
"""

# The kinds of call in calls_test.cpp, in its order. An exit status of 1 to 14 is the place in this list of the first call
# that moved the stack pointer or gave a wrong float result.
CALL_ORDER = ["port_test_c", "port_test_std", "port_test_fast", "port_test_cpp_std", "port_test_cpp_fast",
              "port_test_cpp_float", "member", "std_member", "fast_member", "port_test_wide", "port_test_small",
              "port_test_make", "port_test_cpp_make", "port_test_reg_make"]
SAME_STATUS = 16            # the exit status if either class's same() gives the wrong result
LAST_WORDS = "port test: last words\n"      # what calls_test.cpp writes in the runtime's place at a report's end


class Calls:
    """Builds and runs sources/calls_test.cpp with stand-ins for missing functions and globals.
    In "stop" the first missing call ends the program. In "through" a stand-in that knows how many bytes to pop
    reports its first call and returns. "globals" also supplies storage for missing globals."""

    def __init__(self, case):
        self.case, self.link, self.folder = case, case.link, case.out
        link, flags = case.link, ["-DPORT_TEST_FLOAT_RESULT=%d" % case.ms_names, "-DPORT_TEST_SAME_STATUS=%d" % SAME_STATUS]
        self.compile_cmd, self.source = case.compile_cmd + flags, self.folder / "calls.cpp"
        self.objects = [case.compiled(self.folder, "calls.cpp", source("calls_test.cpp"), flags),
                        case.compiled(self.folder, "second.cpp", SECOND)]
        self.cdecl_default = link.cdecl_default_of(case.compile_cmd)
        keys = [rel(obj) for obj in self.objects]
        tables = read_test_symbols(link, keys)
        calls, second = keys
        defined = {name for name, kind, _ in tables[second] if kind not in link.UNDEF_TYPES}
        missing = sorted(name for name, kind, _ in tables[calls] if kind in link.UNDEF_TYPES and
                         name.startswith(("port_test", "_port_test", "@port_test", "?", "_Z")) and name not in defined)
        plain = link.demangle_all(missing)
        self.plain = dict((n, link.c_name(n) if case.ms_names and not n.startswith("?") else plain.get(n, n)) for n in missing)
        self.data = [n for n in missing if re.search("port_test_(global|array)", self.plain[n])]
        self.functions = [(n, self.plain[n], "test") + link.callee_pops(n, self.plain[n], case.ms_names, self.cdecl_default)
                          for n in missing if n not in self.data]
        self.link_names, self.unlink, self.renamed = {}, {}, self.objects
        if case.ms_names:
            self.link_names, self.unlink = link.link_name_map(tables)
            self.renamed, _ = link.rename_objects(self.objects, keys, tables, self.link_names,
                                                  self.folder / "link-objects", 1)

    @functools.cached_property
    def sizes(self):
        """{a missing global: (its bytes, how they were found, in which file)}"""
        items = [(n, self.link.name_parts(self.plain[n], n)[0] if n.startswith(("?", "_Z")) else self.link.c_name(n),
                  [rel(self.source)]) for n in self.data]
        return self.link.global_sizes(self.compile_cmd, self.folder, items, 1)

    @functools.lru_cache(maxsize=None)
    def program(self, mode):
        """The program linked in one of the three ways; what stops the link ends the test."""
        link, case = self.link, self.case
        stands = [(n, self.sizes[n][0] if self.sizes[n][1] == "whole" else link.GLOBAL_FLOOR) for n in self.data] \
            if mode == "globals" else []
        text, made = self.folder / ("stand-ins-%s.s" % mode), self.folder / ("stand-ins-%s.o" % mode)
        image = self.folder / ("calls-%s.elf" % mode)
        text.write_text(link.standins_text(self.functions, mode != "stop", stands, self.link_names))
        image.unlink(missing_ok=True)
        for command in (case.asm + ["-c", "-o", rel(made), rel(text)],
                        case.drv + ["-no-pie", "-o", rel(image), rel(made), "-Wl,--warn-unresolved-symbols"] +
                        [rel(o) for o in self.renamed]):
            p = link.run(command)
            if p.returncode:
                raise SystemExit("the program %s cannot be linked:\n%s" % (image.name, p.stderr[-1000:]))
        return image

    def run(self, mode, *words):
        """(exit status, standard error) of one run."""
        p = subprocess.run([str(self.program(mode))] + list(words), capture_output=True, timeout=30, stdin=subprocess.DEVNULL)
        return p.returncode, p.stderr.decode("latin-1")

    def fault(self, text):
        """The handler's report: (signal, place, address, error code, trap), or None."""
        m = self.link.FAULT_RE.search(text)
        return tuple(int(x, 16) if x else None for x in m.groups()) if m else None

    def described(self, mode, text, maps=()):
        """(the report's place in words, its note)"""
        names = self.link.RunNames(self.program(mode), self.unlink, {}, list(maps))
        _, place, note = self.link.fault_description(names, text, self.link.FAULT_RE.search(text))
        return names.where(place), note

    def callers(self, mode, text):
        """Return caller names from the handler's frame pointer chain, innermost first, without offsets."""
        names = self.link.RunNames(self.program(mode), self.unlink)
        return [self.link.short_place(place).split("+")[0] for place in self.link.frame_chain(names, text)]

    def function_at(self, mode, at):
        """The name, as a person reads it, of the last code symbol at or below an address."""
        symbols = [(a, self.unlink.get(n, n)) for a, n in self.link.text_symbols(self.program(mode))]
        name = self.link.symbol_at(symbols, at)[0]
        return self.link.demangle_all([name]).get(name, name) if name else ""


def check_sizes(calls, case):
    """A missing global's size: by sizeof, of an array without a bound by its element, and in the next file that uses it where
    the first leaves its type incomplete."""
    link, faults, file = calls.link, [], rel(calls.source)
    for name in calls.data:
        want = (4, "element" if "array" in calls.plain[name] else "whole", file)
        if calls.sizes.get(name) != want:
            faults.append("%s measured %s, not %s" % (calls.plain[name], calls.sizes.get(name), want))
    shapes = []
    for name, text in (("shape-first.cpp", SHAPE_FIRST), ("shape-second.cpp", SHAPE_SECOND)):
        (case.out / name).write_text(text)
        shapes.append(rel(case.out / name))
    got = link.global_sizes(case.compile_cmd, case.out / "shape", [("shape", "port_test_shaped", shapes)], 1).get("shape")
    if got != (20, "whole", shapes[1]) or len(calls.data) != 2:
        faults.append("port_test_shaped measured %s; %d globals missing" % (got, len(calls.data)))
    return verdict("sizes", faults, "two missing globals and one that is whole only in the second file")


def check_calls(calls, case):
    """Every stand-in that goes through leaves the stack as it was, and says its first call once, in order."""
    unsure = [f[1] for f in calls.functions if f[3] is None]
    if unsure and not case.ms_names and not calls.cdecl_default:
        print("skip calls: a Linux name records no convention, and this command has another than a C call's")
        return 0
    status, text = calls.run("through")
    order = [next((c for c in CALL_ORDER if re.search(r"\b%s\b" % c, name)), name)
             for name in re.findall(r"port link: missing test: (.*) \[", text)]
    faults = ["no argument size for %s" % ", ".join(unsure)] if unsure else []
    if "port link: signal" in text:
        faults.append("a fault after the calls: a stand-in left the stack unbalanced")
    elif status:
        faults.append("two classes' functions of one name were linked as one" if status == SAME_STATUS else
                      "the stack pointer moved across %s" % CALL_ORDER[status - 1] if status <= len(CALL_ORDER) else
                      "exit %d" % status)
    if order != CALL_ORDER:
        faults.append("reported %s" % order)
    # A returning stand-in calls the reporter, so its own return address sits above the game's on the stack.
    names = calls.link.RunNames(calls.program("through"), calls.unlink)
    callers = [names.caller_symbol(int(address, 16)) if address else None
               for _, _, _, address in calls.link.MISSING_RE.findall(text)]
    if len(callers) != len(order) or any("port_test_calls" not in (name or "") for name in callers):
        faults.append("expected a caller in port_test_calls for each call, got %s" % callers)
    return verdict("calls", faults, "the stack pointer is the same across %d kinds of call, each said once, in "
                                    "order" % len(order))


def check_first_missing(calls):
    """The first call of a missing function ends the program and reports the function's name and the return address."""
    status, text = calls.run("stop")
    m = re.search(r"port link: missing test: (.*) \[(.*)\]\nport link: called from 0x([0-9a-f]{8})", text)
    # The stand-in reports the return address. One byte earlier is still inside the call instruction.
    caller = calls.function_at("stop", int(m.group(3), 16) - 1) if m else ""
    good = status == calls.link.STOP_EXIT and m and "port_test_c" in m.group(1) and "port_test_calls" in caller
    return verdict("stop", [] if good else ["exit %s, %r, called from %s" % (status, text[:300], caller)],
                   "exit %d at port_test_c, called from port_test_calls" % status)


def check_fault(calls):
    """Check the reports of a read of a missing global, which lies at address 0, and of a write past a null pointer.
    The write goes 0x14 bytes past the pointer, in a program with a stand-in for every missing global. In that program a
    read of a global must cause no fault.
    With "fault" first, the argument count picks the case in calls_test.cpp. One reads the globals, three write."""
    link, faults = calls.link, []
    for mode, words, access, address, said in (("stop", ["fault"], "read", range(link.PAGE_SIZE), "missing global"),
                                               ("globals", ["fault", "null", "write"], "write", (0x14,), "past a null pointer")):
        status, text = calls.run(mode, *words)
        report = calls.fault(text)
        note = link.fault_note(*report, len(calls.data) if mode == "stop" else 0) if report else ""
        if status != link.STOP_EXIT or not report or report[0] != signal.SIGSEGV or report[2] not in address or said not in note or \
                link.fault_access(report[0], *report[3:]) != access or \
                not text.endswith(LAST_WORDS) or text.count(LAST_WORDS) != 1:
            faults.append("%s: exit %s, %r read as %r" % (" ".join(words), status, text[:200], note))
    # The test program discards the sum. A clean exit only tells us the read succeeded without a fault.
    status, text = calls.run("globals", "fault")
    if status or "port link: signal" in text:
        faults.append("a read of a global with a stand-in: exit %s, %r" % (status, text[:200]))
    return verdict("fault", faults, "a read of a missing global and a write past a null pointer named, the runtime's words "
                   "last; reading a global with a zero-filled stand-in caused no fault")


def check_traps(calls):
    """Faults the processor gives no address for, named from the instruction: the compiler's trap for unreachable code, and an
    aligned store to a misaligned address, with the operand's address from the registers. Both use inline assembly."""
    link, faults = calls.link, []
    for word, expected_signal, trap, instruction, said in (
            ("unreachable", signal.SIGILL, link.INVALID_OPCODE_TRAP, "ud2", ["unreachable"]),
            ("aligned", signal.SIGSEGV, link.PROTECTION_TRAP, "movaps",
             ["16-byte aligned", "port_test_bytes+0x4 ", "4 bytes past a 16-byte"])):
        status, text = calls.run("stop", word)
        report = calls.fault(text)
        found = link.instruction_at(calls.program("stop"), report[1]) if report else ""
        note = calls.described("stop", text)[1] if report else ""
        if status != link.STOP_EXIT or not report or (report[0], report[4]) != (expected_signal, trap) or \
                not (found or "").startswith(instruction) or any(words not in note for words in said):
            faults.append("%s: exit %s, %s at %r read as %r" % (word, status, report, found, note))
    return verdict("traps", faults, "ud2 and a store to an address that is not aligned, with its operand")


def check_abort(calls, out):
    """A program that stops itself after imitating the port runtime's refusal of a release: what was refused, by whom it
    was asked, and the place outside the program by the run's memory map."""
    link = calls.link
    # port_test_refuse writes the runtime's rejection message itself and calls abort.
    run = link.Run(calls.program("stop"), out, 10, ["refuse"]).go()
    report = calls.fault(run.err)
    place, note = calls.described("stop", run.err, run.maps) if report else ("", "")
    good = run.status == link.STOP_EXIT and report and report[0] == link.ABORT_SIGNAL and "outside the image's code: in " in place \
        and all(words in note for words in ("stopped itself", "port_test_bytes+0x10 ", "port_test_calls"))
    return verdict("abort", [] if good else ["exit %s, %r at %s (%d mappings read)" % (run.status, note, place, len(run.maps))],
                   "a refused release named with its caller; stopped in %s" % place.split(": in ")[-1][:-1])


def check_chain(calls):
    """A fault under a function with a 2 KB frame: the stack's words end inside that frame, and the chain of frame pointers
    names every caller up to main."""
    link = calls.link
    status, text = calls.run("stop", "chain")
    names = link.RunNames(calls.program("stop"), calls.unlink)
    callers = (int(word, 16) - 1 for word in link.STACK_RE.findall(text))
    words = [names.where(at) for at in callers if names.in_code(at)]
    chain, want = calls.callers("stop", text), ["port_test_chain_outer", "port_test_calls", "main"]
    good = status == link.STOP_EXIT and chain == want and not any("port_test_calls" in w for w in words)
    return verdict("chain", [] if good else ["exit %s, the chain %s, the stack's words %s" % (status, chain, words)],
                   "a fault under a 2 KB frame: " + " <- ".join(chain))


def check_overflow(calls):
    """Check how the program reports a stack overflow with and without an alternate signal stack.
    With one, the handler gives a full report. It reads stack words from the page after the missing page.
    Without one, the signal ends the program without a report.
    When the stack pointer is at the first byte of a page, a call pushes its return address into the page below.
    The stack starts at a random address. Try up to 600 runs to catch an overflow at that boundary."""
    link, faults, edge, runs = calls.link, [], False, 0
    while not edge and runs < 600 and not faults:
        status, text = calls.run("stop", "overflow")
        runs += 1
        registers, report = link.REGISTERS_RE.search(text), calls.fault(text)
        if status != link.STOP_EXIT or not registers or not report or report[0] != signal.SIGSEGV:
            faults.append("exit %s, %r" % (status, text[-300:]))
            break
        # Group 5 is ESP. At a page boundary the call pushes its return address into the page below.
        edge = int(registers.group(5), 16) % link.PAGE_SIZE == 0
        if runs > 1 and not edge:
            continue
        note, words, chain = calls.described("stop", text)[1], len(link.STACK_RE.findall(text)), calls.callers("stop", text)
        if "a stack overflow" not in note or edge and "a missing page just below the stack" not in note or \
                words != link.STACK_WORDS or len(chain) < 8 or set(chain) != {"port_test_overflow"}:
            faults.append("run %d: %d stack words, the chain %s, read as %r" % (runs, words, chain[:4], note))
    status, text = calls.run("stop", "overflow", "plain")
    if status != -signal.SIGSEGV or "port link: signal" in text:
        faults.append("with no alternate stack: exit %s, %r" % (status, text[-200:]))
    return verdict("overflow", faults, "reported whole on a thread with an alternate stack, and by the signal alone without one; "
                   "%s" % ("a call at a page's first byte too (run %d)" % runs if edge else
                           "no call at a page's first byte in %d runs" % runs))


def check_alignment(calls):
    """Every global found in the program keeps the alignment its object asks for."""
    link, plain = calls.link, lambda name: calls.link.demangle_all([name]).get(name, name)
    rows, checked, _ = link.alignment_check(calls.program("stop"), list(zip(calls.objects, ("calls.cpp", "second.cpp"))),
                                            calls.unlink)
    aligned = [(align, at) for name, _, _, align, at, _ in rows if "port_test_aligned" in plain(name)]
    asked = [request for name, request in link.object_alignments(calls.objects[0]).items() if "port_test_plain" in plain(name)]
    # calls_test.cpp requests 16 bytes for one array and leaves the other at the natural alignment of a long.
    alignment, address = aligned[0] if aligned else (None, None)
    plain_alignment, _ = asked[0] if asked else (0, None)
    good = alignment == 16 and address % alignment == 0 and all(kept for *_, kept in rows) and plain_alignment >= 4
    return verdict("alignment", [] if good else ["rows %s, port_test_plain %s" % (rows, asked)],
                   "%d globals, each at its object's alignment" % checked)


def check_time_limit(calls, out):
    """A program still going at the time limit says where it was. A thread that was running gives its place once it is stopped;
    one that waits gives the system call, and the program's code on its stack."""
    link, faults = calls.link, []
    # With "fault" first, calls_test.cpp spins for two arguments and waits in pause (call 29) for five.
    # A row of run.threads is (thread ID, is main, system call number, stack pointer, instruction pointer, stack bytes).
    # The number is -1 for a thread stopped outside a system call and None if its registers are unavailable.
    run = link.Run(calls.program("stop"), out, 2, ["fault", "spin"]).go()
    report = calls.fault(run.err)
    main = next((t for t in run.threads if t[1]), (None,) * 6)
    if run.status is not None or not report or report[0] != link.TIME_SIGNAL or LAST_WORDS in run.err or \
            "port_test_calls" not in calls.function_at("stop", report[1]):
        faults.append("running: exit %s, %r" % (run.status, run.err[:300]))
    if main[2] != -1 or "port_test_calls" not in calls.function_at("stop", main[4]):
        faults.append("the running main thread read as %s" % (main[:5],))
    run = link.Run(calls.program("stop"), out, 2, ["fault", "wait", "in", "a", "call"]).go()
    main = next((t for t in run.threads if t[1]), (None,) * 6)
    names, stack = link.RunNames(calls.program("stop"), calls.unlink), main[5] or b""
    words = [int.from_bytes(stack[i:i + 4], "little") for i in range(0, len(stack) - 3, 4)]
    found = [names.where(w - 1) for w in words if any(low < w <= high for low, high in names.ranges)]
    if run.status is not None or main[2] != 29 or not any("main" in place for place in found):
        faults.append("waiting: exit %s, main thread %s, code on its stack %s" % (run.status, main[:5], found[:6]))
    return verdict("time", faults, "a running and a waiting main thread at the time limit, each with its place")


def check_runtime_overflow(link):
    """The port runtime's stack overflow line with no run: runtime_overflows reads the line of a
    thread with recorded stack bounds and one without. fault_description uses a runtime line only when both the
    instruction and fault address match. That line identifies a large frame's probe below the stack pointer as an
    overflow. For a fault on the stack pointer's page it adds the bounds to the handler's description."""
    class Names:
        image = None

        def data_where(self, a):
            return "0x%x" % a

    def report(ip, addr, esp, err=6):
        regs = dict(eax=1, ecx=2, edx=3, ebx=4, esp=esp, ebp=esp + 0x40, esi=5, edi=6)
        return "port link: signal 0x0000000b at 0x%08x, address 0x%08x, error 0x%08x, trap 0x0000000e\n" \
               "port link: registers %s\n" % (ip, addr, err, " ".join(
                   "%s 0x%08x" % (r, regs[r]) for r, _ in link.FAULT_REGISTERS))
    kept = "port runtime: stack overflow on thread 4242 (the main thread): at 0x08051234, address 0xff9fd000, " \
           "stack pointer 0xffa00100; the thread's stack 0xff9fe000 to 0xffa3e000 (256 KB), the address 4096 bytes " \
           "below its bottom; callers 0x08050010 0x08050020\n"
    other = "port runtime: stack overflow on thread 77 (not the main thread): at 0x08052000, address 0xe0001000, " \
            "stack pointer 0xe0001010; the thread's stack not kept (no port_host_fault_stack on it); callers " \
            "(none found)\n"
    rows = link.runtime_overflows("x\n" + kept + other)
    want = [{"thread": 4242, "main": True, "ip": 0x08051234, "address": 0xff9fd000, "esp": 0xffa00100,
             "low": 0xff9fe000, "high": 0xffa3e000, "kb": 256, "below": 4096, "callers": [0x08050010, 0x08050020]},
            {"thread": 77, "main": False, "ip": 0x08052000, "address": 0xe0001000, "esp": 0xe0001010, "low": None,
             "high": None, "kb": None, "below": None, "callers": []}]
    notes = {}
    for case, errs in (("probe", kept + report(0x08051234, 0xff9fd000, 0xffa00100)),
                       ("probe alone", report(0x08051234, 0xff9fd000, 0xffa00100)),
                       ("page", kept.replace("0xffa00100", "0xff9fd004") + report(0x08051234, 0xff9fd000, 0xff9fd004)),
                       ("another", other + report(0x08051234, 0xff9fd000, 0xffa00100))):
        f = link.FAULT_RE.search(errs)
        notes[case] = link.fault_description(Names(), errs, f)[2] if f else ""
    words = link.runtime_overflow_words(rows[0]) if rows else ""
    ends = "the port runtime's line: stack overflow on the main thread; the thread's stack 0xff9fe000 to " \
           "0xffa3e000 (256 KB), the address 4096 bytes below its bottom"
    if rows != want or not notes["probe"].startswith("a stack overflow: a write to address 0xff9fd000, 12544 bytes "
                                                     "below the stack pointer 0xffa00100 (a large frame's probe") or \
            ends not in notes["probe"] or "overflow" in notes["probe alone"] or \
            "the stack's words begin at the page past it, 0xff9fe000; " + ends not in notes["page"] or \
            notes["another"] != notes["probe alone"] or "12544 bytes below the stack pointer" not in words:
        return failed("runline: rows %s; notes %s; words %r" % (rows, notes, words))
    return passed("runline: the port runtime's stack overflow line read (a kept stack's ends and callers, a thread "
                  "with none); a fault 12544 bytes below the stack pointer named a stack overflow by it, one in the "
                  "stack pointer's page given its stack's ends too, a line of another address taken for nothing: %s" %
                  notes["probe"])


def check_run_order(link, out):
    """run-order.tsv of a run with --run-through: the missing functions alone, in the order of their calls, without the
    report's row for --stack-limit, which comes before them."""
    err = "".join("port link: missing %s [%s]\nport link: called from 0x%08x\n" % call for call in (
        ("platform: one()", "_one", 0x1001), ("game: two()", "_two", 0x1002)))
    lists = {}
    stand_in = types.SimpleNamespace(args=types.SimpleNamespace(run=1, run_through=True), run_note="",
                                     write_list=lambda name, head, rows: lists.update({name: list(rows)}))
    report = link.Report(stand_in, types.SimpleNamespace(ended={}, err=err), out, (None, None, None))
    report.where = lambda at: "0x%08x" % at
    report.row("stack limit", "200 KB", "the run's soft stack limit")
    report.say_missing()
    want = [(1, "platform", "one()", "_one", "0x00001000"), (2, "game", "two()", "_two", "0x00001001")]
    if lists.get("run-order.tsv") != want:
        return failed("runorder: %s, not %s" % (lists.get("run-order.tsv"), want))
    return passed("runorder: run-order.tsv has the missing functions a run went through, in their order, and nothing else")


def check_stack_limit(link, out):
    """--stack-limit with no game run: the run's soft stack limit is the one asked for, set in the started process alone
    (a shell run by Run.go says it; the test's own is unchanged, and a run without the option gets the test's), and the
    option is refused before anything is built without --run or under the least."""
    sdir = out / "stacklimit"
    sdir.mkdir(parents=True, exist_ok=True)
    before = resource.getrlimit(resource.RLIMIT_STACK)
    shell = shutil.which("sh") or "/bin/sh"
    limited, plain = ((run.status, run.out) for run in (link.Run(shell, sdir, 20, ["-c", "ulimit -s"], stack_limit=limit).go()
                                                        for limit in (200 * 1024, None)))
    own = "unlimited" if before[0] == resource.RLIM_INFINITY else str(before[0] // 1024)
    # Keep both --check-tools replies in the diagnostic. refusals_missed reports only failures and requires a tag.
    script = str(ROOT / "port" / "link.py")
    said = []
    for opts, want in ((["--stack-limit", "100"], "--stack-limit goes with --run"),
                       (["--run", "1", "--stack-limit", str(link.STACK_LIMIT_LEAST - 1)], "the least is %d KB" %
                        link.STACK_LIMIT_LEAST)):
        p = subprocess.run([sys.executable, script, "--check-tools"] + opts, capture_output=True, text=True,
                           cwd=str(ROOT), timeout=120)
        said.append((p.returncode, want in p.stderr, p.stderr.strip()[-200:]))
    if limited != (0, "200\n") or plain != (0, own + "\n") or \
            resource.getrlimit(resource.RLIMIT_STACK) != before or any(r != 1 or not ok for r, ok, _ in said):
        return failed("stacklimit: limited %r, plain %r (link.py's own %s), refusals %s" % (
            limited, plain, own, said))
    return passed("stacklimit: --stack-limit 200 gives the run 200 KB (link.py's own %s, kept, and a run without it "
                  "gets that); without --run and under %d KB it is refused before anything is built" % (
                      own, link.STACK_LIMIT_LEAST))


def check_fault_pages(link):
    """Check the push below a page boundary, the last accepted page and the page fault error bits."""
    write, trap = link.PAGE_WRITE, link.PAGE_FAULT_TRAP
    # A push from 0x2000 lands on the page at 0x1000. The last accepted page starts one MiB above it.
    boundaries = ((0xfff, write, False), (0x1000, write, True), (0x1fff, write | link.PAGE_PRESENT, False),
                  (0x101fff, write, True), (0x102000, write, False))
    for number in (link.BUS_ERROR, link.SEGMENTATION_FAULT):
        access = [link.fault_access(number, error, trap) for error in (0, write, write | link.INSTRUCTION_FETCH, None)]
        if access != ["read", "write", "call", None]:
            return failed("fault pages: signal %s gave %r" % (number, access))
        for address, error, want in boundaries:
            if link.stack_overflow_at(number, address, error, trap, 0x2000) != want:
                return failed("fault pages: signal %s at %#x, error %d" % (number, address, error))
    note = link.fault_note(link.SEGMENTATION_FAULT, 0, 0x1ffc, write, trap, overflow=0x2000)
    if "just below" not in note or "page past it, 0x2000" not in note or \
            link.fault_access(link.ILLEGAL_INSTRUCTION, 0, trap) is not None:
        return failed("fault pages: " + note)
    return passed("fault pages: read, write, instruction fetch and stack overflow boundaries")


def check_elf_sections(case, link, out):
    """Check the offsets, stand-in sizes and alignments read from an ELF object, also with an extended section count.
    This test extends both fields. The ELF header has 0 as the section count and 0xffff as the section name table index.
    Section header 0 holds the real numbers. object_alignments follows them. elf_symbols returns None, which leaves the
    symbols to nm and readelf, and data_offsets finds nothing."""
    folder = fresh(out / "elf-sections")
    assembly = folder / "offsets.s"
    limit = link.GLOBAL_OFFSET_LIMIT
    assembly.write_text(".data\n.balign 16\n.globl slot\n.type slot,@object\nslot:\n"
                        f".long missing+4, missing+{limit - 1}, missing+{limit}, missing-1\n")
    obj = case.built(case.asm, folder / "offsets.o", assembly)
    # Keep the expected 16 MiB cutoff and 16-byte access independent of the linker's size estimates.
    if link.data_offsets([obj], ["missing"]) != {"missing": (1 << 24) - 1}:
        return failed("ELF sections: wrong highest offset")
    if link.stand_in_size((None, None, None), 8192, [], 0)[0] != 8192 + 16:
        return failed("ELF sections: missing room for access at the last offset")
    data = bytearray(obj.read_bytes())
    offset, = struct.unpack_from("<I", data, whole.ELF_SECTION_TABLE_OFFSET)
    count_offset = whole.ELF_SECTION_STRIDE_OFFSET + 2  # The count follows the two-byte entry size.
    count, strings = struct.unpack_from("<HH", data, count_offset)
    struct.pack_into("<HH", data, count_offset, 0, link.SHN_XINDEX)
    # Section header zero stores the count in its size field at byte 20 and the name table index in the next field.
    struct.pack_into("<II", data, offset + 20, count, strings)
    obj.write_bytes(data)
    if link.elf_symbols(data) is not None or link.data_offsets([obj], ["missing"]) or \
            link.object_alignments(obj).get("slot") != (16, ".data"):
        return failed("ELF sections: extended section count or name index")
    return passed("ELF sections: extended indexes, exclusive offset limit and fallback size")


def check_rela_offsets(link):
    """Only matching symbols need their RELA addends, which are signed and stored in the entry."""
    names = b"wanted\0other\0"
    symbols = b"".join(link.ELF_SYMBOL_ENTRY.pack(at, 0, 0, 0, 0, 0) for at in (0, names.index(b"other")))
    entries = b"".join(whole.ELF_RELA.pack(0, link.R_386_32, add) for add in (-1, 17))
    # The last reference names the other symbol and ends just before its addend.
    entries += whole.ELF_REL.pack(0, (1 << 8) | link.R_386_32)
    data = names + symbols + entries
    section = types.SimpleNamespace
    sections = [section(kind=0, start=0), section(kind=link.SHT_SYMTAB, start=len(names), link=0),
                section(kind=link.SHT_RELA, start=len(names + symbols), length=3 * whole.ELF_RELA.size, link=1, of=0)]
    with link.replaced(read_elf_object=lambda path: data, elf_section_table=lambda data: (),
                       elf_sections=lambda data: sections):
        offsets = link.data_offsets(["object"], ["wanted"])
    return verdict("RELA offsets", [] if offsets == {"wanted": 17} else [str(offsets)],
                   "signed addends and an unrelated entry cut short")
