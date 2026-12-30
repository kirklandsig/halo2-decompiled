"""Check how physlib_hull_get_support_vertex finds the farthest point in a
direction and how physlib_hull_gather_indexed_vertices copies selected points,
even when input and output overlap.
"""
import random
import struct

import pytest
pytest.importorskip('unicorn')
from unicorn import x86_const as r
from test_constraint_families import put, execute
from test_solver_rows import HEAP, STACK, symbol, solver_images  # noqa: F401

SUPPORT_VA, GATHER_VA = 0x2fd260, 0x2fd430
BLOCKS_OFFSET = 0x30  # The block pointer and block count start here.
VERTEX_ID_FLOAT_TAG = 0x3f000000  # Float bits of 0.5.
VERTEX_INDEX_MASK = 0x1f  # Eight blocks of four vertices.
SUPPORT_MASK_PC = 0x2fd300  # EDX holds the four support-vertex comparison bits here in retail.
OBJECT, DIRECTION, INDICES, OUTPUT, BLOCKS = [
    HEAP, HEAP + 0x100, HEAP + 0x200, HEAP + 0x400, HEAP + 0x1000]


def vertex_query(seed, alias, va):
    rng = random.Random(seed)
    data = bytearray(b'\xcd' * 65536)

    block_count = 2 if seed < 16 else [-1, 0, 1, 2, 3, 4, 7, 8][seed % 8]
    put(data, OBJECT + BLOCKS_OFFSET, 'Ii', BLOCKS, block_count)
    for block in range(8):
        for coordinate in range(3):
            if seed >= 128:
                # Integer transfers must preserve signaling-NaN payloads,
                # subnormals and signed zero, including when output aliases
                # coordinates consumed by a later unrolled iteration.
                bits = [0, 0x80000000, 1, 0x807fffff, 0x7f800001,
                        0xff800123, 0x7fc12345, 0xffc54321]
                put(data, BLOCKS + block * 48 + coordinate * 16, '4I',
                    *(rng.choice(bits) for _ in range(4)))
                continue
            values = [rng.uniform(-10, 10) for _ in range(4)]
            if seed < 16:
                values = [0.0] * 4
                if block == 1 and coordinate == 0:
                    values = [1.0 if seed & (1 << lane) else -1.0 for lane in range(4)]
            elif seed % 11 == 0:
                values = [0.0, -0.0, 1.0, 1.0]
            elif seed % 7 == 0:
                values[(seed + block + coordinate) % 4] = [float('nan'), float('inf'), -float('inf')][block % 3]
            put(data, BLOCKS + block * 48 + coordinate * 16, '4f', *values)
    direction = [1.0, 0.0, 0.0, 17.0] if seed < 16 else [rng.uniform(-3, 3) for _ in range(4)]
    if seed >= 16 and seed % 13 == 0:
        direction = [0.0, -0.0, 0.0, float('nan')]
    elif seed >= 16 and seed % 17 == 0:
        direction[seed % 3] = float('nan')
    put(data, DIRECTION, '4f', *direction)
    count = [-3, 0, 1, 2, 3, 4, 5, 7, 8, 9, 12, 15][seed % 12]
    if seed >= 128:
        count = [16, 17, 19, 20, 21, 23, 24, 31][seed % 8]
    for ordinal in range(max(0, count)):
        put(data, INDICES + ordinal * 2, 'H', rng.randrange(32))
    destination = OUTPUT
    if alias:
        if va == SUPPORT_VA:
            destination = [DIRECTION, BLOCKS, BLOCKS + 16, BLOCKS + 32][seed % 4]
        else:
            # Output replaces coordinates that later indexed reads may use.
            destination = BLOCKS + (seed % 3) * 16
    args = [DIRECTION, destination] if va == SUPPORT_VA else [INDICES, count & 0xffffffff, destination]
    return data, args, destination, count


def run_query(machine, entry, data, args, precision, original, masks):
    def record_mask(uc, pc, size, unused):
        masks.add(uc.reg_read(r.UC_X86_REG_EDX))

    machine.mem_write(STACK, b'\xcd' * 65536)
    hooks = [(SUPPORT_MASK_PC, record_mask)] if original else []
    heap = execute(machine, entry, data, args, OBJECT, hooks, precision)
    assert machine.reg_read(r.UC_X86_REG_FPCW) == precision
    assert machine.reg_read(r.UC_X86_REG_MXCSR) & 0xffc0 == 0x1f80
    return heap


@pytest.mark.parametrize('precision', [0x007f, 0x027f, 0x037f])
@pytest.mark.parametrize('alias', [False, True])
@pytest.mark.parametrize('va,name', [
    (SUPPORT_VA, 'c_physlib_hull_vertex_queries::physlib_hull_get_support_vertex'),
    (GATHER_VA, 'c_physlib_hull_vertex_queries::physlib_hull_gather_indexed_vertices')])
def test_convex_block_queries(solver_images, precision, alias, va, name):
    retail, compiled, symbols = solver_images
    compiled_entry = symbol(symbols, name)
    masks, selected_lanes, counts = set(), set(), set()
    for seed in range(192):
        data, args, destination, count = vertex_query(seed, alias, va)
        counts.add(count)
        results = []
        for index, (machine, entry) in enumerate([(retail, va), (compiled, compiled_entry)]):
            results.append(run_query(machine, entry, data, args, precision, index == 0, masks))
        assert results[0] == results[1], (hex(va), seed, precision, alias)
        if va == SUPPORT_VA:
            tag = struct.unpack_from('<I', results[0], destination - HEAP + 12)[0]
            assert tag & ~VERTEX_INDEX_MASK == VERTEX_ID_FLOAT_TAG
            selected_lanes.add(tag & 3)
    if va == SUPPORT_VA:
        assert masks == set(range(16))
        assert selected_lanes == set(range(4))
    else:
        assert {-3, 0, 1, 3, 4, 5, 7, 8, 9, 15} <= counts
