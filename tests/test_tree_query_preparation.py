"""Compare compiled plane and sphere queries with the retail code in Unicorn.

Run pytest tests/test_tree_query_preparation.py with the solver_images fixture.
Both modes capture the prepared state at the first call to the tree walker.
Preparation tests return immediately from that call. Traversal tests let the
walker and its leaf collectors run on synthetic command streams.
"""
import random
import struct

import pytest

pytest.importorskip('unicorn')
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_ESP, UC_X86_REG_FPCW
from test_constraint_families import put, words, return_from_hook
from test_contact_lifecycle import clobber
from test_solver_rows import (
    HEAP, STACK, X87_PRECISIONS, run_call, symbol as address, solver_images,  # noqa: F401
)

TREE, QUERY, PLANES = HEAP + 0x100, HEAP + 0x800, HEAP + 0x1000
LEAF_INDICES, ENCLOSED_RANGES = HEAP + 0x2000, HEAP + 0x2020


def inputs(kind, seed, traversal):
    """Return a seeded heap image and a plane count from 0 through 32.

    Sphere queries ignore the count. The fourth tree-origin component gives
    the number of fixed-point units per unit of length in the geometry's local coordinates.
    """
    rng = random.Random(seed)
    data = bytearray(rng.randbytes(65536))
    origin = [rng.uniform(-3, 3) for _ in range(3)] + [rng.choice([0.25, 1, 3, 65536])]
    if not traversal:
        origin[3] = [0.0, -0.0, 0.5, -2, 3, float('inf'), float('nan')][seed % 7]
    put(data, TREE, '4f', *origin)
    # Each list starts with 0 to 2 entries. The high capacity bit marks
    # caller-owned storage for 0x100 entries, enough to avoid allocation.
    for array, storage in [(LEAF_INDICES, HEAP + 0x3000), (ENCLOSED_RANGES, HEAP + 0x4000)]:
        put(data, array, 'III', storage, seed % 3, 0x80000100)
    count = seed % 33
    if kind == 'plane':
        put(data, QUERY, 'iI', count, PLANES)
        for index in range(32):
            values = [rng.uniform(-2, 2) for _ in range(4)]
            if traversal:
                # These planes accept x < 1e9, x < -1e9 and x < 1 respectively.
                # The last can cut a box, depending on the tree origin and scale.
                values = [1, 0, 0, [-1e9, 1e9, -1][seed % 3]]
            elif seed % 11 == 0:
                values[index % 4] = [float('nan'), float('inf'), -0.0][index % 3]
            put(data, PLANES + 16 * index, '4f', *values)
    else:
        values = [rng.uniform(-10, 10) for _ in range(3)] + [rng.uniform(-2, 20)]
        if traversal:
            values = [[0, 0, 0, 1e9], [1e9, 0, 0, 1], [0, 0, 0, 1]][seed % 3]
        elif seed % 11 == 0:
            values[seed % 4] = [float('nan'), float('inf'), -0.0][seed % 3]
        put(data, QUERY, '4f', *values)
    # Command bytes follow src/physics_library/shapes/physlib_bounds_tree_volume_queries.cpp.
    # The cases cover termination, leaf encodings, offsets, rescaling,
    # skips, narrow and wide bounds, and two ways to visit both children.
    streams = [
        b'\x00', b'\x37', b'\x50\xa1', b'\x51\x01\x02',
        b'\x09\x17\x60\x12\x52\x00\x01\x02',
        b'\x0a\x01\x00\x64\x01\x02\x53\x00\x00\x01\x04',
        b'\x01\x01\x02\x03\x0b\x00\x00\x01\x00\x39',
        b'\x05\x02\xff\xff\x3a',
        b'\x29\x00\x00\x00\x00\x00\x02\x2a\x00\x00\x00\x00\x00\x02\x2b\x00\x00\x00\x00\x00\x02\x3b',
        b'\x26\x00\x02\x27\x00\x02\x28\x00\x02\x3c',
        b'\x10\x01\x01\x01\x3d\x3e',
        b'\x13\x00\x00\x01\x3d\x3e',
    ]
    stream = streams[(seed // 3) % len(streams)] if traversal else b'\x00'
    data[TREE - HEAP + 0x30:TREE - HEAP + 0x30 + len(stream)] = stream
    return data, count


def execute(uc, entry, walker, data, kind, precision, traversal, alias):
    """Run one query and return the final heap and the walker's initial state.

    precision is the x87 control word. An aliased sphere reads its center
    and radius from the tree origin. The caller sets up plane aliases.
    """
    uc.mem_write(HEAP, bytes(data))
    uc.mem_write(STACK, b'\xcc' * 65536)
    query = TREE if alias and kind == 'sphere' else QUERY
    snapshots = []

    def capture(machine, va, size, user):
        """Record the first walker's arguments and the fields prepared by the query."""
        if snapshots:
            return  # Only the first call sees the prepared state.
        base = machine.reg_read(UC_X86_REG_ECX)
        stack = machine.reg_read(UC_X86_REG_ESP)
        walk_state, root, root_box = words(machine, stack + 4, 3)
        assert root == TREE + 0x30

        def read(offset, length):
            return bytes(machine.mem_read(base + offset, length))

        # Both walkers start with the leaf-list pointer, scale and range-list
        # pointer. The walk state holds six words, the root box two four-float corners.
        fields = [read(0, 4), read(0x10, 4), read(0x20, 4),
                  bytes(machine.mem_read(walk_state, 24)), bytes(machine.mem_read(root_box, 32))]
        if kind == 'plane':
            groups, = words(machine, base + 0x30, 1)
            assert groups <= 8
            # Each array holds eight 64-byte groups of four planes.
            # Compare only the filled groups of coefficients and absolute normal components.
            fields += [groups, read(0x40, groups * 64), read(0x240, groups * 64)]
        else:
            # The sphere collector stores the root box after its doubled
            # center relative to the tree origin and its diameter.
            assert root_box == base + 0x40
            fields += [read(0x30, 16)]
        snapshots.append(tuple(fields))
        if not traversal:
            machine.reg_write(UC_X86_REG_EAX, 0xcafebabe)
            clobber(machine)
            return_from_hook(machine, 12)

    run_call(uc, entry, (TREE, query, LEAF_INDICES, ENCLOSED_RANGES),
             hooks=[(walker, capture)], precision=precision)
    assert uc.reg_read(UC_X86_REG_FPCW) == precision
    assert len(snapshots) == 1
    return bytes(uc.mem_read(HEAP, 65536)), snapshots[0]


NAMES = {
    0x2dd930: 'physlib_tree_collect_in_planes', 0x2ddbd0: 'physlib_tree_collect_in_sphere',
    0x2dc220: 'c_physlib_tree_plane_query::physlib_tree_collect_within_planes',
    0x2dce60: 'c_physlib_tree_sphere_collector::physlib_tree_collect_touching_sphere',
}


@pytest.mark.parametrize('kind,entry,walker', [
    ('plane', 0x2dd930, 0x2dc220), ('sphere', 0x2ddbd0, 0x2dce60),
])
@pytest.mark.parametrize('precision', X87_PRECISIONS)
@pytest.mark.parametrize('traversal', [False, True], ids=['prepared-state', 'real-traversal'])
@pytest.mark.parametrize('alias', [False, True], ids=['separate', 'read-only-alias'])
def test_tree_queries_against_retail(solver_images, kind, entry, walker, precision, traversal, alias):
    retail, compiled, symbols = solver_images
    target = address(symbols, NAMES[entry])
    walk_target = address(symbols, NAMES[walker])
    outcomes = set()
    groups_seen = set()
    for seed in range(132):
        data, count = inputs(kind, seed, traversal)
        if alias and kind == 'plane':
            # The two lists share their storage but keep separate counts.
            # In preparation-only cases the plane array also starts at the tree origin.
            put(data, ENCLOSED_RANGES, 'I', HEAP + 0x3000)
            if not traversal:
                put(data, QUERY, 'iI', count, TREE)
        actual = execute(compiled, target, walk_target, data, kind, precision, traversal, alias)
        expected = execute(retail, entry, walker, data, kind, precision, traversal, alias)
        assert actual == expected, (kind, precision, traversal, seed)
        if kind == 'plane':
            assert actual[1][5] == (count + 3) // 4
        groups_seen.add((count + 3) // 4)
        # Subtract each list's initial count to measure how many entries the walk adds.
        outcomes.add(tuple(
            struct.unpack_from('<I', actual[0], array - HEAP + 4)[0] - seed % 3
            for array in (ENCLOSED_RANGES, LEAF_INDICES)))
    assert groups_seen == set(range(9))
    if traversal:
        assert (0, 0) in outcomes and any(a or b for a, b in outcomes)
