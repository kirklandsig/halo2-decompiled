"""Test LibraryCode in tools/library_code.py and the entries in config/library_versions.csv.

Start at test_the_same_library_function_is_verified_by_its_code for single
functions. The tests using checked show how library calls and data references
affect a caller's report. Start at version_rows for checks of the table's
addresses, reasons and names.

The library is made up. Its entries only load the client and jump on, as those
of the online library do, so two of them differ in nothing but the jump. Our
image starts at 0x401000 and the disc's at 0x1000, with the functions in the
same order and the variables at 0x402000 and 0x50000.
"""
import csv
import os
import re

import pytest

import source_tree
from check import check_function
from check_targets import Identity, Targets, function_targets, settle_statuses
from image_samples import HI, LO, FakeImage, call, image
from library_code import SPECIAL_NAMES, VERSIONS_CSV, LibraryCode
from reduced import LIBRARY_MEMBERS
from standins import Marked
from xbe import ROOT, Section

MAP = """ Preferred load address is 00400000
 0001:00000000 00000200H .text                   CODE
 0002:00000000 00000040H .data                   DATA
 0001:00000000       ?caller@@YIXXZ             00401000 f   a.obj
 0001:00000040       _NetConnect@4              00401040 f   net:net.obj
 0001:00000050       _NetClose@4                00401050 f   net:net.obj
 0001:00000060       ?Connect@CNet@@QAEHK@Z     00401060 f   net:net.obj
 0001:00000090       ?Close@CNet@@QAEHK@Z       00401090 f   net:net.obj
 0001:000000c0       _GetTicks@0                004010c0 f   net:net.obj
 0001:000000d0       _Nothing@0                 004010d0 f   net:net.obj
 0001:000000e0       _LongConnect@4             004010e0 f   net:net.obj
 0001:00000120       _LongClose@4               00401120 f   net:net.obj
 0002:00000000       ?g_net@@3PAVCNet@@A        00402000     net:net.obj
 0002:00000004       ?g_options@@3JA            00402004     a.obj
 0002:00000008       __imp__KeTickCount         00402008     xboxkrnl:xboxkrnl.exe
 0002:00000008       _KeTickCount               00402008     xboxkrnl:xboxkrnl.exe
 0002:0000000c       ?g_net_state@@3PAJA         0040200c     net:net.obj
"""
OUR_BASE, DISC_BASE = 0x401000, 0x1000
OUR_DATA, DISC_DATA = 0x402000, 0x50000
CALLER = Marked('src/a.cpp', DISC_BASE, 'caller', 'void', [])
CONNECT, CLOSE, CONNECT_BODY, CLOSE_BODY, TICKS, NOTHING, LONG_CONNECT, LONG_CLOSE = (
    0x40, 0x50, 0x60, 0x90, 0xc0, 0xd0, 0xe0, 0x120)
KE_TICK_COUNT_ORDINAL = 0x8000009C  # Bit 31 marks an Xbox kernel import by ordinal.
LONG_CODE = b'\x40' * 40  # inc eax, at the start of the two long functions


def entry(base, data, at, body):
    """Return an 11-byte library entry that loads the client into ECX and jumps to body.

    The client address and jump displacement take four bytes each,
    leaving three instruction bytes to compare.
    """
    jump = call(base + at + 6, base + body)
    return b'\x8b\x0d' + data.to_bytes(4, 'little') + b'\xe9' + jump[1:]


def library(base, data, close=b'\x33', connect=b'\x31'):
    """Return the sample library linked at base with its variables at data.

    close and connect set the first opcode in CNet::Close and CNet::Connect
    respectively. Each function repeats that instruction ten times.
    """
    return {
        base + CONNECT: entry(base, data, CONNECT, CONNECT_BODY),
        base + CLOSE: entry(base, data, CLOSE, CLOSE_BODY),
        base + CONNECT_BODY: (connect + b'\xc0') * 10 + b'\xa1' + (data + 0xc).to_bytes(4, 'little') + b'\xc3',
        base + CLOSE_BODY: (close + b'\xc0') * 10 + b'\xc3',
        base + TICKS: b'\xa1' + (data + 8).to_bytes(4, 'little') + b'\x8b\x00\xc3',  # reads the kernel's clock
        base + NOTHING: b'\x33\xc0\xc3',
        base + LONG_CONNECT: LONG_CODE + call(base + LONG_CONNECT + len(LONG_CODE), base + CONNECT_BODY) + b'\xc3',
        base + LONG_CLOSE: LONG_CODE + call(base + LONG_CLOSE + len(LONG_CODE), base + CLOSE_BODY) + b'\xc3',
        data + 8: KE_TICK_COUNT_ORDINAL.to_bytes(4, 'little'),
    }


FIELDS = [CONNECT + 2, CLOSE + 2, CONNECT_BODY + 21, TICKS + 1]
JUMPS = [CONNECT + 7, CLOSE + 7, LONG_CONNECT + len(LONG_CODE) + 1, LONG_CLOSE + len(LONG_CODE) + 1]


def our_image(caller=b'', absolute=(), relative=(), text=MAP):
    """Build the linked image with the caller first and the sample library after it."""
    fixups, last = 'FIXUPS:', 0
    for at in sorted(JUMPS + list(relative)):
        fixups += f' {OUR_BASE + at - 0x400000 - last:x}'
        last = OUR_BASE + at - 0x400000
    code = {OUR_BASE: caller, **library(OUR_BASE, OUR_DATA)}
    return image(text + fixups + '\n', code, [OUR_BASE + at for at in FIELDS + list(absolute)])


def disc_image(caller=b'', changes=None, **library_changes):
    disc = FakeImage({DISC_BASE: caller, **library(DISC_BASE, DISC_DATA, **library_changes), **(changes or {})})
    disc.sections = [Section('XNET', DISC_BASE, 0x200, 0, 0x200, 0)]
    return disc


def compared(ours=None, disc=None, rows=None, markers=(CALLER,), versions=None):
    ours = ours or our_image()
    return LibraryCode(ours, disc or disc_image(), Identity(ours.linkmap, rows or {}, list(markers)), versions or {})


def learned(code, *functions):
    """Record the game's call targets in code and return the same comparison object.

    Give each target as a pair of library offsets, ours first and the disc's
    second. A single offset applies to both libraries.
    """
    pairs = [f if isinstance(f, tuple) else (f, f) for f in functions]
    code.learn([(OUR_BASE + ours, DISC_BASE + disc) for ours, disc in pairs])
    return code


def verdict(code, ours, disc):
    """Return the verdict for a call given its target offset in each library."""
    return code.verdict(code.ours.linkmap.symbol_at(OUR_BASE + ours), DISC_BASE + disc)


@pytest.mark.parametrize('function', [CONNECT, CLOSE, CONNECT_BODY, CLOSE_BODY, TICKS, LONG_CONNECT, LONG_CLOSE])
def test_the_same_library_function_is_verified_by_its_code(function):
    assert verdict(compared(), function, function) == ('verified', None, None)


def test_entries_that_only_jump_on_are_told_apart_by_where_they_jump():
    # Both entries have the same three fixed bytes. Only the jump distinguishes connect from close.
    assert verdict(compared(), CONNECT, CLOSE) == ('differs', None, 'NetConnect > CNet::Connect at 0x1090')


def test_long_functions_with_the_same_code_are_told_apart_by_what_they_call():
    assert verdict(compared(), LONG_CONNECT, LONG_CLOSE)[0] == 'differs'


def test_functions_that_set_one_variable_of_many_are_told_apart_by_the_variable():
    # mov [state + 4], ecx beside mov [state + 8], ecx, as in the graphics library
    text = MAP.replace('_Nothing@0 ', '_SetFirst@4').replace('_GetTicks@0 ', '_SetSecond@4')
    def setters(base, state):
        return {base + at: b'\x89\x0d' + (state + offset).to_bytes(4, 'little') + b'\x90\x90\x90\xc3'
                for at, offset in ((NOTHING, 4), (TICKS, 8))}
    ours = our_image(absolute=[NOTHING + 2, TICKS + 2], text=text)
    ours.absolute.remove(OUR_BASE + TICKS + 1)
    ours.image.code.update(setters(OUR_BASE, OUR_DATA + 0xc))
    code = compared(ours, disc_image(changes=setters(DISC_BASE, DISC_DATA + 0xc)))
    code.learn([(OUR_BASE + at, DISC_BASE + at) for at in (CONNECT, NOTHING, TICKS)])
    assert verdict(code, NOTHING, NOTHING)[0] == 'verified'
    assert verdict(code, NOTHING, TICKS) == ('differs', None, 'SetFirst > g_net_state')


def test_an_address_in_the_middle_of_a_library_function_differs():
    assert verdict(compared(), CONNECT_BODY, CONNECT_BODY + 1)[0] == 'differs'


def test_a_library_function_that_calls_changed_code_differs():
    assert verdict(compared(disc=disc_image(changes={DISC_BASE + CLOSE_BODY: b'\x90'})), CLOSE, CLOSE)[0] == 'differs'


def test_another_version_of_a_function_is_accepted_only_where_it_is_listed():
    newer = disc_image(close=b'\x2b')  # sub eax, eax where ours has xor eax, eax
    assert verdict(compared(disc=newer), CLOSE, CLOSE) == ('differs', None, 'NetClose > CNet::Close at 0x1090')
    listed = compared(disc=newer, versions={DISC_BASE + CLOSE_BODY: 'CNet::Close'})
    assert verdict(listed, CLOSE, CLOSE) == ('verified', None, None)
    assert verdict(listed, CLOSE_BODY, CLOSE_BODY) == ('unverified', 'another library version', None)
    # the list stands for one function at one address, so a wrong call to that address still shows
    assert verdict(listed, CONNECT, CLOSE)[0] == 'differs'


def test_a_version_without_a_name_counts_only_where_a_library_function_calls_it():
    inside = compared(disc=disc_image(close=b'\x2b'), versions={DISC_BASE + CLOSE_BODY: ''})
    learned(inside, CLOSE, LONG_CLOSE)
    assert verdict(inside, LONG_CLOSE, LONG_CLOSE) == ('verified', None, None)
    # an entry that jumps there has only three bytes of its own to compare
    assert verdict(inside, CLOSE, CLOSE) == ('unverified', 'too little library code', None)
    # the game's own call to the address still shows
    learned(inside, CLOSE_BODY)
    assert verdict(inside, CLOSE_BODY, CLOSE_BODY) == ('differs', None, 'CNet::Close at 0x1090')


def test_the_optimizer_can_lead_the_game_inside_a_library_that_it_builds():
    text = MAP.replace('00401090 f   net:net.obj', f'00401090 f   {min(LIBRARY_MEMBERS)}')
    built = compared(our_image(text=text), disc_image(close=b'\x2b'), versions={DISC_BASE + CLOSE_BODY: ''})
    learned(built, CLOSE_BODY)
    assert verdict(built, CLOSE_BODY, CLOSE_BODY) == ('unverified', 'another library version', None)
    assert verdict(built, CONNECT_BODY, CLOSE_BODY)[0] == 'differs'


def test_a_wrong_call_shows_although_a_version_without_a_name_is_behind_it():
    # the disc has our function's own code at another address, so the row means another function
    one = compared(disc=disc_image(close=b'\x2b'), versions={DISC_BASE + CLOSE_BODY: ''})
    learned(one, (LONG_CONNECT, LONG_CLOSE))
    assert verdict(one, LONG_CONNECT, LONG_CLOSE) == ('differs', None, 'LongConnect > CNet::Connect at 0x1090')
    # both are other versions, so only the right calls tell which row means which function
    both = compared(disc=disc_image(close=b'\x2b', connect=b'\x2b'),
                    versions={DISC_BASE + CLOSE_BODY: '', DISC_BASE + CONNECT_BODY: ''})
    learned(both, LONG_CONNECT, LONG_CLOSE, CONNECT, CLOSE, (LONG_CONNECT, LONG_CLOSE))
    assert verdict(both, LONG_CONNECT, LONG_CLOSE)[0] == 'differs'
    assert verdict(both, LONG_CLOSE, LONG_CLOSE)[0] == 'verified'


def test_an_import_is_told_apart_by_its_number():
    other_number = disc_image(changes={DISC_DATA + 8: (0x80000001).to_bytes(4, 'little')})
    # the map gives an import two names, and either can come first
    answer = verdict(compared(disc=other_number), TICKS, TICKS)
    assert answer[0] == 'differs' and answer[2] in ('GetTicks > __imp__KeTickCount', 'GetTicks > _KeTickCount')
    code = compared(disc=other_number)
    assert code.verdict(code.ours.linkmap.symbol_at(OUR_DATA + 8), DISC_DATA + 8)[0] == 'differs'
    assert compared().verdict(code.ours.linkmap.symbol_at(OUR_DATA + 8), DISC_DATA + 8)[0] == 'verified'


def test_a_function_with_too_little_code_stays_open():
    assert verdict(compared(), NOTHING, NOTHING) == ('unverified', 'too little library code', None)


def test_one_name_stands_for_one_address():
    # the disc holds the same code twice, so the code alone cannot say which of the two ours is
    twice = disc_image(changes={DISC_BASE + 0x180: library(DISC_BASE, DISC_DATA)[DISC_BASE + CLOSE_BODY]})
    code = compared(disc=twice)
    assert verdict(code, CLOSE_BODY, CLOSE_BODY)[0] == 'verified'
    assert verdict(code, CLOSE_BODY, 0x180) == ('differs', None, 'the same code as CNet::Close at 0x1090')


@pytest.mark.parametrize('first, label', [
    (b'\xeb\x00', 0xd2),              # jmp to the next label
    (b'\xe8\x01\0\0\0\xc3', 0xd6),  # call the next label; ret
    (b'\x33\xd2', 0xd2),              # fall through to it
])
def test_a_label_in_assembly_is_compared_with_the_code_behind_it(first, label):
    # The map lists the label as a separate function. The assembler knew the
    # distance to it, so neither the jump nor the call needs a linker fixup.
    text = MAP.replace('_Nothing@0 ', '__CIpow    ').replace(
        ' 0001:000000e0', f' 0001:{label:08x}       __powhlp                   {OUR_BASE + label:08x} f   net:net.obj\n'
        ' 0001:000000e0', 1)
    body = first + b'\x31\xc0' * 4
    ours = our_image(text=text)
    ours.image.code[OUR_BASE + NOTHING] = body + b'\xc3'
    for theirs, answer in ((body + b'\xc3', 'verified'), (body[:-2] + b'\x33\xc0\xc3', 'differs')):
        assert verdict(compared(ours, disc_image(changes={DISC_BASE + NOTHING: theirs})), NOTHING, NOTHING)[0] == answer


def test_code_behind_the_end_of_a_function_does_not_count():
    # The map omits a static function immediately after CNet::Close. The extra call belongs to that function.
    hidden = OUR_BASE + CLOSE_BODY + 21
    ours = our_image(relative=[CLOSE_BODY + 22])
    ours.image.code[hidden] = call(hidden, OUR_BASE + CONNECT_BODY) + b'\xc3'
    assert verdict(compared(ours), CLOSE_BODY, CLOSE_BODY)[0] == 'verified'


@pytest.mark.parametrize('row, judged', [({'owner': 'xdk:xnet'}, True), ({'owner': 'game'}, False), (None, True)])
def test_a_call_of_ours_into_the_game_is_judged_where_the_disc_enters_a_library(row, judged):
    # without a row in the inventory the section decides
    text = MAP.replace('?caller@@YIXXZ ', '?unmarked@@YIXXZ')
    code = compared(our_image(text=text), rows={0x1040: {'size': '11', **row}} if row else {}, markers=())
    assert code.settles(code.ours.linkmap.symbol_at(OUR_BASE), 0x1040) is judged


def test_marked_functions_are_left_to_their_markers():
    code = compared(markers=[CALLER, Marked('src/a.cpp', 0x1040, 'other', 'void', [])])
    assert not code.settles(code.ours.linkmap.symbol_at(OUR_BASE), 0x1050)
    assert not code.settles(code.ours.linkmap.symbol_at(OUR_BASE + CONNECT), 0x1040)


def checked(caller_code, disc_code, absolute=(), relative=(), globals_table=None, versions=None, **library_changes):
    """Return the marked caller's report entry after checking its library references."""
    ours, disc = our_image(caller_code, absolute, relative), disc_image(disc_code, **library_changes)
    code = compared(ours, disc, versions=versions)
    code.learn([(OUR_BASE + at, DISC_BASE + at) for at in (CONNECT, CLOSE)])
    targets = Targets(code.identity, ours.image, disc, globals_table or {}, code)
    fields = {OUR_BASE + k for k in absolute}, {OUR_BASE + k for k in relative}
    status, first, _, _ = check_function(caller_code, OUR_BASE, disc_code, DISC_BASE, *fields, LO, HI, code.identity)
    report = {'00001000': dict(name='caller', status=status, size=len(disc_code), ours=len(caller_code),
                               first_difference=first, score=0,
                               targets=function_targets(caller_code, OUR_BASE, disc_code, DISC_BASE, *fields, targets))}
    settle_statuses(report)
    return report['00001000']


def calling(base, function):
    return call(base, base + function) + b'\xc3'


def test_a_call_to_another_library_function_demotes_the_match(capsys):
    right = checked(calling(OUR_BASE, CLOSE), calling(DISC_BASE, CLOSE), relative=[1])
    assert right['status'] == 'matched' and right['targets']['verified'] == 1
    wrong = checked(calling(OUR_BASE, CONNECT), calling(DISC_BASE, CLOSE), relative=[1])
    assert wrong['status'] == 'near' and wrong['targets']['differs'] == 1
    assert ('ours leads to NetConnect, which has other code (NetConnect > CNet::Connect at 0x1090), '
            "retail's to 0x1050") in capsys.readouterr().out


@pytest.mark.parametrize('name, status', [('CNet::Close', 'matched'), ('', 'near')])
def test_a_call_of_the_game_to_another_version_needs_the_name_in_the_table(name, status):
    code = calling(OUR_BASE, CLOSE_BODY), calling(DISC_BASE, CLOSE_BODY)
    assert checked(*code, relative=[1], versions={DISC_BASE + CLOSE_BODY: name}, close=b'\x2b')['status'] == status


def reading(address):
    return b'\xa1' + address.to_bytes(4, 'little') + b'\xc3'


def test_a_library_variable_must_be_the_one_that_the_librarys_own_code_reads():
    assert checked(reading(OUR_DATA + 0xc), reading(DISC_DATA + 0xc), [1])['status'] == 'matched'
    wrong = checked(reading(OUR_DATA + 0xc), reading(DISC_DATA + 4), [1])
    assert wrong['status'] == 'near' and wrong['targets']['differing'][0]['expected'] == '0x5000c'


def test_a_field_behind_the_part_of_a_library_variable_that_its_code_reads_stays_open():
    # the map gives the library's last variable all that follows it, such as an unnamed table of the game
    entry = checked(reading(OUR_DATA + 0x20), reading(DISC_DATA + 0x30), [1])
    assert entry['status'] == 'matched' and entry['targets']['categories'] == {'library data': 1}


def test_a_global_of_the_game_cannot_stand_where_the_library_has_a_variable():
    # the test's globals table puts g_options at the address of the library's g_net
    wrong = checked(reading(OUR_DATA + 4), reading(DISC_DATA), [1], globals_table={'g_options': DISC_DATA})
    assert wrong['status'] == 'near'
    assert wrong['targets']['differing'][0]['ours'] == "g_options, not the library's g_net"
    assert checked(reading(OUR_DATA + 4), reading(DISC_DATA), [1])['status'] == 'near'  # without a row in the table, too
    assert checked(reading(OUR_DATA + 4), reading(DISC_DATA + 4), [1],
                   globals_table={'g_options': DISC_DATA + 4})['status'] == 'matched'


def test_a_listed_stand_in_for_a_library_variable_counts_only_at_its_address():
    code = reading(OUR_DATA + 4), reading(DISC_DATA)
    table = {'g_options': DISC_DATA}
    listed = checked(*code, [1], globals_table=table, versions={DISC_DATA: 'g_options'})
    assert listed['status'] == 'matched' and listed['targets']['verified'] == 1
    for versions in ({DISC_DATA: 'g_other'}, {DISC_DATA: ''}, {DISC_DATA + 0xc: 'g_options'}):
        assert checked(*code, [1], globals_table=table, versions=versions)['status'] == 'near'


def version_rows():
    with open(VERSIONS_CSV, newline='', encoding='utf-8') as f:
        return list(csv.DictReader(f))


def test_every_listed_version_has_a_reason_in_plain_words():
    rows = version_rows()
    assert rows and len({row['address'] for row in rows}) == len(rows)
    for row in rows:
        assert row['reason'].endswith('.'), row
        # neither a class nor a function of a library, such as CNet::Close, NetClose or net_close
        assert not re.search(r'::|\w_\w|[a-z][A-Z]|[A-Z]{2,}[a-z]', row['reason']), row


def test_the_source_has_every_name_of_the_version_table():
    missing = {row['name'] for row in version_rows()} - {'', *SPECIAL_NAMES.values()}
    for path in source_tree.sources() + source_tree.headers():
        if missing:
            with open(os.path.join(ROOT, path), encoding='utf-8') as f:
                text = f.read()
            missing = {m for m in missing if not re.search(rf'\b{re.escape(m)}\b', text)}
    assert not missing
