"""Generate stand-ins for missing functions and globals and a handler that reports faults.
standins_text fills in missing_code.s and adds functions that report their calls and zero-filled globals."""

import re
from pathlib import Path

from .fault_report import FAULT_REGISTERS
from .missing_globals import GLOBAL_ALIGN
from .names import CC_RE, decorated_c_name, nonstatic_member, split_signature
from .objects import STACK_NOTE
from .run_endings import FAULT_SIGNALS, FRAME_LINKS, FRAME_SPAN, STACK_WORDS, STOP_EXIT, TIME_SIGNAL
from .source_index import split_top


def registers_text():
    """Return (code, data) for the fault handler's line of register values in hex.
    The context pointer is the handler's third argument, at 12(%esp) after the return address,
    signal number and signal information pointer. Each FAULT_REGISTERS offset selects a register
    in that context. port_link_hex8 takes the low four bits first, so it writes backward from
    the last of eight digits, seven bytes past the label."""
    code, data = [], ['port_link_regs:\n\t.ascii\t"port link: registers %s 0x"\n' % FAULT_REGISTERS[0][0]]
    for i, (reg, off) in enumerate(FAULT_REGISTERS):
        code.append("\tmovl\t12(%%esp), %%eax\n\tmovl\t%d(%%eax), %%eax\n"
                    "\tmovl\t$port_link_regs_%s + 7, %%edi\n\tcall\tport_link_hex8\n" % (off, reg))
        tail = (" %s 0x" % FAULT_REGISTERS[i + 1][0]) if i + 1 < len(FAULT_REGISTERS) else "\\n"
        data.append('port_link_regs_%s:\n\t.ascii\t"00000000%s"\n' % (reg, tail))
    data.append("port_link_regs_end:\n")
    return "".join(code), "".join(data)


# System call 174 installs one signal handler. The placeholders are the signal number and action label.
# ESI gives the size of the kernel signal mask in bytes.
INSTALL_ONE = """	movl	$174, %%eax
	movl	$%d, %%ebx
	movl	$%s, %%ecx
	xorl	%%edx, %%edx
	movl	$8, %%esi
	int	$0x80
"""


def asm_string(s):
    """Escape backslashes and double quotes for an assembly or C string.
    The caller supplies the surrounding quotes."""
    return s.replace("\\", "\\\\").replace('"', '\\"')


def standins_text(functions, through=False, globals_=(), names=None, words=STACK_WORDS):
    """Generate stand-ins.s, including the fault handler and missing definitions.
    functions contains (mangled name, demangled name, group, bytes to pop or None, floating-point result).
    globals_ contains (mangled name, bytes).

    A missing function reports the call and stops the program. With --run-through, a function with
    a known pop count reports its first call and clears EAX and EDX on every return.
    Concurrent calls can report it more than once.
    It also returns floating-point zero when the name identifies a floating-point result.
    names maps mangled names to assembly labels. Messages keep the original names.
    words sets the number of stack words in a fault report."""
    names = names or {}
    registers, register_data = registers_text()
    actions = [(number, "port_link_action") for number in FAULT_SIGNALS] + [(TIME_SIGNAL, "port_link_time_action")]
    text = (Path(__file__).with_name("missing_code.s")).read_text()
    for mark, value in (("EXIT", STOP_EXIT), ("WORDS", int(words)), ("FRAMES", FRAME_LINKS), ("SPAN", FRAME_SPAN),
                        ("REGS", registers), ("REGDATA", register_data), ("TIMESIG", TIME_SIGNAL),
                        ("INSTALL", "".join(INSTALL_ONE % action for action in actions))):
        text = text.replace("@%s@" % mark, str(value))

    body, data, flags = [], [], []
    for k, (mangled, demangled, group, pop, float_result) in enumerate(functions):
        msg = "port link: missing %s: %s [%s]\n" % (group, demangled, mangled)
        label = names.get(mangled, mangled)
        body.append('\t.globl\t"%s"\n\t.type\t"%s", @function\n"%s":\n' % (label, label, label))
        body.append("\tmovl\t$.Lport_link_m%d, %%ecx\n\tmovl\t$%d, %%edx\n" % (k, len(msg.encode())))
        if through and pop is not None:
            body.append("\tcmpb\t$0, .Lport_link_f%d\n\tjne\t1f\n\tmovb\t$1, .Lport_link_f%d\n"
                        "\tcall\tport_link_note\n1:\txorl\t%%eax, %%eax\n\txorl\t%%edx, %%edx\n%s"
                        "\tret%s\n" % (k, k, "\tfldz\n" if float_result else "", "\t$%d" % pop if pop else ""))
            flags.append(".Lport_link_f%d:\n\t.byte\t0\n" % k)
        else:
            body.append("\tjmp\tport_link_stop\n")
        data.append('.Lport_link_m%d:\n\t.ascii\t"%s\\n"\n' % (k, asm_string(msg[:-1])))
    return text + "\t.text\n" + "".join(body) + "\t.section .rodata\n" + "".join(data) + \
        ("\t.data\n" + "".join(flags) if flags else "") + \
        global_standins_text([(names.get(n, n), b) for n, b in globals_]) + STACK_NOTE


ARG4_TYPES = {"bool", "char", "signed char", "unsigned char", "short", "unsigned short", "int",
              "unsigned int", "long", "unsigned long", "float", "wchar_t", "__wchar_t"}
ARG8_TYPES = {"double", "long double", "__int64", "unsigned __int64", "long long", "unsigned long long"}


def callee_pops(mangled, demangled, ms_names, cdecl_default):
    """Return (argument bytes the callee pops, whether the name indicates a floating-point result).
    A pop count of None means the stand-in must stop. A Linux name gives no calling convention,
    so assume zero bytes only when cdecl_default says all calls use cdecl."""
    decorated = decorated_c_name(mangled) if ms_names else None
    if decorated:
        _, convention, count = decorated
        n = int(count)
        # assume a fast C call passes its first two dwords in registers
        return (n if convention == "__stdcall" else max(0, n - 8)), False
    if not ms_names:
        return (0 if cdecl_default else None), False
    if not mangled.startswith("?"):
        return 0, False                     # an undecorated Microsoft C name is a C call
    sig = split_signature(demangled)
    if sig is None:
        return None, False
    head, params, const = sig
    conv = (re.findall(r"\b__(\w+call)\b", head) or ["cdecl"])[-1]
    ret = re.sub(r"^\s*(?:(?:public|private|protected):\s*)?(?:(?:virtual|static)\s+)?", "", head)
    ret = CC_RE.split(ret, maxsplit=1)[0].strip()
    float_result = ret in ("float", "double", "long double")
    if re.match(r"(struct|union|class)\s", ret) and "*" not in ret and "&" not in ret:
        return None, False                  # a result by value: its size decides how it returns
    if conv == "cdecl":
        return 0, float_result

    # Each pair gives the argument's size and whether it must stay on the stack under __fastcall.
    sizes = []
    for a in ([] if params.strip() in ("", "void") else split_top(params)):
        a = a.strip()
        if "*" in a or "&" in a:
            sizes.append((4, False))
            continue
        without_const = re.sub(r"\bconst\b", "", a).strip()
        # Only the four-byte type test also ignores volatile.
        if re.sub(r"\bvolatile\b", "", without_const).strip() in ARG4_TYPES or a.startswith("enum "):
            sizes.append((4, without_const == "float"))
        elif without_const in ARG8_TYPES:
            sizes.append((8, True))
        else:
            return None, float_result       # the name gives no usable argument size

    # __thiscall passes the object in ECX. Count it as the first argument for __stdcall and __fastcall.
    if nonstatic_member(head) and conv in ("stdcall", "fastcall"):
        sizes.insert(0, (4, False))
    if conv == "fastcall":
        regs, total = 0, 0
        for size, stack_only in sizes:
            if size == 4 and not stack_only and regs < 2:
                regs += 1
            else:
                total += size
        return total, float_result
    return sum(sz for sz, _ in sizes), float_result


def global_standins_text(globals_):
    """The zero-filled stand-ins for [(mangled, bytes)], in .bss."""
    if not globals_:
        return ""
    body = ["\t.bss\n"]
    for n, size in globals_:
        body.append('\t.p2align\t%d\n\t.globl\t"%s"\n\t.type\t"%s", @object\n\t.size\t"%s", %d\n'
                    '"%s":\n\t.zero\t%d\n' % (GLOBAL_ALIGN.bit_length() - 1, n, n, n, size, n, size))
    return "".join(body)
