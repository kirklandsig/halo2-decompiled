"""Pytest checks how libsig identifies library functions despite relocated addresses.

The unit tests build COFF objects in memory. The two integration tests
require the Xbox SDK and retail XBE.
"""
import os
import struct

import pytest

from libsig import Signature, find, library_signatures, object_signatures

SECTION_CODE = 0x20
SECTION_EXECUTE = 0x20000000
SECTION_READ = 0x40000000
SYMBOL_FUNCTION = 0x20
STORAGE_EXTERNAL = 2


def coff(code, relocs, symbols):
    """Return an i386 COFF object with code in a single .text section.

    relocs contains (offset, type) pairs for ten-byte relocation records.
    symbols contains (name, offset) pairs for external functions. Both
    offsets are relative to the start of code.
    """
    nsyms = len(symbols)
    header_size, section_size = 20, 40
    raw = header_size + section_size
    rel = raw + len(code)
    symtab = rel + 10 * len(relocs)
    head = struct.pack('<HHIIIHH', 0x14C, 1, 0, symtab, nsyms, 0, 0)
    flags = SECTION_CODE | SECTION_EXECUTE | SECTION_READ
    sect = struct.pack('<8sIIIIIIHHI', b'.text', 0, 0, len(code), raw, rel, 0, len(relocs), 0, flags)
    body = code + b''.join(struct.pack('<IIH', off, 0, kind) for off, kind in relocs)
    syms = b''.join(struct.pack('<8sIhHBB', name.encode(), off, 1, SYMBOL_FUNCTION, STORAGE_EXTERNAL, 0)
                    for name, off in symbols)
    # The empty COFF string table contains only its four-byte length.
    return head + sect + body + syms + struct.pack('<I', 4)


def test_object_signature_masks_relocations():
    code = bytes.fromhex('55 8bec a1 00000000 5d c3')
    # The DIR32 relocation (0x06) covers the four-byte address after opcode A1.
    sigs = object_signatures(coff(code, [(4, 0x06)], [('_f', 0)]))
    assert len(sigs) == 1 and sigs[0].name == '_f'
    assert sigs[0].mask == bytes([1, 1, 1, 1, 0, 0, 0, 0, 1, 1])


def test_find_unique_hit_with_different_address():
    code = bytes.fromhex('558beca100000000a1000000005dc3')
    sig = object_signatures(coff(code, [(4, 0x06), (9, 0x06)], [('_g', 0)]))[0]
    text = b'\xcc' * 32 + bytes.fromhex('558beca178563412a1ddccbbaa5dc3') + b'\xcc' * 8
    assert find([sig], text, 0x10000) == {0x10020: sig}


def test_find_ignores_ambiguous():
    sig = Signature('lib', 'm', '_h', bytes.fromhex('8b442404c3909090'), b'\1' * 8)
    text = sig.code + sig.code
    assert find([sig], text, 0x10000) == {}


@pytest.mark.sdk
@pytest.mark.retail
def test_retail_libcmt(xdk_dir, retail_xbe):
    from xbe import Xbe
    image = Xbe(retail_xbe)
    text = image.section('.text')
    hits = find(library_signatures(os.path.join(xdk_dir, 'lib', 'libcmt.lib')),
                image.section_bytes(text), text.va)
    names = {va: s.name for va, s in hits.items()}
    assert names.get(0x321340) == '_strncmp'
    assert names.get(0x320bd0) == '__allmul'


@pytest.mark.sdk
@pytest.mark.retail
def test_find_in_dir_agrees_with_find_per_library(xdk_dir, retail_xbe):
    from libsig import COFF_LIBRARIES, find_in_dir
    from xbe import Xbe
    image = Xbe(retail_xbe)
    text = image.section('.text')
    code = image.section_bytes(text)
    lib_dir = os.path.join(xdk_dir, 'lib')
    expected = {}
    for library in COFF_LIBRARIES:
        path = os.path.join(lib_dir, library + '.lib')
        if os.path.exists(path):
            for va in find(library_signatures(path), code, text.va):
                expected.setdefault(va, library)
    assert {va: s.library for va, s in find_in_dir(lib_dir, code, text.va).items()} == expected
