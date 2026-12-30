"""Check which objects physlib_world_refilter_volume_overlaps adds or removes when
the collision filter changes.

Start at test_overlap_updates, which compares the heap and callback logs from
the retail and rebuilt images supplied by solver_images. initial builds the
emulated heap, and Run.hook supplies the broad phase, filter, volume and
allocator callbacks. WorldCall sets up Unicorn memory, the stack and callback
returns for this test and the other world tests.
"""
import struct

import pytest
pytest.importorskip('unicorn')
from unicorn import UC_HOOK_CODE
from unicorn import x86_const as r
from test_constraint_families import put, words
from test_solver_rows import (
    HEAP, SAVED_VALUES, STACK, STOP, WORLD_REGISTERS, X87_PRECISIONS, prepare_call, run_call,
    solver_images, symbol,  # noqa: F401
)

WORLD, OBJECT, BROAD, FILTER_OWNER = [HEAP + n for n in (0, 0x300, 0x400, 0x500)]
OBJECT_TABLE, BROAD_TABLE, FILTER_TABLE = [HEAP + n for n in (0x600, 0x700, 0x800)]
OTHERS = [HEAP + 0x1000 + 0x100 * i for i in range(12)]
LISTENERS = [HEAP + 0x2000 + 0x100 * i for i in range(12)]
MEMORY, MEMORY_TABLE, STACK_BLOCK = [HEAP + n for n in (0x3000, 0x3100, 0x4000)]
ARRAY_BLOCK_TAG = 0x12
CALLBACKS = tuple(STOP + 16 * i for i in range(1, 11))
ALLOCATE, RELEASE, OVERFLOW, FREE_OVERFLOW, BOX, QUERY, ACCEPT, ADD, REMOVE, CHANGED = CALLBACKS


def setup_pair_allocator(data, memory, table, stack_block, overflow):
    """Provide scratch space for the broad phase's temporary pairs.

    The allocator holds its vtable, reference count, stack cursor, free
    bytes, overflow page and overflow payload. A full stack forces an
    overflow allocation. Matching the payload on release calls FREE_OVERFLOW.
    Otherwise 0x12340000 is a nonzero payload distinct from the stack block.
    """
    put(data, memory, '6I', table, 0, stack_block, 0 if overflow else 1024, 0,
        stack_block if overflow else 0x12340000)
    # Slots 4 and 5 allocate and release blocks. Slots 9 and 10 handle overflow.
    put(data, table + 16, '2I', ALLOCATE, RELEASE)
    put(data, table + 36, '2I', OVERFLOW, FREE_OVERFLOW)


def initial(seed, overflow):
    """Build the initial heap with broad-phase types selected by seed.

    The world holds the broad phase at +0xc4, the filter owner at +0xd0 (with
    the filter interface at +8) and a capacity of 16 eight-byte pairs at +0x234.
    """
    data = bytearray(b'\xcd' * 65536)
    put(data, WORLD + 0xc4, 'I', BROAD)
    put(data, WORLD + 0xd0, 'I', FILTER_OWNER)
    put(data, WORLD + 0x234, 'I', 16)
    put(data, OBJECT, 'I', OBJECT_TABLE)
    # Volume slots 6 through 9 report bounds and overlap changes.
    put(data, OBJECT_TABLE + 24, '4I', BOX, ADD, REMOVE, CHANGED)
    put(data, BROAD, 'I', BROAD_TABLE)
    # The broad phase queries overlaps through slot 9.
    put(data, BROAD_TABLE + 36, 'I', QUERY)
    put(data, FILTER_OWNER + 8, 'I', FILTER_TABLE)
    put(data, FILTER_TABLE, 'I', ACCEPT)
    setup_pair_allocator(data, MEMORY, MEMORY_TABLE, STACK_BLOCK, overflow)
    # The volume's collidable starts at +12. Within each collidable the
    # broad-phase handle starts at +16, its kind is at +24 (2 marks a volume)
    # and its owner pointer is at +32.
    put(data, OBJECT + 12 + 24, 'I', 0)
    put(data, OBJECT + 12 + 32, 'I', OBJECT)
    for index, (other, listener) in enumerate(zip(OTHERS, LISTENERS)):
        put(data, other + 24, 'I', [0, 2, 7][(seed + index) % 3])
        put(data, other + 32, 'I', listener)
        put(data, listener, 'I', OBJECT_TABLE)
    return bytes(data)


class WorldCall:
    """Set up the world tests' emulated memory, stack and callback returns."""

    def load_world(self, data, allocator, memory):
        uc = self.uc
        uc.mem_write(HEAP, data)
        uc.mem_write(STOP, b'\xc3' * 4096)
        self.put(allocator, 'I', memory)

    def words(self, at, count=1):
        return words(self.uc, at, count)

    def put(self, at, fmt, *values):
        self.uc.mem_write(at, struct.pack('<' + fmt, *values))

    def done(self, sp, cleanup, result=0xabcdef01):
        """Return from a callback with result in EAX and pop cleanup bytes of arguments.

        Overwrite ECX and EDX so the caller cannot rely on their previous values.
        """
        for reg, value in [(r.UC_X86_REG_EAX, result), (r.UC_X86_REG_ECX, 0xdead1234),
                           (r.UC_X86_REG_EDX, 0xbeef5678)]:
            self.uc.reg_write(reg, value)
        self.uc.reg_write(r.UC_X86_REG_EIP, self.words(sp)[0])
        self.uc.reg_write(r.UC_X86_REG_ESP, sp + 4 + cleanup)

    def pair_allocator(self, pc, sp, stack_block, *, sizes, spacing):
        """Handle array growth and scratch stack overflow for broad-phase pairs."""
        if pc == ALLOCATE:
            size, tag = self.words(sp + 4, 2)
            assert size in sizes
            block = self.allocate_array(size, tag, spacing)
            self.done(sp, 8, block)
        elif pc == RELEASE:
            self.release_array(sp)
        elif pc == OVERFLOW:
            assert self.overflow and self.words(sp + 4)[0] == 128
            self.events.append(('overflow', stack_block, 128))
            self.done(sp, 4, stack_block)
        else:
            assert pc == FREE_OVERFLOW and self.overflow
            assert self.words(sp + 4, 2) == (stack_block, 128)
            self.events.append(('free_overflow', stack_block, 128))
            self.done(sp, 8)

    def allocate_array(self, size, tag, spacing):
        """Record an array allocation and leave spacing bytes before the next block."""
        assert tag == ARRAY_BLOCK_TAG
        block = self.next_block
        self.next_block += spacing
        self.live[block] = size
        self.events.append(('allocate', block, size, tag))
        return block

    def release_array(self, sp):
        """Verify that the allocator receives a live block with its original size."""
        block, size, tag = self.words(sp + 4, 3)
        assert tag == ARRAY_BLOCK_TAG and self.live.pop(block) == size
        self.events.append(('release', block, size, tag))
        self.done(sp, 12)

    def prepare_call(self, receiver, *args):
        """Set the stack and registers for tests that start the call themselves.

        Return the initial ESP and the values that the call must preserve.
        """
        self.uc.mem_write(STACK, b'\xcc' * 65536)
        sp, _ = prepare_call(self.uc, receiver, args, self.precision, stack_offset=self.seed % 4 * 4,
                             registers=WORLD_REGISTERS)
        return sp, SAVED_VALUES

    def run_world(self, receiver, *args, instruction_budget=150000, entry=None,
                  registers=WORLD_REGISTERS, cleanup=None):
        """Check the world call's stack, saved registers and exception chain.

        entry replaces self.entry. Pass registers and cleanup for a function that
        takes an argument in another register or leaves its arguments on the stack.
        """
        uc = self.uc
        uc.mem_write(STACK, b'\xcc' * 65536)
        hook = uc.hook_add(UC_HOOK_CODE, self.hook)
        try:
            run_call(uc, entry or self.entry, args, this=receiver, precision=self.precision,
                     instruction_budget=instruction_budget, stack_offset=self.seed % 4 * 4,
                     registers=registers, cleanup=cleanup, exception_chain=0x12345678)
        finally:
            uc.hook_del(hook)
        assert uc.reg_read(r.UC_X86_REG_FPCW) == self.precision
        assert uc.reg_read(r.UC_X86_REG_MXCSR) == 0x1f80


class Run(WorldCall):
    def __init__(self, uc, entry, allocator, helpers, seed, overflow, mutate, precision):
        self.uc, self.entry, self.helpers = uc, entry, helpers
        self.seed, self.overflow, self.mutate, self.precision = seed, overflow, mutate, precision
        self.events, self.calls, self.live = [], {name: 0 for name in helpers.values()}, {}
        self.next_block, self.filters, self.pairs = HEAP + 0x6000, 0, None
        self.count = [-2, 0, 1, 2, 3, 5, 7, 9][seed % 8]
        self.notify = [0, 1, 0x80, 0xff][seed % 4]
        self.load_world(initial(seed, overflow), allocator, MEMORY)

    def write_bounds(self, sp, receiver):
        assert receiver == OBJECT
        box = self.words(sp + 4)[0]
        # The query must receive both four-float bounds bit for bit,
        # including signed zeros, infinities and the NaN payload.
        bits = [0x3f800000, 0xbf800000, 0, 0x80000000,
                0x7f800000, 0xff800000, 0x7fc12345, self.seed]
        self.put(box, '8I', *bits)
        self.events.append(('box', tuple(bits)))
        self.done(sp, 4)

    def query_overlaps(self, sp, receiver):
        assert receiver == BROAD
        box, self.pairs = self.words(sp + 4, 2)
        assert tuple(self.words(box, 8)) == self.events[-1][1]
        data, count, flags, block, capacity = self.words(self.pairs, 5)
        # The high bit marks borrowed storage. The low bits hold the capacity in pairs.
        assert (data, count, flags, block, capacity) == (STACK_BLOCK, 0, 0x80000010, STACK_BLOCK, 16)
        self.put(self.pairs + 4, 'i', self.count)
        for index in range(max(0, self.count)):
            other = OBJECT + 12 if (index + self.seed) % 5 == 0 else OTHERS[(index + self.seed) % 12]
            self.put(data + index * 8, '2I', 0x12340000 + index, other + 16)
        self.events.append(('query', self.count))
        self.done(sp, 8)

    def filter_pair(self, uc, sp, receiver):
        assert receiver == FILTER_OWNER + 8
        result, own, other = self.words(sp + 4, 3)
        assert own == OBJECT + 12 and other in OTHERS
        accepted = [0, 1, 0x80, 0xff][(self.seed + self.filters) % 4]
        self.events.append(('filter', own, other, accepted))
        self.put(result, 'B', accepted)
        self.filters += 1
        if self.mutate:
            data, count = self.words(self.pairs, 2)
            if self.mutate == 'relocate' and self.filters == 1:
                replacement = HEAP + 0x4500
                uc.mem_write(replacement, bytes(uc.mem_read(data, 128)))
                self.put(self.pairs, 'I', replacement)
                data = replacement
            # Rewrite every pair, including the one being filtered. The
            # caller reads its handle again when appending the candidate.
            for index in range(count):
                self.put(data + index * 8 + 4, 'I', OTHERS[11] + 16)
            if self.filters == 1 and count > 3:
                self.put(self.pairs + 4, 'I', 3)
        self.done(sp, 12, result)

    def notify_pair(self, uc, pc, sp, receiver):
        other = self.words(sp + 4)[0]
        assert receiver == OBJECT or receiver in LISTENERS
        assert other in OTHERS or other == OBJECT + 12
        flag = uc.mem_read(sp + 8, 1)[0] if pc == ADD else None
        if pc == ADD:
            assert flag == 1
        self.events.append(('add' if pc == ADD else 'remove', receiver, other, flag))
        if self.mutate and receiver == OBJECT:
            # Only kind 2 receives a matching callback on the other volume.
            # Change the kind before the caller decides whether to send it.
            self.put(other + 24, 'I', 0 if self.words(other + 24)[0] == 2 else 2)
            self.put(other + 32, 'I', LISTENERS[11])
        self.done(sp, 8 if pc == ADD else 4)

    def hook(self, uc, pc, size, unused):
        """Count calls to the image's array helpers and simulate the virtual calls at STOP + 16*i."""
        if pc in self.helpers:
            self.calls[self.helpers[pc]] += 1
        if pc not in CALLBACKS:
            return
        sp, receiver = uc.reg_read(r.UC_X86_REG_ESP), uc.reg_read(r.UC_X86_REG_ECX)
        if pc == BOX:
            self.write_bounds(sp, receiver)
        elif pc == QUERY:
            self.query_overlaps(sp, receiver)
        elif pc == ACCEPT:
            self.filter_pair(uc, sp, receiver)
        elif pc in (ADD, REMOVE):
            self.notify_pair(uc, pc, sp, receiver)
        elif pc == CHANGED:
            assert receiver == OBJECT and self.notify
            self.events.append(('changed',))
            self.done(sp, 0)
        else:
            assert receiver == MEMORY
            # Candidate arrays double from one four-byte pointer.
            self.pair_allocator(pc, sp, STACK_BLOCK, sizes=(4, 8, 16, 32, 64), spacing=128)

    def run(self):
        """Run one refilter call and return the heap, callback events and helper call counts."""
        self.run_world(WORLD, OBJECT, self.notify)
        assert self.words(MEMORY + 8, 2) == (STACK_BLOCK, 0 if self.overflow else 1024)
        assert not self.live
        assert self.calls['construct'] == self.calls['destroy'] == 1
        assert sum(event[0] == 'changed' for event in self.events) == bool(self.notify)
        return bytes(self.uc.mem_read(HEAP, 65536)), tuple(self.events), tuple(self.calls.items())


@pytest.mark.parametrize('precision', X87_PRECISIONS)
@pytest.mark.parametrize('overflow,mutate', [(False, False), (True, False), (False, True),
    (True, True), (False, 'relocate'), (True, 'relocate')])
def test_overlap_updates(solver_images, precision, overflow, mutate):
    retail, compiled, mapping = solver_images
    entries = [0x30dce0, symbol(mapping, 'c_physlib_volume_refilter::physlib_world_refilter_volume_overlaps')]
    allocators = [0x480118, symbol(mapping, 'g_physlib_memory_allocator')]
    names = {0x30d870: 'construct', 0x30d900: 'destroy', 0x2d91d0: 'grow', 0x2d8db0: 'copy'}
    compiled_helpers = {symbol(mapping, name): label for name, label in [
        ('s_physlib_stack_pair_array::s_physlib_stack_pair_array', 'construct'), ('s_physlib_stack_pair_array::~s_physlib_stack_pair_array', 'destroy'),
        ('physlib_array_double_capacity', 'grow'), ('physlib_memory_copy_bytes', 'copy')]}
    for seed in range(128):
        results = [Run(machine, entry, allocator, helper, seed, overflow, mutate, precision).run()
                   for machine, entry, allocator, helper in zip((retail, compiled), entries, allocators, (names, compiled_helpers))]
        assert results[0] == results[1], (seed, overflow, mutate, precision)
