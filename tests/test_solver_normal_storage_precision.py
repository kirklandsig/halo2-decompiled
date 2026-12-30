"""Compare retail and compiled solver execution of normal-pair operations in Unicorn.

Test byte-exact heap agreement across x87 precision and rounding modes for
competing nonfinite float inputs and partial storage aliasing between bodies
and Jacobian rows.
"""
import itertools
import random

import pytest
from test_solver_rows import (
    END_OPCODE, X87_PRECISIONS, nonfinite_cases, rounded_cases, solver_images,  # noqa: F401
)
from test_solver_dispatch import solver_case, put, compare_case, HEAP, TERMS, STEP, OPS


def normal_case(pair, shared=False, alias=None):
    """Build a heap for normal-pair operation 0 or 1 and return (data, a, b, target_pair)."""
    # Kind 3 selects normal pairs. Seed 2 sets one solver iteration.
    data = solver_case(3, 2)
    # End the stream after the 24-byte header and one or two 8-byte pair operations.
    put(data, OPS + 24 + (pair + 1) * 8, 'I', END_OPCODE)
    # Each body occupies a 128-byte velocity accumulator.
    a, b = HEAP, HEAP if shared else HEAP + 0x80
    target_pair = TERMS + pair * 96
    if alias is not None:
        shift, owner, offset, seed = alias
        rng = random.Random(seed)
        a, b = HEAP + 0x200, HEAP + 0x200 + shift
        for at in range(a - 0xa0, a + 0x140, 4):
            put(data, at, 'f', rng.uniform(-1, 1))
        target_pair = (a if owner == 0 else b) + offset
    # Each normal pair uses two 48-byte linear Jacobian rows (96 bytes).
    first = target_pair - pair * 96
    # The header points to the first row (+4) and both bodies (+12, +16).
    put(data, OPS + 4, 'I', first)
    put(data, OPS + 12, '2I', a, b)
    if pair:
        # Keep the first pair finite and inactive unless aliasing changes it.
        # Set each row's error (+12), mass (+28) and own factor (+44), and pair 0 coupling (+28).
        for at in range(first, first + 96, 16):
            put(data, at, '4f', 0, 0, 0, 0)
        for row in (first, first + 48):
            put(data, row + 12, 'f', -1)
            put(data, row + 28, 'f', 1)
            put(data, row + 44, 'f', 1)
        put(data, OPS + 28, 'f', 0)
    # Mark both records with k_physlib_solver_body_kind (2).
    put(data, a, 'B', 2)
    put(data, b, 'B', 2)
    return data, a, b, target_pair


def compare_normal(images, data, control, pair, context):
    # These retail instructions publish the two projections, stored first
    # error, coupled impulses and comparison. Require the intended pair to run.
    required = ([0x31ca14, 0x31ca63, 0x31ca76, 0x31ca97, 0x31caab, 0x31cab3]
                if pair == 0 else
                [0x31cdad, 0x31cdfb, 0x31ce32, 0x31ce44, 0x31ce4c])
    visits = dict.fromkeys(required, 0)
    snapshots = compare_case(images, data, control, context, retail_coverage=visits)
    assert snapshots[0] == snapshots[1], context
    assert all(count == 1 for count in visits.values()), (context, visits)


def normal_fields(pair, shared, offset):
    """Return the heap and pairs of fields that compete in a normal pair."""
    data, a, b, target_pair = normal_case(pair, shared)
    # Each 8-byte pair operation starts with an opcode, then coupling.
    coupling = OPS + 28 + pair * 8
    # Each 48-byte linear row holds error at +12, mass at +28 and its own
    # factor at +44. The step scales error at +4 and velocity at +8.
    # Vary lanes in a.linear and b.angular against row.linear and row.a.
    return data, [
        (target_pair + 12, STEP + 8), (target_pair + 44, target_pair + 28),
        (target_pair + 92, coupling), (target_pair + 12, target_pair + 60),
        (STEP + 4, STEP + 8), (a + 16 + offset, target_pair + offset),
        (b + 32 + offset, target_pair + 16 + offset), (coupling, STEP + 4),
    ]


@pytest.mark.parametrize('pair', [0, 1])
@pytest.mark.parametrize('precision', X87_PRECISIONS)
def test_normal_pair_nonfinite_storage(solver_images, pair, precision):
    def build(shared, offset):
        return normal_fields(pair, shared, offset)

    for data, control, case in nonfinite_cases(precision, build):
        compare_normal(solver_images, data, control, pair, ('normal stored values', pair, *case))


@pytest.mark.parametrize('pair', [0, 1])
@pytest.mark.parametrize('precision', X87_PRECISIONS)
def test_normal_pair_partial_storage_alias(solver_images, pair, precision):
    def inputs():
        # Shift body B relative to A and start the rows in either body's
        # linear velocity, angular velocity or inverse inertia.
        for alias in itertools.product([-32, -16, 0, 16, 32], range(2), [16, 32, 48], range(6)):
            data, _, _, _ = normal_case(pair, alias=alias)
            seed = alias[3]
            put(data, OPS + 28 + pair * 8, 'f', [0, .001, .2, 100, -.25, .75][seed])
            yield data, (alias,)

    # Coincident row starts leave 21 distinct placements per seed and mode.
    for data, control, case in rounded_cases(precision, inputs, expected_count=504):
        compare_normal(solver_images, data, control, pair, ('normal storage alias', pair, *case))
