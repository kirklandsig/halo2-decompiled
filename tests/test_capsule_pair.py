"""Check where physlib_capsule_capsule_closest_points and the matching agent
method report contact between two shapes with rounded ends.

Run with pytest tests/test_capsule_pair.py. The solver_images fixture from
test_solver_rows supplies both images and the checker's symbols. Each image
runs its own geometry code. A collector records the contacts for comparison.
"""
import random
import struct

import pytest
pytest.importorskip('unicorn')
from unicorn import x86_const as r
from test_constraint_families import put, return_from_hook, words
from test_solver_rows import HEAP, STACK, STOP, run_call, symbol, solver_images  # noqa: F401

AGENT_CLOSEST = 0x2f3920
DUMMY_AGENT = HEAP + 0xf000
A, B, SHAPES, PLACEMENTS, INPUT, COLLECTOR, CALLBACK = [
    HEAP, HEAP + 0x100, HEAP + 0x200, HEAP + 0x400,
    HEAP + 0x800, HEAP + 0x900, STOP + 16]


def capsule_pair(seed, geometry):
    rng = random.Random(seed)
    data = bytearray(b'\xcd' * 65536)

    for index, body in enumerate((A, B)):
        shape, placement = SHAPES + 0x100 * index, PLACEMENTS + 0x100 * index
        # The body holds a shape pointer, key, placement pointer and parent.
        # The shape has its radius at +12 and two 16-byte endpoints at +16.
        # The placement has three axes at +32 and a translation at +80.
        put(data, body, '4I', shape, seed + index, placement, 0)
        put(data, shape + 12, 'f', [0.0, 0.1, 0.5, 2.0][(seed + index) % 4])
        ends = [(-1, 0, 0, 1), (1, 0, 0, 1)] if index == 0 else [(0, -1, 0, 1), (0, 1, 0, 1)]
        if geometry in ('parallel', 'alias'):
            direction = [(0, 2, 3), (2, 0, 3), (2, 3, 0)][seed % 3]
            ends = [tuple(-v for v in direction) + (1,), direction + (1,)]
        elif geometry == 'point':
            point = (0, 0, 0, 1)
            ends = [point, point] if index == 0 or seed % 2 else ends
        elif geometry == 'nonfinite':
            ends = [list(point) for point in ends]
            ends[seed % 2][(seed // 2) % 4] = [float('nan'), float('inf'), -float('inf')][seed % 3]
        for j, point in enumerate(ends):
            put(data, shape + 16 + 16 * j, '4f', *point)
        for j, axis in enumerate([(1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 1, 0)]):
            put(data, placement + 32 + 16 * j, '4f', *axis)
        put(data, placement + 80, '4f', rng.uniform(-0.5, 0.5), rng.uniform(-0.5, 0.5),
            (0 if index == 0 else [0.01, 0.5, 3.0][seed % 3]), 0)
        if geometry == 'clamped':
            put(data, placement + 80, '4f', index * [1.0, 2.0, 8.0][seed % 3],
                index * [2.0, 0.0, -3.0][(seed // 3) % 3], 0, 0)
        elif geometry in ('parallel', 'point', 'alias'):
            put(data, placement + 80, '4f', 0, 0, index * [0.0, 0.125, 8.0, 0.0][seed % 4], 0)
        if geometry != 'crossed' and seed % 8 == 7:
            # Rotate both bodies a quarter turn about Z and keep their translations.
            for j, axis in enumerate([(0, 1, 0, 0), (-1, 0, 0, 0), (0, 0, 1, 0)]):
                put(data, placement + 32 + 16 * j, '4f', *axis)
    if geometry == 'alias':
        # B shares A's placement, shape or both for remainders 0, 1 and 2.
        if seed % 3 != 0:
            put(data, B, 'I', SHAPES)
        if seed % 3 != 1:
            put(data, B + 8, 'I', PLACEMENTS)
    # The tolerance at +8 extends the combined radii for the distance test.
    put(data, INPUT + 8, 'f', [0.0, 0.125, -0.25, float('nan')][seed % 4])
    # Place the collector's vtable at +16 with add_contact in its second slot.
    put(data, COLLECTOR, 'I', COLLECTOR + 16)
    put(data, COLLECTOR + 20, 'I', CALLBACK)
    return data


def collect_contact(machine, events):
    sp = machine.reg_read(r.UC_X86_REG_ESP)
    contact, = words(machine, sp + 4)
    assert machine.reg_read(r.UC_X86_REG_ECX) == COLLECTOR
    # Two 16-byte vectors hold the point and normal. The next
    # eight bytes hold the two body pointers.
    payload = bytes(machine.mem_read(contact, 40))
    assert struct.unpack('<2I', payload[32:]) == (A, B)
    events.append(payload)
    # Simulate add_contact returning. Clobber the volatile registers
    # and pop the return address and the contact pointer.
    machine.reg_write(r.UC_X86_REG_EAX, 0xabcdef01)
    machine.reg_write(r.UC_X86_REG_ECX, 0x87654321)
    machine.reg_write(r.UC_X86_REG_EDX, 0x10203040)
    return_from_hook(machine, 4)


def run_query(uc, start, data, cursor, limit, precision, va, original, paths, axes):
    uc.mem_write(HEAP, bytes(data))
    uc.mem_write(cursor, struct.pack('<I', 0))
    uc.mem_write(limit, struct.pack('<I', 0))
    events = []

    def record_path(machine, pc, size, unused):
        offset = pc - va
        if offset == 0x2d4:
            axes.add(machine.reg_read(r.UC_X86_REG_ECX))
        else:
            paths.add(offset)

    def callback(machine, pc, size, unused):
        collect_contact(machine, events)

    hooks = [(CALLBACK, callback)]
    if original:
        # Record the clamped, crossed and parallel paths and the fallback axis.
        hooks.extend((va + offset, record_path) for offset in (0x1bf, 0x1cc, 0x282, 0x2d4))
    uc.mem_write(STACK, b'\xcd' * 65536)
    # Only the method pops its arguments. It never reads the agent itself.
    receiver = DUMMY_AGENT if va == AGENT_CLOSEST else None
    run_call(uc, start, [A, B, INPUT, COLLECTOR], receiver, hooks, precision)
    assert uc.reg_read(r.UC_X86_REG_FPCW) == precision
    return bytes(uc.mem_read(HEAP, 65536)), events


def check_geometry_coverage(geometry, admissions, paths, axes):
    if geometry == 'crossed':
        assert admissions == {False, True}
        assert 0x1cc in paths
    elif geometry == 'clamped':
        assert admissions == {False, True}
        assert 0x1bf in paths
    elif geometry == 'parallel':
        assert 0x282 in paths
        assert axes == {0, 1, 2}
    elif geometry == 'point':
        assert 0x282 in paths


@pytest.mark.parametrize('geometry', ['crossed', 'clamped', 'parallel', 'point', 'nonfinite', 'alias'])
# x87 control words for 24-, 53- and 64-bit significands, respectively.
@pytest.mark.parametrize('precision', [0x007f, 0x027f, 0x037f])
@pytest.mark.parametrize('va,name', [(AGENT_CLOSEST, 'c_physlib_capsule_capsule_closest_view::physlib_capsule_capsule_agent_closest'),
                                   (0x2f3d00, 'physlib_capsule_capsule_closest_points')])
def test_capsule_contacts_against_retail(solver_images, precision, va, name, geometry):
    retail, compiled, symbols = solver_images
    compiled_entry = symbol(symbols, name)
    # Each list gives the retail address first and the checker address second.
    # Equal cursor and limit values prevent the query from recording timing marks.
    cursors = [0x480154, symbol(symbols, 'g_physlib_timing_buffer_cursor')]
    limits = [0x480158, symbol(symbols, 'g_physlib_timing_buffer_limit')]
    # Across all seeds, track the retail branches, fallback axes and whether
    # the collector receives a contact.
    paths, axes, admissions = set(), set(), set()
    for seed in range(96):
        data = capsule_pair(seed, geometry)
        results = []
        for index, (uc, start) in enumerate([(retail, va), (compiled, compiled_entry)]):
            results.append(run_query(uc, start, data, cursors[index], limits[index],
                                     precision, va, index == 0, paths, axes))
        assert results[0] == results[1], (hex(va), seed, precision, results[0][1], results[1][1])
        admissions.add(bool(results[0][1]))
    check_geometry_coverage(geometry, admissions, paths, axes)
