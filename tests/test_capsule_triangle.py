"""Compare capsule and triangle queries in the retail and checker images.

Run with pytest tests/test_capsule_triangle.py. On Windows add
-p no:faulthandler for Unicorn. The solver_images fixture from test_solver_rows
requires the local retail executable and a checker-built image.

Each image runs its own geometry helpers on the same generated inputs.
The test supplies the collector and contact owner, simulates array growth
and disables timing by setting both the buffer cursor and limit to zero.
"""
import math
import random
import struct

import pytest
pytest.importorskip('unicorn')
from unicorn.x86_const import (
    UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESP, UC_X86_REG_FPCW,
)
from test_solver_rows import solver_images, HEAP, STACK, STOP, symbol  # noqa: F401
from test_constraint_families import call_with_distinct_registers, put, words, return_from_hook

A, B, SHAPE_A, SHAPE_B = [HEAP + n for n in (0x100, 0x140, 0x200, 0x300)]
POSE_A, POSE_B, INPUT, AGENT = [HEAP + n for n in (0x400, 0x500, 0x600, 0x700)]
COLLECTOR, OWNER, TABLE, ARRAY, ITEMS = [HEAP + n for n in (0x800, 0x840, 0x880, 0x900, 0x1000)]
COLLECT, ADD_CONTACT, RELEASE_CONTACT = STOP + 0x100, STOP + 0x120, STOP + 0x130

UPDATE = 0x2f4440
AGENT_CLOSEST = 0x2f4f00
AGENT_PENETRATIONS = 0x2f63d0
PENETRATIONS = 0x2f6db0
# Map retail query addresses to checker names. Members take this in ECX.
TARGETS = {
    UPDATE: 'c_physlib_capsule_triangle_update::physlib_capsule_triangle_agent_update',
    AGENT_CLOSEST: 'c_physlib_capsule_triangle_distance::physlib_capsule_triangle_agent_closest',
    0x2f5960: 'physlib_capsule_triangle_closest_points',
    AGENT_PENETRATIONS: 'c_physlib_capsule_triangle_overlap::physlib_capsule_triangle_agent_penetrations',
    PENETRATIONS: 'physlib_capsule_triangle_penetrations',
}
MEMBERS = {UPDATE, AGENT_CLOSEST, AGENT_PENETRATIONS}
PENETRATION_QUERIES = {AGENT_PENETRATIONS, PENETRATIONS}


def inputs(seed):
    """Return a 64 KiB heap for one case, with capsule A and triangle B.
    The seed selects the geometry, poses, tolerance and initial contact IDs.
    """
    rng = random.Random(AGENT_CLOSEST + seed)
    data = bytearray(65536)

    def vec(address, xyz):
        put(data, address, '4f', *xyz, 0)

    triangle = [(-2, -1, 0), (2, -1, 0), (0, 2, 0)]
    ends = [(-0.5, 0, 0.1), (0.5, 0, 0.1)]
    # Mode 0 puts the capsule above the face. Modes 1 through 7 move it across
    # the face, above the bottom edge, outside in the face plane, far above,
    # to a point below, across at a slant or along an edge with signed zero.
    # Modes 8 and 9 collapse the triangle to a point or line. Modes 10 and 11
    # use nonfinite coordinates. The last four modes randomize both endpoints.
    mode = seed % 16
    if mode == 1:
        ends = [(0, 0, -1), (0, 0, 1)]
    elif mode == 2:
        ends = [(-3, -1, 0.1), (3, -1, 0.1)]
    elif mode == 3:
        ends = [(3, 3, 0), (4, 4, 0)]
    elif mode == 4:
        ends = [(-0.5, 0, 6), (0.5, 0, 6)]
    elif mode == 5:
        ends = [(0, 0, -0.1), (0, 0, -0.1)]
    elif mode == 6:
        ends = [(-3, 0, -0.5), (3, 0, 0.5)]
    elif mode == 7:
        ends = [(-2, -1, -0.0), (0, 2, 0.0)]
    elif mode == 8:
        triangle = [(0, 0, 0)] * 3
    elif mode == 9:
        triangle = [(-2, 0, 0), (0, 0, 0), (2, 0, 0)]
    elif mode == 10:
        ends = [(math.nan, 0, 0), (0, 0, math.inf)]
    elif mode == 11:
        triangle = [(math.nan, 0, 0), (1, 0, 0), (0, 1, 0)]
    elif mode >= 12:
        ends = [tuple(rng.uniform(-3, 3) for _ in range(3)) for _ in range(2)]
    if seed & 16:
        triangle = triangle[::-1]
    radius = [0, 0.15, 0.5, 1.0][seed // 16 % 4]
    put(data, SHAPE_A + 12, 'f', radius)
    put(data, SHAPE_B + 12, 'f', radius / 3)
    for i, v in enumerate(ends):
        vec(SHAPE_A + 16 + 16 * i, v)
    for i, v in enumerate(triangle):
        vec(SHAPE_B + 16 + 16 * i, v)
    # Equal rotations and translations preserve the analytic cases. The last
    # four modes add 0.51 radians to B's rotation and keep the translations equal.
    for index, pose in enumerate((POSE_A, POSE_B)):
        angle = (seed // 32) * 0.37 + (index * 0.51 if mode >= 12 else 0)
        c, s = math.cos(angle), math.sin(angle)
        for i, v in enumerate(((c, s, 0), (-s, c, 0), (0, 0, 1))):
            vec(pose + 32 + 16 * i, v)
        vec(pose + 80, (0.25, -0.5, 0.125) if seed & 64 else (0, 0, 0))
    put(data, A, '4I', SHAPE_A, 3, POSE_A, 0)
    put(data, B, '4I', SHAPE_B, 7, POSE_B, 0)
    if seed % 31 == 0:
        # Make A use B's pose and read the triangle's first two corners
        # as capsule endpoints.
        put(data, A, '4I', SHAPE_B, 3, POSE_B, 0)
    # The query reads its separation tolerance at +8. The agent holds the
    # contact owner at +8, three 16-bit IDs at +12 and triangle measures at +20.
    # An ID of 0xffff means the agent has no contact in that slot.
    put(data, INPUT + 8, 'f', [-0.1, 0, 0.05, 0.5][seed // 4 % 4])
    put(data, AGENT + 8, 'I', OWNER)
    put(data, AGENT + 12, '3H', *([0xffff] * 3 if seed % 3 else [10, 11, 12]))
    put(data, OWNER, 'I', TABLE + 16)
    put(data, TABLE, '2I', 0, COLLECT)
    put(data, TABLE + 16, '3I', 0, ADD_CONTACT, RELEASE_CONTACT)
    put(data, COLLECTOR, 'I', TABLE)
    # The array holds a data pointer, count and capacity. The high bit marks
    # borrowed storage. Capacity one lets a second contact trigger growth.
    put(data, ARRAY, '3I', ITEMS, 0, 0x80000000 | (1 if seed & 1 else 8))
    data[ITEMS - HEAP:ITEMS - HEAP + 0x400] = b'\xcd' * 0x400
    return data


def invoke(uc, address, args, receiver, precision, hooks=()):
    """Run a geometry call and check that it preserves the x87 control word."""
    uc.mem_write(STACK, b'\xa7' * 65536)
    call_with_distinct_registers(uc, address, args, receiver, range(0xabc000, 0xabc004),
                                 hooks, precision, instruction_budget=300000)
    assert uc.reg_read(UC_X86_REG_FPCW) == precision


def run(uc, addresses, va, seed, precision):
    """Run one seeded query and return the final heap, events and geometry helpers called.

    va identifies the retail query. addresses maps it and the helper names
    to their locations in the image running under Unicorn.
    """
    uc.mem_write(HEAP, bytes(inputs(seed)))
    for timer in addresses['timer']:
        uc.mem_write(timer, b'\0' * 4)
    invoke(uc, addresses['measures'], [SHAPE_B + 16, AGENT + 20], None, precision)
    events = []
    helpers = set()

    def finish(pop, result=0):
        """Return from a simulated call with result in EAX, removing pop
        argument bytes in addition to the return address.
        """
        uc.reg_write(UC_X86_REG_EAX, result)
        uc.reg_write(UC_X86_REG_ECX, 0x12345678)
        uc.reg_write(UC_X86_REG_EDX, 0x87654321)
        return_from_hook(uc, pop)

    def callback(machine, pc, size, user):
        """Record visits to geometry helpers and let them run. Supply the
        results of array growth and the collector and owner methods here.
        """
        sp = uc.reg_read(UC_X86_REG_ESP)
        if pc in (addresses['segments'], addresses['capsule_edge']):
            helpers.add('segments' if pc == addresses['segments'] else 'capsule_edge')
        elif pc == addresses['grow']:
            array, element_size = words(uc, sp + 4, 2)
            # A kept contact has two 16-byte vectors and a 16-bit ID, padded
            # to 48 bytes for alignment. ITEMS has room to grow in place.
            assert array == ARRAY and element_size == 48
            _, count, cap = words(uc, array, 3)
            events.append(('grow', count, cap & 0x7fffffff))
            uc.mem_write(array + 8, struct.pack('<I', 0x80000000 | max(1, (cap & 0x7fffffff) * 2)))
            finish(0)
        elif pc == COLLECT and va in PENETRATION_QUERIES:
            assert uc.reg_read(UC_X86_REG_ECX) == COLLECTOR
            assert words(uc, sp + 4, 2) == (A, B)
            events.append(('pair', A, B))
            finish(8)
        elif pc == COLLECT:
            assert uc.reg_read(UC_X86_REG_ECX) == COLLECTOR
            point = words(uc, sp + 4, 1)[0]
            # The collector gets the point and normal followed by two body
            # pointers. The owner's contact record holds only the 32 bytes of
            # vector data. The owner gets both bodies and the input separately.
            events.append(('contact', bytes(uc.mem_read(point, 40))))
            finish(4)
        elif pc == ADD_CONTACT:
            assert uc.reg_read(UC_X86_REG_ECX) == OWNER
            a, b, inp, point = words(uc, sp + 4, 4)
            assert (a, b, inp) == (A, B, INPUT)
            events.append(('add', bytes(uc.mem_read(point, 32))))
            finish(16, 0xffff if seed % 7 == 0 else 20 + len(events))
        elif pc == RELEASE_CONTACT:
            assert uc.reg_read(UC_X86_REG_ECX) == OWNER
            events.append(('release', words(uc, sp + 4, 1)[0]))
            finish(4)

    # The update takes a results structure pointing to the contact array.
    # The other queries take a collector with a vtable.
    if va == UPDATE:
        uc.mem_write(COLLECTOR, struct.pack('<I', ARRAY))
    targets = [addresses[name] for name in ('grow', 'segments', 'capsule_edge')]
    targets.extend((COLLECT, ADD_CONTACT, RELEASE_CONTACT))
    hooks = [(target, callback) for target in targets]
    invoke(uc, addresses[va], [A, B, INPUT, COLLECTOR], AGENT if va in MEMBERS else None, precision, hooks)
    return bytes(uc.mem_read(HEAP, 65536)), events, helpers


@pytest.mark.parametrize('va', TARGETS, ids=hex)
# x87 control words for 24-, 53- and 64-bit significands, respectively.
@pytest.mark.parametrize('precision', [0x7f, 0x27f, 0x37f])
def test_capsule_triangle_queries_match_retail(solver_images, va, precision):
    retail, compiled, symbols = solver_images
    retail_addresses = {v: v for v in TARGETS}
    retail_addresses.update(measures=0x308a50, grow=0x2d91d0, segments=0x308590,
                            capsule_edge=0x2f28f0, timer=[0x480154, 0x480158])
    compiled_addresses = {v: symbol(symbols, name) for v, name in TARGETS.items()}
    compiled_addresses.update(
        measures=symbol(symbols, 'physlib_triangle_get_normalization_factors'),
        grow=symbol(symbols, 'physlib_array_double_capacity'),
        segments=symbol(symbols, 'physlib_segments_find_closest_points'),
        capsule_edge=symbol(symbols, 'physlib_capsule_segment_get_contacts'),
        timer=[symbol(symbols, 'g_physlib_timing_buffer_cursor'), symbol(symbols, 'g_physlib_timing_buffer_limit')])
    kinds, helper_paths, empty = set(), set(), False
    for seed in range(128):
        expected = run(retail, retail_addresses, va, seed, precision)
        actual = run(compiled, compiled_addresses, va, seed, precision)
        assert expected == actual, (hex(va), seed, hex(precision), expected[1], actual[1])
        kinds.update(event[0] for event in expected[1])
        helper_paths.update(expected[2])
        empty |= not expected[1]
    assert empty
    assert 'segments' in helper_paths
    if va == UPDATE:
        assert {'add', 'release', 'grow'} <= kinds
        assert 'capsule_edge' in helper_paths
    elif va in PENETRATION_QUERIES:
        assert 'pair' in kinds
    else:
        assert 'contact' in kinds
