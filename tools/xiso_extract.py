"""Lists or extracts the files of an Xbox disc image (XISO).

    python tools/xiso_extract.py <image.iso>                     list every file
    python tools/xiso_extract.py <image.iso> <out_dir> [path...]  extract the named
                                                                  files (all when none)

Handles images whose game partition starts at offset 0 (XISO) and full
Redump images (game partition at 0x18300000). Never writes to the image.
"""
import argparse
import hashlib
import os
import struct
import sys

SECTOR = 0x800
HEADER_OFFSET = 32 * SECTOR  # The XDVDFS volume header starts at sector 32.
TREE_OFFSET_UNIT = 4  # Directory tree links count four-byte words.
ENTRY_HEADER = struct.Struct('<HHIIBB')  # 14 bytes before the name
ATTR_DIRECTORY = 0x10
MAGIC = b'MICROSOFT*XBOX*MEDIA'
PARTITION_OFFSETS = (0, 0x18300000)
MAX_DIR_DEPTH = 256


def find_partition(f):
    """Return (partition_offset, root_sector, root_size) for the open image f.

    Check each candidate partition for an Xbox disc filesystem (XDVDFS)
    header. Raise EOFError for truncated root metadata. Call sys.exit()
    if no header matches.
    """
    for base in PARTITION_OFFSETS:
        f.seek(base + HEADER_OFFSET)
        if f.read(len(MAGIC)) == MAGIC:
            metadata = f.read(8)
            if len(metadata) < 8:
                raise EOFError(
                    f'truncated XISO header at offset {base + HEADER_OFFSET}: '
                    f'wanted 8 bytes of root directory metadata, got {len(metadata)}'
                )
            return (base, *struct.unpack('<II', metadata))
    sys.exit('not an Xbox disc image (no XDVDFS header found)')


# Names Windows opens as devices, with or without an extension, in any case.
_WINDOWS_DEVICES = {'CON', 'PRN', 'AUX', 'NUL',
                    *(f'COM{c}' for c in '123456789\u00b9\u00b2\u00b3'),
                    *(f'LPT{c}' for c in '123456789\u00b9\u00b2\u00b3')}
_WINDOWS_RESERVED = set('<>:"|?*')


def _safe_name(name):
    """Reject path components that would escape the output directory, or that
    Windows would turn into something else: a device (CON, NUL, COM1.txt), an
    alternate data stream (a::$DATA), or a name it silently alters (a trailing
    dot or space)."""
    if (name in ('', '.', '..') or '/' in name or '\\' in name
            or any(ord(c) < 32 for c in name) or _WINDOWS_RESERVED & set(name)
            or name.split('.', 1)[0].rstrip(' ').upper() in _WINDOWS_DEVICES
            or name[-1] in '. '):
        raise ValueError(f'refusing unsafe XISO path component: {name!r}')
    return name


def walk(f, base, sector, size, prefix, out, seen_dirs=None, depth=0):
    """Append (path, size, start_sector) entries to out for this directory tree.

    Prepend prefix to each name. Record subdirectories with a trailing '/'
    and size zero, then recurse. Track (sector, size) pairs in seen_dirs
    to break cycles. Raise ValueError for unsafe names or excessive nesting
    and EOFError for truncated directory data or names.
    """
    if size == 0:
        return
    if depth > MAX_DIR_DEPTH:
        raise ValueError(f'XISO directory nesting exceeds {MAX_DIR_DEPTH}')
    if seen_dirs is None:
        seen_dirs = set()
    key = (sector, size)
    if key in seen_dirs:
        return
    seen_dirs.add(key)

    f.seek(base + sector * SECTOR)
    data = f.read(size)
    if len(data) < size:
        raise EOFError(
            f'truncated XISO directory at sector {sector}: '
            f'wanted {size} bytes, got {len(data)}'
        )
    stack, seen = [0], set()
    while stack:
        off = stack.pop()
        byte_offset = off * TREE_OFFSET_UNIT
        name_start = byte_offset + ENTRY_HEADER.size
        if off in seen or name_start > len(data):
            continue
        seen.add(off)
        left, right, start, fsize, attr, nlen = ENTRY_HEADER.unpack_from(data, byte_offset)
        if left == 0xFFFF:  # padding
            continue
        if name_start + nlen > len(data):
            raise EOFError(
                f'truncated XISO directory entry at sector {sector} offset {off}'
            )
        name = _safe_name(data[name_start:name_start + nlen].decode('latin-1'))
        if attr & ATTR_DIRECTORY:
            folder = prefix + name + '/'
            out.append((folder, 0, start))
            walk(f, base, start, fsize, folder, out, seen_dirs, depth + 1)
        else:
            out.append((prefix + name, fsize, start))
        stack += [x for x in (left, right) if x]


def _read_entries(f):
    """Return the partition offset and sorted directory entries for the open image f."""
    base, root_sector, root_size = find_partition(f)
    entries = []
    walk(f, base, root_sector, root_size, '', entries)
    entries.sort()
    return base, entries


def list_entries(image):
    """Return sorted (path, size, start_sector) tuples from an XISO image.
    Directory paths end in a slash and have a reported size of zero."""
    with open(image, 'rb') as f:
        _, entries = _read_entries(f)
        return entries


def _destination_path(out_dir, path):
    """Join path under out_dir and refuse anything that escapes it."""
    out_root = os.path.realpath(out_dir)
    parts = [p for p in path.split('/') if p]
    for part in parts:
        _safe_name(part)
    dst = os.path.realpath(os.path.join(out_root, *parts))
    try:
        common = os.path.commonpath([out_root, dst])
    except ValueError as e:
        raise ValueError(f'XISO path escapes output directory: {path!r}') from e
    if common != out_root:
        raise ValueError(f'XISO path escapes output directory: {path!r}')
    return dst


def _copy_file(f, base, start, size, dst):
    """Copy size bytes from sector start to dst and return their SHA-256 hex digest.

    Raise EOFError on a short read. Rename dst + '.part' into place only
    on success and remove the temporary file on failure.
    """
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    part = dst + '.part'
    f.seek(base + start * SECTOR)
    digest = hashlib.sha256()
    try:
        with open(part, 'wb') as out_file:
            left = size
            while left:
                chunk = f.read(min(left, 1 << 20))
                if not chunk:
                    raise EOFError(
                        f'truncated XISO file data at sector {start}: '
                        f'{left} bytes still needed'
                    )
                digest.update(chunk)
                out_file.write(chunk)
                left -= len(chunk)
        os.replace(part, dst)
    except BaseException:
        try:
            os.remove(part)
        except FileNotFoundError:
            pass
        raise
    return digest.hexdigest()


def extract(image, out_dir, paths=None):
    """Extract files into out_dir and return [(path, sha256_hex), ...].

    Extract every file if paths is None or empty. Otherwise extract only
    the named files. Skip directories and print each extracted path with
    its digest in sorted path order.
    """
    wanted = set(paths or ())
    digests = []
    with open(image, 'rb') as f:
        base, entries = _read_entries(f)
        for path, size, start in entries:
            if path.endswith('/') or (wanted and path not in wanted):
                continue
            dst = _destination_path(out_dir, path)
            digest = _copy_file(f, base, start, size, dst)
            digests.append((path, digest))
            print(f'{path}  sha256 {digest}')
    return digests


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('image')
    ap.add_argument('out_dir', nargs='?')
    ap.add_argument('paths', nargs='*')
    args = ap.parse_args()

    try:
        if not args.out_dir:
            entries = list_entries(args.image)
            for path, size, _ in entries:
                print(f'{size:>12}  {path}')
            print(f'{len(entries)} entries, {sum(e[1] for e in entries)} bytes')
            return
        extract(args.image, args.out_dir, args.paths)
    except FileNotFoundError as e:
        if e.filename != args.image:
            raise
        ap.exit(2, f'Disc image "{args.image}" not found (pass the image path as the first argument).\n')
    except (ValueError, EOFError) as e:
        sys.exit(f'error: {e}')


if __name__ == '__main__':
    main()
