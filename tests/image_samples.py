"""Synthetic code, relocations and maps for checker and audit tests."""
import reduced
from linkmap import LinkMap
from xbe import Section


# For absolute fields with both targets outside their functions, the checker accepts retail addresses in [LO, HI).
LO, HI = 0x10000, 0x600000


def _jump_table_function(base, order, case=b'\x90'):
    """Build an x86 jump through a table at base + 12.

    The one-byte instruction case, a nop and a ret start at offsets 7, 8
    and 9. Two bytes of fill follow. Each offset in order becomes an
    absolute address in the table.
    """
    body = bytes.fromhex('ff2485') + (base + 12).to_bytes(4, 'little') + case + bytes.fromhex('90' 'c3')
    return body + bytes.fromhex('9090') + b''.join((base + o).to_bytes(4, 'little') for o in order)


# Absolute address fields in the jump instruction and the three table entries.
JUMP_TABLE_FIELDS = {0x401000 + 3, 0x401000 + 12, 0x401000 + 16, 0x401000 + 20}


class FakeImage:
    """A Pe stand-in: code at given addresses, absolute fixups, one section."""

    def __init__(self, code, fixups=()):
        self.code, self.fixups = code, set(fixups)
        self.sections = [Section('.text', 0x401000, 0x100, 0, 0x100, 0)]

    def read(self, va, size):
        """Read size bytes at virtual address va, filling gaps with 0xcc."""
        out = bytearray(b'\xcc' * size)
        for start, data in self.code.items():
            for i, b in enumerate(data):
                if 0 <= start + i - va < size:
                    out[start + i - va] = b
        return bytes(out)


def image(text, code, fixups=()):
    """Build a reduced.Image from linker map text, code bytes keyed by
    virtual address and the addresses of absolute fixups.
    """
    return reduced.Image(LinkMap(text), FakeImage(code, fixups))


def call(source, target):
    """Encode an x86 call at source. Its displacement is relative to the
    address just past the five-byte instruction.
    """
    return bytes.fromhex('e8') + ((target - (source + 5)) & 0xFFFFFFFF).to_bytes(4, 'little')
