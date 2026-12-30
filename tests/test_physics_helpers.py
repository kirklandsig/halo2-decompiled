"""Compare the physics library's math, pair handling and storage routines in the retail XBE and the rebuilt executable.

Run with pytest tests/test_physics_helpers.py. Supply Unicorn, the retail XBE
and a full check's build/halo2.exe, build/halo2.map and build/report.json.

Unicorn runs each image's code with the same inputs. Mock allocator, filter
and listener calls record their arguments so the tests can compare the calls
as well as the resulting memory and return values.

Start with compare to see what must agree. Machine.run sets up each call
and uses run_call to check the stack pointer and callee-saved registers.
For inputs, see test_physics_math, test_pair_processing, test_storage_and_tables
and test_embedded_handler_contract. The last test calls Machine.run directly.
"""
import json
import math
import random
import struct
from pathlib import Path

import pytest

unicorn = pytest.importorskip("unicorn", reason="optional x86 differential checks")
from unicorn import x86_const as reg

from test_constraint_families import put, words
from test_solver_rows import HEAP, STACK, STOP, X87_PRECISIONS, machine as load_image, run_call
from linkmap import LinkMap
from pe import Pe
from xbe import Xbe, retail_xbe_path

ROOT = Path(__file__).resolve().parents[1]
# Fixed addresses in the emulated process let both images use identical pointers.
# STOP is the return destination. MOCK holds the callback stubs.
MOCK = STOP + 0x1000
OBJECT, INPUT, OUTPUT = HEAP + 0x1000, HEAP + 0x2000, HEAP + 0x2400
ADDED, REMOVED, NODES = HEAP + 0x2800, HEAP + 0x3000, HEAP + 0x4000
HANDLERS, FILTER, ALLOCATOR, BLOCK = HEAP + 0x5000, HEAP + 0x5500, HEAP + 0x5600, HEAP + 0x8000
ALLOC, FREE, ACCEPT, ADD, REMOVE, FLOAT_RETURN = [MOCK + x for x in (0, 0x10, 0x20, 0x30, 0x40, 0x100)]
NOTIFY_ADD, NOTIFY_REMOVE = MOCK + 0x50, MOCK + 0x60
NOTIFIERS, NOTIFY_TABLE = HEAP + 0x6500, HEAP + 0xf300
ADD_TABLE, ALLOC_TABLE, FILTER_TABLE = HEAP + 0xf000, HEAP + 0xf100, HEAP + 0xf200

# DELETE runs the deleting destructor. DESTROY only runs the destructor.
VOLUME_PAIR_ADDED = 0x315e70
VOLUME_PAIR_REMOVED = 0x315ef0
ROTATION_FROM_QUATERNION = 0x372500
APPROXIMATE_ATAN2 = 0x3725e0
DESTROY_POINTER_SERVICE = 0x372680
CREATE_POINTER_SERVICE = 0x3726f0
DELETE_POINTER_SERVICE = 0x372730
DESTROY_RECORD_BUFFER = 0x372760
CREATE_RECORD_SERVICE = 0x372790
DELETE_RECORD_SERVICE = 0x3727d0
DESTROY_RECORD_SERVICE = 0x372800
DESTROY_DISPATCH_TABLE = 0x3728b0
DISPATCH_PAIR_CHANGES = 0x3728c0
CREATE_DISPATCH_TABLE = 0x372a40
SORT_PAIR_RANGE = 0x372a80
PREPARE_PAIR_LIST = 0x372b50

MATH_TARGETS = (ROTATION_FROM_QUATERNION, APPROXIMATE_ATAN2)
PAIR_TARGETS = (SORT_PAIR_RANGE, PREPARE_PAIR_LIST, DISPATCH_PAIR_CHANGES)
STORAGE_TARGETS = (
    DESTROY_POINTER_SERVICE, CREATE_POINTER_SERVICE, DELETE_POINTER_SERVICE, DESTROY_RECORD_BUFFER,
    CREATE_RECORD_SERVICE, DELETE_RECORD_SERVICE, DESTROY_RECORD_SERVICE,
    DESTROY_DISPATCH_TABLE, CREATE_DISPATCH_TABLE,
)
TARGETS = (VOLUME_PAIR_ADDED, VOLUME_PAIR_REMOVED, *MATH_TARGETS, *STORAGE_TARGETS, *PAIR_TARGETS)
RETAIL_TABLES = {"pointer": 0x43e528, "records": 0x43e52c, "reference": 0x452c30,
                 "handler": 0x43e534, "handler_base": 0x41387c, "volume_notifier": 0x413888}
CLASSES = {"pointer": "c_physlib_pointer_array_service", "records": "c_physlib_text_record_service",
           "reference": "c_physlib_referenced_object", "handler": "s_physlib_null_pair_listener",
           "handler_base": "c_physlib_broadphase_pair_listener", "volume_notifier": "c_physlib_volume_pair_notifier"}


def fresh_heap():
    """Build a heap with the mock allocator, filter and pair listeners installed."""
    memory = bytearray(b"\xcd" * 0x10000)
    put(memory, ALLOCATOR, "I", ALLOC_TABLE)
    # Allocator slots 4 and 5 allocate and release blocks.
    put(memory, ALLOC_TABLE, "6I", 0, 0, 0, 0, ALLOC, FREE)
    put(memory, FILTER, "I", FILTER_TABLE)
    put(memory, FILTER_TABLE, "I", ACCEPT)
    put(memory, ADD_TABLE, "3I", 0, ADD, REMOVE)
    # Volume slots 7 and 8 receive overlap additions and removals.
    put(memory, NOTIFY_TABLE, "9I", *([0] * 7 + [NOTIFY_ADD, NOTIFY_REMOVE]))
    for i in range(24):
        put(memory, NOTIFIERS + i * 16, "I", NOTIFY_TABLE)
    for i in range(64):
        put(memory, HANDLERS + i * 16, "I", ADD_TABLE)
        put(memory, OBJECT + i * 4, "I", HANDLERS + i * 16)
    return memory


class Machine:
    """Run one image in 32-bit x86 emulation.

    entries maps retail function addresses to entry points in this image.
    tables maps listener and storage class keys to this image's vtables.
    allocator is the address of the image's global allocator pointer.
    """

    def __init__(self, image, entries, tables, allocator):
        self.entries, self.tables = entries, tables
        self.uc = load_image(image)
        self.uc.mem_map(MOCK, 0x2000)
        self.uc.mem_write(allocator, struct.pack("<I", ALLOCATOR))
        # Each mock executes RET imm16 (0xc2). The immediate is the number of argument bytes to pop.
        for address, cleanup in [(ALLOC, 8), (FREE, 12), (ACCEPT, 12), (ADD, 4), (REMOVE, 4),
                                 (NOTIFY_ADD, 8), (NOTIFY_REMOVE, 4)]:
            self.uc.mem_write(address, b"\xc2" + struct.pack("<H", cleanup))
        # FSTP stores the x87 return value as a float at OUTPUT. The following JMP
        # is relative to the end of the two instructions, 11 bytes after FLOAT_RETURN.
        self.uc.mem_write(FLOAT_RETURN, b"\xd9\x1d" + struct.pack("<I", OUTPUT) +
                          b"\xe9" + struct.pack("<i", STOP - FLOAT_RETURN - 11))
        self.uc.hook_add(unicorn.UC_HOOK_CODE, self.callback)

    def callback(self, machine, address, size, unused):
        """Handle a mock call before its RET executes. Unicorn invokes this hook at every instruction.

        ECX holds this. The stack starts with the return address followed by the arguments.
        Record the call, supply its result and overwrite the caller-saved registers.
        """
        if address not in (ALLOC, FREE, ACCEPT, ADD, REMOVE, NOTIFY_ADD, NOTIFY_REMOVE):
            return
        sp = machine.reg_read(reg.UC_X86_REG_ESP)
        this = machine.reg_read(reg.UC_X86_REG_ECX)
        result = 0xbad0cafe
        if address == ALLOC:
            assert this == ALLOCATOR
            length, tag = words(machine, sp + 4, 2)
            self.events.append(("allocate", length, tag))
            result = BLOCK
        elif address == FREE:
            assert this == ALLOCATOR
            self.events.append(("release", *words(machine, sp + 4, 3)))
        elif address == ACCEPT:
            assert this == FILTER
            # accept returns a one-bool record through a hidden result pointer.
            # Each collidable holds an endpoint at +0x10, so its sort key
            # and kind are at +0x14 and +0x18 relative to the collidable.
            result, first, second = words(machine, sp + 4, 3)
            allowed = False
            if first and second:
                first_key, second_key = words(machine, first + 0x14, 1)[0], words(machine, second + 0x14, 1)[0]
                # Vary acceptance reproducibly. On every third seed, change an accepted
                # endpoint's kind to check that dispatch looks it up after filtering.
                allowed = ((first_key ^ second_key ^ self.seed) & 3) != 0
                if allowed and self.seed % 3 == 0:
                    kind = words(machine, first + 0x18, 1)[0]
                    machine.mem_write(first + 0x18, struct.pack("<I", (kind + 1) & 7))
            self.events.append(("accept", first, second, allowed))
            machine.mem_write(result, bytes([allowed]))
        elif address in (NOTIFY_ADD, NOTIFY_REMOVE):
            other = words(machine, sp + 4, 1)[0]
            assert NOTIFIERS <= this < NOTIFIERS + 24 * 16 and (this - NOTIFIERS) % 16 == 0
            if address == NOTIFY_ADD:
                flag = words(machine, sp + 8, 1)[0] & 0xff
                self.events.append(("notify_add", this, other, flag))
            else:
                self.events.append(("notify_remove", this, other))
        else:
            pair = words(machine, sp + 4, 1)[0]
            first, second = words(machine, pair, 2)
            first_kind, second_kind = words(machine, first + 8, 1)[0], words(machine, second + 8, 1)[0]
            slot = first_kind * 8 + second_kind
            assert this == HANDLERS + slot * 16
            self.events.append(("add" if address == ADD else "remove",
                                slot, pair, first, second))
        machine.reg_write(reg.UC_X86_REG_EAX, result)
        machine.reg_write(reg.UC_X86_REG_ECX, 0xfeed1234)
        machine.reg_write(reg.UC_X86_REG_EDX, 0xface5678)

    def run(self, entry, memory, args=(), this=OBJECT, cleanup=0, precision=0x37f,
            seed=0, capture_float=False):
        """Call entry with the supplied heap, 32-bit stack arguments and ECX value.

        cleanup counts argument bytes the callee must pop. precision sets the x87
        control word. The seed varies stack alignment and filter behavior.
        Return the final heap, callback events and EAX. With capture_float,
        the heap also holds the floating-point return value at OUTPUT.
        """
        self.events, self.seed = [], seed
        self.uc.mem_write(HEAP, bytes(memory))
        self.uc.mem_write(STACK, b"\xcc" * 0x10000)
        # Distinct values detect swaps between callee-saved registers.
        registers = {
            reg.UC_X86_REG_EBX: 0x12345678, reg.UC_X86_REG_ESI: 0x23456789,
            reg.UC_X86_REG_EDI: 0x3456789a, reg.UC_X86_REG_EBP: 0x456789ab,
            reg.UC_X86_REG_EAX: 0, reg.UC_X86_REG_EDX: 0,
        }
        run_call(self.uc, entry, args, this=this, precision=precision, instruction_budget=200000,
                 registers=registers, cleanup=cleanup, stack_offset=(seed & 3) * 4,
                 return_address=FLOAT_RETURN if capture_float else STOP)
        return (bytearray(self.uc.mem_read(HEAP, len(memory))), tuple(self.events),
                self.uc.reg_read(reg.UC_X86_REG_EAX))

    def normalize(self, memory, fields):
        """Verify each (address, kind) vtable pointer, zero it in memory and return the heap as bytes.

        The two images place the same vtables at different addresses.
        """
        for address, kind in fields:
            pointer = struct.unpack_from("<I", memory, address - HEAP)[0]
            assert pointer == self.tables[kind], (kind, hex(pointer), hex(self.tables[kind]))
            put(memory, address, "I", 0)
        return bytes(memory)


@pytest.fixture(scope="module")
def machines():
    """Return the retail and rebuilt machines, using the check report and linker map to pair their functions."""
    path = Path(retail_xbe_path())
    if not path.exists() or not (ROOT / "build/halo2.exe").exists():
        pytest.skip("retail XBE and full build required")
    report = json.loads((ROOT / "build/report.json").read_text())
    mapping = LinkMap.read(ROOT / "build/halo2.map")
    entries = {}
    for va in TARGETS:
        name = report.get(f"{va:08x}", {}).get("name", "")
        # An implicit copy constructor can share the requested constructor's plain name.
        candidates = [s for s in mapping.find(name) if "ABV0@@Z" not in s.name] if name else []
        if not candidates:
            pytest.skip("full build does not contain the physics support batch")
        assert len(candidates) == 1
        entries[va] = candidates[0].va
    tables = {}
    for kind, name in CLASSES.items():
        # MSVC prefixes a class's decorated vtable symbol with ??_7.
        matches = {s.va for s in mapping.symbols if s.name.startswith("??_7" + name + "@@")}
        assert len(matches) == 1, (kind, matches)
        tables[kind] = matches.pop()
    allocator = mapping.find("g_physlib_memory_allocator")
    assert len(allocator) == 1
    # 0x480118 is the retail address of g_physlib_memory_allocator.
    retail = Machine(Xbe(path), {v: v for v in TARGETS}, RETAIL_TABLES, 0x480118)
    compiled = Machine(Pe(ROOT / "build/halo2.exe"), entries, tables, allocator[0].va)
    # Slot 0 in each service vtable holds its deleting destructor.
    # Slots 1 and 2 in the volume pair notifier's vtable handle pair additions and removals.
    for machine in [retail, compiled]:
        for kind, va in [("pointer", DELETE_POINTER_SERVICE), ("records", DELETE_RECORD_SERVICE)]:
            assert words(machine.uc, machine.tables[kind], 1)[0] == machine.entries[va]
        assert words(machine.uc, machine.tables["volume_notifier"] + 4, 2) == (
            machine.entries[VOLUME_PAIR_ADDED], machine.entries[VOLUME_PAIR_REMOVED])
    return retail, compiled


def compare(machines, va, memory, args=(), cleanup=0, precision=0x37f, seed=0,
            fields=(), return_value=False, capture_float=False):
    """Run the function at retail address va in both images with copies of the same heap.

    Compare callback events and heap bytes after checking the vtable fields.
    return_value includes EAX in the comparison. capture_float stores the x87
    result in the heap for a byte-for-byte comparison.
    """
    results = []
    for machine in machines:
        initial = bytearray(memory)
        if va in (DESTROY_POINTER_SERVICE, DELETE_POINTER_SERVICE):
            put(initial, OBJECT, "I", machine.tables["pointer"])
        elif va in (DESTROY_RECORD_SERVICE, DELETE_RECORD_SERVICE):
            put(initial, OBJECT, "I", machine.tables["records"])
        elif va == DESTROY_DISPATCH_TABLE:
            put(initial, OBJECT + 0x100, "I", machine.tables["handler"])
        result, events, eax = machine.run(machine.entries[va], initial, args, cleanup=cleanup,
                                          precision=precision, seed=seed, capture_float=capture_float)
        results.append((machine.normalize(result, fields), events, eax if return_value else None))
    assert results[0] == results[1], (hex(va), seed, precision)


# Quaternion-to-matrix conversion and approximate atan2, with x87 precision
# set to 24, 53 and 64 significand bits respectively.
@pytest.mark.parametrize("va", MATH_TARGETS)
@pytest.mark.parametrize("precision", X87_PRECISIONS)
def test_physics_math(machines, va, precision):
    edges = [0.0, -0.0, 1.0, -1.0, 1e-20, -1e-20, 1e10, -1e10, math.inf, -math.inf, math.nan]
    for seed in range(128):
        rng = random.Random(seed)
        memory = fresh_heap()
        if va == ROTATION_FROM_QUATERNION:
            # The quaternion occupies separate storage or overlaps the first or second matrix column.
            source = [INPUT, OBJECT, OBJECT + 16][seed % 3]
            values = [rng.uniform(-2, 2) for _ in range(4)]
            if seed < len(edges):
                values[seed % 4] = edges[seed]
            put(memory, source, "4f", *values)
            compare(machines, va, memory, (source,), 4, precision, seed)
        else:
            values = (edges[seed % len(edges)], edges[(seed // len(edges)) % len(edges)]) if seed < 121 else (
                rng.uniform(-100, 100), rng.uniform(-100, 100))
            args = struct.unpack("<II", struct.pack("<ff", *values))
            compare(machines, va, memory, args, precision=precision, seed=seed, capture_float=True)


def pair_case(seed):
    """Return the seeded generator, a heap with 24 endpoints and up to 24 pairs.

    Each endpoint is represented by (unsigned sort key, address). Choosing
    with replacement permits repeated pairs and pairs with identical endpoints.
    """
    rng = random.Random(seed)
    memory = fresh_heap()
    handles = []
    for i in range(24):
        # Each collidable starts 64 bytes after the last. Relative to
        # its endpoint at +16, the key is at +4, kind at +8 and owner at +16.
        handle = NODES + i * 64 + 16
        key = rng.choice([0, 1, 2, 7, 0x7fffffff, 0x80000000, 0xffffffff])
        put(memory, handle, "3I", 0, key, rng.randrange(8))
        put(memory, handle + 16, "I", NOTIFIERS + i * 16)
        handles.append((key, handle))
    pairs = []
    for i in range(seed % 25):
        a, b = rng.choice(handles), rng.choice(handles)
        pairs.append((a, b))
    return rng, memory, pairs


def write_pairs(memory, address, pairs):
    """Store the endpoint pointers of each pair in order."""
    for i, ((_, first), (_, second)) in enumerate(pairs):
        put(memory, address + i * 8, "2I", first, second)


@pytest.mark.parametrize("va", PAIR_TARGETS)
def test_pair_processing(machines, va):
    """Compare whole-list preparation, inclusive range sorting and dispatch of pair changes."""
    for seed in range(192):
        rng, memory, pairs = pair_case(seed)
        if va == PREPARE_PAIR_LIST:
            write_pairs(memory, ADDED, pairs)
            count = len(pairs) if seed % 31 else -1
            compare(machines, va, memory, (ADDED, count & 0xffffffff), seed=seed)
        elif va == SORT_PAIR_RANGE:
            if not pairs:
                pairs = [((0, NODES + 16), (0, NODES + 16))]
            write_pairs(memory, ADDED, pairs)
            low = rng.randrange(len(pairs))
            high = rng.randrange(low, len(pairs))
            compare(machines, va, memory, (ADDED, low, high, 0), seed=seed)
        else:
            # When both lists have entries, dispatch expects the smaller key first in each pair
            # and both lists sorted by key pairs.
            # Sample the lists independently so a pair can appear in both and cancel out.
            pairs = [(a, b) if a[0] <= b[0] else (b, a) for a, b in pairs]
            added = sorted([p for p in pairs if rng.randrange(3)], key=lambda p: (p[0][0], p[1][0]))
            removed = sorted([p for p in pairs if rng.randrange(3)], key=lambda p: (p[0][0], p[1][0]))
            write_pairs(memory, ADDED, added)
            write_pairs(memory, REMOVED, removed)
            compare(machines, va, memory, (ADDED if added else 0, len(added),
                    REMOVED if removed else 0, len(removed), FILTER if added else 0), 20, seed=seed)


@pytest.mark.parametrize("va", STORAGE_TARGETS)
def test_storage_and_tables(machines, va):
    """Compare service factories, ordinary and deleting destructors, and listener table setup and teardown.

    The pointer and text services occupy 0x14 and 0x18 bytes respectively.
    Their headers store the 16-bit block size and reference count at OBJECT + 4 and +6.
    The listener table's embedded listener follows 64 four-byte pointers at offset 0x100.
    """
    for seed in range(64):
        memory = fresh_heap()
        count, capacity = seed % 7, seed % 7 + seed % 3
        # A set high bit marks storage the array must leave allocated.
        flags = capacity | (0x80000000 if seed & 1 else 0)
        fields, args, cleanup, returns = [], (), 0, False
        if va in (CREATE_POINTER_SERVICE, CREATE_RECORD_SERVICE):
            fields = [(BLOCK, "pointer" if va == CREATE_POINTER_SERVICE else "records")]
            returns = True
        elif va in (DESTROY_POINTER_SERVICE, DELETE_POINTER_SERVICE):
            put(memory, OBJECT + 4, "HH3I", 0x14, 1, INPUT, count, flags)
            fields = [(OBJECT, "reference")]
            if va == DELETE_POINTER_SERVICE:
                args, cleanup, returns = (seed & 3,), 4, True
        elif va == DESTROY_RECORD_BUFFER:
            put(memory, OBJECT, "3I", INPUT, count, flags)
        elif va in (DESTROY_RECORD_SERVICE, DELETE_RECORD_SERVICE):
            put(memory, OBJECT + 4, "HHI3I", 0x18, 1, 0, INPUT, count, flags)
            # Distribute the records across three shared strings. Each text pointer follows
            # a 12-byte header whose reference count stores the number of live references minus one.
            uses = [0] * 3
            for i in range(count):
                uses[i % 3] += 1
                put(memory, INPUT + i * 12, "3I", NODES + (i % 3) * 128 + 12, 0, 0)
            for i, use_count in enumerate(uses):
                length = 10 + i  # Bytes before the string terminator.
                put(memory, NODES + i * 128, "3I", 0, length, max(0, use_count - 1) + seed % 3)
            fields = [(OBJECT, "reference")]
            if va == DELETE_RECORD_SERVICE:
                args, cleanup, returns = (seed & 3,), 4, True
        else:
            fields = [(OBJECT + 0x100, "handler" if va == CREATE_DISPATCH_TABLE else "handler_base")]
        compare(machines, va, memory, args, cleanup, seed=seed, fields=fields, return_value=returns)


@pytest.mark.parametrize("slot", [0, 1, 2])
@pytest.mark.parametrize("kind", ["handler", "volume_notifier"])
def test_embedded_handler_contract(machines, slot, kind):
    for seed in range(64):
        results = []
        for machine in machines:
            memory = fresh_heap()
            # Give each listener its own allocation so slot 0 can request deletion.
            # Slots 1 and 2 report additions and removals. Endpoint type 2 denotes a query volume.
            put(memory, INPUT, "I", machine.tables[kind])
            first, second = NODES + 16, NODES + 80
            put(memory, first, "3I", 0, 1, 2 if seed & 1 else 0)
            put(memory, second, "3I", 0, 2, 2 if seed & 2 else 0)
            put(memory, first + 16, "I", NOTIFIERS)
            put(memory, second + 16, "I", NOTIFIERS + 16)
            put(memory, ADDED, "2I", first, second)
            entry = words(machine.uc, machine.tables[kind] + slot * 4, 1)[0]
            args = (seed & 3,) if slot == 0 else (ADDED,)
            output, events, eax = machine.run(entry, memory, args, this=INPUT, cleanup=4, seed=seed)
            final_kind = "handler_base" if slot == 0 else kind
            results.append((machine.normalize(output, [(INPUT, final_kind)]), events, eax if slot == 0 else None))
        assert results[0] == results[1], (kind, slot, seed)
