"""Check how physlib_broadphase_insert_entity reports possible collisions when a
body enters the world.

Run pytest tests/test_broadphase_insert_entity.py with the solver_images fixture.
The test supplies bounds, overlap queries, dispatch and island collection.
It runs the recorder's add and remove methods and checks the temporary
arrays' lifetimes, the final heap and the sequence of calls.
"""

import pytest
pytest.importorskip('unicorn')
from unicorn import x86_const as r
from test_overlap_updates import (
    ALLOCATE, RELEASE, OVERFLOW, FREE_OVERFLOW, WorldCall, setup_pair_allocator,
)
from test_constraint_families import put
from test_solver_rows import HEAP, X87_PRECISIONS, STOP, symbol, solver_images  # noqa: F401

WORLD, ENTITY, SHAPE, MOTION, BROADPHASE, TOLERANCE = [HEAP + x for x in (0, 0x300, 0x400, 0x500, 0x600, 0x700)]
SHAPE_TABLE, BROADPHASE_TABLE, DISPATCH, SECOND_DISPATCH, LISTENER = [HEAP + x for x in (0x800, 0x900, 0xa00, 0xc00, 0xe00)]
OTHERS = [HEAP + 0x1000 + i * 0x40 for i in range(12)]
OTHER_ENTITIES = [HEAP + 0x1800 + i * 0x80 for i in range(12)]
ISLANDS = [HEAP + 0x2800 + i * 0x100 for i in range(6)]
MEMORY, MEMORY_TABLE, STACK_BLOCK = [HEAP + x for x in (0x3800, 0x3900, 0x4000)]
BOUNDS, QUERY, NEXT = [STOP + i * 16 for i in range(5, 8)]
PAIR_ADDED, PAIR_REMOVED = 1, 2


def initial(seed, overflow):
    """Build the heap for one case. Overflow leaves the allocator's stack full."""
    data = bytearray(b'\xcd' * 65536)
    # The world holds the broad phase (+0xc4), tolerance and filter (+0xcc,
    # +0xd0), and pair dispatcher (+0x138).
    put(data, WORLD + 0xc4, 'I', BROADPHASE)
    put(data, WORLD + 0xcc, '2I', TOLERANCE, LISTENER if seed % 3 else 0)
    put(data, WORLD + 0x138, 'I', DISPATCH)
    # The temporary array holds 16 eight-byte pairs, a 128-byte stack block.
    put(data, WORLD + 0x234, 'I', 16)
    # The collidable starts at +12 and its handle at +16 within it (entity +28).
    # The entity's fixed flag and island pointer follow at +0x40 and +0x44.
    put(data, ENTITY + 12, '3I', 0 if seed % 17 == 0 else SHAPE, 0, MOTION)
    put(data, ENTITY + 0x40, 'B', seed % 2)
    put(data, ENTITY + 0x44, 'I', ISLANDS[0])
    # Shape slot 6 computes bounds. Broad-phase slot 1 inserts the box.
    put(data, SHAPE, 'I', SHAPE_TABLE)
    put(data, SHAPE_TABLE + 24, 'I', BOUNDS)
    put(data, BROADPHASE, 'I', BROADPHASE_TABLE)
    put(data, BROADPHASE_TABLE + 4, 'I', QUERY)
    # IEEE-754 float bits for 0.0, 1.0, -1.0, +inf, -inf and a quiet NaN.
    put(data, TOLERANCE + 8, 'I', [0, 0x3f800000, 0xbf800000, 0x7f800000, 0xff800000, 0x7fc12345][seed % 6])
    # Both dispatchers start with the body pair listener (+0x24) pointing
    # to their embedded default listener (+0x100).
    put(data, DISPATCH + 0x24, 'I', DISPATCH + 0x100)
    put(data, SECOND_DISPATCH + 0x24, 'I', SECOND_DISPATCH + 0x100)
    setup_pair_allocator(data, MEMORY, MEMORY_TABLE, STACK_BLOCK, overflow)
    for i, (other, entity) in enumerate(zip(OTHERS, OTHER_ENTITIES)):
        # Each other collidable points back to its entity at +32.
        put(data, other + 32, 'I', entity)
        put(data, entity + 0x40, 'B', int((seed + i) % 7 == 0))
        put(data, entity + 0x44, 'I', ISLANDS[i % 6])
    # Each island has separate addition and removal queues at 0x80 and 0x8c.
    # The high capacity bit marks the 16 slots as externally owned.
    for i, island in enumerate(ISLANDS):
        put(data, island + 0x80, '3I', HEAP + 0x5000 + i * 0x100, 0, 0x80000010)
        put(data, island + 0x8c, '3I', HEAP + 0x5080 + i * 0x100, 0, 0x80000010)
    return bytes(data)


class Run(WorldCall):
    def __init__(self, uc, entry, allocator, dispatch, collect, helpers, seed, overflow, mutate, precision):
        self.uc, self.entry, self.dispatch, self.collect, self.helpers = uc, entry, dispatch, collect, helpers
        self.seed, self.overflow, self.mutate, self.precision = seed, overflow, mutate, precision
        self.events, self.calls, self.live = [], {name: 0 for name in helpers.values()}, {}
        self.next_block, self.queue, self.recorder, self.dispatch_sp = HEAP + 0x6000, [], None, None
        self.count = [-2, 0, 1, 3, 5, 9, 12][seed % 7]
        self.absent = seed % 17 == 0
        self.load_world(initial(seed, overflow), allocator, MEMORY)

    def next_callback(self):
        """Enter the next recorder method or return from the simulated dispatcher.

        Each method returns to NEXT, where the hook resumes this queue.
        dispatch_sp preserves the dispatcher's original return address.
        """
        if self.queue:
            slot, pair = self.queue.pop(0)
            table = self.words(self.recorder)[0]
            entry = self.words(table + slot * 4)[0]
            sp = self.dispatch_sp - 0x200
            self.put(sp, '2I', NEXT, pair)
            self.uc.reg_write(r.UC_X86_REG_ESP, sp)
            self.uc.reg_write(r.UC_X86_REG_ECX, self.recorder)
            self.uc.reg_write(r.UC_X86_REG_EIP, entry)
        else:
            assert self.calls['record_add'] == self.count
            if self.seed % 3 == 1:
                assert self.calls['record_remove'] == 1
            data, count, flags = self.words(self.recorder + 8, 3)
            self.events.append(('recorded', tuple(self.words(data, count)), flags))
            if self.mutate:
                self.put(WORLD + 0x138, 'I', SECOND_DISPATCH)
            self.done(self.dispatch_sp, 20)

    def query_pairs(self, sp, receiver):
        handle, bounds, added = self.words(sp + 4, 3)
        assert receiver == BROADPHASE and handle == ENTITY + 28
        assert self.words(bounds, 8) == tuple(self.seed * 100 + i for i in range(8))
        assert self.words(added, 5) == (STACK_BLOCK, 0, 0x80000010, STACK_BLOCK, 16)
        self.put(added + 4, 'i', self.count)
        for i in range(max(self.count, 0)):
            pair = (ENTITY + 28, OTHERS[i % 12] + 16)
            if i % 2:
                pair = tuple(reversed(pair))
            self.put(STACK_BLOCK + i * 8, '2I', *pair)
        if self.mutate:
            self.put(ENTITY + 0x40, 'B', 1)
        self.events.append(('query', self.count))
        self.done(sp, 12)

    def dispatch_pairs(self, sp, receiver):
        assert receiver == DISPATCH
        data, count, removed, removed_count, listener = self.words(sp + 4, 5)
        # The filter interface is the listener's second base, eight bytes in.
        assert (data, count, removed, removed_count, listener) == (
            STACK_BLOCK, self.count, 0, 0, LISTENER + 8 if self.seed % 3 else 0)
        self.dispatch_sp = sp
        self.recorder = self.words(DISPATCH + 0x24)[0]
        # The recorder starts with the collidable and four inline island slots.
        assert self.words(self.recorder + 4, 4) == (
            ENTITY + 12, self.recorder + 20, 0, 0x80000004)
        self.events.append(('dispatch', tuple(self.words(data, count * 2)), listener))
        self.queue = [(PAIR_ADDED, data + i * 8) for i in range(count)]
        if self.seed % 3 == 1:
            self.queue.append((PAIR_REMOVED, data))
        self.next_callback()

    def hook(self, uc, pc, size, unused):
        """Count helper calls and simulate the allocator and collision services.

        With mutate set, callbacks change the entity's fixed flag, the world's
        dispatcher and an island's pending count while insertion is in progress.
        """
        if pc in self.helpers:
            self.calls[self.helpers[pc]] += 1
        if pc == NEXT:
            self.next_callback()
            return
        if pc not in (ALLOCATE, RELEASE, OVERFLOW, FREE_OVERFLOW, BOUNDS, QUERY, self.dispatch, self.collect):
            return
        sp, receiver = uc.reg_read(r.UC_X86_REG_ESP), uc.reg_read(r.UC_X86_REG_ECX)
        if pc == BOUNDS:
            transform, tolerance, bounds = self.words(sp + 4, 3)
            # The placement stores the transform 32 bytes into the motion data.
            assert receiver == SHAPE and transform == MOTION + 32
            self.events.append(('bounds', transform, tolerance, bytes(uc.mem_read(transform, 64))))
            self.put(bounds, '8I', *[self.seed * 100 + i for i in range(8)])
            self.done(sp, 12)
        elif pc == QUERY:
            self.query_pairs(sp, receiver)
        elif pc == self.dispatch:
            self.dispatch_pairs(sp, receiver)
        elif pc == self.collect:
            data, count, removed, removed_count = self.words(sp + 4, 4)
            assert receiver in ISLANDS and removed == removed_count == 0
            self.events.append(('collect', receiver, count, tuple(self.words(data, count * 2))))
            if self.mutate:
                self.put(receiver + 0x84, 'I', 7)
            self.done(sp, 16)
        else:
            assert receiver == MEMORY
            self.pair_allocator(pc, sp, STACK_BLOCK, sizes=range(1, 513), spacing=512)

    def run(self):
        """Check the calling convention and cleanup, then return heap bytes, events and call counts."""
        self.run_world(WORLD, ENTITY)
        assert not self.live
        assert self.words(MEMORY + 8, 2) == (STACK_BLOCK, 0 if self.overflow else 1024)
        assert self.calls['construct'] == self.calls['destroy'] == int(not self.absent)
        if self.recorder:
            current = SECOND_DISPATCH if self.mutate else DISPATCH
            assert self.words(current + 0x24)[0] == current + 0x100
            for event in self.events:
                if event[0] == 'collect':
                    assert self.words(event[1] + 0x84)[0] == 0
        return bytes(self.uc.mem_read(HEAP, 65536)), tuple(self.events), tuple(self.calls.items())


@pytest.mark.parametrize('precision', X87_PRECISIONS)
@pytest.mark.parametrize('overflow,mutate', [(False, False), (True, False), (False, True), (True, True)])
def test_broadphase_insert_entity(solver_images, precision, overflow, mutate):
    retail, compiled, mapping = solver_images
    entries = [0x30df80, symbol(mapping, 'c_physlib_entity_inserter::physlib_broadphase_insert_entity')]
    allocators = [0x480118, symbol(mapping, 'g_physlib_memory_allocator')]
    dispatches = [0x3728c0, symbol(mapping, 'c_physlib_overlap_dispatcher::physlib_broadphase_dispatch_pair_changes')]
    collectors = [0x3173f0, symbol(mapping, 'c_physlib_island_pair_collector::physlib_island_update_pairs')]
    names = {0x30d870: 'construct', 0x30d900: 'destroy', 0x30dad0: 'record_add', 0x30dba0: 'record_remove',
             0x30dc30: 'removed_pair', 0x2d91d0: 'grow', 0x2d8db0: 'copy', 0x30dc80: 'recorder_destroy'}
    compiled_helpers = {symbol(mapping, name): label for name, label in [
        ('s_physlib_stack_pair_array::s_physlib_stack_pair_array', 'construct'), ('s_physlib_stack_pair_array::~s_physlib_stack_pair_array', 'destroy'),
        ('c_physlib_pair_island_recorder::pair_added', 'record_add'), ('c_physlib_pair_island_recorder::pair_removed', 'record_remove'),
        ('c_physlib_island_pair_removals::physlib_island_queue_pair_removal', 'removed_pair'), ('physlib_array_double_capacity', 'grow'), ('physlib_memory_copy_bytes', 'copy'),
        ('c_physlib_island_recorder_storage::~c_physlib_island_recorder_storage', 'recorder_destroy')]}
    for seed in range(128):
        results = [Run(machine, entry, allocator, dispatch, collect, helper, seed, overflow, mutate, precision).run()
                   for machine, entry, allocator, dispatch, collect, helper in zip((retail, compiled), entries, allocators,
                       dispatches, collectors, (names, compiled_helpers))]
        assert results[0] == results[1], (seed, overflow, mutate, precision)
