"""Test XISO listing and extraction from synthetic partitions and Redump full-disc images.

The tests also check unsafe paths, truncation, directory cycles and the
command-line errors for missing, invalid or incomplete XDVDFS headers.
"""
from __future__ import annotations

import hashlib
import struct
import sys
import time
from pathlib import Path

import pytest

import xiso_extract as xiso
from image_samples import XDVDFS_HEADER_OFFSET, xiso_with_root

SECTOR = xiso.SECTOR
MAGIC = xiso.MAGIC
DIR_ATTR = 0x10
REDUMP_OFFSET = 0x18300000


def _entry(start: int, fsize: int, attr: int, name: str) -> bytes:
    """Encode a directory entry with no left or right child."""
    name_b = name.encode('latin-1')
    return struct.pack('<HHIIBB', 0, 0, start, fsize, attr, len(name_b)) + name_b


@pytest.mark.parametrize('extract', [False, True])
def test_missing_image_names_the_first_argument(tmp_path, xiso_error, extract, capsys):
    image = tmp_path / 'missing image.iso'
    assert xiso_error(image, extract) == 2
    output = capsys.readouterr()
    assert not output.out and len(output.err.splitlines()) == 1
    assert str(image) in output.err and 'first argument' in output.err


def test_missing_output_is_not_reported_as_a_missing_image(tmp_path, monkeypatch):
    def fail_copy(*args):
        raise FileNotFoundError(2, 'missing output', 'file.part')

    image = tmp_path / 'test.iso'
    image.write_bytes(xiso_with_root(1, _entry(2, 4, 0, 'file'), {2: b'data'}))
    monkeypatch.setattr(xiso, '_copy_file', fail_copy)
    monkeypatch.setattr(sys, 'argv', ['xiso_extract.py', str(image), str(tmp_path / 'out')])
    with pytest.raises(FileNotFoundError, match='file.part'):
        xiso.main()


def test_rejects_dotdot_filename(tmp_path: Path) -> None:
    """A crafted \"..\" directory entry must not write outside out_dir."""
    root = _entry(2, 4, 0, '..')
    img = xiso_with_root(1, root, {2: b'EVIL'})
    iso = tmp_path / 'evil.iso'
    iso.write_bytes(img)
    out = tmp_path / 'out'
    out.mkdir()
    with pytest.raises(ValueError, match=r'\.\.|unsafe|escape'):
        xiso.extract(str(iso), str(out))
    siblings = [p for p in tmp_path.iterdir() if p.name not in ('evil.iso', 'out')]
    assert siblings == []
    assert list(out.rglob('*')) == []


def test_truncated_image_does_not_hang(tmp_path: Path) -> None:
    """A file size larger than remaining image bytes must not loop forever."""
    root = _entry(2, 1_000_000, 0, 'big.bin')
    img = xiso_with_root(1, root, {2: b'short!!!'})
    iso = tmp_path / 'trunc.iso'
    iso.write_bytes(img)
    out = tmp_path / 'out'
    out.mkdir()
    t0 = time.monotonic()
    with pytest.raises(EOFError):
        xiso.extract(str(iso), str(out))
    assert time.monotonic() - t0 < 2.0
    assert list(out.rglob('*')) == []


def test_directory_cycle_does_not_recurse_forever(tmp_path: Path) -> None:
    """A directory whose child points back at a parent must stop."""
    ent_a = _entry(2, SECTOR, DIR_ATTR, 'a')
    ent_b = _entry(1, SECTOR, DIR_ATTR, 'b')
    # The root spans a full sector, as declared by the link back from b.
    img = xiso_with_root(1, ent_a.ljust(SECTOR, b'\0'), {2: ent_b})
    iso = tmp_path / 'cycle.iso'
    iso.write_bytes(img)

    t0 = time.monotonic()
    entries = xiso.list_entries(str(iso))
    assert time.monotonic() - t0 < 2.0
    assert len(entries) < 100


@pytest.mark.parametrize('name', [
    'CON', 'nul', 'Aux.txt', 'com1', 'LPT9.log', 'COM¹', 'con .txt',  # devices
    'a::$DATA', 'a:b', 'what?', 'x<y', 'pipe|name', 'quote"d', 'star*',     # streams, reserved
    'tab\tname', 'trailing.', 'trailing ',                                   # control, altered
])
def test_rejects_names_windows_reads_as_something_else(tmp_path: Path, name: str) -> None:
    img = xiso_with_root(1, _entry(2, 4, 0, name), {2: b'EVIL'})
    iso = tmp_path / 'win.iso'
    iso.write_bytes(img)
    out = tmp_path / 'out'
    out.mkdir()
    with pytest.raises(ValueError, match='unsafe'):
        xiso.extract(str(iso), str(out))
    assert list(out.rglob('*')) == []


@pytest.mark.parametrize('name', ['console.txt', 'CONFIG', 'nul_file', 'com10', 'default.xbe', 'a.b.c'])
def test_ordinary_names_still_extract(tmp_path: Path, name: str) -> None:
    img = xiso_with_root(1, _entry(2, 4, 0, name), {2: b'DATA'})
    iso = tmp_path / 'ok.iso'
    iso.write_bytes(img)
    out = tmp_path / 'out'
    out.mkdir()
    xiso.extract(str(iso), str(out))
    assert (out / name).read_bytes() == b'DATA'


def test_redump_partition_lists_and_extracts(tmp_path: Path, capsys) -> None:
    """A full-disc partition uses relative sectors without filling the gap."""
    payload = b'Synthetic XISO payload\x00\xff\n'
    root = _entry(34, len(payload), 0, 'sample.bin')
    iso = tmp_path / 'redump.iso'
    with iso.open('wb') as f:
        f.seek(REDUMP_OFFSET)
        f.write(xiso_with_root(33, root, {34: payload}))

    assert iso.stat().st_size > REDUMP_OFFSET
    # st_blocks counts allocated 512-byte blocks, not the sparse logical size.
    stat = iso.stat()
    if hasattr(stat, 'st_blocks'):
        assert stat.st_blocks * 512 < 1 << 20
    with iso.open('rb') as f:
        assert xiso.find_partition(f) == (REDUMP_OFFSET, 33, len(root))
    assert xiso.list_entries(str(iso)) == [('sample.bin', len(payload), 34)]

    out = tmp_path / 'out'
    digest = hashlib.sha256(payload).hexdigest()
    assert xiso.extract(str(iso), str(out)) == [('sample.bin', digest)]
    extracted = out / 'sample.bin'
    assert extracted.read_bytes() == payload
    assert hashlib.sha256(extracted.read_bytes()).hexdigest() == digest
    assert capsys.readouterr().out == f'sample.bin  sha256 {digest}\n'
    assert list(out.iterdir()) == [extracted]


@pytest.mark.parametrize('base', [0, REDUMP_OFFSET])
@pytest.mark.parametrize('header', [b'', b'\x00' * len(MAGIC), MAGIC[:-1], b'X' + MAGIC[1:]])
@pytest.mark.parametrize('extract', [False, True], ids=['list', 'extract'])
def test_missing_or_invalid_header_exits_cleanly(
    tmp_path: Path, xiso_error, base: int, header: bytes, extract: bool,
) -> None:
    iso = tmp_path / 'invalid.iso'
    with iso.open('wb') as f:
        if header:
            f.seek(base + XDVDFS_HEADER_OFFSET)
            f.write(header)
    assert xiso_error(iso, extract) == 'not an Xbox disc image (no XDVDFS header found)'


@pytest.mark.parametrize('base', [0, REDUMP_OFFSET])
@pytest.mark.parametrize('metadata_size', [0, 4, 7])
@pytest.mark.parametrize('extract', [False, True], ids=['list', 'extract'])
def test_truncated_header_exits_cleanly(
    tmp_path: Path, xiso_error, base: int, metadata_size: int, extract: bool,
) -> None:
    iso = tmp_path / 'truncated-header.iso'
    with iso.open('wb') as f:
        f.seek(base + XDVDFS_HEADER_OFFSET)
        f.write(MAGIC + struct.pack('<II', 33, SECTOR)[:metadata_size])
    assert xiso_error(iso, extract) == (
        f'error: truncated XISO header at offset {base + XDVDFS_HEADER_OFFSET}: '
        f'wanted 8 bytes of root directory metadata, got {metadata_size}'
    )
