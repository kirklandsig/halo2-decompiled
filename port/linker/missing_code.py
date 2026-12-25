"""Stand-ins for what a program still lacks: a function that reports itself, a zero-filled global."""

import re
from pathlib import Path

from .fault_report import FAULT_REGISTERS
from .missing_globals import GLOBAL_ALIGN
from .names import C_DECORATED_RE, split_signature
from .objects import STACK_NOTE
from .run_endings import FAULT_SIGNALS, FRAME_LINKS, FRAME_SPAN, STACK_WORDS, STOP_EXIT, TIME_SIGNAL
from .source_index import split_top


def registers_text():
    """(code, data) of the handler's registers line: each of FAULT_REGISTERS from the interrupted context, in hex."""
    code, data = [], ['port_link_regs:\n\t.ascii\t"port link: registers %s 0x"\n' % FAULT_REGISTERS[0][0]]
    for i, (reg, off) in enumerate(FAULT_REGISTERS):
        code.append("\tmovl\t12(%%esp), %%eax\n\tmovl\t%d(%%eax), %%eax\n"
                    "\tmovl\t$port_link_regs_%s + 7, %%edi\n\tcall\tport_link_hex8\n" % (off, reg))
        tail = (" %s 0x" % FAULT_REGISTERS[i + 1][0]) if i + 1 < len(FAULT_REGISTERS) else "\\n"
        data.append('port_link_regs_%s:\n\t.ascii\t"00000000%s"\n' % (reg, tail))
    data.append("port_link_regs_end:\n")
    return "".join(code), "".join(data)


INSTALL_ONE = """	movl	$174, %%eax
	movl	$%d, %%ebx
	movl	$%s, %%ecx
	xorl	%%edx, %%edx
	movl	$8, %%esi
	int	$0x80
"""


def asm_string(s):
    """Text for an assembler's or C's string."""
    return s.replace("\\", "\\\\").replace('"', '\\"')


def standins_text(functions, through=False, globals_=(), names=None, words=STACK_WORDS):
    """stand-ins.s for the missing functions, [(mangled, demangled, group, bytes the callee pops or None, returns a float)],
    and the missing globals, [(mangled, bytes)]. A stand-in ends the program; with through (--run-through) one whose argument
    bytes are known reports its first call only and returns zero, popping its arguments as its convention does. names
    ({mangled: link name}) gives the labels; the messages keep the real names. words: how many of the stack's words a fault's
    report lists."""
    names = names or {}
    registers, register_data = registers_text()
    actions = [(number, "port_link_action") for number in FAULT_SIGNALS] + [(TIME_SIGNAL, "port_link_time_action")]
    text = (Path(__file__).with_name("missing_code.s")).read_text()
    for mark, value in (("EXIT", STOP_EXIT), ("WORDS", int(words)), ("FRAMES", FRAME_LINKS), ("SPAN", FRAME_SPAN),
                        ("REGS", registers), ("REGDATA", register_data), ("TIMESIG", TIME_SIGNAL),
                        ("INSTALL", "".join(INSTALL_ONE % action for action in actions))):
        text = text.replace("@%s@" % mark, str(value))
    body, data, flags = [], [], []
    for k, (n, d, g, pop, fret) in enumerate(functions):
        msg = "port link: missing %s: %s [%s]\n" % (g, d, n)
        ln = names.get(n, n)
        body.append('\t.globl\t"%s"\n\t.type\t"%s", @function\n"%s":\n' % (ln, ln, ln))
        body.append("\tmovl\t$.Lport_link_m%d, %%ecx\n\tmovl\t$%d, %%edx\n" % (k, len(msg.encode())))
        if through and pop is not None:
            body.append("\tcmpb\t$0, .Lport_link_f%d\n\tjne\t1f\n\tmovb\t$1, .Lport_link_f%d\n"
                        "\tcall\tport_link_note\n1:\txorl\t%%eax, %%eax\n\txorl\t%%edx, %%edx\n%s"
                        "\tret%s\n" % (k, k, "\tfldz\n" if fret else "", "\t$%d" % pop if pop else ""))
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
    """(the bytes a missing function's own return would pop off the stack, whether it returns a float), from its name; (None,
    False) when the name does not tell: a structure by value, whose size it does not give, or a Linux name where not every
    function is a C call (cdecl_default)."""
    m = C_DECORATED_RE.match(mangled) if ms_names else None
    if m:
        n = int(mangled.rsplit("@", 1)[1])
        # a fast call's first two dword arguments travel in registers
        return (n if mangled.startswith("_") else max(0, n - 8)), False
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
    ret = re.split(r"\s+__\w+call\b", ret)[0].strip()
    fret = ret in ("float", "double", "long double")
    if re.match(r"(struct|union|class)\s", ret) and "*" not in ret and "&" not in ret:
        return None, False                  # a result by value: its size decides how it returns
    if conv == "cdecl":
        return 0, fret
    sizes = []
    for a in ([] if params.strip() in ("", "void") else split_top(params)):
        a = a.strip()
        if "*" in a or "&" in a:
            sizes.append((4, False))
        elif re.sub(r"\bconst\b|\bvolatile\b", "", a).strip() in ARG4_TYPES or a.startswith("enum "):
            sizes.append((4, re.sub(r"\bconst\b", "", a).strip() == "float"))
        elif re.sub(r"\bconst\b", "", a).strip() in ARG8_TYPES:
            sizes.append((8, True))
        else:
            return None, fret               # a structure by value
    # a member function's object: in ECX for __thiscall, the first argument for the others (on the stack for __stdcall, ECX
    # for __fastcall)
    member = bool(re.match(r"\s*(public|private|protected):", head)) and \
        not re.search(r"\bstatic\b", head)
    if member and conv in ("stdcall", "fastcall"):
        sizes.insert(0, (4, False))
    if conv == "fastcall":
        regs, total = 0, 0
        for size, not_reg in sizes:
            if size == 4 and not not_reg and regs < 2:
                regs += 1
            else:
                total += size
        return total, fret
    return sum(sz for sz, _ in sizes), fret


def global_standins_text(globals_):
    """The zero-filled stand-ins for [(mangled, bytes)], in .bss."""
    if not globals_:
        return ""
    body = ["\t.bss\n"]
    for n, size in globals_:
        body.append('\t.p2align\t%d\n\t.globl\t"%s"\n\t.type\t"%s", @object\n\t.size\t"%s", %d\n'
                    '"%s":\n\t.zero\t%d\n' % (GLOBAL_ALIGN.bit_length() - 1, n, n, n, size, n, size))
    return "".join(body)
