"""Find the registers in which a function of the console's program takes its arguments.

The console's linker saw every caller of a function and chose the registers as it liked. A register belongs to the arguments
if the code can read it before writing it. A push that saves a register or makes room does not count. A bit of the result
stands for each: bits 0 to 5 for the whole-number registers in call.h's order, bits 8 to 15 for xmm0 to xmm7.

The code is what objdump prints. port/compat/console_code_registers_test.py has an example of each form that counts here."""

import re

WHOLE = ("eax", "ecx", "edx", "ebx", "esi", "edi")
KEPT = {"ebp", "ebx", "esi", "edi"}         # a function hands these back as it found them
SHORT = {name: place for place, names in enumerate((("ax", "al", "ah"), ("cx", "cl", "ch"), ("dx", "dl", "dh"),
                                                    ("bx", "bl", "bh"), ("si",), ("di",))) for name in names}
BITS = {**{name: 1 << place for place, name in enumerate(WHOLE)}, **{name: 1 << place for name, place in SHORT.items()},
        **{"xmm%d" % i: 1 << 8 + i for i in range(8)}}
NAME = re.compile(r"\b(%s)\b" % "|".join(BITS))
# these write their first operand without reading it
ONLY_WRITES = re.compile(r"mov\w*|lea|lods|pop|cvt\w+|(?:sqrt|rcp|rsqrt)[sp]s|set\w+|fnstsw")
# these read nothing of a register that is both their operands (sbb leaves the borrow alone)
CLEARS = ("xor", "xorps", "pxor", "sub", "sbb")
# what instructions read and write besides the operands that are printed
HIDDEN = {"cdq": ("eax", "edx"), "cwde": ("eax", ""), "idiv": ("eax edx", "eax edx"), "div": ("eax edx", "eax edx"),
          "mul": ("eax", "eax edx"), "sahf": ("eax", ""), "lahf": ("", "eax"), "rep": ("ecx", ""), "repz": ("ecx", ""),
          "repnz": ("ecx", "")}
# a register put into itself: bytes that only bring the loop behind them to a better address
FILLS = re.compile(r"(\w+),(?:\1|\[\1(?:\+eiz\*1)?\+0x0\])")
RESULT = BITS["eax"] | BITS["xmm0"]


def direct_target(word, operands):
    """Return the address of a direct call or jump, or None for any other instruction."""
    if word[0] in "cj" and re.fullmatch(r"0x[0-9a-f]+", operands):
        return int(operands, 16)
    return None


def bits(text):
    """the registers that a text names"""
    found = 0
    for name in NAME.findall(text):
        found |= BITS[name]
    return found


def reads_and_writes(word, operands):
    """the registers that an instruction reads and those that it writes; calls and jumps are not asked for"""
    first, _, rest = operands.partition(",")
    if word in ("mov", "lea") and FILLS.fullmatch(operands):
        return 0, 0
    if word == "imul" and not rest:
        word = "mul"                         # (the same registers, for numbers with a sign)
    if word in HIDDEN:
        read, written = map(bits, HIDDEN[word])
        return read | bits(operands), written
    if "[" in first or not NAME.fullmatch(first):
        return bits(operands), 0
    if word in CLEARS and first == rest or word == "or" and rest == "0xffffffff":
        return 0, bits(first)
    if ONLY_WRITES.fullmatch(word) or word == "imul" and rest.count(","):
        return bits(rest), bits(first)
    return bits(operands), 0 if word in ("cmp", "test", "comiss", "ucomiss") else bits(first)


def pushes_for_itself(code):
    """Return the indices of pushes that appear to save registers or make room for local variables.
    Treat a push of a register in KEPT as a save if a pop names it anywhere in the function.
    The console's compiler also pushes ecx at the start to make room for a variable.
    """
    restored = KEPT & {operands for _, word, operands in code if word == "pop"}
    found, opening = set(), True
    for i, (_, word, operands) in enumerate(code):
        opening = opening and (word == "push" and (operands in WHOLE or operands in KEPT) or
                               word == "sub" and operands.startswith("esp,") or (word, operands) == ("mov", "ebp,esp"))
        if word == "push" and (operands in restored or opening and operands == "ecx"):
            found.add(i)
    return found


class Registers:
    """Works out the registers of functions, given their code: {start: [(address, instruction, operands)]}."""

    def __init__(self, code):
        self.code, self.known = code, {}

    def taken_by(self, start):
        """Return the mask of registers the function can read before writing them.
        A lookup for a function still under analysis returns zero to break the recursion.
        The completed analysis replaces that temporary answer.
        """
        if start not in self.known:
            self.known[start] = 0
            self.known[start] = self.work_out(self.code.get(start, ()))
        return self.known[start]

    def work_out(self, code):
        """Return the mask of registers needed on entry to the function.

        needed[i] holds the registers needed before instruction i. Combine the needs
        of all possible next instructions, remove the registers this instruction
        writes, and add the ones it reads. Scan backward until no mask changes
        because a jump can lead back to an earlier instruction.
        """
        places = {address: i for i, (address, _, _) in enumerate(code)}
        for_itself = pushes_for_itself(code)
        steps = [(0, 0, (i + 1,)) if i in for_itself else self.step(word, operands, places, i)
                 for i, (_, word, operands) in enumerate(code)]
        behind_jumps = [i + 1 for i, (_, word, _) in enumerate(code[:-1]) if word in ("jmp", "ret")]
        needed, changed = [0] * (len(code) + 1), True
        while changed:
            changed = False
            for i in range(len(code) - 1, -1, -1):
                read, written, after = steps[i]
                later = 0
                for k in behind_jumps if after is None else after:       # (None: the jump of a switch)
                    later |= needed[k]
                now = read | later & ~written
                changed |= now != needed[i]
                needed[i] = now
        return needed[0]

    def step(self, word, operands, places, i):
        """Return (registers read, registers written, where the code goes on) for instruction i.
        The third is a tuple of indices into the function's code. It is None for the jump of a switch,
        whose cases can start behind any jmp or ret."""
        if word == "ret":
            return 0, 0, ()
        target = direct_target(word, operands)
        if target is not None:
            if word == "call":
                return self.taken_by(target), RESULT, (i + 1,)
            not_taken = () if word == "jmp" else (i + 1,)
            if target in places:
                return 0, 0, not_taken + (places[target],)
            return self.taken_by(target), 0, not_taken
        if word == "jmp":
            return bits(operands), 0, None
        return (*reads_and_writes(word, operands), (i + 1,))
