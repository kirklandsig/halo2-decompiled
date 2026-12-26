"""port/compat/console_code/console_program.py: the console's program as tools/check.py links it, and what its functions work
on, read from its code and its map."""

import bisect
import collections
import re
import struct
import subprocess

import same_code

MATHEMATICS = re.compile(r"__CI\w+|__ftol2?|_fmod")     # the C library's, as the console's compiler calls them
STEP = re.compile(r"(?:mul|add|sub|div|sqrt)ss|f(?:mul|add|sub|div|sqrt|sin|cos|patan|imul|iadd|idiv|isub)\w*")
INSTRUCTION = re.compile(r"\s*([0-9a-f]+):\t(\S+)\s*([^<]*)")
SYMBOL = re.compile(r"^ *[0-9a-f]{4}:[0-9a-f]{8} +(\S+) +([0-9a-f]{8}) (f?)", re.M)
ADDRESS = re.compile(r"0x([0-9a-f]{6,8})\b")
NOT_ALONE = re.compile(r"rdtsc|int|in|out|hlt|cli|sti|wbinvd|(?:rd|wr)msr")


class Console:
    """The console's program: its functions by address, their code, and its variables."""

    def __init__(self, program, names):
        data = program.read_bytes()
        head, = struct.unpack_from("<I", data, 0x3c)
        count, = struct.unpack_from("<H", data, head + 6)
        size, = struct.unpack_from("<H", data, head + 20)
        self.base, self.size = (struct.unpack_from("<I", data, head + 24 + at)[0] for at in (28, 56))
        self.parts, self.variables = [], []              # (address, place in the file, size, written to); where variables are
        for i in range(count):
            room, at, length, place = struct.unpack_from("<4I", data, head + 24 + size + 40 * i + 8)
            flags, = struct.unpack_from("<I", data, head + 24 + size + 40 * i + 36)
            self.parts.append((self.base + at, place, min(room, length), flags >> 31))
            if flags >> 31:
                self.variables.append(range(self.base + at, self.base + at + room))
        self.name, functions = {}, set()
        for name, address, function in SYMBOL.findall(program.with_suffix(".map").read_text(errors="replace")):
            self.name.setdefault(int(address, 16), same_code.plain(names.decorated(name)))
            if function:
                functions.add(int(address, 16))
        self.starts, self.named = sorted(functions), sorted(self.name)
        self.code = self.read_code(program)
        self.facts = {}

    def read_code(self, program):
        code = collections.defaultdict(list)
        text = subprocess.run(["objdump", "-d", "-M", "intel", "--no-show-raw-insn", str(program)], capture_output=True,
                              text=True).stdout
        for line in text.splitlines():
            m = INSTRUCTION.match(line)
            if m:
                code[self.function_at(int(m.group(1), 16))].append((m.group(2), m.group(3).strip()))
        return code

    def function_at(self, address):
        return self.starts[max(bisect.bisect_right(self.starts, address) - 1, 0)]

    def variable_at(self, address):
        """(start, distance from it) of an address in the variable that has the last name before it"""
        start = self.named[bisect.bisect_right(self.named, address) - 1]
        return start, address - start

    def read_function(self, start):
        """(functions it calls, variables it names, float steps, arguments it takes off the stack), None instead of the first
        where it does what a call alone cannot show: a call through a pointer, the clock"""
        calls, variables, steps, ends = set(), set(), 0, set()
        for word, operands in self.code[start]:
            steps += bool(STEP.fullmatch(word))
            target = word[0] in "cj" and re.fullmatch(r"0x([0-9a-f]+)", operands)       # (a call or a jump)
            if word == "ret":
                ends.add(int(operands or "0", 16) // 4)
            if NOT_ALONE.fullmatch(word) or word == "call" and not target or "fs:" in operands or \
                    word == "jmp" and not target and "*4" not in operands:
                calls = None
            elif target and calls is not None and (word == "call" or self.function_at(int(target.group(1), 16)) != start):
                calls.add(int(target.group(1), 16))
            if calls is None:
                break
            variables.update(self.variable_at(int(a, 16)) for a in ADDRESS.findall(operands)
                             if any(int(a, 16) in part for part in self.variables))
        return calls, variables, steps, ends.pop() if len(ends) == 1 else None

    def works_on(self, start):
        """{variable: how far from its start} that a function and all that it calls use; None where it calls what a test cannot
        run"""
        seen, todo, variables = set(), [start], {}
        while todo:
            function = todo.pop()
            if function in seen or MATHEMATICS.fullmatch(self.name.get(function, "")):
                continue
            seen.add(function)
            if function not in self.facts:
                self.facts[function] = self.read_function(function) if function in self.code else (None, (), 0, None)
            calls, named, _, _ = self.facts[function]
            if calls is None:
                return None
            for variable, distance in named:
                variables[variable] = max(distance, variables.get(variable, 0))
            todo += calls
        return variables
