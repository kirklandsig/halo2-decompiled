"""Find Xbox SDK functions in the retail XBE by their machine code.

inventory.py calls find_in_dir() on the retail .text section. Each signature
ignores the bytes that the linker fills in at relocation sites.

This requires ordinary COFF objects. The D3D8 and XGRAPHICS libraries
used by the build contain link-time code generation (LTCG) intermediate code.
inventory.py identifies the D3D section by name.

    python tools/libsig.py <xdk lib dir> <default.xbe>   count the hits
"""
import argparse
import os
import struct
from dataclasses import dataclass

COFF_LIBRARIES = ('libcmt', 'libcpmt', 'xapilib', 'dsound', 'xonlines', 'xvoice', 'xnet', 'd3dx8')
MIN_COMPARED = 6  # shorter signatures match too much by chance
CODE = 0x20  # IMAGE_SCN_CNT_CODE
MASKED = {0x06: 4, 0x07: 4, 0x0A: 2, 0x0B: 4, 0x14: 4}  # DIR32, DIR32NB, SECTION, SECREL, REL32


@dataclass(frozen=True)
class Signature:
    library: str
    member: str
    name: str
    code: bytes
    mask: bytes


def archive_members(data):
    """(name, bytes) for each object in a COFF archive (.lib)."""
    if data[:8] != b'!<arch>\n':
        raise ValueError('not a COFF archive')
    # The eight-byte archive signature precedes the first 60-byte member header.
    members, longnames, header_at = [], b'', 8
    while header_at + 60 <= len(data):
        name = data[header_at:header_at + 16].decode('latin-1').rstrip()
        size = int(data[header_at + 48:header_at + 58].decode().strip())
        body = data[header_at + 60:header_at + 60 + size]
        if name == '//':
            longnames = body
        elif name != '/':  # COFF uses '/' for the archive's linker symbol tables.
            if name.startswith('/') and name[1:].isdigit():
                k = int(name[1:])
                name = longnames[k:longnames.index(b'\0', k)].decode('latin-1')
            members.append((name.rstrip('/'), body))
        header_at += 60 + size + (size & 1)  # odd-sized members have one padding byte
    return members


def object_signatures(obj, library='', member=''):
    """Extract function signatures from the bytes of one i386 COFF object.

    library and member identify the source of each signature. A mask byte
    of 1 compares the corresponding code byte. A zero skips it.
    """
    # COFF sizes in bytes: file header 20, section header 40, symbol 18, relocation 10.
    machine, nsec, _, symtab, nsyms, optsize, _ = struct.unpack_from('<HHIIIHH', obj, 0)
    if machine != 0x14C:
        return []  # import stubs and LTCG intermediate code
    strings = symtab + 18 * nsyms
    sections = []
    for i in range(nsec):
        o = 20 + optsize + 40 * i
        _, _, _, rsize, rptr, relptr, _, nrel, _, chars = struct.unpack_from('<8sIIIIIIHHI', obj, o)
        sections.append((rsize, rptr, relptr, nrel, chars))

    names = {}  # section index -> [(offset, name)]
    k = 0
    while k < nsyms:
        o = symtab + 18 * k
        raw, value, section, kind, storage, aux = struct.unpack_from('<8sIhHBB', obj, o)
        if raw[:4] == b'\0\0\0\0':
            start = strings + struct.unpack_from('<I', raw, 4)[0]
            name = obj[start:obj.index(b'\0', start)].decode('latin-1')
        else:
            name = raw.rstrip(b'\0').decode('latin-1')
        # Keep defined external symbols (2) and static functions (3, type 0x20)
        # without auxiliary records. COFF section numbers start at one.
        if section > 0 and (storage == 2 or (storage == 3 and kind == 0x20 and aux == 0)):
            names.setdefault(section - 1, []).append((value, name))
        k += 1 + aux

    signatures = []
    for index, offsets in names.items():
        rsize, rptr, relptr, nrel, chars = sections[index]
        if not chars & CODE or rptr == 0:
            continue
        code = obj[rptr:rptr + rsize]
        mask = bytearray(b'\1' * rsize)
        for r in range(nrel):
            at, _, kind = struct.unpack_from('<IIH', obj, relptr + 10 * r)
            width = MASKED.get(kind, 0)
            mask[at:at + width] = bytes(width)
        offsets = sorted(set(offsets))
        for n, (start, name) in enumerate(offsets):
            end = offsets[n + 1][0] if n + 1 < len(offsets) else rsize
            body, bits = code[start:end], bytes(mask[start:end])
            while body and body[-1] in (0xCC, 0x90):  # trailing alignment fill
                body, bits = body[:-1], bits[:-1]
            if sum(bits) >= MIN_COMPARED:
                signatures.append(Signature(library, member, name, body, bits))
    return signatures


def library_signatures(path):
    library = os.path.splitext(os.path.basename(path))[0].lower()
    with open(path, 'rb') as f:
        members = archive_members(f.read())
    return [s for member, body in members for s in object_signatures(body, library, member)]


def _anchor(sig):
    """The longest run of compared bytes: (offset, bytes)."""
    best, start = (0, b''), None
    for i, bit in enumerate(sig.mask + b'\0'):
        if bit and start is None:
            start = i
        elif not bit and start is not None:
            if i - start > len(best[1]):
                best = (start, sig.code[start:i])
            start = None
    return best


def _equal(sig, text, at):
    """Whether the whole signature fits at byte offset at and all unmasked bytes match."""
    window = text[at:at + len(sig.code)]
    return len(window) == len(sig.code) and all(
        not m or a == b for a, b, m in zip(sig.code, window, sig.mask))


def find(signatures, text, text_va):
    """Map retail addresses to signatures that match exactly once in text.

    text_va is the address of the first byte. The search needs at least
    four consecutive unmasked bytes as an anchor. If several signatures
    identify the same address, the last one wins.
    """
    hits = {}
    for sig in signatures:
        offset, anchor = _anchor(sig)
        if len(anchor) < 4:
            continue
        places, pos = [], text.find(anchor)
        while pos >= 0 and len(places) < 2:
            at = pos - offset
            if at >= 0 and _equal(sig, text, at):
                places.append(at)
            pos = text.find(anchor, pos + 1)
        if len(places) == 1:
            hits[text_va + places[0]] = sig
    return hits


def find_in_dir(lib_dir, text, text_va):
    """Search all available COFF_LIBRARIES together using find()'s match criteria.

    Return one signature per retail address. The earliest library in
    COFF_LIBRARIES wins ties. Within that library, the first matching
    signature in anchor-prefix group order wins. Groups follow the order
    in which their prefixes first appear in the index.
    """
    index = {}  # the anchor's first four bytes -> [[rank, signature, anchor offset, places]]
    for rank, library in enumerate(COFF_LIBRARIES):
        path = os.path.join(lib_dir, library + '.lib')
        if os.path.exists(path):
            for sig in library_signatures(path):
                offset, anchor = _anchor(sig)
                if len(anchor) >= 4:
                    index.setdefault(struct.unpack('<I', anchor[:4])[0], []).append([rank, sig, offset, []])
    # Four starting offsets cover every possible four-byte anchor prefix.
    # Subtract the anchor's offset to recover the candidate function start.
    for shift in range(4):
        whole = (len(text) - shift) // 4 * 4
        for k, (dword,) in enumerate(struct.iter_unpack('<I', text[shift:shift + whole])):
            for _, sig, offset, places in index.get(dword, ()):
                at = shift + 4 * k - offset
                if len(places) < 2 and at >= 0 and _equal(sig, text, at):
                    places.append(at)
    hits = {}
    for rank, sig, _, places in (e for entries in index.values() for e in entries):
        if len(places) == 1 and rank < hits.get(text_va + places[0], (len(COFF_LIBRARIES),))[0]:
            hits[text_va + places[0]] = (rank, sig)
    return {va: sig for va, (_, sig) in hits.items()}


def main():
    from collections import Counter

    from xbe import load

    ap = argparse.ArgumentParser(description='Count functions in the retail XBE that match each Xbox SDK library.')
    ap.add_argument('lib_dir', help="the SDK's lib folder")
    ap.add_argument('xbe', help='path to the retail Xbox executable')
    args = ap.parse_args()
    image = load(args.xbe)
    text = image.section('.text')
    hits = Counter(s.library for s in find_in_dir(args.lib_dir, image.section_bytes(text), text.va).values())
    for library in COFF_LIBRARIES:
        print(f'{library:<10} {hits[library]} functions')


if __name__ == '__main__':
    main()
