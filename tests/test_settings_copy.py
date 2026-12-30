"""Compare retail and compiled copies of the properties of physics world objects in Unicorn.

Run pytest tests/test_settings_copy.py with the solver_images fixture.
The test supplies the allocator methods. Both images run their own array
growth and byte-copy code, including cases with overlapping property pairs.
"""

import pytest
pytest.importorskip('unicorn')
from test_overlap_updates import ARRAY_BLOCK_TAG, WorldCall
from unicorn import x86_const as r
from test_constraint_families import put
from test_solver_rows import HEAP, X87_PRECISIONS, STOP, symbol, solver_images  # noqa: F401

OBJECT, DESCRIPTION, SOURCE, DESTINATION, ALTERNATE = [HEAP + n for n in (0, 0x100, 0x300, 0x500, 0x800)]
MEMORY, TABLE, BLOCK = HEAP + 0x1000, HEAP + 0x1100, HEAP + 0x2000
ALLOCATE, RELEASE = STOP + 16, STOP + 32


def initial(seed, mode, grow):
    """Return the initial heap and whether copying this case requires allocation.

    Each property has two four-byte fields. Forward and backward shift the
    destination by one field. Header makes the first copy overwrite the
    destination array's own data pointer and size.
    """
    data = bytearray(b'\xcd' * 65536)
    count = [-2, 0, 1, 2, 3, 7][seed % 6]
    source, destination = SOURCE, DESTINATION
    if mode == 'same':
        destination = source
    elif mode == 'forward':
        destination = source + 4
    elif mode == 'backward':
        destination = source - 4
    elif mode == 'header':
        count, destination = 1, OBJECT + 0x30
    actual_growth = grow and mode == 'separate' and count > 1
    put(data, MEMORY, 'I', TABLE)
    # Allocator vtable slots 4 and 5 hold allocate_block and release_block.
    put(data, TABLE + 4 * 4, '2I', ALLOCATE, RELEASE)
    # Set collision_filter (+0x28) and the properties array (+0x30) on OBJECT.
    put(data, OBJECT + 0x28, 'I', seed if seed % 2 else 0)
    # The destination owns one slot when growth is required. Otherwise
    # the high bit marks 64 slots of externally owned storage.
    put(data, OBJECT + 0x30, '3I', destination, 1, 1 if actual_growth else 0x80000040)
    # Set collision_filter (+0) and the properties array (+12) on DESCRIPTION.
    put(data, DESCRIPTION, 'I', seed)
    put(data, DESCRIPTION + 12, 'IiI', source, count, 0x80000040)
    for index in range(10):
        put(data, source + index * 8, '2I', (0x87654321 + seed * 77 + index * 19) & 0xffffffff,
            (0xfedcba98 - seed * 17 - index * 31) & 0xffffffff)
    if mode == 'header':
        put(data, source, '2I', ALTERNATE, seed + 1)
    return bytes(data), actual_growth


class Run(WorldCall):
    def __init__(self, machine, entry, allocator, helpers, seed, mode, grow, mutate, precision):
        self.uc, self.entry, self.helpers = machine, entry, helpers
        self.seed, self.mutate, self.precision = seed, mutate, precision
        self.events, self.calls = [], {name: 0 for name in helpers.values()}
        data, self.grows = initial(seed, mode, grow)
        self.load_world(data, allocator, MEMORY)

    def hook(self, uc, pc, size, unused):
        """Count growth and copy calls and supply the allocator's responses."""
        if pc in self.helpers:
            self.calls[self.helpers[pc]] += 1
        if pc not in (ALLOCATE, RELEASE):
            return
        sp = uc.reg_read(r.UC_X86_REG_ESP)
        assert self.grows and uc.reg_read(r.UC_X86_REG_ECX) == MEMORY
        if pc == ALLOCATE:
            size, tag = self.words(sp + 4, 2)
            # Growth requests two to seven eight-byte properties with the array allocation tag.
            assert 16 <= size <= 56 and tag == ARRAY_BLOCK_TAG
            self.events.append(('allocate', size, tag))
            # Change description->properties.size (+16) and the first source entry during resize
            # to expose which values the copy loop rereads.
            if self.mutate:
                self.put(DESCRIPTION + 16, 'I', 1)
                self.put(SOURCE, '2I', 0x12340000 + self.seed, 0x56780000 + self.seed)
            self.done(sp, 8, BLOCK)
        else:
            assert self.words(sp + 4, 3) == (DESTINATION, 8, ARRAY_BLOCK_TAG)
            self.events.append(('release', DESTINATION, 8, ARRAY_BLOCK_TAG))
            self.done(sp, 12)

    def run(self):
        """Check the calling convention and allocation counts, then return heap bytes, events and call counts."""
        self.run_world(OBJECT, DESCRIPTION, instruction_budget=30000)
        assert len(self.events) == int(self.grows) * 2
        assert self.calls['grow'] == self.calls['copy'] == int(self.grows)
        return bytes(self.uc.mem_read(HEAP, 65536)), tuple(self.events), tuple(self.calls.items())


@pytest.mark.parametrize('precision', X87_PRECISIONS)
@pytest.mark.parametrize('mode,grow,mutate', [('separate', False, False), ('separate', True, False),
    ('separate', True, True), ('same', False, False), ('forward', False, False),
    ('backward', False, False), ('header', False, False)])
def test_settings_copy(solver_images, precision, mode, grow, mutate):
    retail, compiled, mapping = solver_images
    entries = [0x3124c0, symbol(mapping, 'c_physlib_object_property_view::physlib_world_object_apply_properties')]
    allocators = [0x480118, symbol(mapping, 'g_physlib_memory_allocator')]
    helpers = [{0x2d9160: 'grow', 0x2d8db0: 'copy'},
               {symbol(mapping, 'physlib_array_set_capacity'): 'grow', symbol(mapping, 'physlib_memory_copy_bytes'): 'copy'}]
    for seed in range(96):
        results = [Run(machine, entry, allocator, helper, seed, mode, grow, mutate, precision).run()
                   for machine, entry, allocator, helper in zip((retail, compiled), entries, allocators, helpers)]
        assert results[0] == results[1], (seed, mode, grow, mutate, precision)
