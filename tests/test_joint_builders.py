"""Check how the ragdoll and hinge builders turn joint angles and friction into
limits on motion.

The solver_images fixture requires the local retail XBE and a full checker
build. Unicorn runs each builder and its callees in both images.
No retail executable bytes are stored in the tests.
"""
import random

import pytest

pytest.importorskip('unicorn')
from test_solver_rows import PAIR, OUTPUT, case, solver_images  # noqa: F401
from test_constraint_families import JOINT, joint_case, address, put, execute

# The ragdoll stores cone, plane and twist limits followed by friction.
# The limited hinge stores the two angle limits, friction and previous angle.
RAGDOLL_LIMITS, HINGE_LIMITS = JOINT + 0x80, JOINT + 0xc8
WORLD_TWIST_A, WORLD_TWIST_B, WORLD_PLANE_B = JOINT + 0x200, JOINT + 0x210, JOINT + 0x220
# x87 control words for 24-, 53- and 64-bit significands.
PRECISIONS = [0x7f, 0x27f, 0x37f]


@pytest.mark.parametrize('va,name', [
    (0x312fe0, 'c_physlib_ragdoll::build'),
    (0x313810, 'c_physlib_limited_hinge::build'),
    (0x313ef0, 'c_physlib_hinge::build'),
])
@pytest.mark.parametrize('precision', PRECISIONS)
def test_joint_builders_against_retail(solver_images, va, name, precision):
    retail, compiled, symbols = solver_images
    target = address(symbols, name)
    for seed in range(64):
        data = joint_case(seed)
        rng = random.Random(seed)
        for offset in range(0x20, 0x90, 16):
            put(data, JOINT + offset, '4f', *(rng.uniform(-2, 2) for _ in range(3)), 0)
        friction = [0.0, -1.0, 0.25, 4.0][seed % 4]
        if va == 0x312fe0:
            put(data, RAGDOLL_LIMITS, '6f', 0.25, -0.5, 0.7, -0.8, 0.9, friction)
            result_offset, result_count = 0x98, 9
        elif va == 0x313810:
            put(data, HINGE_LIMITS, '4f', -1.5, 2, friction, [-7, -3.14, 0, 3.14, 7][seed % 5])
            result_offset, result_count = 0x90, 7
        else:
            result_offset, result_count = 0x70, 5
        # Each solver result holds two floats, impulse and error.
        for i in range(result_count * 2):
            put(data, JOINT + result_offset + 4 * i, 'f', rng.uniform(-1, 1))
        expected = execute(retail, va, data, [PAIR, OUTPUT], JOINT, precision=precision)
        actual = execute(compiled, target, data, [PAIR, OUTPUT], JOINT, precision=precision)
        assert actual == expected, (name, seed, precision)


@pytest.mark.parametrize('precision', PRECISIONS)
def test_swing_limits_and_degenerate_axes(solver_images, precision):
    retail, compiled, symbols = solver_images
    target = address(symbols, 'c_physlib_ragdoll::build_swing_limits')
    vectors = [
        (0, 0, 0, 0), (1, 0, 0, 0), (-1, 0, 0, 0),
        (1, 0.0001, 0, 0), (1, 0.001, 0, 0),
        (0, 1, 0, 0), (0.2, -0.4, 0.8, 0),
        (0, 2**-12, 2**-12, 0),  # The squared cross product with (1, 0, 0) is exactly 2**-23.
        (float('nan'), 0, 0, 0), (float('inf'), 1, 0, 0),
    ]
    for seed in range(len(vectors)**2):
        # Use the solver input for physlib_solver_add_angular_limits.
        data, _ = case(0x31f000, seed)
        put(data, RAGDOLL_LIMITS, '3f', 0.25, -0.5, 0.7)
        put(data, WORLD_TWIST_A, '4f', 1, 0, 0, 0)
        put(data, WORLD_TWIST_B, '4f', *vectors[seed % len(vectors)])
        put(data, WORLD_PLANE_B, '4f', *vectors[seed // len(vectors)])
        args = [WORLD_TWIST_A, WORLD_TWIST_B, WORLD_PLANE_B, PAIR, OUTPUT]
        expected = execute(retail, 0x312e00, data, args, JOINT, precision=precision)
        actual = execute(compiled, target, data, args, JOINT, precision=precision)
        assert actual == expected, (seed, precision)
