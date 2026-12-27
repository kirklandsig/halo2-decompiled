"""Find the registers in which a function of the console's program takes its arguments.

The console's linker saw every caller of a function and chose the registers as it liked. A register belongs to the arguments
if the code can read it before writing it. A push that saves a register or makes room does not count. A bit of the result
stands for each: bits 0 to 5 for the whole-number registers in call.h's order, bits 8 to 15 for xmm0 to xmm7."""

import re

WHOLE = ("eax", "ecx", "edx", "ebx", "esi", "edi")
SHORT = {name: place for place, names in enumerate((("ax", "al", "ah"), ("cx", "cl", "ch"), ("dx", "dl", "dh"),
                                                    ("bx", "bl", "bh"), ("si",), ("di",))) for name in names}
BITS = {**{name: 1 << place for place, name in enumerate(WHOLE)}, **{name: 1 << place for name, place in SHORT.items()},
        **{"xmm%d" % i: 1 << 8 + i for i in range(8)}}
NAME = re.compile(r"\b(%s)\b" % "|".join(BITS))
# these write their first operand without reading it
ONLY_WRITES = re.compile(r"mov\w*|lea|pop|cvt\w+|(?:sqrt|rcp|rsqrt)[sp]s|set\w+|fnstsw")
# what instructions read and write besides their operands
HIDDEN = {"cdq": ("eax", "edx"), "cwde": ("eax", ""), "idiv": ("eax edx", "eax edx"), "div": ("eax edx", "eax edx"),
          "mul": ("eax", "eax edx"), "sahf": ("eax", ""), "stos": ("eax ecx edi", ""), "movs": ("ecx esi edi", ""),
          "rep": ("eax ecx esi edi", ""), "repz": ("eax ecx esi edi", ""), "repnz": ("eax ecx edi", "")}
RESULT = BITS["eax"] | BITS["xmm0"]


def bits(text):
    """the registers that a text names"""
    found = 0
    for name in NAME.findall(text):
        found |= BITS[name]
    return found


def reads_and_writes(word, operands):
    """the registers that an instruction reads and those that it writes; calls and jumps are not asked for"""
    if word in HIDDEN:
        read, written = map(bits, HIDDEN[word])
        return read | bits(operands), written
    first, _, rest = operands.partition(",")
    if "[" in first or not NAME.fullmatch(first):
        return bits(operands), 0
    clears = word in ("xor", "xorps", "sub", "pxor") and first == rest or word == "or" and rest == "0xffffffff"
    if clears or ONLY_WRITES.fullmatch(word) or word == "imul" and rest.count(","):
        return 0 if clears else bits(rest), bits(first)
    return bits(operands), 0 if word in ("cmp", "test", "comiss", "ucomiss") else bits(first)


class Registers:
    """Works out the registers of functions, given their code: {start: [(address, instruction, operands)]}."""

    def __init__(self, code):
        self.code, self.known = code, {}

    def taken_by(self, start):
        """the registers that a function reads before it writes them; none for one that calls itself on the way"""
        if start not in self.known:
            self.known[start] = 0
            self.known[start] = self.work_out(self.code.get(start, ()))
        return self.known[start]

    def work_out(self, code):
        """what the code needs at its start: from the end backwards, until nothing changes any more"""
        places = {address: i for i, (address, _, _) in enumerate(code)}
        restored = {operands for _, word, operands in code if word == "pop"}
        steps, opening = [], True
        for i, (_, word, operands) in enumerate(code):
            opening = opening and (word == "push" or word == "sub" and operands.startswith("esp"))
            saves = word == "push" and (opening or operands in restored)
            steps.append((0, 0, (i + 1,)) if saves else self.step(word, operands, places, i))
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
        """(registers read, registers written, where the code goes on) for one instruction"""
        if word == "ret":
            return 0, 0, ()
        target = word[0] in "cj" and re.fullmatch(r"0x([0-9a-f]+)", operands)
        if target and word == "call":
            return self.taken_by(int(target.group(1), 16)), RESULT, (i + 1,)
        if target:
            to = places.get(int(target.group(1), 16))
            on = () if word == "jmp" else (i + 1,)
            return (self.taken_by(int(target.group(1), 16)), 0, on) if to is None else (0, 0, on + (to,))
        if word == "jmp":
            return bits(operands), 0, None
        return (*reads_and_writes(word, operands), (i + 1,))
