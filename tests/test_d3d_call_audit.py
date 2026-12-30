"""Test how d3d_call_audit flags suspect direct D3D8 calls in matched functions.

Synthetic instructions, linker maps and fake images stand in for a full build.
"""
import pytest

from d3d_call_audit import MIN_FIXED, audit, unique_target
from functions import body_calls
from image_samples import FakeImage, call, image
from standins import Marked


def test_trace_excludes_immediate_and_unreached_e8_bytes():
    # mov eax, imm32; jmp over a fake call; real direct call; ret
    body = b'\xb8\xe8\0\0\0\xeb\x05' + call(0x1007, 0x2000) + call(0x100c, 0x3000) + b'\xc3'
    assert body_calls(body, 0x1000) == {(12, 0x3000)}


def test_short_or_ambiguous_matches_have_no_identity():
    assert MIN_FIXED == 32
    body = bytes(range(40))
    at_limit = set(range(len(body) - MIN_FIXED))
    one_short = set(range(len(body) - (MIN_FIXED - 1)))
    assert unique_target(body, {1: (body, one_short)}) is None
    assert unique_target(body, {1: (body, at_limit)}) == 1
    assert unique_target(body, {1: (body, set()), 2: (body, {1, 2})}) is None
    assert unique_target(body, {1: (bytes([99]) + body[1:], {0})}) == 1


@pytest.mark.parametrize('mode, flagged', [
    ('different', True), ('correct', False), ('folded_alias', True),
    ('ambiguous', False), ('same_file_only', True), ('near_witness', True), ('stale_caller', False),
])
def test_whole_link_audit_preserves_wrong_callee_as_a_lead_only(mode, flagged, capsys):
    base = 0x401000
    target = 0x2000
    first = call(base, base + (0x80 if mode == 'correct' else 0x40)) + b'\xc3'
    if mode == 'stale_caller':
        first = first[:-1] + b'\xcb'
    second = call(base + 0x20, base + 0x80) + b'\xc3'
    # A made-up callee body with an absolute-address field; leave 32+ fixed bytes.
    body = b'\xa1\x30\x20\x40\x00' + (b'\x40\x50\x58' * 11) + b'\xc3'
    alternate = body if mode == 'ambiguous' else body[:-1] + b'\xcb'
    table = ''' Preferred load address is 00400000
 0001:00000000 000000c0H .text                   CODE
 0001:00000000       ?walk@@YIXXZ              00401000 f   a.obj
 0001:00000020       ?witness@@YIXXZ           00401020 f   b.obj
 0001:00000040       _old                      00401040 f   old.obj
 0001:00000080       _new                      00401080 f   new.obj
FIXUPS: 1001 20
'''
    if mode == 'folded_alias':
        table = table.replace('FIXUPS:', ' 0001:00000080       _alias                    00401080 f   alias.obj\nFIXUPS:')
    linked = image(table, {base: first, base+0x20: second, base+0x40: alternate, base+0x80: body},
                   [base+0x41, base+0x81])
    retail = FakeImage({0x1000: call(0x1000, target)+b'\xc3', 0x1020: call(0x1020, target)+b'\xc3',
                        target: body[:1]+b'\x77\x66\x55\x00'+body[5:]})
    rows = {0x1000: {'owner': 'game', 'source': 'a.cpp', 'size': 6},
            0x1020: {'owner': 'game', 'source': 'a.cpp' if mode == 'same_file_only' else 'b.cpp', 'size': 6},
            target: {'owner': 'xdk:d3d8', 'size': len(body)}}
    markers = [Marked(rows[va]['source'], va, name, 'void', []) for va, name in [(0x1000, 'walk'), (0x1020, 'witness')]]
    report = {'00001000': {'status':'matched'}, '00001020': {'status':'near' if mode == 'near_witness' else 'matched'}}
    audit(linked, retail, rows, markers, report)
    output = capsys.readouterr().out
    assert ('a.cpp 0x1000 call at 0x1000: built _old;' in output) == flagged
    assert ('1 suspect' if flagged else '0 suspect') in output
    if flagged:
        others = 0 if mode in ('same_file_only', 'near_witness') else 1
        assert f'corroborating source files: {others}' in output
