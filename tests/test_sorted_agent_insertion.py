"""Compare retail and compiled insertion into the physics library's sorted overlap list.

Run pytest tests/test_sorted_agent_insertion.py with the solver_images fixture.
Unicorn runs the pair and island merge queue helpers. The test supplies
island activation, contact manager creation, agent construction, shape and
motion queries, filtering and release.
"""
import struct

import pytest
pytest.importorskip('unicorn')
from unicorn import x86_const as r
from test_constraint_families import put, words, return_from_hook
from test_contact_lifecycle import clobber
from test_solver_rows import (
    HEAP, X87_PRECISIONS, STACK, STOP, WORLD_REGISTERS, run_call, symbol, solver_images,  # noqa: F401
)

# A and B are collidables. EA and EB are their entities, XA and XB their
# replacements. IA and IB are islands. MA, MB, MX and MY are the four motions.
MERGER, WORLD, PAIR, A, B, EA, EB, XA, XB = [HEAP + x for x in (0x100, 0x400, 0x800, 0x900, 0xa00, 0xb00, 0xc00, 0xd00, 0xe00)]
IA, IB, SHAPEA, SHAPEB, MA, MB, MX, MY = [HEAP + x for x in (0x1000, 0x1100, 0x1200, 0x1300, 0x1400, 0x1500, 0x1600, 0x1700)]
INPUT, NEXT_INPUT, DISPATCH, NEXT_DISPATCH = [HEAP + x for x in (0x1800, 0x1900, 0x2000, 0x3400)]
CREATORS, OLD, OUTPUT, HANDLES, MANAGER, AGENT, FILTER, VT = [HEAP + x for x in (0x4800, 0x5800, 0x5c00, 0x6000, 0x6800, 0x6900, 0x6a00, 0x6c00)]
CREATE, SHAPE, MOTION, FILTER_CALL, RELEASE, HANDLER, NEXT_HANDLER = [STOP + x for x in range(16, 128, 16)]


def initial(seed, overlap):
    """Build a heap with a sorted list and one incoming pair.

    The seed selects the list length, sort keys, island states and types.
    With overlap set, the merger writes into the list it reads.
    """
    data = bytearray(b'\xcd' * 65536)
    # The merger stores the world at +4 and old_record_count at +0x50.
    # A zero count skips the duplicate check.
    put(data, MERGER + 4, 'I', WORLD)
    put(data, MERGER + 0x50, 'I', seed % 3)
    count = seed % 8
    # The four pointers at +0x7c are the collision input, cursor, end and output.
    # Each 16-byte record points to handles at +16 in the collidables.
    # Their sort keys start four bytes into the handles.
    put(data, MERGER + 0x7c, '4I', INPUT, OLD, OLD + count * 16, OLD if overlap else OUTPUT)
    put(data, PAIR, '2I', A + 16, B + 16)
    high = 0x80000000 if seed % 5 == 0 else 0
    key = seed // 8 % 8
    put(data, A, 'I', SHAPEA)
    put(data, B, 'I', SHAPEB)
    put(data, A + 16, '2I', 0, high + key)
    put(data, B + 16, '2I', 0, seed % 4)
    put(data, A + 32, 'I', EA)
    put(data, B + 32, 'I', EB)
    for i in range(8):
        handle = HANDLES + i * 32
        put(data, handle, '4I', 0, high + i, 0, i % 4)
        put(data, OLD + i * 16, '4I', handle, handle + 8, 0x12340000 + i, 0xabcd0000 + i)
    for entity, motion, island, kind in [
            (EA, MA, IA, seed % 12),
            (EB, MB, IA if seed % 4 == 0 else IB, seed // 12 % 8),
            (XA, MX, IA, 0),
            (XB, MY, IB, 0)]:
        # The entity stores motion at 0x3c, fixed at 0x40, island at 0x44 and response_type at 0x48.
        put(data, entity + 0x3c, '2I', motion, seed // 3 % 2)
        put(data, entity + 0x44, 'Ib', island, kind)
    # The merger sits at offset 0x1c in the current island. Put EA there
    # in some cases so insertion must choose the other island.
    if seed % 9 == 0:
        put(data, EA + 0x44, 'I', MERGER - 0x1c)
    # Each island stores list_index at 0x24 (-1 marks the fixed island),
    # is_awake at 0x29 and can_add_pairs_directly at 0x30.
    for island in (IA, IB, MERGER - 0x1c):
        put(data, island + 0x24, 'i', -1 if seed % 7 == 0 else 3)
        put(data, island + 0x29, 'B', seed % 2)
        put(data, island + 0x30, 'B', seed // 2 % 2)
        # The island queues deferred pairs. The world queues island merges.
        # Each queue has 16 externally owned slots.
        if island != MERGER - 0x1c:
            put(data, island + 0x74, '3I', HEAP + 0x7000 + (island - IA) * 2, 0, 0x80000010)
    put(data, WORLD + 0x20, '3I', HEAP + 0x7500, 0, 0x80000010)
    put(data, WORLD + 0x250, 'I', FILTER)
    put(data, INPUT, 'I', DISPATCH)
    put(data, NEXT_INPUT, 'I', NEXT_DISPATCH)
    # The table reserves eight rows of eight factory pointers at offset 12.
    # The test also fills the next 32 shape type masks with factory pointers.
    # The 32 by 32 array of shape-pair handlers follows at 0x18c.
    for i in range(96):
        creator = CREATORS + i * 16
        put(data, creator, '2I', VT, i)
        put(data, DISPATCH + 12 + i * 4, 'I', creator)
        put(data, NEXT_DISPATCH + 12 + i * 4, 'I', creator)
    for i in range(1024):
        put(data, DISPATCH + 0x18c + i * 4, 'I', HANDLER)
        put(data, NEXT_DISPATCH + 0x18c + i * 4, 'I', NEXT_HANDLER)
    for obj, table in [
            (SHAPEA, VT + 0x40), (SHAPEB, VT + 0x40),
            (MA, VT + 0x80), (MB, VT + 0x80), (MX, VT + 0x80), (MY, VT + 0x80),
            (MANAGER, VT + 0xc0), (FILTER, VT + 0x100)]:
        put(data, obj, 'I', table)
    put(data, VT + 4, 'I', CREATE)
    put(data, VT + 0x40 + 20, 'I', SHAPE)
    put(data, VT + 0x80 + 24, 'I', MOTION)
    put(data, VT + 0xc0 + 16, 'I', RELEASE)
    put(data, VT + 0x100 + 4, 'I', FILTER_CALL)
    # A null contact_manager at +8 makes the manager clean itself up.
    put(data, AGENT + 8, 'I', int(seed % 5 != 1))
    return bytes(data)


class Run:
    def __init__(self, uc, entry, activate, helpers, seed, mutate, precision, overlap):
        self.uc, self.entry, self.activate, self.helpers = uc, entry, activate, helpers
        self.seed, self.mutate, self.precision = seed, mutate, precision
        self.events = []
        self.calls = {x: 0 for x in helpers.values()}
        self.saved_input = INPUT
        self.saved_dispatch = DISPATCH
        uc.mem_write(HEAP, initial(seed, overlap))
        uc.mem_write(STOP, b'\xc3' * 4096)

    def put(self, at, fmt, *values):
        self.uc.mem_write(at, struct.pack('<' + fmt, *values))

    def done(self, cleanup, result=0xabcdef01):
        """Return the callback result and pop the callee's argument bytes."""
        self.uc.reg_write(r.UC_X86_REG_EAX, result)
        clobber(self.uc)
        return_from_hook(self.uc, cleanup)

    def hook(self, uc, pc, size, unused):
        """Count queue helper calls and simulate the other services.

        With mutate set, callbacks change island state, dispatch tables and
        entity pointers to expose which values insertion saves or rereads.
        """
        if pc in self.helpers:
            self.calls[self.helpers[pc]] += 1
            return
        sp, this = uc.reg_read(r.UC_X86_REG_ESP), uc.reg_read(r.UC_X86_REG_ECX)
        if pc == self.activate:
            island = words(uc, sp + 4)[0]
            assert this == WORLD and island in (IA, IB)
            self.events.append(('activate', island))
            self.put(island + 0x29, 'B', 1)
            # Activation can change whether the island accepts pairs directly.
            if self.mutate:
                self.put(island + 0x30, 'B', self.seed // 4 % 2)
            self.done(4)
        elif pc == CREATE:
            assert this == CREATORS + ((self.seed % 12) * 8 + self.seed // 12 % 8) * 16
            assert words(uc, sp + 4, 3) == (A, B, INPUT)
            self.events.append(('create', this, A, B, INPUT))
            # Insertion saves the collision input and its dispatcher after create returns.
            if self.mutate:
                self.put(MERGER + 0x7c, 'I', NEXT_INPUT)
                self.saved_input = NEXT_INPUT
                self.saved_dispatch = NEXT_DISPATCH
            self.done(12, MANAGER)
        elif pc == SHAPE:
            assert this in (SHAPEA, SHAPEB)
            kind = self.seed % 32 if this == SHAPEA else (self.seed // 32 + self.seed * 7) % 32
            self.events.append(('shape', this, kind))
            if self.mutate:
                # Change both pointers during the shape queries. The agent
                # constructor should still use the values saved after create.
                self.put(MERGER + 0x7c, 'I', INPUT)
                self.put(self.saved_input, 'I', DISPATCH)
                index = (self.seed % 32) * 32 + (self.seed // 32 + self.seed * 7) % 32
                self.put(self.saved_dispatch + 0x18c + index * 4, 'I', NEXT_HANDLER)
            self.done(0, kind)
        elif pc in (HANDLER, NEXT_HANDLER):
            args = words(uc, sp + 4, 4)
            assert args == (A, B, self.saved_input, MANAGER)
            assert pc == (NEXT_HANDLER if self.mutate else HANDLER)
            self.events.append(('handler', pc, args))
            if self.mutate:
                self.put(A + 32, 'I', XA)
                self.put(B + 32, 'I', XB)
            self.done(0, 0 if self.seed % 5 == 0 else AGENT)
        elif pc == MOTION:
            assert this in (MA, MB, MX, MY)
            # Motion type 6 is keyframed. It bypasses the fixed flag check.
            kind = [0, 1, 6, 7][(self.seed + (1 if this in (MB, MY) else 0)) % 4]
            self.events.append(('motion', this, kind))
            if self.mutate and this == MX:
                self.put(B + 32, 'I', EB)
                self.put(XA + 0x40, 'B', self.seed // 7 % 2)
            self.done(0, kind)
        elif pc == FILTER_CALL:
            # The filter returns a one-byte c_physlib_boolean through an output pointer.
            output, a, b = words(uc, sp + 4, 3)
            assert this == FILTER and (a, b) == (A, B)
            value = [0, 1, 127, 128, 255][self.seed % 5]
            self.put(output, 'B', value)
            self.events.append(('filter', A, B, value))
            self.done(12, output)
        else:
            assert pc == RELEASE and this == MANAGER
            self.events.append(('release', MANAGER))
            self.done(0)

    def run(self):
        """Check the calling convention, then return heap bytes, events and queue helper counts."""
        uc = self.uc
        uc.mem_write(STACK, b'\xcc' * 65536)
        callbacks = (self.activate, CREATE, SHAPE, MOTION, FILTER_CALL, RELEASE, HANDLER, NEXT_HANDLER)
        hooks = [(address, self.hook) for address in (*self.helpers, *callbacks)]
        run_call(uc, self.entry, (PAIR,), this=MERGER, hooks=hooks,
                 precision=self.precision, registers=WORLD_REGISTERS)
        assert uc.reg_read(r.UC_X86_REG_FPCW) == self.precision
        assert uc.reg_read(r.UC_X86_REG_MXCSR) == 0x1f80
        return bytes(uc.mem_read(HEAP, 65536)), tuple(self.events), tuple(self.calls.items())


@pytest.mark.parametrize('precision', X87_PRECISIONS)
@pytest.mark.parametrize('mutate', [False, True])
@pytest.mark.parametrize('overlap', [False, True])
def test_sorted_agent_insertion(solver_images, precision, mutate, overlap):
    retail, compiled, mapping = solver_images
    entries = [0x316dd0, symbol(mapping, 'c_physlib_overlap_pair_merger::physlib_island_add_pair')]
    activations = [0x30ccd0, symbol(mapping, 'c_physlib_game_world::physlib_world_activate_island')]
    names = [(0x316c50, 'c_physlib_island_membership::physlib_island_queue_pair', 'defer'),
             (0x30d160, 'c_physlib_island_merge_queue::physlib_world_queue_island_merge', 'connect')]
    helpers = [{va: label for va, name, label in names},
               {symbol(mapping, name): label for va, name, label in names}]
    coverage = set()
    for seed in range(256):
        results = [Run(uc, entry, activate, helper, seed, mutate, precision, overlap).run()
                   for uc, entry, activate, helper in zip((retail, compiled), entries, activations, helpers)]
        assert results[0] == results[1], (seed, mutate, precision, overlap)
        coverage.update(event[0] for event in results[0][1])
    assert {'create', 'shape', 'handler', 'motion', 'filter', 'release', 'activate'} <= coverage
