"""Synthetic code, relocations and maps for checker and audit tests."""
import reduced
from linkmap import LinkMap
from xbe import Section


LO, HI = 0x10000, 0x600000


def _jump_table_function(base, order, case=b'\x90'):
    """jmp [eax*4+table]; three case bodies (case, nop, ret); two bytes of fill; a table of three absolute
    entries at offset 12, pointing at the case bodies in order."""
    body = bytes.fromhex('ff2485') + (base + 12).to_bytes(4, 'little') + case + bytes.fromhex('90' 'c3')
    return body + bytes.fromhex('9090') + b''.join((base + o).to_bytes(4, 'little') for o in order)


JUMP_TABLE_FIELDS = {0x401000 + 3, 0x401000 + 12, 0x401000 + 16, 0x401000 + 20}


class FakeImage:
    """A Pe stand-in: code at given addresses, absolute fixups, one section."""

    def __init__(self, code, fixups=()):
        self.code, self.fixups = code, set(fixups)
        self.sections = [Section('.text', 0x401000, 0x100, 0, 0x100, 0)]

    def read(self, va, size):
        out = bytearray(b'\xcc' * size)
        for start, data in self.code.items():
            for i, b in enumerate(data):
                if 0 <= start + i - va < size:
                    out[start + i - va] = b
        return bytes(out)


def image(text, code, fixups=()):
    """A reduced.Image over a map text and FakeImage code."""
    return reduced.Image(LinkMap(text), FakeImage(code, fixups))


def call(source, target):
    return bytes.fromhex('e8') + ((target - (source + 5)) & 0xFFFFFFFF).to_bytes(4, 'little')
