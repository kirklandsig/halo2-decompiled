"""Reads an Xbox executable (XBE): header, certificate, sections, libraries.

    python tools/xbe.py <default.xbe>      print a summary

tools/check.py reads the retail image with Xbe(path). Command-line tools
such as tools/disasm.py use load(path) to report file and format errors.
This module also re-exports the workspace and SDK paths from source_tree
for callers that import ROOT, FUNCTIONS_CSV, retail_xbe_path or xdk_dir.

Xbe raises ValueError for truncated fields and invalid header pointers.
A header pointer below the image base would give a negative file offset,
which Python would interpret relative to the end of the file.
"""
import argparse
import datetime
import hashlib
import struct
import sys
from dataclasses import dataclass

if __package__:
    from .source_tree import FUNCTIONS_CSV, ROOT, retail_xbe_path, xdk_dir
else:
    from source_tree import FUNCTIONS_CSV, ROOT, retail_xbe_path, xdk_dir


# the entry point is stored XORed with one of these, by kind of build
ENTRY_KEYS = {'retail': 0xA8FC57AB, 'debug': 0x94859D4B}

# fixed header fields this reader uses run through the library-table address
HEADER_SIZE = 0x168
CERT_USED = 0xA4  # title id, title name, game region


@dataclass
class Section:
    """A section in an XBE or PE image. va and vsize give its virtual
    address and size in memory. raw and rsize give its file offset and
    size on disk. All sizes and offsets are in bytes.

    Keep the original XBE flags for callers inspecting the section header.
    Pe supplies zero. Inventory uses names to identify code because the
    executable flag also appears on data sections.
    """
    name: str
    va: int
    vsize: int
    raw: int
    rsize: int
    flags: int


class Xbe:
    def __init__(self, path):
        self.path = path
        with open(path, 'rb') as f:
            data = self.data = f.read()
        if data[:4] != b'XBEH':
            raise ValueError(f'{path}: not an XBE')
        self._need(0, HEADER_SIZE, 'header')
        # The fixed header fields use byte offsets from the start of the file.
        self.base, = struct.unpack_from('<I', data, 0x104)
        self.timestamp, cert_va, nsec, sec_va = struct.unpack_from('<IIII', data, 0x114)
        debug_va, = struct.unpack_from('<I', data, 0x14C)
        self.debug_path = self.cstr(debug_va, 'debug path')
        self.sections = []
        if nsec:
            # Each section header occupies 56 bytes. We use its first six 32-bit fields.
            table = self._va_off(sec_va, nsec * 56, 'section table')
            for i in range(nsec):
                flags, va, vsize, raw, rsize, name_va = struct.unpack_from(
                    '<IIIIII', data, table + i * 56)
                name = self.cstr(name_va, 'section name')
                if raw > len(data) or rsize > len(data) - raw:
                    raise ValueError(f'{path}: section {name} raw data is outside the file')
                self.sections.append(Section(name, va, vsize, raw, rsize, flags))
        # Accept the first key that decodes the entry point into a section.
        # If neither works, keep the encoded value and report an unknown build.
        entry, = struct.unpack_from('<I', data, 0x128)
        self.kind, self.entry = 'unknown', entry
        for kind, key in ENTRY_KEYS.items():
            decoded = entry ^ key
            if any(s.va <= decoded < s.va + s.vsize for s in self.sections):
                self.kind, self.entry = kind, decoded
                break
        nlib, lib_va = struct.unpack_from('<II', data, 0x160)
        self.libraries = []
        if nlib:
            lib_off = self._va_off(lib_va, nlib * 16, 'library table')
            for i in range(nlib):
                # Each 16-byte record has an 8-byte name and four 16-bit fields.
                record = lib_off + i * 16
                name = data[record:record + 8].rstrip(b'\0').decode('latin-1')
                major, minor, build, flags = struct.unpack_from('<HHHH', data, record + 8)
                self.libraries.append((name, f'{major}.{minor}.{build}', flags))
        cert_off = self._va_off(cert_va, CERT_USED, 'certificate')
        self.title_id, = struct.unpack_from('<I', data, cert_off + 8)
        try:
            # The title field holds 40 UTF-16 code units starting at certificate offset 0xC.
            self.title = data[cert_off + 0xC:cert_off + 0xC + 80].decode('utf-16le').rstrip('\0')
        except UnicodeDecodeError as e:
            raise ValueError(f'{path}: certificate title is not UTF-16') from e
        self.region, = struct.unpack_from('<I', data, cert_off + 0xA0)

    def _need(self, off, size, what):
        """Return off if size bytes fit in the file there. Otherwise raise
        ValueError with what identifying the truncated field or table."""
        if off < 0 or size < 0 or off > len(self.data) or size > len(self.data) - off:
            raise ValueError(f'{self.path}: truncated XBE ({what})')
        return off

    def _va_off(self, va, size, what):
        """File offset of a header pointer. Header pointers are image VAs of
        bytes stored at file offset va - base; a VA below the base is outside."""
        if va < self.base:
            raise ValueError(f'{self.path}: {what} points outside the file ({va:#x})')
        return self._need(va - self.base, size, what)

    def cstr(self, va, what='string'):
        """Read a null-terminated Latin-1 string at a header virtual address.
        Use what to identify the field in error messages."""
        o = self._va_off(va, 1, what)
        end = self.data.find(b'\0', o)
        if end < 0:
            raise ValueError(f'{self.path}: {what} is not terminated')
        return self.data[o:end].decode('latin-1')

    def section(self, name):
        """The first section with this name (a name can repeat; BINKYUY2 does)."""
        for s in self.sections:
            if s.name == name:
                return s
        raise ValueError(f'{self.path}: no {name!r} section')

    def section_bytes(self, section):
        """Return the bytes stored on disk for section, without zero padding."""
        return self.data[section.raw:section.raw + section.rsize]

    def read(self, va, size):
        """Read size bytes from the section containing virtual address va.
        Pad with zeros past its raw data. A read never continues into the
        next section. tools/pe.py uses this method for linked images too."""
        for s in self.sections:
            if s.va <= va < s.va + s.vsize:
                o = va - s.va
                chunk = self.data[s.raw + o:s.raw + min(o + size, s.rsize)]
                return chunk + bytes(size - len(chunk))
        raise ValueError(f'{va:#x} is in no section')


def load(path):
    """The XBE at path. OSError and ValueError become a one-line SystemExit."""
    try:
        return Xbe(path)
    except OSError as e:
        sys.exit(f'error: {path}: {e.strerror}')
    except ValueError as e:
        sys.exit(f'error: {e}')


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('xbe')
    args = ap.parse_args()
    image = load(args.xbe)
    try:
        when = datetime.datetime.fromtimestamp(image.timestamp, datetime.timezone.utc)
        linked = f'{when:%Y-%m-%d %H:%M:%S} UTC'
    except (OverflowError, OSError, ValueError):
        linked = f'invalid timestamp {image.timestamp}'
    print(f'sha256      {hashlib.sha256(image.data).hexdigest()}')
    print(f'title       {image.title} ({image.title_id:08X}), region {image.region:#x}')
    print(f'debug path  {image.debug_path}')
    print(f'linked      {linked}')
    print(f'entry       {image.entry:#x} ({image.kind} build)')
    for s in image.sections:
        print(f'  {s.name:<10} va {s.va:08x} size {s.vsize:08x}')
    for name, version, flags in image.libraries:
        print(f'  lib {name:<8} {version} flags {flags:#06x}')


if __name__ == '__main__':
    main()
