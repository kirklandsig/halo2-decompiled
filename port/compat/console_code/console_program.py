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
FLOAT_ARITHMETIC = re.compile(r"(?:mul|add|sub|div|sqrt)ss|f(?:mul|add|sub|div|sqrt|sin|cos|patan|imul|iadd|idiv|isub)\w*")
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

    def read_sections(self, data):
        """Read the 32-bit Portable Executable (PE) headers for the image bounds and writable ranges."""
        # Byte offsets in the DOS header, PE header, optional header and section record, respectively.
        PE_HEADER_POINTER = 0x3c
        SECTION_COUNT, OPTIONAL_HEADER_SIZE, OPTIONAL_HEADER_START = 6, 20, 24
        IMAGE_BASE, IMAGE_SIZE = 28, 56
        VIRTUAL_SIZE, CHARACTERISTICS = 8, 36
        SECTION_RECORD_SIZE = 40
        SECTION_WRITABLE_BIT = 31

        pe_header, = struct.unpack_from("<I", data, PE_HEADER_POINTER)
        section_count, = struct.unpack_from("<H", data, pe_header + SECTION_COUNT)
        optional_header_size, = struct.unpack_from("<H", data, pe_header + OPTIONAL_HEADER_SIZE)
        optional_header = pe_header + OPTIONAL_HEADER_START
        self.base, = struct.unpack_from("<I", data, optional_header + IMAGE_BASE)
        self.size, = struct.unpack_from("<I", data, optional_header + IMAGE_SIZE)
        section_table = optional_header + optional_header_size

        # Each part gives its load address, file offset, byte count and writable flag.
        # Variables can also occupy the space beyond the file data in a writable part.
        self.parts, self.variables = [], []
        for i in range(section_count):
            section = section_table + i * SECTION_RECORD_SIZE
            virtual_size, relative_address, file_size, file_offset = struct.unpack_from(
                "<4I", data, section + VIRTUAL_SIZE)
            flags, = struct.unpack_from("<I", data, section + CHARACTERISTICS)
            address = self.base + relative_address
            writable = flags >> SECTION_WRITABLE_BIT
            self.parts.append((address, file_offset, min(virtual_size, file_size), writable))
            if writable:
                self.variables.append(range(address, address + virtual_size))

    def __init__(self, program, names):
        self.read_sections(program.read_bytes())
        self.name, functions = {}, set()
        for name, address_text, function in SYMBOL.findall(program.with_suffix(".map").read_text(errors="replace")):
            address = int(address_text, 16)
            self.name.setdefault(address, same_code.plain(names.decorated(name)))
            if function:
                functions.add(address)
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
            if table:
                table_address = int(table.group(1), 16)
                if self.function_at(table_address) == function:
                    tables[function] = min(table_address, tables.get(function, self.base + self.size))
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
        calls, variables, float_operations, ends = set(), set(), 0, set()
        for _, word, operands in self.code[start]:
            float_operations += bool(FLOAT_ARITHMETIC.fullmatch(word))
            target = word[0] in "cj" and re.fullmatch(r"0x([0-9a-f]+)", operands)       # (a call or a jump)
            if word == "ret":
                ends.add(int(operands or "0", 16) // 4)
            if (NOT_ALONE.fullmatch(word) or "fs:" in operands or
                    (word == "call" and not target) or
                    (word == "jmp" and not target and "*4" not in operands)):
                calls = None
                break
            if target:
                destination = int(target.group(1), 16)
                if word == "call" or self.function_at(destination) != start:
                    calls.add(destination)
            for candidate in ADDRESS.findall(operands):
                address = int(candidate, 16)
                if any(address in part for part in self.variables):
                    variables.add(self.variable_at(address))
        return calls, variables, float_operations, ends.pop() if len(ends) == 1 else None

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
