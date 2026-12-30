"""Pytest compares collision-pair and whole-island merges in the retail and checker images.

The solver_images fixture supplies both images for Unicorn. Hooks simulate
allocation, island activation and deletion, and cleanup of duplicate pairs.
Array growth, copying and temporary storage use the code in each image.
"""
import pytest
pytest.importorskip('unicorn')
from unicorn import x86_const as r
from test_overlap_updates import WorldCall
from test_constraint_families import put, put_scratch_stack, ARRAY_BLOCK_TAG, UNOWNED_FLAG
from test_solver_rows import HEAP, STOP, WORLD_REGISTERS, symbol, solver_images  # noqa: F401

WORLD, FIRST, SECOND, LAST = [HEAP + x for x in (0, 0x200, 0x400, 0x600)]
BODY_LIST, ACTION_LIST, CONSTRAINT_LIST = 0x3c, 0x4c, 0x58
MEMBER_LISTS = ((BODY_LIST, 0x44), (ACTION_LIST, 0x10), (CONSTRAINT_LIST, 0x14))
AGENT_PAIRS, PENDING_PAIRS = 0x68, 0x74
DEST, SOURCE = FIRST + AGENT_PAIRS, SECOND + AGENT_PAIRS
ACTIVE, PAIRS_A, PAIRS_B, ALTERNATE = [HEAP + x for x in (0x800, 0x1000, 0x1400, 0x1800)]
BODIES, AGENTS, MEMBERS, TABLE, MEMORY, BLOCK = [HEAP + x for x in (0x2000, 0x3000, 0x4000, 0x6000, 0x6200, 0x7000)]
ALLOCATE, RELEASE, OVERFLOW, UNSTACK, AGENT_CLEANUP, MANAGER_CLEANUP, DELETE = [STOP + x for x in range(16, 128, 16)]


def initial(seed, overflow, grow):
    """Return heap bytes for two islands with seeded pair lists and members.

    grow leaves the arrays full. overflow leaves no free stack storage.
    """
    data = bytearray(b'\xcd' * 65536)
    counts = [0, 1, 2, 4, 7, 14]
    na, nb = counts[seed % 6], counts[seed // 6 % 6]
    put(data, WORLD + 8, '3I', ACTIVE, 3, UNOWNED_FLAG | 4)
    put(data, ACTIVE, '3I', FIRST, SECOND, LAST)
    ids = [0, 1, 2, 3, 0x7fffffff, 0x80000000, 0xfffffffe, 0xffffffff]
    for side, island, pairs, count in [(0, FIRST, PAIRS_A, na), (1, SECOND, PAIRS_B, nb)]:
        put(data, island, 'I', TABLE)
        # Solver totals begin at +8. The world list index is at +0x24.
        # needs_split_check and active share consecutive bytes at +0x28 and +0x29.
        # needs_recovery at +0xae records a solver overflow.
        put(data, island + 8, '5I', seed + side, 0xffffffff - side, seed * 3, side + 9, 0xfffffffe)
        put(data, island + 0x24, 'I', side)
        put(data, island + 0x28, '2B', [0, 1, 127, 255][(seed + side) % 4], (seed >> side) & 1)
        put(data, island + 0xae, 'B', seed // 2 % 2)
        put(data, island + AGENT_PAIRS, '3I', pairs, count, UNOWNED_FLAG | (count if grow else 32))
        # The two rank lists interleave, overlap or coincide. Equal ID pairs
        # have distinct body addresses, so duplicate detection must compare IDs.
        ranks = [(i * 2 + side) if seed % 4 == 0 else i + (side * 6 if seed % 4 == 1 else 0) for i in range(16)]
        if seed % 8 >= 4:
            ranks = [31 - rank for rank in ranks]
        keys = sorted((ids[rank // 4], ids[rank % 4 + (4 if seed % 4 == 3 else 0)]) for rank in ranks)
        for i, (first_id, second_id) in enumerate(keys):
            body = BODIES + side * 0x400 + i * 32
            agent = AGENTS + side * 0x400 + i * 32
            put(data, body, '4I', 0x12340000 + i, first_id, 0x56780000 + i, second_id)
            put(data, agent, '3I', TABLE + 0x40, side * 16 + i, agent + 16)
            put(data, agent + 16, '2I', TABLE + 0x80, side * 16 + i)
            put(data, pairs + i * 16, '4I', body, body + 8, agent, 0x10000 * side + i)
        # Each member points back to its island. Bodies also store their index at +0x58.
        arrays = HEAP + 0x5000 + side * 0x400
        members = MEMBERS + side * 0x800
        for n, (offset, owner_offset) in enumerate(MEMBER_LISTS):
            backing = arrays + n * 0x100
            count = (seed + side + n) % 4
            put(data, island + offset, '3I', backing, count, UNOWNED_FLAG | (count if grow else 16))
            for i in range(4):
                member = members + n * 0x200 + i * 0x80
                put(data, backing + i * 4, 'I', member)
                put(data, member + owner_offset, 'I', island)
                if offset == BODY_LIST:
                    put(data, member + 0x58, 'I', i)

        # Pending pairs store two words each and have no owner pointer.
        pending = arrays + 0x300
        count = (seed + side + 3) % 4
        put(data, island + PENDING_PAIRS, '3I', pending, count, UNOWNED_FLAG | (count if grow else 16))
        for i in range(4):
            put(data, pending + i * 8, '2I', members + 0x600 + i * 0x80, i + side * 100)
    data[ALTERNATE - HEAP:ALTERNATE - HEAP + 256] = data[PAIRS_B - HEAP:PAIRS_B - HEAP + 256]
    put(data, LAST + 0x24, 'I', 2)
    put(data, TABLE, 'I', DELETE)
    # Agent slot 5 and manager slot 4 clean up a duplicate pair.
    # Allocator slots 4 and 5 manage blocks, slots 9 and 10 handle stack overflow.
    put(data, TABLE + 0x40 + 20, 'I', AGENT_CLEANUP)
    put(data, TABLE + 0x80 + 16, 'I', MANAGER_CLEANUP)
    put(data, TABLE + 0x100 + 16, '2I', ALLOCATE, RELEASE)
    put(data, TABLE + 0x100 + 36, '2I', OVERFLOW, UNSTACK)
    put_scratch_stack(data, MEMORY, TABLE + 0x100, BLOCK, 4096, overflow)
    return bytes(data)


class Run(WorldCall):
    def __init__(self, uc, entries, allocator, activate, helpers, seed, mode, overflow, mutate, precision):
        self.uc, self.entries, self.activate, self.helpers = uc, entries, activate, helpers
        self.seed, self.mode, self.overflow, self.mutate, self.precision = seed, mode, overflow, mutate, precision
        self.events, self.live, self.expected_managers = [], {}, []
        self.calls = {name: 0 for name in helpers.values()}
        self.next_block, self.changed = HEAP + 0x8000, False
        self.load_world(initial(seed, overflow, seed % 2 == 0), allocator, MEMORY)
        self.original_size = self.words(DEST + 4)[0]

    def hook(self, uc, pc, size, unused):
        """Count calls to helpers and simulate the callbacks at their entry addresses.

        With mutate set, callbacks change pointers and sizes to test which
        values the merge saves across calls and which it reads again.
        """
        if pc in self.helpers:
            self.calls[self.helpers[pc]] += 1
        if pc not in (self.activate, ALLOCATE, RELEASE, OVERFLOW, UNSTACK, AGENT_CLEANUP, MANAGER_CLEANUP, DELETE):
            return
        sp, this = uc.reg_read(r.UC_X86_REG_ESP), uc.reg_read(r.UC_X86_REG_ECX)
        if pc == self.activate:
            island = self.words(sp + 4)[0]
            assert this == WORLD and island in (FIRST, SECOND)
            self.events.append(('activate', island))
            self.put(island + 0x29, 'B', 1)
            self.done(sp, 4)
        elif pc == DELETE:
            assert this == SECOND and self.words(sp + 4)[0] == 1
            self.events.append(('delete', this, 1))
            self.put(this + 4, 'I', 0xdead0001)
            self.done(sp, 4)
        elif pc == AGENT_CLEANUP:
            manager = self.words(this + 8)[0]
            self.expected_managers.append(manager)
            self.events.append(('agent_cleanup', this, manager))
            if self.mutate:
                self.put(this + 8, 'I', AGENTS + 16)
                if not self.changed:
                    self.changed = True
                    self.put(SOURCE, 'I', ALTERNATE)
                    count = self.words(SOURCE + 4)[0]
                    if count:
                        self.put(ALTERNATE + (count - 1) * 16 + 12, 'I', 0xabcdef77)
                    self.put(DEST + 4, 'I', 1)
            self.done(sp, 0)
        elif pc == MANAGER_CLEANUP:
            assert self.expected_managers.pop(0) == this
            self.events.append(('manager_cleanup', this))
            self.done(sp, 0)
        elif pc in (ALLOCATE, OVERFLOW):
            amount = self.words(sp + 4)[0]
            assert this == MEMORY and 0 < amount < 2048
            if pc == OVERFLOW:
                assert self.overflow and amount == self.original_size * 16
                self.events.append(('overflow', BLOCK, amount))
                if self.mutate:
                    # Constructor capacity is captured before this callback; resize reloads size.
                    self.put(DEST + 4, 'I', self.original_size + 1)
                self.done(sp, 4, BLOCK)
            else:
                assert self.words(sp + 8)[0] == ARRAY_BLOCK_TAG
                block = self.next_block
                self.next_block += (amount + 31) & ~31
                assert self.next_block < HEAP + 65536
                self.live[block] = amount
                self.events.append(('allocate', block, amount, ARRAY_BLOCK_TAG))
                self.done(sp, 8, block)
        else:
            block, amount = self.words(sp + 4, 2)
            assert this == MEMORY
            if pc == UNSTACK:
                assert self.overflow and (block, amount) == (BLOCK, self.original_size * 16)
                self.events.append(('unstack', block, amount))
                self.done(sp, 8)
            else:
                assert self.words(sp + 12)[0] == ARRAY_BLOCK_TAG and self.live.pop(block) == amount
                self.events.append(('release', block, amount, ARRAY_BLOCK_TAG))
                self.done(sp, 12)

    def run(self):
        """Run one merge and return the heap, callback events and helper call counts."""
        uc = self.uc
        same = self.mode == 'island' and self.seed % 13 == 0
        entry = self.entries[self.mode]
        if self.mode == 'pairs':
            # The pair merge takes DEST in ESI and leaves SOURCE on the stack.
            self.run_world(WORLD, SOURCE, instruction_budget=250000, entry=entry,
                           registers={**WORLD_REGISTERS, r.UC_X86_REG_ESI: DEST}, cleanup=0)
        else:
            self.run_world(WORLD, FIRST, FIRST if same else SECOND, instruction_budget=250000, entry=entry)
        assert not self.expected_managers
        assert self.words(MEMORY + 8, 2) == (BLOCK, 0 if self.overflow else 4096)
        assert self.calls['construct'] == self.calls['destroy'] == int(not same)
        if self.mode == 'island':
            assert uc.reg_read(r.UC_X86_REG_EAX) == FIRST
            assert self.words(WORLD + 12)[0] == (3 if same else 2)
            if not same:
                assert self.words(ACTIVE, 2) == (FIRST, LAST) and self.words(LAST + 0x24)[0] == 1
        # A clear capacity high bit means the array owns its block.
        # Convert capacity to bytes using 16 per collision pair, 8 per
        # pending pair and 4 per body, action or constraint pointer.
        widths = {AGENT_PAIRS: 16}
        if self.mode == 'island':
            widths.update({BODY_LIST: 4, ACTION_LIST: 4, CONSTRAINT_LIST: 4, PENDING_PAIRS: 8})
        owned = {}
        for offset, width in widths.items():
            block, _, capacity = self.words(FIRST + offset, 3)
            if not capacity & UNOWNED_FLAG:
                owned[block] = (capacity & 0x7fffffff) * width
        assert self.live == owned
        return bytes(uc.mem_read(HEAP, 65536)), tuple(self.events), tuple(self.calls.items())


# Run each merge at x87 single, double and extended precision.
# These control words select 24-, 53- and 64-bit significands, respectively.
@pytest.mark.parametrize('precision', [0x7f, 0x27f, 0x37f])
@pytest.mark.parametrize('mode', ['pairs', 'island'])
@pytest.mark.parametrize('overflow,mutate', [(False, False), (True, False), (True, True)])
def test_island_pair_merge(solver_images, precision, mode, overflow, mutate):
    retail, compiled, mapping = solver_images
    entries = [{'pairs': 0x30ed40, 'island': 0x30f030},
               {'pairs': symbol(mapping, 'physlib_island_merge_pairs'), 'island': symbol(mapping, 'c_physlib_island_merger::physlib_world_merge_islands')}]
    names = [(0x30d9a0, 's_physlib_stack_vector_buffer::s_physlib_stack_vector_buffer', 'construct'),
             (0x30da30, 's_physlib_stack_vector_buffer::~s_physlib_stack_vector_buffer', 'destroy'),
             (0x2d9160, 'physlib_array_set_capacity', 'grow'), (0x2d8db0, 'physlib_memory_copy_bytes', 'copy')]
    helpers = [{va: label for va, name, label in names}, {symbol(mapping, name): label for va, name, label in names}]
    for seed in range(144):
        result = [Run(uc, entry, allocator, activate, helper, seed, mode, overflow, mutate, precision).run()
                  for uc, entry, allocator, activate, helper in zip((retail, compiled), entries,
                      (0x480118, symbol(mapping, 'g_physlib_memory_allocator')),
                      (0x30ccd0, symbol(mapping, 'c_physlib_game_world::physlib_world_activate_island')), helpers)]
        assert result[0] == result[1], (seed, mode, overflow, mutate, precision)
