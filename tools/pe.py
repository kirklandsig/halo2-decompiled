"""Read a linked PE image with Pe(path).

The checker and game build use its virtual addresses, sections and relocations.
"""
import struct

from xbe import Section, Xbe


class Pe:
    """Read a PE32 image. read(va, size) returns bytes at a virtual address.
    fixups holds the virtual addresses of fields the loader relocates."""

    def __init__(self, path):
        data = self.data = open(path, 'rb').read()
        # The DOS header stores the file offset of the PE signature at 0x3C.
        pe, = struct.unpack_from('<I', data, 0x3C)
        # The four-byte signature precedes the 20-byte COFF header.
        # NumberOfSections and SizeOfOptionalHeader are at PE offsets 6 and 20.
        nsec, = struct.unpack_from('<H', data, pe + 6)
        opt = pe + 24
        base = self.base = struct.unpack_from('<I', data, opt + 28)[0]  # PE32 ImageBase
        table = opt + struct.unpack_from('<H', data, pe + 20)[0]
        self.sections = []
        for i in range(nsec):
            # Each 40-byte section header starts with an eight-byte name,
            # then virtual size, relative virtual address, raw size and file offset.
            vs, va, rs, ra = struct.unpack_from('<IIII', data, table + i * 40 + 8)
            self.sections.append(Section('', base + va, vs, ra, rs, 0))
        # Keep only HIGHLOW relocations, which adjust a 32-bit address.
        self.fixups = set()
        # PE32 data directories start at offset 96. Entry 5 gives the
        # relative virtual address and size of the base relocation table.
        rva, size = struct.unpack_from('<II', data, opt + 96 + 5 * 8)
        if rva:
            blocks = self.read(base + rva, size)
            # Each block has an eight-byte header followed by two-byte entries.
            block_offset = 0
            while block_offset + 8 <= size:
                page, length = struct.unpack_from('<II', blocks, block_offset)
                if length < 8:
                    break
                for k in range(8, length, 2):
                    # The high four bits give the type, the low twelve the offset in the page.
                    entry, = struct.unpack_from('<H', blocks, block_offset + k)
                    if entry >> 12 == 3:  # IMAGE_REL_BASED_HIGHLOW
                        self.fixups.add(base + page + (entry & 0xFFF))
                block_offset += length

    read = Xbe.read
