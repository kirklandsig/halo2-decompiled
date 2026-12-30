"""Check how physlib_world_collect_references gathers bodies, actions, query
volumes and noncontact constraints. It skips contact constraints. The query
volumes can share storage with the output array.

Pytest supplies the retail and rebuilt images through solver_images. Unicorn
runs physlib_world_collect_references and its array helpers. The test supplies
the allocator callbacks and the virtual call that identifies a constraint's kind.
"""

import pytest
pytest.importorskip('unicorn')
from unicorn import x86_const as r
from test_overlap_updates import WorldCall
from test_constraint_families import put
from test_solver_rows import HEAP, X87_PRECISIONS, STOP, symbol, solver_images  # noqa: F401

WORLD, OUT, FIXED = HEAP, HEAP + 0x200, HEAP + 0x400
ISLANDS = [HEAP + 0x500 + 0x100 * i for i in range(4)]
ACTIVE, INACTIVE, QUERY_VOLUMES, OUTPUT = [HEAP + n for n in (0x1000, 0x1100, 0x1800, 0x2000)]
BODIES, CONSTRAINTS, CONSTRAINT_TABLE = [HEAP + n for n in (0x3000, 0x4000, 0x4800)]
MEMORY, MEMORY_TABLE = HEAP + 0x5000, HEAP + 0x5100
ALLOCATE, RELEASE, KIND = STOP + 16, STOP + 32, STOP + 48

# Each island has a block of pointer arrays. The fixed island owns block 0.
ISLAND_LISTS = HEAP + 0x1200
LIST_BYTES, CONSTRAINT_OFFSET = 0x100, 0x80


def initial(seed, grow, alias):
    """Build a world and its output array in the emulated heap.

    The seed selects list lengths and contents. Each body stores its
    collision_shape pointer at +12 (zero when absent). The world stores active
    islands at +8, inactive islands at +0x14, the fixed island at +0x2c, the
    collision filter at +0xd0 and query volumes at +0x120 with count at +0x124.
    With grow set, the output starts with room for two pointers. With alias
    set, the world's query volumes share the output's initial storage.
    """
    data = bytearray(b'\xcd' * 65536)
    put(data, MEMORY, 'I', MEMORY_TABLE)
    put(data, MEMORY_TABLE + 16, '2I', ALLOCATE, RELEASE)
    # Constraint slot 8 returns the kind. The collector skips contacts (kind 11).
    put(data, CONSTRAINT_TABLE + 32, 'I', KIND)
    for i in range(32):
        put(data, BODIES + i * 16, '4I', seed, i, 0, (seed + i) % 2)
        put(data, CONSTRAINTS + i * 16, '4I', CONSTRAINT_TABLE, [0, 11, 3, 11, 0xffffffff][(seed + i) % 5], i, seed)
    for i, island in enumerate([FIXED] + ISLANDS):
        block = ISLAND_LISTS + i * LIST_BYTES
        # Each island holds bodies, actions and constraints, in that order.
        # The collector reads the fixed island's first body even when it has no shape.
        counts = [1 + seed % 4 if i == 0 else (seed + i) % 4,
                  (seed // 2 + i) % 4, (seed // 3 + i) % 5]
        for off, delta, count in zip((0x3c, 0x4c, 0x58), (0, 0x40, CONSTRAINT_OFFSET), counts):
            put(data, island + off, '3I', block + delta, count, 0x80000010)
            for j in range(8):
                # Only the constraint list at +0x58 needs objects with a vtable.
                if off == 0x58:
                    value = CONSTRAINTS + ((i * 5 + j) % 32) * 16
                else:
                    value = BODIES + ((i * 7 + j) % 32) * 16
                put(data, block + delta + 4 * j, 'I', value)
    # An island can appear twice in either list.
    put(data, ACTIVE, '4I', ISLANDS[0], ISLANDS[1], ISLANDS[0], ISLANDS[3])
    put(data, INACTIVE, '4I', ISLANDS[2], ISLANDS[3], ISLANDS[1], ISLANDS[2])
    put(data, WORLD + 8, '3I', ACTIVE, seed % 4, 0x80000004)
    put(data, WORLD + 0x14, '3I', INACTIVE, seed // 4 % 4, 0x80000004)
    put(data, WORLD + 0x2c, 'I', FIXED)
    put(data, WORLD + 0xd0, 'I', 0 if seed % 3 == 0 else BODIES + 31 * 16)
    volume_count = [-2, 0, 1, 3, 5][seed % 5]
    put(data, WORLD + 0x120, 'Ii', OUTPUT if alias else QUERY_VOLUMES, volume_count)
    for i in range(64):
        put(data, OUTPUT + i * 4, 'I', BODIES + (i % 32) * 16)
        if i < 8:
            put(data, QUERY_VOLUMES + i * 4, 'I', BODIES + (31 - i) * 16)
    # The high bit marks borrowed storage. Capacity counts four-byte pointers.
    put(data, OUT, '3I', OUTPUT, seed % 3, 2 if grow else 0x80000080)
    return bytes(data)


class Run(WorldCall):
    def __init__(self, uc, entry, allocator, helpers, seed, grow, alias, mutate, precision):
        self.uc, self.entry, self.helpers = uc, entry, helpers
        self.seed, self.mutate, self.precision = seed, mutate, precision
        self.events, self.calls, self.live = [], {name: 0 for name in helpers.values()}, {}
        self.next_block, self.kinds = HEAP + 0x6000, 0
        if grow:
            self.live[OUTPUT] = 8
        self.load_world(initial(seed, grow, alias), allocator, MEMORY)

    def hook(self, uc, pc, size, unused):
        """Count calls to the image's helpers and simulate constraint and allocator calls."""
        if pc in self.helpers:
            self.calls[self.helpers[pc]] += 1
        if pc not in (ALLOCATE, RELEASE, KIND):
            return
        sp, receiver = uc.reg_read(r.UC_X86_REG_ESP), uc.reg_read(r.UC_X86_REG_ECX)
        if pc == KIND:
            assert CONSTRAINTS <= receiver < CONSTRAINTS + 512 and receiver % 16 == 0
            kind = self.words(receiver + 4)[0]
            self.events.append(('kind', receiver, kind))
            self.kinds += 1
            if self.mutate and self.kinds == 1:
                # Replace the collision filter. Only clear the inactive count
                # if the first active island made this first kind call.
                self.put(WORLD + 0xd0, 'I', BODIES + 13 * 16)
                active_count = self.seed % 4
                first_constraint_count = (self.seed // 3 + 1) % 5
                if active_count and first_constraint_count:
                    self.put(WORLD + 0x18, 'I', 0)
                # The collector saves the count (+0x5c) but rereads the pointers.
                self.put(ISLANDS[0] + 0x5c, 'I', 0)
                first_constraints = ISLAND_LISTS + LIST_BYTES + CONSTRAINT_OFFSET
                self.put(first_constraints + 4, 'I', CONSTRAINTS + 27 * 16)
            self.done(sp, 0, kind)
        elif pc == ALLOCATE:
            assert receiver == MEMORY
            size, tag = self.words(sp + 4, 2)
            assert 0 < size <= 1024
            block = self.allocate_array(size, tag, spacing=(size + 63) & ~63)
            assert self.next_block < HEAP + 65536
            # Change the query volumes while the collector is still gathering bodies.
            if self.mutate and len(self.events) == 1:
                self.put(WORLD + 0x124, 'I', 2)
                self.put(QUERY_VOLUMES, '2I', BODIES + 16, BODIES + 32)
            self.done(sp, 8, block)
        else:
            assert receiver == MEMORY
            self.release_array(sp)

    def run(self):
        """Run one collection and return the heap, events, helper counts and live allocations."""
        self.run_world(None, WORLD, OUT)
        data, count, flags = self.words(OUT, 3)
        assert count < 128
        # All temporary arrays must be gone. Only storage owned by OUT may remain.
        assert self.live == ({} if flags & 0x80000000 else {data: flags * 4})
        assert self.calls['bodies'] == self.calls['constraints'] == self.calls['actions'] == 1
        assert self.calls['insert'] >= 4
        return bytes(self.uc.mem_read(HEAP, 65536)), tuple(self.events), tuple(self.calls.items()), tuple(self.live.items())


@pytest.mark.parametrize('precision', X87_PRECISIONS)
@pytest.mark.parametrize('grow,alias,mutate', [(False, False, False), (True, False, False),
    (False, True, False), (True, True, False), (False, False, True), (True, False, True)])
def test_world_collect_references(solver_images, precision, grow, alias, mutate):
    retail, compiled, mapping = solver_images
    entries = [0x30d480, symbol(mapping, 'physlib_world_collect_references')]
    allocators = [0x480118, symbol(mapping, 'g_physlib_memory_allocator')]
    helpers = [(0x30c650, 'insert', 's_physlib_object_pointer_array::physlib_pointer_array_insert_range'),
               (0x30ced0, 'bodies', 'physlib_world_collect_bodies'),
               (0x30cf70, 'constraints', 'physlib_world_collect_noncontact_constraints'),
               (0x30d0c0, 'actions', 'physlib_world_collect_actions'),
               (0x2d9160, 'reserve', 'physlib_array_set_capacity'),
               (0x2d91d0, 'grow', 'physlib_array_double_capacity'),
               (0x2d8db0, 'copy', 'physlib_memory_copy_bytes')]
    helpers = [{va: label for va, label, _ in helpers},
               {symbol(mapping, name): label for _, label, name in helpers}]
    for seed in range(96):
        results = [Run(machine, entry, allocator, helper, seed, grow, alias, mutate, precision).run()
                   for machine, entry, allocator, helper in zip((retail, compiled), entries, allocators, helpers)]
        assert results[0] == results[1], (seed, grow, alias, mutate, precision)
