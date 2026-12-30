"""Compare retail and compiled execution of three-row contact friction with spin in Unicorn.

Compare the heap byte for byte across x87 precision and rounding modes with
competing NaN payloads, infinities and signed zeros. The tests leave the
floating-point status flags unchecked.
"""

import pytest

from test_solver_rows import END_OPCODE, X87_PRECISIONS, nonfinite_cases, solver_images  # noqa: F401
from test_solver_dispatch import (
    solver_case, put, compare_case, HEAP, TERMS, STEP, OPS,
)


def friction_fields(shared, offset):
    """Return the heap and pairs of fields that compete in friction with spin."""
    # Kind 8 selects spin friction. Seed 2 sets one solver iteration.
    data = solver_case(8, 2)
    # End the stream after the 24-byte header and one 24-byte operation.
    put(data, OPS + 48, 'I', END_OPCODE)
    # The header's second body (+16) can point to the first 128-byte accumulator.
    a, b = HEAP, HEAP if shared else HEAP + 0x80
    put(data, OPS + 16, 'I', b)
    # Two 48-byte tangent rows hold errors (+12, +60) and factors (+44, +92).
    # The 32-byte spin row holds mass (+108) and error (+124). Vary coupling
    # and maximum impulse (+32, +36) against step scales for velocity (+8)
    # and friction (+12) or row values. The vector pairs use a.angular with
    # row0.a and b.linear with row1.linear.
    return data, [
        (TERMS + 12, TERMS + 44), (TERMS + 60, TERMS + 92),
        (TERMS + 108, TERMS + 124), (OPS + 32, STEP + 12),
        (a + 32 + offset, TERMS + 16 + offset),
        (b + 16 + offset, TERMS + 48 + offset),
        (OPS + 36, TERMS + 44), (STEP + 8, STEP + 12),
    ]


@pytest.mark.parametrize('precision', X87_PRECISIONS)
def test_contact_friction_nonfinite_rounding(solver_images, precision):
    for data, control, case in nonfinite_cases(precision, friction_fields):
        context = ('three-row friction', *case)
        snapshots = compare_case(solver_images, data, control, context)
        assert snapshots[0] == snapshots[1], context
