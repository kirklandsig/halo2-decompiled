// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_22C0A0.CPP: the fixed buffer allocator Havok's memory uses
   (vtable 0x4576a4; unknown_146a20.h): allocations grow up from the buffer's
   start and their table (an offset and a size each) down from its end */

#include <string.h>
#include "unknown_11c920.h"
#include "unknown_146a20.h"

struct s_fixed_memory_entry
{
	long offset;
	long size;
};

/* places an allocation at the offset (rounded up to 16 bytes for an
   alignment above 1) when it ends within the limit, and fills its entry */
// @retail 0x22c330
void *c_havok_fixed_memory::function_22c330(long alignment, long limit,
	long size, long offset, s_fixed_memory_entry *entry)
{
	void *result = NULL;
	if (limit >= offset)
	{
		switch (alignment)
		{
		case 1:
			if (limit >= size + offset)
			{
				entry->offset = offset;
				entry->size = size;
				result = (byte *)m_buffer + offset;
			}
			break;
		case 2:
		case 4:
		case 8:
		case 16:
		{
			long aligned_offset = (offset + 15) & ~15;
			if (limit >= aligned_offset + size)
			{
				entry->offset = aligned_offset;
				entry->size = size;
				result = (byte *)m_buffer + aligned_offset;
			}
			break;
		}
		default:
			__assume(0);
		}
	}
	return result;
}

// @retail 0x22c0a0
void *c_havok_fixed_memory::allocate(long size, long memory_class)
{
	return allocate_aligned(1, size, memory_class);
}

// @retail 0x22c0c0
void c_havok_fixed_memory::deallocate(void *address)
{
	deallocate_aligned(address);
}

/* drops the allocation's entry from the table */
// @retail 0x22c280
void c_havok_fixed_memory::deallocate_aligned(void *address)
{
	for (long i = 0; i < m_count; i++)
	{
		if ((byte *)m_buffer + ((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-1 - i].offset == address)
		{
			for (long j = i; j < m_count - 1; j++)
			{
				((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-1 - j] = ((s_fixed_memory_entry *)((byte *)m_buffer + m_size))[-2 - j];
			}
			m_count--;
			return;
		}
	}
}

// @retail 0x22c300
void *c_havok_fixed_memory::allocate16(long size, long memory_class)
{
	return allocate_aligned(16, size, memory_class);
}

// @retail 0x22c320
void c_havok_fixed_memory::deallocate16(void *address, long size, long memory_class)
{
	deallocate_aligned(address);
}

/* what the fixed buffers report: the header's size, the bytes allocated and
   the allocations */
struct s_fixed_memory_statistics
{
	long header_size;
	long allocated_size;
	long unknown08;
	long allocation_count;
	long unknown10;
};

struct s_fixed_memory_statistics_16
{
	long header_size;
	long allocated_size;
	long allocation_count;
	long unknown0c;
};

// @retail 0x22cbd0
void fixed_memory_get_statistics(c_havok_fixed_memory *memory, s_fixed_memory_statistics *statistics)
{
	if (memory)
	{
		statistics->header_size = 0x30;
		statistics->allocation_count = memory->m_count;
		statistics->allocated_size = 0;
		for (long i = 0; i < memory->m_count; i++)
		{
			s_fixed_memory_entry *entries = (s_fixed_memory_entry *)((byte *)memory->m_buffer + memory->m_size);

			statistics->allocated_size += entries[-1 - i].size;
		}
		statistics->unknown10 = 0;
	}
	else
	{
		memset(statistics, 0, sizeof(*statistics));
	}
}

// @retail 0x22cc30
void fixed_memory_get_statistics_16(c_havok_fixed_memory *memory, s_fixed_memory_statistics_16 *statistics)
{
	if (memory)
	{
		statistics->header_size = 0x30;
		statistics->allocation_count = memory->m_count;
		statistics->allocated_size = 0;
		for (long i = 0; i < memory->m_count; i++)
		{
			s_fixed_memory_entry *entries = (s_fixed_memory_entry *)((byte *)memory->m_buffer + memory->m_size);

			statistics->allocated_size += entries[-1 - i].size;
		}
		statistics->allocation_count = memory->m_count;
		statistics->unknown0c = 0;
	}
	else
	{
		memset(statistics, 0, sizeof(*statistics));
	}
}


// score 125 (was 133, fast build on r848): the entry table addressed through one slot pointer gains only 3 (130);
// with used declared after offset and case 0 dropped it scores 118 but is 8 bytes short (retail
// keeps case 0, so the dropped case is wrong). Retail keeps m_size in edi and the result in its
// stack slot.
// b15C (11-17) walk against retail, fast build on r848: statements, branch senses, offsets and the 0x22c330 call match
// retail. Case 0 is dropped (the earlier 8-bytes-short variant was another form): retail's switch indexes its byte
// table with alignment from base 0x22c267 (movzx at 0x22c206), 16 entries for cases 1..16, and ours was 425 bytes with
// case 0, 424 without (133 -> 132); `offset` declared before `used` gives retail's xor esi/ebp order at 0x22c0db (->
// 125). Left: retail's tail (0x22c1eb..0x22c24e) is function_22c330 inlined, with `entry` read back on the failing path
// (0x22c228, 0x22c22c) while the loop keeps the call at 0x22c14e. Without the noinline both sites inline (488 bytes,
// 235); the tail calling it gives 215 (355 bytes), a written-out copy filling `entry` 182 (388), the hybrid 128 (416).
// Also differing: result is carried in eax here but retail stores it to [esp+0x10] right after the call (0x22c155);
// m_size sits in edi from 0x22c101. Tried, no gain: `long *field` at m_buffer + m_size - (i * 8 + 4) (retail's -4 base,
// 0x22c12c) with a `from[-1] = from[0]` shift (m_size - j * 8 then + m_buffer, 0x22c1a0) 122; do-while, guarded for,
// `i` outside, local copies of m_size/m_count, a found-local, all 24 declaration orders (125 best).
// F542: at +0x32 the table limit still goes in edi rather than ecx. A separate append result 138, same
// with a fixed destination 122, completing the gap record for append 143 (table or byte offset). Looking
// up the offset and size separately by byte displacement gives retail's cursor on size with offset at -4
// (124), also using displacements for the move and insertion 122, adding the completed record 140.
// Publishing the fields separately 150, with the byte scan 147, testing the return value directly 118
// (416 B). Separate append record with field stores 141, whole store 124 (436 B, restores the edx/ebp
// reloads on failure). Complete the record only after the result test 120, store offset and size directly
// 119 at 424 B. NOT kept: gain under 8 or wrong length. A shared byte limit or slot address gives 120
// with two lookups per move, 118 with the source only, 126 with separate records, 121 with direct stores.
// On separate records: gap record in the call block 124, common result test 184, publishing the gap
// result after insertion 180, breaking before insertion 167. Returning the accepted append pointer only on
// success restores the immediate spill and single return, but swaps the result and index slots (+0x15)
// and drops the failure loads (before insertion 134, after 138). Returning it after the append test 149,
// direct result on both branches 125, rejecting a full table first 143.
// A shared insertion helper 228-259 out of line, 175-212 inlined (the immediate result spill to [esp+10h]
// returns but the move loop survives on append). Moving from the old count 204, field stores 210,
// postincrement 204, shift before increment 218, only the gap insertion in the helper 124 or 125.
// NOT kept: one-caller helper and length. The scan and append still need the same result slot.
// Separate table byte count or last occupied end 125. Availability query 147 (edi for the size
// but frame 0x10), indexed slots 146, whole records or memcpy 143. Both sites calling 0x22c330
// 213 at 355 B. Table extent plus independent field lookups 118 at 424 B with either empty case.
// NOT kept: one-caller helper and gain under 8. A separate final entry 133, shared 148, publishing
// before the store 133, after with a boundary query 128. A local capacity flag 132, with the
// append pointer committed before the store 135. This gets the immediate spill at +0x10 and
// matches through +0x44 but adds setl and test. Comparing the named boundary without the flag
// 136 by assignment or subtraction, refreshing it 118, named request end 137, early
// rejection 151, separate tail 139, publishing last 130. Naming the allocation
// before the slot index 133, direct comparison 122, renaming the index alone 133.
// M3 lane 15 r227 (reduced-image screens with 0x22c330, 0x22c0a0 and 0x22c390, MATCH each run; control 125 at 424 B).
// Lead: retail's tail is 0x22c330 expanded while the loop keeps the call, the link-time inliner's site-frequency
// limit. The tail calling 0x22c330 with its noinline declaration kept 214 (355 B); with the declaration dropped both
// sites expand 235 (488 B), main's written-out tail then 222 (476 B); dropping it, the tail calling 0x22c330 and a
// folding `if (0 < m_count)` guard around the loop (`long i = 0;` ahead of it) keeps the loop call out of line and
// expands the tail: 112 at 424 B (aligned rows 43). On that, the record declared in the loop call's block and in the
// tail's block 124 at 424 B (aligned rows 36): the tail is then retail's instruction for instruction, the record's
// fields in EBP/EDX on success and read back from its cells on failure (only the tail's own block-local needed, 124).
// Left there: the loop's strength-reduced record pointer (retail's points at the size field, -4; ours at the offset
// field, -8; a size-field pointer spelling, per-use indexing and `&entries[-1 - i]` all give ours, 124), the size
// argument reloaded at the loop top in retail (ours loads it once above the guard's branch), and the insertion index
// in EAX (ours EDI). A forced-ranking search on that form (40 decisions) found no match, best 99 (the result in ECX).
// On the 112 form: the tail's copy field by field 136 (436 B); the loop record as `&items[-i - 1]` 172 (448 B); both
// 196. On the 124 form: the found record stored through the loop's record address 126; the offset update as
// `size + limit` 124; the guard as a braced `if (m_count > 0)` with the index declared in the `for` 133; the guard
// around a do-while 137 (428 B); `long i;` with the `for` initialising it 124. The guard and the moved declaration are
// match-only, so the body stays as it was; held as a lead.
// Round of 12-20, guard/accessor spellings of the +0x32 table limit, fast build, control 125 at 424 B (none gained):
// `used < m_size - m_count * 8 - 8` 125 (same code); limit hoisted to a named local before the guard 135;
// `used + m_count * 8 + 8 < m_size` 154 (408 B); `m_size - used > m_count * 8 + 8` 147; `used + m_count * 8 < m_size - 8` 142;
// limit as a pointer compare against `table - m_count - 1` 140; `used` read through `table[-m_count]` 139; the last
// record found through a named `start = m_size - m_count * 8` 137; an added `&& m_size > 0` 142 (436 B).
// F651: both placements through function_22c330 with ordinary inlining and byte-indexed records.
// Check capacity and scan together on the populated path 169, reserve the boundary once 151,
// one-based slots 188. Stop on a result 154, select before shifting by result or exhaustion
// 209/233, populated path with selection or result stop 181/174. With the extra scan guard,
// independent byte lookups give the size cursor and immediate spill but load size at +0x49
// instead of +0x64. Byte moves 133, indexed moves 131, one-based slots 125, late shift 236.
// Displaced last end, separate move slots or slot counts 157 each, retained boundary 167,
// retained position 185, shared record 141. Original last end with separate move slots 133
// or a shared output record 123 at 424 bytes. NOT kept: extra guard and gain under 8.
// AC793: Both placements through function_22c330 with ordinary inlining. Reverse indexing at
// every use or sized displacements 234 each, testing the proposal after the gap check 216,
// early full exit 231, exhaustion by position 224. Tail as the last candidate 179 (loop call,
// expanded tail). Stopped cursor 135, source-based while walk 159 (both expand the loop and
// call in the tail). Common insertion 157, common publication 211, capacity bool 233.
// Sharing occupancy across both tests 157 with either scan, separate room tests 175. With
// the extra count guard and a single source per shift 126, typed table extent 125, previous
// position 138, requested end 126, block index 135, return from gap 159. The 126 has the -4
// cursor, immediate spill, EAX insertion index and failure reloads. Still ECX for the buffer
// size and a request load before the empty branch. Count after shift 123 at 424 bytes.
// NOT kept: extra guard, count order and gain under 8. All twelve peers stayed matched.
// @retail 0x22c0d0
void *c_havok_fixed_memory::allocate_aligned(long alignment, long size, long memory_class)
{
    void *result = NULL;
    long offset = 0;
    long used = 0;
    s_fixed_memory_entry entry;
    if (m_count > 0)
    {
        s_fixed_memory_entry *last = (s_fixed_memory_entry *)((byte *)m_buffer + m_size - m_count * 8);
        used = last->offset + last->size;
    }
    if (used < m_size - (m_count * 8 + 8))
    {
        long i;
        for (i = 0; i < m_count; ++i)
        {
            s_fixed_memory_entry *current = (s_fixed_memory_entry *)((byte *)m_buffer + m_size - (i * 8 + 8));
            long limit = current->offset;
            if (limit >= size + offset)
            {
                result = function_22c330(alignment, limit, size, offset, &entry);
                if (result)
                {
                    m_count++;
                    for (long j = m_count - 1; j > i; --j)
                    {
                        s_fixed_memory_entry *items = (s_fixed_memory_entry *)((byte *)m_buffer + m_size);
                        items[-j - 1] = items[-j];
                    }
                    s_fixed_memory_entry *items = (s_fixed_memory_entry *)((byte *)m_buffer + m_size);
                    items[-i - 1] = entry;
                    break;
                }
            }
            offset = limit + current->size;
        }
        if (!result)
        {
            long limit = m_size - (m_count * 8 + 8);
            if (limit >= offset)
            {
                switch (alignment)
                {
                case 1: break;
                case 2: offset = (offset + 15) & ~15; break;
                case 4: offset = (offset + 15) & ~15; break;
                case 8: offset = (offset + 15) & ~15; break;
                case 16: offset = (offset + 15) & ~15; break;
                default: __assume(0);
                }
                if (limit >= size + offset) result = (byte *)m_buffer + offset;
            }
            if (result)
            {
                m_count++;
                s_fixed_memory_entry *items = (s_fixed_memory_entry *)((byte *)m_buffer + m_size);
                items[-m_count].offset = offset;
                items[-m_count].size = size;
            }
        }
    }
    return result;
}


// @retail 0x22c390
void function_22c390(c_havok_abstract_allocator *memory, s_fixed_memory_statistics_16 *statistics)
{
    c_havok_fixed_memory *storage = (c_havok_fixed_memory *)memory;
    statistics->header_size = 0x15040;
    statistics->allocation_count = storage->m_count;
    statistics->allocated_size = 0;
    for (long i = 0; i < storage->m_count; i++)
    {
        s_fixed_memory_entry *entries = (s_fixed_memory_entry *)((byte *)storage->m_buffer + storage->m_size);
        statistics->allocated_size += entries[-1 - i].size;
    }
    statistics->unknown0c = 0;
}

/* the size class of an allocation: 1 to 16, or NONE past 0x2000 */
static __forceinline long pool_size_class(long size)
{
    if (size <= 8)
        return 1;
    if (size <= 16)
        return 2;
    if (size <= 32)
        return 3;
    if (size <= 48)
        return 4;
    if (size <= 64)
        return 5;
    if (size <= 96)
        return 6;
    if (size <= 128)
        return 7;
    if (size <= 160)
        return 8;
    if (size <= 192)
        return 9;
    if (size <= 256)
        return 10;
    if (size <= 320)
        return 11;
    if (size <= 512)
        return 12;
    if (size <= 1024)
        return 13;
    if (size <= 2048)
        return 14;
    if (size <= 4096)
        return 15;
    if (size <= 8192)
        return 16;
    return NONE;
}

// @retail 0x22c3e0
c_havok_page_pool_allocator::c_havok_page_pool_allocator()
{
    unknown18 = 0;
    unknown1c = 0;
    unknown20 = 0;
    page_count = 0;
    memset(unknownf0344, 0, sizeof(unknownf0344));
    memset(unknownf0388, 0, sizeof(unknownf0388));
    for (long i = 16; i >= 0; i--)
        unknown24[i] = 0;
    for (long size = 0; size <= 0x200; size++)
    {
        long size_class = pool_size_class(size);
        small_classes[size] = (byte)size_class;
        class_sizes[size_class] = size;
    }
    for (long i = 0; i < 8; i++)
    {
        long size = (i + 1) * 0x400;
        long size_class = pool_size_class(size);
        large_classes[i] = size_class;
        class_sizes[size_class] = size;
    }
    unknown2d0[0] = 0;
    unknown2d0[1] = 0;
    unknown2d0[2] = 0;
    unknown2d0[3] = 0;
    page_size = 0x2000;
    unknown2e4 = 0x40;
    function_2d6fc0((void *)(((dword)pages + 0xf) & ~0xf), 0x4000);
}


struct s_physics_pool_statistics
{
    long allocated, pages, used_pages, page_size, free_size;
    real used_fraction;
    struct s_entry { long size, stride, count, used; } entries[16];
    long metadata_size, entry_count;
};

struct s_22cb00_memory
{
    byte unknown00[0x1c];
    long field_1c;
    long field_20;
    byte unknown24[0x6c - 0x24];
    long field_6c[16];
    byte unknownac[0xf0340 - 0xac];
    long field_f0340;
    byte unknownf0344[4];
    long field_f0348[16];
    byte unknownf0388[4];
    long field_f038c[16];
};

// @retail 0x22cb00
void function_22cb00(c_havok_abstract_allocator *memory, s_physics_pool_statistics *statistics)
{
    s_22cb00_memory *storage = (s_22cb00_memory *)memory;
    statistics->allocated = 0xf03d0;
    statistics->pages = 0x76;
    statistics->used_pages = storage->field_f0340;
    statistics->page_size = 0x2000;
    statistics->free_size = storage->field_1c - storage->field_20 + 1;
    long used = 0;
    for (long i = 15; i >= 0; --i)
    {
        used += (storage->field_f0348[i] - storage->field_f038c[i]) * storage->field_6c[i];
    }
    statistics->used_fraction = (real)used * (1.0f / 966656.0f);
    statistics->entry_count = 16;
    statistics->metadata_size = 0;
    memset(statistics->entries, 0, sizeof(statistics->entries));
}

/* the fraction of the pool's blocks in use */
// @retail 0x22cb90
real c_havok_page_pool_allocator::get_used_fraction(void)
{
    s_22cb00_memory *storage = (s_22cb00_memory *)this;
    long used = 0;
    for (long i = 15; i >= 0; --i)
    {
        used += (storage->field_f0348[i] - storage->field_f038c[i]) * storage->field_6c[i];
    }
    return (real)used * (1.0f / 966656.0f);
}
