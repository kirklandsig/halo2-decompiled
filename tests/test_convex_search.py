"""Compare physlib_convex_find_penetration_features and physlib_convex_find_closest_features
with the retail XBE using synthetic convex shapes.

When real_tetrahedron is true, each image selects a separating face with
physlib_tetrahedron_select_separating_face. Otherwise a hook picks the face
or reports that none separates the shapes. Both modes simulate the penetration
query and run the other feature helpers normally.
"""
import math
import random
import struct
from typing import NamedTuple, Optional

import pytest
pytest.importorskip('unicorn')
from unicorn import Uc, UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_ESP
from test_constraint_families import address, execute, put, return_from_hook, words
from test_solver_rows import HEAP, STACK, STOP, solver_images  # noqa: F401

SEARCH, FIRST, SECOND, TRANSFORM, STATE, RESULT = [HEAP + x for x in (0, 1024, 1280, 1536, 1792, 2048)]
VTABLE, SUPPORT, GATHER = HEAP + 2304, STOP + 16, STOP + 32
SUPPORT_SLOT, GATHER_SLOT = 12 * 4, 13 * 4
PREVIOUS_B, SKIP_PENETRATION = SEARCH + 8, SEARCH + 12
VERTEX_COUNTS, VERTEX_LIMITS = STATE + 8, STATE + 10
# The simplex holds four 16-byte vertices per shape followed by the pair count.
SIMPLEX_SECOND, SIMPLEX_COUNT = 64, 128
# Also exercise a synthetic -1 outside the penetration solver's three statuses.
SUCCESS, HULL_FULL, FAILED, UNKNOWN_STATUS = 0, 1, 2, 0xffffffff
PENETRATION_STATUSES = (SUCCESS, HULL_FULL, FAILED, UNKNOWN_STATUS)


class SearchImage(NamedTuple):
    """Locate one search and its helper routines in a Unicorn machine."""
    uc: Uc
    entry: int
    penetration: int
    zero: int
    tetrahedron: Optional[int] = None


def search_images(solver_images, closest):
    """Locate both copies of the search and the helpers the test intercepts."""
    retail, compiled, symbols = solver_images
    if closest:
        entry = 0x3048a0
        name = 'c_physlib_convex_feature_search::physlib_convex_find_closest_features'
        retail_face = 0x303540
        compiled_face = address(symbols, 'physlib_tetrahedron_select_separating_face')
    else:
        entry = 0x303dd0
        name = 'c_physlib_convex_feature_search::physlib_convex_find_penetration_features'
        retail_face = compiled_face = None
    return (
        SearchImage(retail, entry, 0x30a6b0, 0x4801e0, retail_face),
        SearchImage(compiled, address(symbols, name), address(symbols, 'physlib_shapes_compute_penetration'),
                    address(symbols, 'g_physlib_zero_vector'), compiled_face),
    )


def vector(values, identity=0):
    return struct.pack('<3fI', *values[:3], identity)


def base_case(seed):
    """Seed the search workspace and place the second shape in the first shape's frame."""
    rng = random.Random(seed)
    data = bytearray(b'\xcd' * 65536)
    for offset in range(0, 0x170, 16):
        put(data, SEARCH + offset, '3fI', *(rng.uniform(-3, 3) for _ in range(3)), offset // 16)
    put(data, FIRST, 'I', VTABLE)
    put(data, SECOND, 'I', VTABLE)
    put(data, VTABLE + SUPPORT_SLOT, 'I', SUPPORT)
    put(data, VTABLE + GATHER_SLOT, 'I', GATHER)
    angle = seed * 0.37
    rotation = [(math.cos(angle), math.sin(angle), 0), (-math.sin(angle), math.cos(angle), 0), (0, 0, 1)]
    for i, row in enumerate(rotation):
        put(data, TRANSFORM + 16 * i, '3fI', *row, 0)
    put(data, TRANSFORM + 48, '3fI', *(rng.uniform(-2, 2) for _ in range(3)), 0)
    put(data, STATE, '16x')
    return rng, data


def returned_features(rng, seed):
    """Return three vertices per side, keeping the identity of each repeated vertex."""
    sides = []
    for side in range(2):
        count = 1 + (seed // (3 ** side)) % 3
        points = [vector([rng.uniform(-3, 3) for _ in range(3)], side * 16 + i) for i in range(count)]
        sides.append([points[i % count] for i in range(3)])
    return sides


def penetration_hook(uc, seed, output, trace):
    """Record the incoming simplex and supply the selected vertices and solver status."""
    sp = uc.reg_read(UC_X86_REG_ESP)
    first, second, transform, simplex, differences, result = words(uc, sp + 4, 6)
    count, = words(uc, simplex + SIMPLEX_COUNT)
    trace.append(('penetration', first, second, transform, count,
                  bytes(uc.mem_read(simplex, count * 16)),
                  bytes(uc.mem_read(simplex + SIMPLEX_SECOND, count * 16)),
                  bytes(uc.mem_read(differences, count * 16))))
    a, b = output
    for i in range(3):
        uc.mem_write(simplex + 16 * i, a[i])
        uc.mem_write(simplex + SIMPLEX_SECOND + 16 * i, b[i])
    uc.mem_write(simplex + SIMPLEX_COUNT, struct.pack('<I', 1 if seed % 13 == 0 else 3))
    uc.mem_write(result, struct.pack('<4f', 0.5, -0.25, 0.75, 0.0))
    uc.reg_write(UC_X86_REG_EAX, PENETRATION_STATUSES[seed % 4])
    return_from_hook(uc)


def run_search(image, data, args, precision, hook):
    """Run the search and return its status and the entire heap."""
    uc = image.uc
    uc.mem_write(image.zero, bytes(16))
    uc.mem_write(STACK, b'\xcd' * 65536)
    # Closest search observes every retail branch and the face selector's
    # dynamic return address. A direct penetration test needs only one hook.
    if image.tetrahedron is None:
        heap = execute(uc, image.entry, data, args, SEARCH, [(image.penetration, hook)],
                       precision, instruction_budget=500000)
    else:
        handle = uc.hook_add(UC_HOOK_CODE, hook)
        try:
            heap = execute(uc, image.entry, data, args, SEARCH, precision=precision, instruction_budget=500000)
        finally:
            uc.hook_del(handle)
    return uc.reg_read(UC_X86_REG_EAX), heap


def compare_searches(results, traces, seed, precision):
    """Compare the call sequences, return values and heaps, reporting the first changed byte."""
    assert traces[0] == traces[1], (seed, precision, 'calls', traces)
    assert results[0] == results[1], (
        seed, precision, 'first difference',
        next((i for i, (a, b) in enumerate(zip(results[0][1], results[1][1])) if a != b), None))


@pytest.mark.parametrize('precision', [0x7f, 0x27f, 0x37f])
def test_penetration_fallback_against_retail(solver_images, precision):
    images = search_images(solver_images, closest=False)
    for seed in range(144):
        rng, data = base_case(seed)
        put(data, SEARCH, '2i', 1 + seed % 4, 1 + (seed // 4) % 4)
        put(data, PREVIOUS_B, 'i', seed % 3)
        output = returned_features(rng, seed)
        results, traces = [], []
        for image in images:
            trace = []

            def hook(machine, pc, size, user):
                penetration_hook(machine, seed, output, trace)

            results.append(run_search(image, data, [FIRST, SECOND, TRANSFORM, STATE], precision, hook))
            traces.append(trace)
        compare_searches(results, traces, seed, precision)


def closest_case(seed):
    """Build two four-vertex hulls and the cached feature pair for the first iteration."""
    rng, data = base_case(seed + 10000)
    counts = [(1, 1), (1, 2), (2, 1), (1, 3), (3, 1), (2, 2)][seed % 6]
    put(data, PREVIOUS_B, 'i', seed % 3)
    put(data, SKIP_PENETRATION, 'B', seed % 2)
    hulls = [[vector([rng.uniform(-2, 2) + (3 if side else 0) for _ in range(3)], i)
              for i in range(4)] for side in range(2)]
    # Apply replacements in order so seeds divisible by several periods stay reproducible.
    if seed % 17 == 0:
        hulls[1] = hulls[0][:]
    if seed % 19 == 0:
        hulls[0] = [hulls[0][0]] * 4
    if seed % 23 == 0:
        hulls = [[vector([0.0, 0.0, 0.0], i) for i in range(4)] for _ in range(2)]
    if seed % 29 == 0:
        hulls[0] = [vector([-0.0, 0.0, -0.0], i) for i in range(4)]
    if seed % 31 == 0:
        hulls[0] = [vector([math.inf, 1.0, 0.0], i) for i in range(4)]
    if seed % 37 == 0:
        hulls[0] = [vector([math.nan, 0.0, 1.0], i) for i in range(4)]
    if seed % 41 == 0:
        hulls[0] = [vector([i * 1e-38, -i * 1e-38, 1e-38], i) for i in range(4)]
    if seed % 43 == 0:
        hulls[0] = [vector([i * 1e30, -i * 1e30, 1e30], i) for i in range(4)]
    if seed % 53 == 0:
        # A point above the triangle forces a fourth support vertex on the first side.
        points = [(0, 0, 0), (2, 0, 0), (0, 2, 0), (0.25, 0.25, 2)]
        hulls[0] = [vector(point, i) for i, point in enumerate(points)]
        hulls[1] = [vector((0.25, 0.25, 0.25), i) for i in range(4)]
        counts = (3, 1)
        for i, row in enumerate([(1, 0, 0), (0, 1, 0), (0, 0, 1), (0, 0, 0)]):
            put(data, TRANSFORM + 16 * i, '3fI', *row, 0)
    # The two counts give the number of cached vertex IDs used by each hull.
    put(data, STATE, '4H', 0, 1, 2, 3)
    put(data, VERTEX_COUNTS, '2b', *counts)
    put(data, VERTEX_LIMITS, '2b', 4, 4)
    return data, hulls, returned_features(rng, seed)


def shape_query(machine, pc, hulls, trace):
    """Gather indexed vertices or return the vertex farthest along the requested direction."""
    sp = machine.reg_read(UC_X86_REG_ESP)
    side = int(machine.reg_read(UC_X86_REG_ECX) == SECOND)
    hull = hulls[side]
    if pc == GATHER:
        ids, count, out = words(machine, sp + 4, 3)
        indices = struct.unpack('<' + 'H' * count, machine.mem_read(ids, count * 2))
        trace.append(('vertices', side, indices, out))
        for i, index in enumerate(indices):
            machine.mem_write(out + 16 * i, hull[index % 4])
        cleanup = 12
    else:
        direction, out = words(machine, sp + 4, 2)
        raw = bytes(machine.mem_read(direction, 16))
        values = struct.unpack('<4f', raw)

        def projection(i):
            point = struct.unpack('<3f', hull[i][:12])
            return sum(a * b for a, b in zip(point, values[:3]))

        index = max(range(4), key=projection)
        trace.append(('support', side, index, out, raw))
        machine.mem_write(out, hull[index])
        cleanup = 8
    machine.reg_write(UC_X86_REG_EAX, 0)
    return_from_hook(machine, cleanup)


def closest_hook(image, seed, hulls, output, real_tetrahedron, trace, visited):
    """Return a hook that records search decisions and supplies the synthetic shape queries."""
    tetrahedron_return = None

    def hook(machine, pc, size, user):
        nonlocal tetrahedron_return
        if visited is not None:
            visited.add(pc)
        if pc == tetrahedron_return:
            value = machine.reg_read(UC_X86_REG_EAX)
            trace.append(('tetra_result', value if value < 0x80000000 else value - 0x100000000))
            tetrahedron_return = None
        if pc in (GATHER, SUPPORT):
            shape_query(machine, pc, hulls, trace)
        elif pc == image.penetration:
            penetration_hook(machine, seed, output, trace)
        elif pc == image.tetrahedron:
            point = machine.reg_read(UC_X86_REG_EBX)
            corners = machine.reg_read(UC_X86_REG_EAX)
            sp = machine.reg_read(UC_X86_REG_ESP)
            sign, = words(machine, sp + 4)
            trace.append(('tetra', point, corners, sign))
            if real_tetrahedron:
                tetrahedron_return, = words(machine, sp)
            else:
                machine.reg_write(UC_X86_REG_EAX, 0xffffffff if seed % 3 == 0 else seed % 4)
                return_from_hook(machine)

    return hook


def check_search_coverage(visited, real_tetrahedron, tetrahedron_results):
    """Require both feature orders and both outcomes of the real face selector."""
    # Both edge/triangle orders, tetrahedron orders and support-query orders.
    required = {0x3049ae, 0x3049cc, 0x304aa1, 0x304c12, 0x304e0f, 0x3051ff, 0x3053ef, 0x30550a, 0x305515}
    assert required <= visited, [hex(pc) for pc in required - visited]
    if real_tetrahedron:
        assert -1 in tetrahedron_results and any(value >= 0 for value in tetrahedron_results), tetrahedron_results


@pytest.mark.parametrize('precision', [0x7f, 0x27f, 0x37f])
@pytest.mark.parametrize('real_tetrahedron', [False, True])
def test_closest_search_against_retail(solver_images, precision, real_tetrahedron):
    images = search_images(solver_images, closest=True)
    visited, tetrahedron_results = set(), set()
    for seed in range(320):
        data, hulls, output = closest_case(seed)
        results, traces = [], []
        for image in images:
            trace = []
            hook = closest_hook(image, seed, hulls, output, real_tetrahedron, trace,
                                visited if image is images[0] else None)
            results.append(run_search(image, data, [FIRST, SECOND, TRANSFORM, STATE, RESULT], precision, hook))
            traces.append(trace)
        compare_searches(results, traces, seed, precision)
        tetrahedron_results.update(event[1] for event in traces[0] if event[0] == 'tetra_result')
    check_search_coverage(visited, real_tetrahedron, tetrahedron_results)
