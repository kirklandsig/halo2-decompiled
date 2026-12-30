"""Test the Xbox executable parser and summary command in tools/xbe.py.

Run pytest tests/test_xbe.py. Most tests build small XBE files. The retail
test reads RETAIL_XBE or orig/default.xbe and skips if the file is absent.
No test needs the SDK.
"""
import struct
import sys
import time

import pytest

from image_samples import BASE, OFF_DEBUG_VA, OFF_RAW, build_xbe
from xbe import Xbe, load, main


def test_reads_certificate_sections_and_retail_entry(tmp_path):
    image = Xbe(str(build_xbe(tmp_path / 'game.xbe')))
    assert image.title == 'Halo 2'
    assert image.title_id == 0x4D530064
    assert image.region == 0x7  # the field at 0xA0, not the canary at 0x9C
    assert image.kind == 'retail' and image.entry == 0x11010
    assert image.debug_path == r'c:\halo2\bin\halo2ship.exe'
    text = image.section('.text')
    assert (text.va, text.vsize, text.rsize) == (0x11000, 0x20, 0x10)
    assert image.section_bytes(text) == b'\x90' * 0x10
    assert image.libraries == [('XBOXKRNL', '1.0.5849', 0x4001)]


def test_debug_entry_and_unknown_when_it_misses_every_section(tmp_path):
    debug = Xbe(str(build_xbe(tmp_path / 'debug.xbe', entry_kind='debug')))
    assert debug.kind == 'debug' and debug.entry == 0x11010
    unknown = Xbe(str(build_xbe(tmp_path / 'unk.xbe', entry_va=0x20000)))
    assert unknown.kind == 'unknown'


def test_read_pads_past_raw_bytes_and_rejects_other_addresses(tmp_path):
    path = build_xbe(tmp_path / 'pad.xbe', sections=[
        ('.text', 0x11000, 0x20, OFF_RAW, 4, b'\x11\x22\x33\x44'),
    ])
    image = Xbe(str(path))
    assert image.read(0x11000, 8) == b'\x11\x22\x33\x44' + bytes(4)
    with pytest.raises(ValueError, match='no section'):
        image.read(0x1, 4)


def test_duplicate_section_name_returns_the_first(tmp_path):
    path = build_xbe(tmp_path / 'dup.xbe', sections=[
        ('BINKYUY2', 0x11000, 0x10, OFF_RAW, 4, b'AAAA'),
        ('BINKYUY2', 0x12000, 0x10, OFF_RAW + 16, 4, b'BBBB'),
    ])
    image = Xbe(str(path))
    assert image.section('BINKYUY2').va == 0x11000
    assert image.section_bytes(image.sections[1]) == b'BBBB'
    with pytest.raises(ValueError, match="no '.missing' section"):
        image.section('.missing')


def test_truncated_header_is_a_clean_error(tmp_path):
    path = tmp_path / 'short.xbe'
    path.write_bytes(b'XBEH' + b'\0' * 8)
    with pytest.raises(ValueError, match='truncated XBE'):
        Xbe(str(path))


def test_not_an_xbe(tmp_path):
    path = tmp_path / 'no.xbe'
    path.write_bytes(b'NOPE' + b'\0' * 0x200)
    with pytest.raises(ValueError, match='not an XBE'):
        Xbe(str(path))


def test_pointer_below_base_does_not_read_the_end_of_the_file(tmp_path):
    path = build_xbe(tmp_path / 'low.xbe', debug_va=0, tail=b'SECRET\0')
    with pytest.raises(ValueError, match='debug path') as exc:
        Xbe(str(path))
    assert 'SECRET' not in str(exc.value)


def test_unterminated_debug_path(tmp_path):
    path = build_xbe(tmp_path / 'nonul.xbe')
    data = bytearray(path.read_bytes())
    tail = b'NO-NUL-HERE!!'
    struct.pack_into('<I', data, OFF_DEBUG_VA, BASE + len(data))
    path.write_bytes(bytes(data) + tail)
    with pytest.raises(ValueError, match='not terminated'):
        Xbe(str(path))


def test_section_raw_data_outside_the_file(tmp_path):
    path = build_xbe(tmp_path / 'raw.xbe', sections=[
        ('.text', 0x11000, 0x10, 0xFFFFFFF0, 16, b''),
    ])
    with pytest.raises(ValueError, match='raw data is outside'):
        Xbe(str(path))


def test_huge_section_count_is_rejected_quickly(tmp_path):
    path = build_xbe(tmp_path / 'huge.xbe', nsec=0x1000000, sections=[])
    t0 = time.monotonic()
    with pytest.raises(ValueError, match='section table'):
        Xbe(str(path))
    assert time.monotonic() - t0 < 1.0


def test_summary_prints_the_header(tmp_path, capsys, monkeypatch):
    path = build_xbe(tmp_path / 'game.xbe')
    monkeypatch.setattr(sys, 'argv', ['xbe.py', str(path)])
    main()
    out = capsys.readouterr().out
    assert 'Halo 2 (4D530064), region 0x7' in out
    assert '0x11010 (retail build)' in out
    assert '2001-09-09' in out
    assert 'lib XBOXKRNL 1.0.5849' in out


def test_load_reports_missing_and_bad_files(tmp_path):
    with pytest.raises(SystemExit, match='No such file') as missing:
        load(str(tmp_path / 'missing.xbe'))
    assert missing.value.code != 0
    bad = tmp_path / 'bad.xbe'
    bad.write_bytes(b'NOPE')
    with pytest.raises(SystemExit, match='not an XBE') as bad_exit:
        load(str(bad))
    assert bad_exit.value.code != 0


def test_main_requires_a_path(monkeypatch):
    monkeypatch.setattr(sys, 'argv', ['xbe.py'])
    with pytest.raises(SystemExit) as exc:
        main()
    assert exc.value.code == 2


@pytest.mark.retail
def test_retail_header_matches_the_disc_build(retail_xbe):
    image = Xbe(retail_xbe)
    assert (image.title, image.title_id, image.region, image.kind) == ('Halo 2', 0x4D530064, 0x7, 'retail')
    assert image.entry == 0x2d0aee
    assert image.section('.text').va == 0x12000
    assert image.section('BINKYUY2').va == 0x3f3220  # first section of that name
    assert len(image.sections) == 33
    assert ('XBOXKRNL', '1.0.5849', 16385) in image.libraries
    assert len(image.read(image.section('.text').va, 16)) == 16
