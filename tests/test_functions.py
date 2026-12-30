"""Test how functions.discover finds function boundaries in x86 code.

Start at FakeImage and test_call_and_padding for synthetic code or
test_retail_known_functions for the full XBE check.

Run pytest tests/test_functions.py. Most tests use synthetic instructions.
The retail check uses RETAIL_XBE or orig/default.xbe and skips if absent.

Function ends are exclusive. Each jump table is recorded as
(address, bytes per entry, entry count).
"""
from dataclasses import dataclass

import pytest

from functions import discover
from inventory import NOT_STARTS
from xbe import Section, Xbe


@dataclass
class FakeImage:
    """An XBE stand-in with .text at 0x1000 and optional .data at 0x8000."""
    code: bytes
    data: bytes = b''
    entry: int = 0x1000

    def __post_init__(self):
        self.sections = [Section('.text', 0x1000, len(self.code), 0, len(self.code), 0)]
        if self.data:
            self.sections.append(Section('.data', 0x8000, len(self.data), len(self.code), len(self.data), 0))
        self._bytes = self.code + self.data

    def section(self, name):
        return next(s for s in self.sections if s.name == name)

    def section_bytes(self, s):
        return self._bytes[s.raw:s.raw + s.rsize]


def pad(code, to):
    """Append int3 bytes until the code is at least `to` bytes long."""
    return code + b'\xcc' * (to - len(code))


def test_call_and_padding():
    # 0x1000: call 0x1010 ; ret ; int3 padding ; 0x1010: xor eax, eax ; ret
    code = pad(bytes.fromhex('e80b000000c3'), 0x10) + bytes.fromhex('33c0c3')
    found = discover(FakeImage(code))
    assert sorted(found) == [0x1000, 0x1010]
    assert found[0x1000].end == 0x1006 and found[0x1000].calls == {0x1010}
    assert found[0x1010].end == 0x1013


def test_jump_table_bounded_by_cmp():
    code = bytes.fromhex(
        '83f802'          # 1000 cmp eax, 2
        '7713'            # 1003 ja 1018
        'ff24851c100000'  # 1005 jmp [eax*4 + 0x101c]
        'b801000000c3'    # 100c case 0
        'b802000000c3'    # 1012 case 1
        '33c0c3'          # 1018 case 2 and default
        '90'              # 101b alignment
        '0c100000' '12100000' '18100000')  # 101c table, 3 entries
    found = discover(FakeImage(code))
    assert list(found) == [0x1000]
    assert found[0x1000].end == 0x1028
    assert found[0x1000].tables == [(0x101c, 4, 3)]


def test_switch_without_bound_check_keeps_its_labels_and_table():
    # Without a bound check, discovery must infer the table length from
    # its entries and keep the case labels and table in this function.
    code = bytes.fromhex(
        '8b442404'                 # 1000 mov eax, [esp + 4]
        'ff248520100000'           # 1004 jmp [eax*4 + 0x1020]
        'b801000000c3'             # 100b case 0
        'b802000000c3'             # 1011 case 1
        '33c0c3'                   # 1017 case 2
        '8d9b00000000'             # 101a alignment
        '0b100000' '11100000' '17100000'  # 1020 label table
        'cccccccc'                 # 102c padding
        'c3')                      # 1030 next function
    found = discover(FakeImage(code))
    assert sorted(found) == [0x1000, 0x1030]
    assert found[0x1000].end == 0x102c
    assert found[0x1000].tables == [(0x1020, 4, 3)]


def test_two_level_switch_keeps_its_labels_and_both_tables():
    # As in retail 0x6e1e0, MSVC emits two tables and no bound check.
    # The first case value is 2, so eax + 0x102a reads the first index
    # at 0x102c. Each byte selects a label at 0x1020. Value 6 selects
    # the null label and is unreachable.
    code = bytes.fromhex(
        '8b442404'                 # 1000 mov eax, [esp + 4]
        '0fb6882a100000'           # 1004 movzx ecx, byte ptr [eax + 0x102a]
        'ff248d20100000'           # 100b jmp [ecx*4 + 0x1020]
        'b801000000c3'             # 1012 label 0
        '33c0c3'                   # 1018 label 1
        '8bff8d4900'               # 101b alignment
        '12100000' '18100000' '00000000'  # 1020 label table, label 2 null
        '000101000201'             # 102c index table, for values 2..7
        + 'cc' * 14 +              # 1032 padding
        'c3')                      # 1040 next function
    found = discover(FakeImage(code))
    assert sorted(found) == [0x1000, 0x1040]
    assert found[0x1000].end == 0x1032
    assert found[0x1000].tables == [(0x1020, 4, 3), (0x102c, 1, 6)]


def test_compare_that_does_not_feed_ja_is_not_a_bound_check():
    # As in retail 0xe7280, setg consumes the flags from cmp.
    # Treating 1 as the highest case value would give two entries instead of three.
    code = bytes.fromhex(
        '8b442404'                 # 1000 mov eax, [esp + 4]
        '83f801'                   # 1004 cmp eax, 1
        '0f9fc1'                   # 1007 setg cl
        'ff248520100000'           # 100a jmp [eax*4 + 0x1020]
        'b801000000c3'             # 1011 case 0
        'b802000000c3'             # 1017 case 1
        '33c0c3'                   # 101d case 2
        '11100000' '17100000' '1d100000'  # 1020 label table
        'cccccccc'                 # 102c padding
        'c3')                      # 1030 next function
    found = discover(FakeImage(code))
    assert sorted(found) == [0x1000, 0x1030]
    assert found[0x1000].end == 0x102c
    assert found[0x1000].tables == [(0x1020, 4, 3)]


def test_tail_jump_to_known_start():
    # 0x1000: jmp 0x1010 (another function, seeded) ; 0x1010: ret
    code = pad(bytes.fromhex('e90b000000'), 0x10) + bytes.fromhex('c3')
    found = discover(FakeImage(code), seeds=[0x1010])
    assert found[0x1000].end == 0x1005 and found[0x1000].tail_jumps == {0x1010}
    assert 0x1010 in found


def test_data_pointer_finds_callback():
    # 0x1000: ret ; padding ; 0x1010: callback only reached through .data
    code = pad(bytes.fromhex('c3'), 0x10) + bytes.fromhex('b801000000c3')
    found = discover(FakeImage(code, data=(0x1010).to_bytes(4, 'little')))
    assert 0x1010 in found and found[0x1010].end == 0x1016


def test_gap_after_packed_functions_becomes_a_function():
    # two packed functions, the second reached by nothing: ret ; mov eax,1 ; ret
    code = bytes.fromhex('c3b801000000c3')
    found = discover(FakeImage(code))
    assert sorted(found) == [0x1000, 0x1001]


def test_end_clamped_at_next_start():
    # The callee at 0x1010 returns. The caller has no ret of its own,
    # so its trace runs into the seeded function at 0x1005.
    code = pad(bytes.fromhex('e80b000000') + bytes.fromhex('33c0c3'), 0x10) + bytes.fromhex('c3')
    found = discover(FakeImage(code), seeds=[0x1005, 0x1010])
    assert found[0x1000].end == 0x1005 and found[0x1000].calls == {0x1010}
    assert found[0x1005].end == 0x1008


def test_clamp_drops_calls_tail_jumps_and_tables_past_the_cut():
    code = pad(
        bytes.fromhex('90' * 8)            # 1000 nops, falling into the next function
        + bytes.fromhex(
            'e833000000'             # 1008 call 0x1040
            '83f802'                 # 100d cmp eax, 2
            '7708'                   # 1010 ja 101a
            'ff248520100000'         # 1012 jmp [eax*4 + 0x1020]
            'c3'                     # 1019 case: ret
            'e921000000'             # 101a jmp 0x1040 (tail)
            '90')                    # 101f padding
        + bytes.fromhex('19100000') * 3,   # 1020 table, 3 entries
        0x40) + bytes.fromhex('c3')
    found = discover(FakeImage(code), seeds=[0x1008, 0x1040])
    first, second = found[0x1000], found[0x1008]
    assert first.end == 0x1008
    assert first.calls == set() and first.tail_jumps == set() and first.tables == []
    assert second.calls == {0x1040} and second.tail_jumps == {0x1040}
    assert second.tables == [(0x1020, 4, 3)] and second.end == 0x102c


def test_weak_start_inside_strong_function_is_dropped():
    # The entry contains 31 nops and a ret. The pointer in .data suggests
    # a second start at 0x1010, a 16-byte boundary inside the nops.
    code = bytes.fromhex('90' * 0x1f + 'c3')
    found = discover(FakeImage(code, data=(0x1010).to_bytes(4, 'little')))
    assert list(found) == [0x1000]
    assert found[0x1000].end == 0x1020
    assert all(f.end > f.start for f in found.values())


def test_weak_start_at_padding_is_not_a_function():
    # 0x1000: ret ; int3 padding ; .data points at 0x1004, an int3
    code = pad(bytes.fromhex('c3'), 0x10)
    found = discover(FakeImage(code, data=(0x1004).to_bytes(4, 'little')))
    assert list(found) == [0x1000]


def test_weak_start_inside_an_earlier_weak_function_is_dropped():
    # Both pointers in .data suggest function starts. At 0x1010 the first
    # points to a run of 31 inc instructions followed by ret. The second
    # points inside that run.
    code = pad(bytes.fromhex('c3'), 0x10) + bytes.fromhex('40' * 0x1f + 'c3')
    data = (0x1010).to_bytes(4, 'little') + (0x1020).to_bytes(4, 'little')
    found = discover(FakeImage(code, data=data))
    assert sorted(found) == [0x1000, 0x1010]
    assert found[0x1010].end == 0x1030


@pytest.mark.retail
def test_retail_known_functions(retail_xbe):
    found = discover(Xbe(retail_xbe), not_starts=NOT_STARTS)
    assert found[0x163ba0].end == 0x163bf4      # crc32_add_bytes, ends with ret 4
    # 0x2238f4 never returns: its callers end at the call and the pop after it
    assert found[0x2305d0].end == 0x2305f5 and found[0x2305f5].end == 0x230612
    assert found[0x236917].end == 0x236926 and found[0x236926].end == 0x236937
    assert found[0x120c30].end == 0x120c35      # call 0x120c40, which loops forever, then padding
    assert 0x231c00 not in found and found[0x231ae9].end == 0x231c8c
    assert found[0x163c00].end == 0x163c35      # crc32_build_table
    assert found[0x163ba0].calls == {0x163c00}
    assert found[0x1782a0].tail_jumps == {0x17add0}
    ordered = list(found.values())
    assert all(f.end > f.start for f in ordered)                         # no empty functions
    assert all(a.end <= b.start for a, b in zip(ordered, ordered[1:]))   # extents never overlap
    assert len(found) > 9954                    # more than the direct call targets alone


def test_discover_takes_a_section_object_for_same_named_sections():
    class TwoBink(FakeImage):
        def __post_init__(self):
            self.sections = [Section('BINK', 0x1000, 3, 0, 3, 0), Section('BINK', 0x2000, 3, 3, 3, 0)]
            self._bytes = self.code

    image = TwoBink(bytes.fromhex('33c0c3') + bytes.fromhex('33dbc3'), entry=0x1000)
    first, second = image.sections
    assert list(discover(image, section=first)) == [0x1000]
    assert list(discover(image, seeds=[0x2000], section=second)) == [0x2000]


def test_jump_back_after_an_instruction_ending_in_0xcc_stays_inside():
    # retail 0x24cf66: movss [ebp - 0x34], xmm0 ends in 0xCC, and a loop jumps back right after it
    code = bytes.fromhex(
        '55'                # 1000 push ebp
        '8bec'              # 1001 mov ebp, esp
        'f30f1145cc'        # 1003 movss [ebp - 0x34], xmm0
        '40'                # 1008 inc eax
        '83f805'            # 1009 cmp eax, 5
        '7d05'              # 100c jge 1013
        'e9f5ffffff'        # 100e jmp 1008 (inc eax, just after movss)
        '5d'                # 1013 pop ebp
        'c3')               # 1014 ret
    found = discover(FakeImage(code))
    assert list(found) == [0x1000]
    assert found[0x1000].end == 0x1015 and found[0x1000].tail_jumps == set()


def test_jump_to_a_frame_set_up_is_a_tail_call():
    # retail 0x2c9a58: a jump over its own ret to the next function's push ebp ; mov ebp, esp
    code = bytes.fromhex(
        '85c0'              # 1000 test eax, eax
        '7505'              # 1002 jne 1009
        'e902000000'        # 1004 jmp 100b
        '5e'                # 1009 pop esi
        'c3'                # 100a ret
        '55'                # 100b push ebp
        '8bec'              # 100c mov ebp, esp
        '5d'                # 100e pop ebp
        'c3')               # 100f ret
    found = discover(FakeImage(code))
    assert sorted(found) == [0x1000, 0x100b]
    assert found[0x1000].end == 0x100b and found[0x1000].tail_jumps == {0x100b}
    assert found[0x100b].end == 0x1010


def test_weak_start_inside_an_instruction_of_a_gap_function_is_dropped():
    # In retail, 0x232400 points into a ret 4. Here 0x1010 points into
    # a mov. Scanning the gap after the entry reveals the whole instruction.
    code = bytes.fromhex(
        'c3'                # 1000 the entry: ret
        + '40' * 13 +       # 1001 inc eax ... (a function nothing references)
        'b801020304'        # 100e mov eax, 0x04030201, over 0x1010
        'c3')               # 1013 ret
    found = discover(FakeImage(code, data=(0x1010).to_bytes(4, 'little')))
    assert sorted(found) == [0x1000, 0x1001]
    assert found[0x1001].end == 0x1014


def test_pointer_passed_where_a_known_function_is_passed_is_a_function():
    # As at retail 0x236973, the callback has no padding or alignment.
    # Both calls pass their first argument to 0x1040. The known callback
    # at 0x1030 identifies 0x1036 as another callback in that argument slot.
    code = pad(bytes.fromhex(
        '6830100000'        # 1000 push 0x1030
        'e836000000'        # 1005 call 0x1040
        '6836100000'        # 100a push 0x1036
        'e82c000000'        # 100f call 0x1040
        'c3'), 0x30) + bytes.fromhex(  # 1014 ret
        '33c0'              # 1030 xor eax, eax (no ret: falls into the next function)
        '40404040'          # 1032 inc eax x4
        'b801000000c3'      # 1036 mov eax, 1 ; ret
        'cccccccc'          # 103c padding
        'c3')               # 1040 the callee
    found = discover(FakeImage(code))
    assert sorted(found) == [0x1000, 0x1030, 0x1036, 0x1040]
    assert found[0x1030].end == 0x1036


def test_code_a_followed_jump_reaches_past_the_next_start_is_a_function():
    # Like the retail dispatcher that jumps to 0x238acf, the entry jumps
    # over another function. Cutting the entry at 0x1010 leaves the jump
    # target at 0x1015 for a second scan of the gaps.
    code = bytes.fromhex(
        '85c0'              # 1000 test eax, eax
        '7405'              # 1002 je 1009
        'e90c000000'        # 1004 jmp 1015
        'e802000000'        # 1009 call 1010
        'c3'                # 100e ret
        '90'                # 100f alignment
        '33c0c3'            # 1010 xor eax, eax ; ret
        '9090'              # 1013 alignment
        'b801000000c3')     # 1015 mov eax, 1 ; ret
    found = discover(FakeImage(code))
    assert sorted(found) == [0x1000, 0x1010, 0x1015]
    assert found[0x1000].end == 0x1010 and found[0x1015].end == 0x101b

def test_call_that_never_returns_ends_the_caller_after_its_pops():
    # retail 0x2305ef: call 0x2238f4 ; pop esi, and the next function right after
    code = pad(bytes.fromhex(
        '56'                # 1000 push esi
        '33f6'              # 1001 xor esi, esi
        'e818000000'        # 1003 call 1020, which never returns
        '5e'                # 1008 pop esi
        'b801000000'        # 1009 mov eax, 1 (a function nothing references)
        'c20400'), 0x20) + bytes.fromhex(  # 100e ret 4
        'ebfe')             # 1020 jmp 1020
    found = discover(FakeImage(code))
    assert sorted(found) == [0x1000, 0x1009, 0x1020]
    assert found[0x1000].end == 0x1009 and found[0x1000].calls == {0x1020}
    assert found[0x1009].end == 0x1011


def test_a_function_that_only_calls_one_that_never_returns_never_returns():
    # Retail 0x236917 calls only 0x2238f4, which never returns.
    # Here 0x1010 calls the endless loop at 0x1020 and ends after its pop.
    # Its caller at 0x1000 ends immediately after the call to 0x1010.
    code = pad(bytes.fromhex(
        'e80b000000'        # 1000 call 1010
        'b801000000c3'), 0x10) + pad(bytes.fromhex(  # 1005 mov eax, 1 ; ret
        '56'                # 1010 push esi
        'e80a000000'        # 1011 call 1020
        '5e'                # 1016 pop esi
        '33c0c3'), 0x10) + bytes.fromhex(  # 1017 xor eax, eax ; ret
        'ebfe')             # 1020 jmp 1020
    found = discover(FakeImage(code))
    assert sorted(found) == [0x1000, 0x1005, 0x1010, 0x1017, 0x1020]
    assert found[0x1000].end == 0x1005 and found[0x1010].end == 0x1017


@pytest.mark.parametrize('callee', ['ffe0', 'c3', 'e9fb0f0000'])  # jmp eax ; ret ; jmp out of the code
def test_a_callee_with_a_way_out_returns(callee):
    # an indirect jump, a ret or a path the trace cannot follow: the caller runs on
    code = pad(bytes.fromhex('e80b000000' '33c0c3'), 0x10) + bytes.fromhex(callee)
    found = discover(FakeImage(code))
    assert sorted(found) == [0x1000, 0x1010]
    assert found[0x1000].end == 0x1008


def test_not_starts_are_never_starts_even_when_seeded_or_pointed_at():
    # retail 0x231c00: 16-aligned, inside 0x231ae9, and data happens to hold it
    code = bytes.fromhex('90' * 0x1f + 'c3')
    image = FakeImage(code, data=(0x1010).to_bytes(4, 'little'))
    assert sorted(discover(image, seeds=[0x1010])) == [0x1000, 0x1010]
    found = discover(image, seeds=[0x1010], not_starts={0x1010})
    assert list(found) == [0x1000] and found[0x1000].end == 0x1020
