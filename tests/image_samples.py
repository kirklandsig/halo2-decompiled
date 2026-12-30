"""Build synthetic code, linker maps, executables and disc images for the tool tests."""
import struct
from collections import Counter

import reduced
from linkmap import LinkMap
from xbe import CERT_USED, ENTRY_KEYS, Section
from xiso_extract import MAGIC, SECTOR


# For absolute fields with both targets outside their functions, the checker accepts retail addresses in [LO, HI).
LO, HI = 0x10000, 0x600000


def jump_table_function(base, order, case=b'\x90'):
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
    """Stand in for Pe with code at given addresses, absolute fixups and one section."""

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


def inline_ranking_sample(features, calls=None):
    """Return inventory rows and feature counts for ranking possible inlines.

    With 80 extra functions, a feature shared by three stays below the 5%
    cutoff. Each extra function has too few features to rank.
    """
    calls = calls or {}
    rows = {}
    for va in (0x1000, 0x2000, 0x3000, 0x4000):
        rows[va] = {'owner': 'game', 'size': '64', 'calls': calls.get(va, ''), 'source': '', 'status': 'matched'}
    counts = features.copy()
    for k in range(80):
        va = 0x10000 + k
        rows[va] = {'owner': 'game', 'size': '64', 'calls': ''}
        counts[va] = Counter({f'filler {k}': 1})
    return rows, counts


BASE = 0x10000
OFF_DEBUG_VA = 0x14C
OFF_DEBUG = 0x180
OFF_NAMES = 0x200
OFF_SECTIONS = 0x280
OFF_LIBS = 0x400
OFF_CERT = 0x500
OFF_RAW = 0x800


def _cstr(buf, off, text):
    """Write a null-terminated Latin-1 string at file offset off and return its virtual address."""
    raw = text.encode('latin-1') + b'\0'
    buf[off:off + len(raw)] = raw
    return BASE + off


def build_xbe(path, *, entry_va=0x11010, entry_kind='retail', debug_va=None,
              sections=None, libraries=(('XBOXKRNL', 1, 0, 5849, 0x4001),), nsec=None, tail=b''):
    """Write a synthetic XBE and return its path.

    Header pointers refer to bytes at file offset va - BASE. Each section
    supplies a name, virtual address and size, raw offset and size, and data.
    Override nsec to give the header a deliberately incorrect count.
    """
    if sections is None:
        sections = [('.text', 0x11000, 0x20, OFF_RAW, 0x10, b'\x90' * 0x10)]
    buf = bytearray(OFF_RAW + 0x40)
    buf[:4] = b'XBEH'
    struct.pack_into('<I', buf, 0x104, BASE)
    names_at = OFF_NAMES
    # The parser reads the first six 32-bit fields of each 56-byte section header.
    for i, (name, va, vsize, raw, rsize, data) in enumerate(sections):
        name_va = _cstr(buf, names_at, name)
        names_at += len(name) + 1
        # Allow an invalid raw offset in the header without allocating
        # enough memory to reach it. Data starting inside the buffer may extend it.
        if raw <= len(buf):
            buf[raw:raw + len(data)] = data
        struct.pack_into('<IIIIII', buf, OFF_SECTIONS + i * 56, 0, va, vsize, raw, rsize, name_va)
    if nsec is None:
        nsec = len(sections)
    for i, (name, major, minor, build, flags) in enumerate(libraries):
        off = OFF_LIBS + i * 16
        struct.pack_into('<8sHHHH', buf, off, name.encode('latin-1'), major, minor, build, flags)
    cert = bytearray(CERT_USED)
    struct.pack_into('<I', cert, 8, 0x4D530064)  # Title ID
    encoded = 'Halo 2'.encode('utf-16le')
    cert[0xC:0xC + len(encoded)] = encoded
    struct.pack_into('<I', cert, 0x9C, 0xFFFFFFFF)  # A canary catches reads one field early.
    struct.pack_into('<I', cert, 0xA0, 0x7)  # Region
    buf[OFF_CERT:OFF_CERT + len(cert)] = cert
    if debug_va is None:
        debug_va = _cstr(buf, OFF_DEBUG, r'c:\halo2\bin\halo2ship.exe')
    struct.pack_into('<IIII', buf, 0x114, 1_000_000_000,  # Timestamp
                     BASE + OFF_CERT, nsec, BASE + OFF_SECTIONS)
    key = ENTRY_KEYS.get(entry_kind, 0)
    struct.pack_into('<I', buf, 0x128, (entry_va ^ key) & 0xFFFFFFFF)
    struct.pack_into('<I', buf, OFF_DEBUG_VA, debug_va)
    struct.pack_into('<II', buf, 0x160, len(libraries), BASE + OFF_LIBS if libraries else 0)
    buf.extend(tail)
    path.write_bytes(buf)
    return path


XDVDFS_HEADER_OFFSET = 32 * SECTOR
XDVDFS_HEADER_SIZE = len(MAGIC) + 8  # The signature precedes the root sector and byte count.


def xiso_with_root(root_sector, root_bytes, extra_sectors):
    """Build an XISO partition with a root directory and data keyed by sector."""
    sectors = {root_sector: root_bytes, **extra_sectors}
    size = max(XDVDFS_HEADER_OFFSET + XDVDFS_HEADER_SIZE, (max(sectors) + 1) * SECTOR)
    image = bytearray(size)
    metadata = XDVDFS_HEADER_OFFSET + len(MAGIC)
    image[XDVDFS_HEADER_OFFSET:metadata] = MAGIC
    struct.pack_into('<II', image, metadata, root_sector, len(root_bytes))
    for sector, data in sectors.items():
        start = sector * SECTOR
        image[start:start + len(data)] = data
    return bytes(image)
