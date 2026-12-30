"""Check how physlib_world_reinsert_constrained_entity reconnects a body to the
group of bodies that move with it.

test_island_registration compares reinsertion in the retail and rebuilt images.
initial sets up the body, its constraints and actions, and the islands.
Run.hook simulates island assignment, broad-phase insertion (adding the body to
the search for overlapping bounding boxes), constraint and action callbacks,
and allocation. Each image runs its own array growth, copying, action transfer
and temporary storage code in Unicorn.
"""
import pytest
pytest.importorskip('unicorn')
from unicorn import x86_const as r
from test_overlap_updates import WorldCall
from test_constraint_families import put, put_scratch_stack, ARRAY_BLOCK_TAG, UNOWNED_FLAG
from test_solver_rows import HEAP, STOP, symbol, solver_images  # noqa: F401

WORLD, MEMBER, ISLAND, FIXED, ADDED = [HEAP + x for x in (0, 0x200, 0x400, 0x500, 0x600)]
PEERS, CONSTRAINTS, ACTIONS = [HEAP + x for x in (0x1000, 0x2000, 0x3000)]
ADDED_DATA, LINKS, ACTION_DATA, FIXED_DATA = [HEAP + x for x in (0x800, 0x900, 0xa00, 0xb00)]
PAIR_DATA, ISLAND_LINKS, ISLAND_ACTIONS = [HEAP + x for x in (0x4000, 0x4400, 0x4800)]
TABLES, MEMORY, BLOCK, ALLOCATIONS = [HEAP + x for x in (0x5000, 0x5800, 0x6000, 0x8000)]
TYPE, INFO, ADD, MEMBERS, ALLOCATE, RELEASE, OVERFLOW, UNSTACK = [STOP + x for x in range(16, 144, 16)]

# The world queues pairs while locked. Include lock bytes on both sides of the sign bit.
MERGE_PAIRS, FIXED_ISLAND, LOCKED = 0x20, 0x2c, 0x12c
LOCK_VALUES = (0, 1, 127, 128, 255)
ENTITY_FIXED, ENTITY_ISLAND = 0x40, 0x44
ENTITY_CONSTRAINTS, ENTITY_CONSTRAINT_COUNT = 0x88, 0x8c
ENTITY_ACTIONS, ENTITY_ACTION_COUNT = 0x94, 0x98
TEST_INDEX = 8
CONSTRAINT_BODIES = 12  # Two body pointers followed by the owner.
ACTION_OWNER = 16
ISLAND_DIRTY, ACTION_LIST, CONSTRAINT_LIST = 0x28, 0x4c, 0x58

# The constraint vtable starts at TABLES. Slot offsets below are in bytes.
ACTION_TABLE, ISLAND_TABLE, MEMORY_TABLE = TABLES + 0x80, TABLES + 0xc0, TABLES + 0x100
KIND_SLOT, INFO_SLOT = 8 * 4, 10 * 4
MEMBERS_SLOT, ADD_USAGE_SLOT = 6 * 4, 2 * 4
BLOCK_SLOTS, OVERFLOW_SLOTS = 4 * 4, 9 * 4
STACK_CURSOR = 8  # Followed by the number of free bytes.


def initial(seed, grow, overflow):
    """Build the heap for an entity on ISLAND with constraints and actions on the fixed island.

    The seed selects list lengths, fixed peers and the world's lock byte.
    grow fills the destination arrays. overflow leaves no free stack storage.
    """
    data = bytearray(b'\xcd' * 65536)
    counts = [-2, 0, 1, 2, 4, 6]
    put(data, WORLD + MERGE_PAIRS, '3I', PAIR_DATA, seed % 3, (seed % 3 if grow else 128) | UNOWNED_FLAG)
    put(data, WORLD + FIXED_ISLAND, 'I', FIXED)
    put(data, WORLD + LOCKED, 'B', LOCK_VALUES[seed % len(LOCK_VALUES)])
    put(data, MEMBER + ENTITY_FIXED, 'B', int(seed % 11 == 0))
    put(data, MEMBER + ENTITY_ISLAND, 'I', ISLAND)
    put(data, MEMBER + ENTITY_CONSTRAINTS, 'Ii', LINKS, counts[seed % 6])
    put(data, MEMBER + ENTITY_ACTIONS, 'Ii', ACTION_DATA, counts[seed // 3 % 6])
    put(data, ADDED, 'IiI', ADDED_DATA, counts[seed // 2 % 6], UNOWNED_FLAG | 8)
    for index in range(8):
        put(data, PEERS + index * 0x100 + ENTITY_FIXED, 'B', int((index + seed) % 3 == 0))
        constraint, action = CONSTRAINTS + index * 0x40, ACTIONS + index * 0x40
        first = MEMBER if (index + seed) % 2 else PEERS + index * 0x100
        second = PEERS + ((index + 1) % 8) * 0x100
        put(data, constraint, 'I', TABLES)
        put(data, constraint + TEST_INDEX, 'I', index)
        put(data, constraint + CONSTRAINT_BODIES, '3I', first, second, FIXED)
        put(data, action, 'I', ACTION_TABLE)
        put(data, action + TEST_INDEX, 'I', index)
        put(data, action + ACTION_OWNER, 'I', FIXED)
        put(data, ADDED_DATA + index * 4, 'I', constraint)
        put(data, LINKS + index * 4, 'I', constraint)
        put(data, ACTION_DATA + index * 4, 'I', action)
        put(data, FIXED_DATA + index * 4, 'I', ACTIONS + (7 - index) * 0x40)
    for island in (ISLAND, FIXED):
        put(data, island, 'I', ISLAND_TABLE)
        put(data, island + ISLAND_DIRTY, 'B', 0)
    put(data, ISLAND + ACTION_LIST, '3I', ISLAND_ACTIONS, 0, UNOWNED_FLAG | (0 if grow else 32))
    put(data, ISLAND + CONSTRAINT_LIST, '3I', ISLAND_LINKS, 0, UNOWNED_FLAG | (0 if grow else 32))
    put(data, FIXED + ACTION_LIST, '3I', FIXED_DATA, 8, UNOWNED_FLAG | 8)
    put(data, TABLES + KIND_SLOT, 'I', TYPE)
    put(data, TABLES + INFO_SLOT, 'I', INFO)
    put(data, ACTION_TABLE + MEMBERS_SLOT, 'I', MEMBERS)
    put(data, ISLAND_TABLE + ADD_USAGE_SLOT, 'I', ADD)
    put(data, MEMORY_TABLE + BLOCK_SLOTS, '2I', ALLOCATE, RELEASE)
    put(data, MEMORY_TABLE + OVERFLOW_SLOTS, '2I', OVERFLOW, UNSTACK)
    put_scratch_stack(data, MEMORY, MEMORY_TABLE, BLOCK, 4096, overflow)
    return bytes(data)


class Run(WorldCall):
    def __init__(self, machine, entry, allocator, boundaries, helpers, seed, grow, overflow, mutate, precision):
        self.uc, self.entry, self.boundaries, self.helpers = machine, entry, boundaries, helpers
        self.seed, self.overflow, self.mutate, self.precision = seed, overflow, mutate, precision
        self.events, self.live, self.freed = [], {}, set()
        self.helper_calls = {name: 0 for name in helpers.values()}
        self.next_block = ALLOCATIONS
        self.initial_lock = LOCK_VALUES[seed % len(LOCK_VALUES)]
        self.load_world(initial(seed, grow, overflow), allocator, MEMORY)

    def allocate(self, pc, sp, this):
        assert this == MEMORY
        amount = self.words(sp + 4)[0]
        if pc == ALLOCATE:
            assert self.words(sp + 8)[0] == ARRAY_BLOCK_TAG and 0 < amount <= 4096
            result = self.next_block
            self.next_block += (amount + 31) & ~31
            assert self.next_block < HEAP + 65536
            self.live[result] = amount
            self.events.append(('allocate', result, amount, ARRAY_BLOCK_TAG))
            self.done(sp, 8, result)
        else:
            # The temporary action-member array starts with 16 four-byte pointers.
            assert self.overflow and amount == 64
            self.events.append(('overflow', BLOCK, amount))
            if self.mutate and self.seed % 2 == 0:
                self.put(MEMBER + ENTITY_ACTION_COUNT, 'I', 4)
            self.done(sp, 4, BLOCK)

    def release(self, pc, sp, this):
        assert this == MEMORY
        block, amount = self.words(sp + 4, 2)
        if pc == RELEASE:
            assert self.words(sp + 12)[0] == ARRAY_BLOCK_TAG
            assert self.live.pop(block) == amount and block not in self.freed
            self.freed.add(block)
            self.events.append(('release', block, amount, ARRAY_BLOCK_TAG))
            self.done(sp, 12)
        else:
            assert self.overflow and (block, amount) == (BLOCK, 64)
            self.events.append(('unstack', block, amount))
            self.done(sp, 8)

    def constraint_type(self, sp, this):
        index = (this - CONSTRAINTS) // 0x40
        assert 0 <= index < 8
        # Contact constraints (11) do not queue an island merge.
        kind = [0, 1, 10, 11, 12, 0xffffffff][(index + self.seed) % 6]
        self.events.append(('type', index, kind))
        if self.mutate and index == 0:
            # The tested body must reload this slot after the type callback.
            self.put(LINKS, 'I', CONSTRAINTS + 7 * 0x40)
            self.put(MEMBER + ENTITY_CONSTRAINT_COUNT, 'I', 4)
        self.done(sp, 0, kind)

    def constraint_info(self, sp, this):
        index = (this - CONSTRAINTS) // 0x40
        output = self.words(sp + 4)[0]
        assert 0 <= index < 8
        values = (index, self.seed, 0x12345678, 0x87654321)
        self.put(output, '4I', *values)
        self.events.append(('info', index, values))
        if self.mutate and index == 0:
            self.put(ADDED_DATA, 'I', CONSTRAINTS + 7 * 0x40)
        self.done(sp, 4)

    def add_constraint(self, sp, this):
        constraint, info = self.words(sp + 4, 2)
        assert this == ISLAND
        self.events.append(('add', constraint, self.words(info, 4)))
        if self.mutate and self.seed % 3 == 0:
            self.put(ADDED + 4, 'I', 1)
        # Change added[0] again to check which constraint receives the island pointer.
        if self.mutate and constraint == CONSTRAINTS + 7 * 0x40:
            self.put(ADDED_DATA, 'I', CONSTRAINTS + 6 * 0x40)
        self.done(sp, 8)

    def action_members(self, sp, this):
        index = (this - ACTIONS) // 0x40
        assert 0 <= index < 8
        output = self.words(sp + 4)[0]
        block, old_count, capacity = self.words(output, 3)
        assert block == BLOCK and capacity == (UNOWNED_FLAG | 16)
        # Some callbacks append to the previous list instead of resetting it.
        values = [MEMBER, PEERS + ((self.seed + index) % 8) * 0x100,
                  PEERS + ((self.seed + index + 3) % 8) * 0x100]
        start = old_count if self.seed % 5 == 0 and old_count <= 9 else 0
        for n, peer in enumerate(values):
            self.put(block + (start + n) * 4, 'I', peer)
        self.put(output + 4, 'I', start + len(values))
        self.events.append(('members', index, old_count, tuple(values), start))
        if self.mutate and index == 0:
            self.put(MEMBER + ENTITY_ACTION_COUNT, 'I', 3)
            self.put(ACTION_DATA + 4, 'I', ACTIONS + 7 * 0x40)
        self.done(sp, 4)

    def hook(self, uc, pc, size, unused):
        """Count helper calls and simulate world, allocator and object callbacks.

        With mutate set, callbacks change list entries and lengths to expose
        stale values retained across calls.
        """
        if pc in self.helpers:
            self.helper_calls[self.helpers[pc]] += 1
        if pc not in self.boundaries and pc not in (TYPE, INFO, ADD, MEMBERS, ALLOCATE, RELEASE, OVERFLOW, UNSTACK):
            return
        sp, this = uc.reg_read(r.UC_X86_REG_ESP), uc.reg_read(r.UC_X86_REG_ECX)
        if pc in self.boundaries:
            assert this == WORLD and self.words(sp + 4)[0] == MEMBER
            assert bytes(uc.mem_read(WORLD + LOCKED, 1)) == b'\x01'
            self.events.append((self.boundaries[pc], this, MEMBER))
            # Both setup hooks leave the member on ISLAND.
            self.put(MEMBER + ENTITY_ISLAND, 'I', ISLAND)
            self.done(sp, 4)
        elif pc in (ALLOCATE, OVERFLOW):
            self.allocate(pc, sp, this)
        elif pc in (RELEASE, UNSTACK):
            self.release(pc, sp, this)
        elif pc == TYPE:
            self.constraint_type(sp, this)
        elif pc == INFO:
            self.constraint_info(sp, this)
        elif pc == ADD:
            self.add_constraint(sp, this)
        else:
            self.action_members(sp, this)

    def run(self):
        """Run reinsertion and return the heap, callback events, helper counts and queued pairs."""
        uc = self.uc
        self.run_world(WORLD, MEMBER, ADDED, instruction_budget=200000)
        assert bytes(uc.mem_read(WORLD + LOCKED, 1)) == bytes([self.initial_lock])
        assert self.words(MEMORY + STACK_CURSOR, 2) == (BLOCK, 0 if self.overflow else 4096)
        assert self.helper_calls['construct'] == self.helper_calls['destroy'] == 1
        assert self.helper_calls['attach'] == self.helper_calls['detach']
        assert sum(e[0] == 'overflow' for e in self.events) == int(self.overflow)
        assert sum(e[0] == 'unstack' for e in self.events) == int(self.overflow)
        owned = {self.words(at)[0] for at in (WORLD + MERGE_PAIRS, ISLAND + ACTION_LIST, ISLAND + CONSTRAINT_LIST)
                 if self.words(at + 8)[0] & UNOWNED_FLAG == 0}
        assert owned == set(self.live)
        pairs, count = self.words(WORLD + MERGE_PAIRS, 2)
        pair_values = tuple(self.words(pairs + n * 8, 2) for n in range(count))
        return (bytes(uc.mem_read(HEAP, 65536)), tuple(self.events),
                tuple(self.helper_calls.items()), pair_values)


# x87 control words for 24-, 53- and 64-bit significands.
@pytest.mark.parametrize('precision', [0x7f, 0x27f, 0x37f])
@pytest.mark.parametrize('grow,overflow', [(False, False), (True, False), (True, True)])
@pytest.mark.parametrize('mutate', [False, True])
def test_island_registration(solver_images, precision, grow, overflow, mutate):
    retail, compiled, mapping = solver_images
    entries = [0x30f380, symbol(mapping, 'c_physlib_entity_inserter::physlib_world_reinsert_constrained_entity')]
    allocators = [0x480118, symbol(mapping, 'g_physlib_memory_allocator')]
    boundaries = [{0x30c8e0: 'assign_island', 0x30df80: 'broadphase_insert'},
                  {symbol(mapping, 'c_physlib_entity_inserter::physlib_world_assign_entity_island'): 'assign_island',
                   symbol(mapping, 'c_physlib_entity_inserter::physlib_broadphase_insert_entity'): 'broadphase_insert'}]
    names = {'grow': 'physlib_array_set_capacity', 'double': 'physlib_array_double_capacity',
             'copy': 'physlib_memory_copy_bytes', 'attach': 'c_physlib_island_membership::physlib_island_add_action',
             'detach': 'c_physlib_island_action_remover::physlib_island_remove_action',
             'construct': 's_physlib_stack_word_array::s_physlib_stack_word_array', 'destroy': 's_physlib_stack_word_array::~s_physlib_stack_word_array'}
    helpers = [dict(zip((0x2d9160, 0x2d91d0, 0x2d8db0, 0x316d60, 0x3169c0, 0x30d740, 0x30d7d0), names)),
               {symbol(mapping, name): kind for kind, name in names.items()}]
    invoked, kinds, self_pair = set(), set(), False
    for seed in range(96):
        results = [Run(machine, entry, allocator, boundary, helper, seed, grow, overflow, mutate, precision).run()
                   for machine, entry, allocator, boundary, helper in
                   zip((retail, compiled), entries, allocators, boundaries, helpers)]
        assert results[0] == results[1], (seed, grow, overflow, mutate, precision)
        invoked.update(name for name, count in results[0][2] if count)
        kinds.update(e[2] for e in results[0][1] if e[0] == 'type')
        # A nonfixed first endpoint can pair with itself when the second is fixed.
        self_pair |= (MEMBER, MEMBER) in results[0][3]
    assert kinds == {0, 1, 10, 11, 12, 0xffffffff}
    assert self_pair
    assert {'attach', 'detach', 'construct', 'destroy'} <= invoked
    if grow:
        assert invoked == set(names)
