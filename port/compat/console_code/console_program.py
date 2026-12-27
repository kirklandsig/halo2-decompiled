"""Read the console executable and its link map. Find the functions that can run in isolation
and the global variables each test must supply."""

import bisect
import collections
import re
import struct
import subprocess

import same_code
from registers import Registers

MATHEMATICS = re.compile(r"__CI\w+|__ftol2?|_fmod")     # the C library's, as the console's compiler calls them
STEP = re.compile(r"(?:mul|add|sub|div|sqrt)ss|f(?:mul|add|sub|div|sqrt|sin|cos|patan|imul|iadd|idiv|isub)\w*")
INSTRUCTION = re.compile(r"\s*([0-9a-f]+):\t(\S+)\s*([^<]*)")
SYMBOL = re.compile(r"^ *[0-9a-f]{4}:[0-9a-f]{8} +(\S+) +([0-9a-f]{8}) (f?)", re.M)
TABLE = re.compile(r"\*4\+0x([0-9a-f]+)\]")
ADDRESS = re.compile(r"0x([0-9a-f]{6,8})\b")
NOT_ALONE = re.compile(r"rdtsc|int|in|out|hlt|cli|sti|wbinvd|(?:rd|wr)msr")


def instructions(program):
    """Yields (address, instruction, operands) for each line of a program's code."""
    lines = subprocess.run(["objdump", "-d", "-M", "intel", "--no-show-raw-insn", str(program)], capture_output=True,
                           text=True).stdout.splitlines()
    for m in filter(None, map(INSTRUCTION.match, lines)):
        yield int(m.group(1), 16), m.group(2), m.group(3).strip()


class Console:
    """The console's program: its functions by address, their code, and its variables."""

    def __init__(self, program, names):
        data = program.read_bytes()
        head, = struct.unpack_from("<I", data, 0x3c)
        count, = struct.unpack_from("<H", data, head + 6)
        size, = struct.unpack_from("<H", data, head + 20)
        self.base, self.size = (struct.unpack_from("<I", data, head + 24 + at)[0] for at in (28, 56))
        # Each part gives its load address, file offset, byte count and writable flag.
        # Variables can also occupy the space beyond the file data in a writable part.
        self.parts, self.variables = [], []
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
        self.registers = Registers(self.code)
        self.facts = {}

    def read_code(self, program):
        """{function: [(address, instruction, operands)]}, without the tables of a switch, which lie behind its function's code"""
        code, tables = collections.defaultdict(list), {}
        for address, word, operands in instructions(program):
            function = self.function_at(address)
            if address >= tables.get(function, address + 1):
                continue
            code[function].append((address, word, operands))
            table = word == "jmp" and TABLE.search(operands)
            if table and self.function_at(int(table.group(1), 16)) == function:
                tables[function] = min(int(table.group(1), 16), tables.get(function, self.base + self.size))
        return code

    def function_at(self, address):
        """Return the last function start at or below the address, or the first start if the address is lower."""
        return self.starts[max(bisect.bisect_right(self.starts, address) - 1, 0)]

    def variable_at(self, address):
        """Return the nearest symbol address at or below this address and the byte offset from it.
        Below the first symbol, this wraps to the last.
        """
        start = self.named[bisect.bisect_right(self.named, address) - 1]
        return start, address - start

    def read_function(self, start):
        """Return call targets, global references, float arithmetic count and stack words popped on return.

        If the function cannot run in isolation, the targets are None and the scan stops early.
        The stack count is None if the returns give no single answer.
        """
        calls, variables, steps, ends = set(), set(), 0, set()
        for _, word, operands in self.code[start]:
            steps += bool(STEP.fullmatch(word))
            target = word[0] in "cj" and re.fullmatch(r"0x([0-9a-f]+)", operands)       # (a call or a jump)
            if word == "ret":
                ends.add(int(operands or "0", 16) // 4)
            if NOT_ALONE.fullmatch(word) or word == "call" and not target or "fs:" in operands or \
                    word == "jmp" and not target and "*4" not in operands:
                calls = None
            elif target and calls is not None and (word == "call" or
                                                   self.function_at(int(target.group(1), 16)) != start):
                calls.add(int(target.group(1), 16))
            if calls is None:
                break
            variables.update(self.variable_at(int(a, 16)) for a in ADDRESS.findall(operands)
                             if any(int(a, 16) in part for part in self.variables))
        return calls, variables, steps, ends.pop() if len(ends) == 1 else None

    def works_on(self, start):
        """Map each global address to the largest byte offset used by this function or its callees.
        Return None if any function in the search cannot run in isolation.
        """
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
