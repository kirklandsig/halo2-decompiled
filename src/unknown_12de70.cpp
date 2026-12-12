// @flags /O2 /arch:SSE /Gr
#include "allocator_storage.h"
/* UNKNOWN_12DE70.CPP: geometry blocks streamed from the cache file: a request
   queues a read job for the block, and the block is linked (its fixups
   applied) once the read is done. Decompiled by lane F for the sound
   promotions (0x18c630, 0x18c720). */

#include "unknown_11c920.h"
#include <xtl.h>
#include "globals.h"
#include "data_array.h"
#include "geometry_cache.h"
#include "unknown_223b60.h"
#include "physical_memory.h"
#include "async.h"
#include "main_messages.h"

/* the cache file's physical memory: blocks of 24 bytes */
extern s_physical_object *g_4e649c;
extern dword g_4e6494;

/* a read in flight (12 bytes) */
struct s_cache_block
{
	short identifier;
	bool done;
	byte priority;
	long job;
	s_geometry_block_info *block;
};

s_record_pool *g_4e648c;
long g_4e64a0;
long g_4e64a4;
long g_4e64a8;
bool g_4e64b0;
bool g_468c4c = true;

long function_213760(dword location, long size, void *buffer, dword *bytes_read, bool *done, long type, long priority);
bool function_120ce0(long job, long priority);
void function_120d50(bool volatile *done, bool idle);
long function_120bf0(void);
void function_12e0c0(void);

static inline s_physical_object *physical_object_get(void)
{
	return g_4e649c;
}

static inline s_physical_block *physical_block_get(long index)
{
	return &((s_physical_block *)physical_object_get()->blocks->data)[index & 0xffff];
}

// @retail 0x12e3a0
bool function_12e3a0(bool wait, s_geometry_block_info *block, bool urgent, long priority)
{
	bool immediate = wait || urgent;
	long local_6 = block->block_size;
	long local_7 = immediate ? 1 : 5;
	long physical_index = function_13d370(g_4e649c, local_6, local_7);

	if (physical_index != NONE)
	{
		dword address = (physical_block_get(physical_index)->offset << physical_object_get()->page_shift) + g_4e6494;
		long cache_index = datum_new_at_index_with_salt(g_4e648c, physical_index);
		s_cache_block *cache_block = &((s_cache_block *)g_4e648c->data)[cache_index & 0xffff];
		long size;
	
		cache_block->block = block;
		block->cache_block_index = physical_index;
		cache_block->block->runtime_linked = false;
		size = block->block_size;
		if (size & 0x1ff)
		{
			size = (size | 0x1ff) + 1;
		}
		long local_2 = block->block_offset;
		volatile long local_0 = *(long *)((byte *)block + 0x18);
		cache_block->job = function_213760(local_2, size, (void *)address, NULL, &cache_block->done, 4, priority);
		cache_block->priority = (byte)priority;
		return true;
	}
	return false;
}

// @retail 0x12de70
bool function_12de70(s_geometry_block_info *block, dword flags)
{
	bool result = false;

	if (block->runtime_linked)
	{
		physical_block_get(block->cache_block_index)->time = physical_object_get()->time;
		result = true;
	}
	else if (block->section_data_size > 0 && block->resource_data_size >= 0)
	{
		bool wait = flags & 1;
		bool optional = (flags >> 2) & 1;
		bool load = (flags >> 1) & 1;
		bool background = (flags >> 3) & 1;
		bool urgent = false;
		bool structure = false;
		dword group_tag = *(dword *)&g_4e3b44[block->owner_tag_index];
		long priority;

		if (group_tag == 'ltmp' || group_tag == 'sbsp')
		{
			structure = true;
		}
		if (g_468c4c)
		{
			wait = false;
		}

		if (g_4e64a0 > 0 && load && !optional && !wait)
		{
			if (g_4e64a4 == 0 || g_4e64a4 == 1 && structure)
			{
				urgent = true;
			}
			if (g_4e64a0 == 1 && urgent)
			{
				wait = true;
			}
		}

		if (urgent)
		{
			priority = 2;
		}
		else if (wait)
		{
			priority = 7;
		}
		else if (background)
		{
			priority = 5;
		}
		else
		{
			priority = !optional + 1;
		}

		if (block->cache_block_index == NONE && load)
		{
			function_12e3a0(wait, block, urgent, priority);
		}

		long physical_index = block->cache_block_index;
		if (physical_index != NONE)
		{
			s_cache_block *cache_block = &((s_cache_block *)g_4e648c->data)[physical_index & 0xffff];

			bool done = cache_block->done;
			physical_block_get(physical_index)->time = physical_object_get()->time;
			if (!done)
			{
				if (priority > cache_block->priority)
				{
					function_120ce0(cache_block->job, 7);
					cache_block->priority = (byte)priority;
				}
				if (wait)
					function_120d50(&cache_block->done, true);
			}
			if (cache_block->done)
			{
				result = true;
				if (!block->runtime_linked)
				{
					fixup_group_apply((s_fixup_group *)block, (byte *)(physical_block_get(block->cache_block_index)->offset << physical_object_get()->page_shift) + g_4e6494);
					block->runtime_linked = true;
				}
			}
		}
		else if (!optional && load)
		{
			g_4e64b0 = true;
		}
		if (!result && structure)
		{
			g_4e64a8++;
		}
	}
	return result;
}

/* blocks waiting to be requested (8 bytes each) */
struct s_pending_block
{
	short identifier;
	byte unknown02[2];
	s_geometry_block_info *block;
};

s_record_pool *g_4e6490;
dword g_55e728;

// @retail 0x12dcb0
bool function_12dcb0(s_geometry_block_info *block)
{
	bool result = false;

	if (block && block->section_data_size > 0 && block->resource_data_size >= 0)
	{
		if (block->runtime_linked)
		{
			if (block->cache_block_index != NONE)
			{
				result = true;
				physical_block_get(block->cache_block_index)->time = physical_object_get()->time;
			}
			else
			{
				block->runtime_linked = false;
			}
		}
		else if (g_4e64a0 > 0 && g_4e6098)
		{
			function_12de70(block, 3);
		}
		else if (!(block->flags & 4))
		{
			long pending_index = record_pool_allocate(g_4e6490);

			if (pending_index != NONE)
			{
				((s_pending_block *)g_4e6490->data)[pending_index & 0xffff].block = block;
				block->flags |= 4;
			}
			else if (GetTickCount() > g_55e728)
			{
				g_55e728 = GetTickCount() + 30000;
			}
		}
	}
	return result;
}
long g_4e64ac;

void __stdcall function_12e290(long block_index);
bool __stdcall geometry_cache_block_busy(long block_index);

/* blocks of the geometry cache have no state of their own (identical to,
   and folded with, c_object_type_definition::v30) */
static byte __stdcall geometry_cache_block_state(long block_index)
{
	return 0;
}

// @retail 0x12d8b0
void geometry_cache_initialize(void)
{
	g_4e648c = data_new_inlined("xbox geometry", 0x200, sizeof(s_cache_block), 0, g_468758);
	g_4e6490 = data_new_inlined("xbox predicted geometry", 0x15e, sizeof(s_pending_block), 0, g_468758);
	g_4e649c = physical_memory_new("xbox geometry cache", 0, 0xc, 0x200, function_12e290, geometry_cache_block_busy, geometry_cache_block_state, g_468758);
}

// @retail 0x12d970
void geometry_cache_dispose(void)
{
	if (g_4e648c)
	{
		data_dispose(g_4e648c);
		g_4e648c = NULL;
	}
	if (g_4e6490)
	{
		data_dispose(g_4e6490);
		g_4e6490 = NULL;
	}
	if (g_4e649c)
	{
		g_4e649c->allocator->deallocate(g_4e649c);
		g_4e649c = NULL;
	}
}

// @retail 0x12daf0
void geometry_cache_initialize_for_new_map(void)
{
	g_4e64a0 = 0;
	g_4e64b0 = false;
	g_4e64ac = 0;
	if (g_4e648c)
	{
		g_4e648c->valid = true;
		record_pool_release_all(g_4e648c);
	}
	if (g_4e6490)
	{
		g_4e6490->valid = true;
		record_pool_release_all(g_4e6490);
	}
}

// @retail 0x12db40
void geometry_cache_dispose_from_old_map(void)
{
	physical_memory_new_frame(g_4e649c);
	function_12e0c0();
	if (g_4e648c)
	{
		g_4e648c->valid = false;
	}
	if (g_4e6490)
	{
		g_4e6490->valid = false;
	}
}

/* the reads still in flight */
// @retail 0x12dba0
long function_12dba0(void)
{
	long count = 0;

	if (g_4e6490->valid)
	{
		s_record_pool_iterator iterator;
		s_cache_block *cache_block;

		iterator.data = g_4e648c;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while ((cache_block = (s_cache_block *)data_iterator_next_inlined(&iterator)) != NULL)
		{
			if (!cache_block->done)
			{
				count++;
			}
		}
	}
	return count;
}

/* requests the predicted blocks, a few at a time */
// @retail 0x12dc10
void function_12dc10(void)
{
	s_record_pool *pending_blocks = g_4e6490;

	if (pending_blocks->valid && async_globals.tasks_added <= 25)
	{
		long requests = function_12dba0();
		struct
		{
			s_pending_block *field_0;
			s_record_pool_iterator field_4;
		} local_0;

		local_0.field_4.data = pending_blocks;
		local_0.field_4.index = NONE;
		local_0.field_4.datum_index = NONE;
		while ((local_0.field_0 = (s_pending_block *)data_iterator_next_calling(&local_0.field_4)) != NULL && requests < 5)
		{
			function_12de70(local_0.field_0->block, 6);
			byte *local_1 = &local_0.field_0->block->flags;
			*local_1 &= ~4;
			record_pool_release(g_4e6490, local_0.field_4.datum_index);
			requests++;
		}
	}
}

/* forgets a block: its prediction and its memory */
static __forceinline byte *function_12ddd1(s_record_pool_iterator *arg_0)
{
	s_record_pool *local_0 = arg_0->data;
	long local_1 = arg_0->index + 1;
	long local_2 = NONE;
	if (local_1 >= 0)
	{
		for (; local_1 < *(long volatile *)&local_0->high_water_index; local_1++)
		{
			if (local_0->bitmap[local_1 >> 5] & (1 << (local_1 & 0x1f)))
			{
				local_2 = local_1;
				break;
			}
		}
	}
	byte *local_3;
	if (local_2 != NONE)
	{
		local_3 = local_0->data + local_0->size * local_2;
		arg_0->index = local_2;
		arg_0->datum_index = (*(short *)local_3 << 16) | local_2;
	}
	else
	{
		arg_0->index = local_0->maximum_count;
		arg_0->datum_index = NONE;
		local_3 = NULL;
	}
	return local_3;
}

static __forceinline void function_12ddd2(byte *arg_0)
{
	*arg_0 &= ~4;
}

// @retail 0x12ddd0
void function_12ddd0(s_geometry_block_info *block)
{
	if (block->flags & 4)
	{
		s_record_pool_iterator iterator;
		s_pending_block *pending;

		iterator.data = g_4e6490;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while ((pending = (s_pending_block *)function_12ddd1(&iterator)) != NULL)
		{
			if (block == pending->block)
			{
				record_pool_release(g_4e6490, iterator.datum_index);
				break;
			}
		}
	}
	function_12ddd2(&block->flags);
	if (block->cache_block_index != NONE)
	{
		g_4e649c->block_delete(block->cache_block_index);
		block->cache_block_index = NONE;
		block->runtime_linked = false;
	}
}

// @retail 0x12e0c0
void function_12e0c0(void)
{
	if (g_4e649c)
	{
		D3DDevice_KickPushBuffer();
		D3DDevice_IsBusy();
		physical_memory_flush(g_4e649c);
		if (g_4e6490->valid)
		{
			s_record_pool_iterator iterator;
			s_pending_block *pending;

			iterator.data = g_4e6490;
			iterator.index = NONE;
			iterator.datum_index = NONE;
			while ((pending = (s_pending_block *)data_iterator_next_calling(&iterator)) != NULL)
			{
				byte *local_0 = &pending->block->flags;
				*local_0 &= ~4;
				record_pool_release(g_4e6490, iterator.datum_index);
			}
		}
	}
}

/* forgets the blocks of one tag */
// @retail 0x12e150
void function_12e150(long tag_index)
{
	D3DDevice_KickPushBuffer();
	D3DDevice_IsBusy();
	if (g_4e648c && g_4e648c->valid)
	{
		s_record_pool_iterator iterator;
		s_cache_block *cache_block;
		s_pending_block *pending;

		iterator.data = g_4e648c;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while ((cache_block = (s_cache_block *)data_iterator_next_calling(&iterator)) != NULL)
		{
			if (*(long *)&cache_block->block->owner_tag_index == tag_index)
			{
				function_12ddd0(cache_block->block);
			}
		}

		iterator.data = g_4e6490;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while ((pending = (s_pending_block *)data_iterator_next_calling(&iterator)) != NULL)
		{
			if (*(long *)&pending->block->owner_tag_index == tag_index)
			{
				record_pool_release(g_4e6490, iterator.datum_index);
			}
		}
	}
}

static inline s_cache_block *geometry_cache_block_get(long index)
{
	return &((s_cache_block *)g_4e648c->data)[index & 0xffff];
}

/* whether a cache block is still in use: read this tick, still loading, or read in the last 5 ticks with
   linked resources that are still in use (the call reads the block field again through the pool, as
   retail does) */
// @retail 0x12e210
bool __stdcall geometry_cache_block_busy(long block_index)
{
	s_cache_block *cache_block = geometry_cache_block_get(block_index);
	s_physical_block *physical_block = physical_block_get(block_index);
	long age = physical_object_get()->time - physical_block->time;
	bool result = false;

	if (age == 0)
	{
		return true;
	}
	if (!cache_block->done)
	{
		return true;
	}
	if (age < 5 && cache_block->block->runtime_linked)
	{
		result = fixup_group_has_resource((s_fixup_group *)geometry_cache_block_get(block_index)->block, (byte *)(physical_block->offset << physical_object_get()->page_shift) + g_4e6494);
	}
	return result;
}

// score 27 (was 27): ours loads the pointer into esi where retail uses edx or ecx, and the result fields are
// read in a different order. In the loop retail loads the block into edx and copies it to esi for the
// release call; after the loop ours loads it into edx and copies it to ecx. Tried: an inline helper taking
// the group for the pointer clear 51 (cache block moves to ebp); with a shared address helper 51; the
// count in a local read before the block 68; the index read through its address 51; the block re-read 51;
// alone (no other change): the loop's block read at each use 27, the physical block re-derived into
// its local in the loop 27, the page shift read into a local first 27, the address through an inline
// helper 27 (all identical code); the pointer record cleared by memset 82. Round 31: the release
// call's block re-read through the pool getter (as 0x12e210 does) 115 (the pool is reloaded,
// 293 bytes); a named block local for the test and the pointer after the loop 51 (cache block
// and physical index swap edi/ebp); the release address in a local before the call 27 and a
// group local for the pointer clear 27 (both identical code); the time adjusted through the
// physical block local without the field pointer 45 (the time is loaded, not addressed).
// Round 119 (lane 8, fast): the post-loop unlink as an inline helper taking the group 51 (the tail then
// matches retail, but the cache block and the index*24 product swap edi/ebp); one block local for
// the loop and the tail 51 (same); that local also holding the entry test's block 51 (same); the pool
// entry through the existing getter 27 (same code, kept); the tail's pointer offset through the
// block's own field 27 (same code). One-file LTCG harness (no edi/ebp swap there), each with the tail
// helper: `continue` when unlinked, a cache-block release helper, a group release helper, a named
// linked flag, a derived-struct group, the block through a cast of its field's address: aligned 8
// each, as the helper alone (the in-loop block still goes straight to esi; retail loads edx and
// copies it to esi); the count stored after the block read 32 (the store sinks past the test).
// Round 46 (fast): the loop's block local declared before the loop 27; declared ahead of the tasks
// store 27; the release under `if (!linked) continue;` 27; the address as `(byte *)g_4e6494 + (offset <<
// shift)` 27; the physical block looked up at entry, before the block test, 27 (all identical code). In-loop
// block still goes straight to ESI (retail EDX, copied late).
// Round 95: the cache block's declaration split from its lookup 27; the loop block declared
// before the loop 27; the physical block declared before the block guard 27; the time field
// pointer declared before its assignment 27; the loop block initialized before the loop and
// refreshed in it 27; the tail pointer declaration split 27; the pool release written in both
// block arms 75 at 277 bytes; the parameter renamed by its cache role 27 (all others 265 bytes).
// Round 61 (fast): the count named and stored after the block read 73 (266 bytes: the count moves to EDI, the group keeps ESI); a block local for the tail's test and
// pointer 51 (tail exact, cache block and index*24 swap EDI/EBP); a group local inside the tail's arm 27 (a temp plus a copy, identical), the pointer offset read first 27;
// a group local inside the loop's arm 27 (the copy coalesces into ESI, no EDX), with the tail's block local 51.
// Round 89 (fast): named count with the flag read straight from the block before the store and the block re-read in the arm 18 (266 bytes, aligned 6: the block goes to EDX as retail and the tail is
// exact with no helper, the store stays after the load and the arm reloads; one-use count and bool, so not kept without a match), with `!= 0` 48 (271); count and block named with the flag from it 73
// (266), block named then the store 73 (266); store first with the flag or block and flag named 27/27; loop read at each use 27, with the tail's named block 51; the tail's block named inside the arm 27,
// with the loop's read at each use 27; a group and base named in the arm 27, the base named with the block direct 27; the arm's read as `*(s_fixup_group **)&` 27, as long 27, the test's through a cast
// view 27 (a typed view does not stop the CSE). Diagnostic: the release callee as (base, group) 27 (same code; a contributor's function). Retail's block looks like a scratch temp with the arm's own load forwarded to `mov esi, edx`.
// Round 155 (m3 lane 6, fast): the loop's release through an inline helper taking (block, index) 27; the loop's test and release
// as an inline helper taking (cache block, index) 27 (real build; the harness only before); one physical-object local for the
// loop's blocks and page shift 27; the tail as an inline helper taking the cache block 27; a group local before the tail's test
// for the pointer 51 (edi/ebp swap). Diagnostics: with no release in the loop the tail still loads EDX and copies it to ECX, so
// the tail copy is the tail's own; the swap follows the number of `cache_block->block` reads (the tail's block local plus the
// loop read at each use and the tail's pointer base read through the cache block gives no swap, 38, but reloads the base).
// Round 80 (m3 lane 10, fast): round 89's 18 form rebuilt: once the loop's block load lands in EDX the tail is exact with no other change, so the
// tail's copy follows the loop. The release's block re-read with the address in a local first 27; the test re-reading the block field with the loop
// local kept for the argument 27; diagnostics: the block read before the wait 71 (not retail's order), the count store written in both arms of the
// linked test 18 (266 bytes: the stores merge after the test and the arm reloads the block into ESI). Retail's loop looks like two loads of the block
// field with the second turned into `mov esi, edx` after allocation, as our tail does with `mov ecx, edx`: the loop and the tail trade which pair
// is CSE'd. The release address named before the linked test (not in the arm) 27.
// Round 177 (m3 lane 4, fast): LEAD, what splits the loop's block into EDX and a copy. A block read used once in the arm merges
// with the test's read (one load, straight into ESI); a block value used twice in the arm stays apart from the test's read, and
// the arm's load then becomes `mov esi, edx`. Diagnostic (wrong code, reverted): the loop read at each use with a second arm use
// (`+ cache_block->block->cache_block_index` on the address) and a block local in the tail gives retail's loop and tail line for
// line with EDI/EBP as retail, 41 at 272 bytes, differing only by the added field's own load and add. So retail's arm uses the
// block twice and its tail once (a block local, or one read). A second use in the test's own block instead (`&& flags != 0xff`,
// diagnostic) 55 (269 bytes): no copy, so it has to be in the arm. New, each with the loop read at each use and the tail block
// local: the entry test through the pool getter 81; the last store through the pool getter 109 (286 bytes); the linked test
// repeated inside the loop's arm 51 and an arm block local beside the direct read 51 (both second uses fold away before they
// count); the group passed as the address of the block's first field 51; the tail's offset through the block's own field 51.
// Re-measured: loop read at each use with a tail block local 51 (EDI/EBP swap), with a group local in the tail's arm 27, that
// tail alone 27, a group local in the loop's arm with the tail block local 51. The matched sibling 0x12e210 reads the block
// twice through two lookups (two loads, no copy); the three fixup functions have no caller outside this file.
// Wanted: a second use of the block in the loop's arm that leaves no code of its own.
// Round 85 (m3 lane 14, fast): LEAD, the second use is a separate load. The arm reading the block through
// `&cache_block->block` taken before the loop (the test reading the field directly) gives 14 at 266 bytes: the two loads
// stay apart, as in matched 0x12e210, where the arm's re-read through the getter is its own `mov esi, [edi+8]`. The test's
// block then goes to EDX as retail and the tail is exact. Left: our arm loads ESI from [edi+8] after EDX has been reused
// for the pool data, where retail copies EDX into ESI before that load and reads the page shift first. Not kept (a field
// read through its own address, mixed with direct reads; match-only). On that form, the same code: the group in a local
// before the call 14, the pointer for the test and the direct read in the arm 14, group and base locals 14, the pointer
// taken at the top 14, the tail's two reads through it as well 14; the release callee as (base, group) (a contributor's
// function, measured and put back) 14, same code; the page shift named first 14 (same code); the tail reading the block
// once into a local for its test and pointer 18. On the original body: the block local initialised above the tasks store
// 71 (the block is loaded before the count and held in ESI across the lock calls); `__assume(local_1 != NULL)` in the arm
// 45. A 600 s permuter run on the 14 form found nothing (its reduced image scores that form 73, the full image 13).
// Round 87 (m3 lane 14, fast): the EDI/EBP choice and whether the loop test's block stays apart follow the number of
// reads of the cache block's field in the loop. With a block local for the tail's test and pointer: the loop read at each
// use 51; that with a dead `(void)cache_block->block;` in the arm 51 (same code); with an unused block local in the arm
// (diagnostic, a redundant statement) 18 at 266 bytes: EDI/EBP, the test's EDX and the tail are retail's, and only the
// arm's own `mov esi, [edi+8]` (after the pool data load) stands where retail has `mov esi, edx` before it; a group local
// in the arm 51; the loop's block local kept for the argument with the test reading the field 51; group and base as two
// statements in the arm 51; a block local in the arm with the linked test repeated on it 53 (267 bytes). Compile-only:
// the physical block getter with a pool local or an allocator local gives the same load order. Retail's arm load is a
// second read forwarded from the test's register: it needs a real second use of the block in the arm, ahead of the
// base's loads.
// Round 163 (m3 lane 8, fast with 0x12e210, which stays matched): LEAD, the loop arm reading the block at each use with
// the tail reading it once into a block local (re-measured 51: tail exact, cache block and the index product swap
// EDI/EBP), plus the task count named and stored after the arm's flag read (`long count = 120bf0(); bool linked =
// block->runtime_linked; tasks_added = count; if (linked) ...`) 22 at 266 bytes: EDI/EBP, the flag read into EDX and the
// tail test are retail's; left are the count store after that read (retail before it), the arm's own `mov esi, [edi +
// 8]` after the pool data load (retail `mov esi, edx` before it) and the tail's two stores one rotation step off. Not
// kept: one-use count and flag. On that form: the group read into a local ahead of the address 22, the store written in
// both arms of the flag test 22, the contributor's release callee as (base, group) (diagnostic, put back) 22, all the same
// code. Also: the store first with a named flag 51 (the two reads merge again); a block local in the arm with
// `__assume(block != NULL)` 65.
// Round 94 (m3 lane 13, fast with 0x12e210, which stays matched): round 85's 14 form re-measured 14 (266 bytes). On it: the
// release address in a local ahead of the linked test 14 (same code: sunk into the arm); round 163's count named and stored
// after the flag read 18 (266 bytes, the store stays after the load); the field pointer declared inside the loop 14; the
// pointer typed `s_fixup_group **` for the argument with no cast at the call 14; the group read through the pointer into a
// local ahead of the linked test 14 (sunk); the time adjusted through the physical block with no field pointer 70 (268
// bytes). In every 14 form the arm's own `mov esi, [edi + 8]` comes after the pool data load into EDX; retail's `mov esi,
// edx` comes before it, as if the argument were set up first and the scheduler then hoisted the pool and shift loads
// above the copy (the data load into EDX cannot cross it). On the base form the address local ahead of the block read
// re-measured 27 (round 80's form).
// Round 98 (m3 lane 14, fast with 0x12e210, which stays matched): round 85's 14 form re-measured 14. To set the group up
// before the address, the release step as an inline helper taking (group, physical index): on the 14 form 14, forced
// inline 14 (both the same code: the arm still reloads ESI after the offset load); on the base body with the field read
// directly 27; a helper taking the block, testing its linked flag and releasing 27; the 14 form with the test and the
// arm each through its own reference to the field 14 (same code).
// Round 130 (m3 lane 12, fast with 0x12e210, which stays matched): the cache block as a const pointer 27; the loop's
// block local as a const pointer 27; the loop test as `busy(...) != false` 27 (all same code); the time test with its
// operands swapped 28 (first difference +0x41); the tail's pointer offset read through the geometry block's own
// section-offset field (no fixup-group cast) 27.
// Round 100 (m3 lane 13, fast with 0x12e210, which stays matched): the task count stored to the file-level counter
// g_4e28f0 (0x12b450's spelling of the same address, never address-taken) in place of the async aggregate's field 27
// (same code: the store's alias status does not move the arm's block load), with the loop read at each use and the
// tail's block local 51; the physical object's time read once into a named local for the compare and the store 27;
// the release address as a named dword inside the arm 27; the wait as a guarded do/while 27 (all 27 the same code).
// Round 128 (m3 lane 16, fast with 0x12e210, which stays matched): the loop's block local as a reference to the field 27
// (same code); one reference to the block field at the guard's top for every later read 51 (EDI/EBP swap, the loop block
// still straight to ESI); the tail's pointer clear through an inline helper taking the group with the loop read at each
// use 51 (tail exact, EDI/EBP swap); both linked tests through an inline accessor taking the cache block 27 (same code);
// the cache block bound by reference for every access 27 (same code).
// Round 174 (m3 lane 7, fast with 0x12e210, which stays matched): the count named, the block read, then the count stored
// to 0x12b450's never-address-taken spelling g_4e28f0 73 (266 B: the count takes EDI, the cache block EBP); round 163's
// named count and flag with the store to g_4e28f0 and a tail block local 51 (the store now moves above the flag read, as in
// retail, but the flag and argument reads merge into ESI again and EDI/EBP swap: with async_globals the store stays below);
// the time decrement as `physical_block->time--` with no field pointer 55; the arm's group read through a second field overlaid
// on `block` (an anonymous union) 27 (same code: the two reads still merge); the time field bound as `long &` 27
// (same code).
// Round 138 (m3 lane 12, fast with 0x12e210, which stays matched; control 27): the loop's linked test through a new
// trivial inline accessor taking the block 27 (same code); the group passed as the address of the block's first field on
// this body 27 (same code); the tail's test and pointer through a block local 51 (tail exact, EDI/EBP swap); the group
// through a fresh `geometry_cache_block_get(block_index)->block` lookup (0x12e210's spelling) 115 (293 B); the arm as a new
// inline helper taking the block by const reference, the group named first inside it, with the test read straight from
// the field 27 (the reference read merges with the test's before allocation).
// Round 140 (m3 lane 12, fast with 0x12e210, which stays matched; control 27): round 85's field-reference form with the
// count stored through g_4e28f0 18 (266 B: the store then sinks below the linked test, the arm still loads ESI late); that
// form with the roles reversed (the test through the reference, the arm reading the field) 14 (266 B, the same code as the
// original 14 form), with g_4e28f0 18, with the physical block local dropped 14; the arm's lookup through the block's own
// `cache_block_index` (0x12de70's apply spelling, a second use of the block in the arm) 71 (the arm forms its own index
// product, EBP unused); the one-use physical block local dropped (time pointer straight from the lookup) 27 and a named
// `linked` flag in the real build 27 (both the same code).
// M3 lane 9 r141 (fast with 0x12e210, which stays matched; control 27, round 85's field-pointer form re-measured 14):
// the group read through the field pointer into a local ahead of the loop's linked test (test direct) 14 (266 B: the
// read still sinks into the arm and loads `[edi + 8]` after the pool data); the test through the field pointer with the
// group read directly ahead of it 14 (same code); that first form with the tail's block local 18; the field-pointer form
// with the tail's block local 18; one field pointer declared in the loop for both the test and the arm 27 (merged, base
// code), with the tail's block local 51 (EDI/EBP swap). Redundant parens, 1-3 deep, around the release address's shifted
// offset or the time decrement 27 each (6 forms, the same code).
// Round 142 (m3 lane 12, fast with every function of this file listed, all 15 others stay matched; control 27): the
// arm's address through a new inline accessor that takes the block table as a parameter 27; the physical object, its
// block table and its page shift named in the arm ahead of the call 27; the address through a new inline
// `physical_block_address(index)` helper 27 (all three the same code: how the base is spelled never moves the pool or
// shift loads). Same-role locals merged or split (after one shared loop index matched 0x12eb00): the loop read at each
// use with a tail block local, re-measured 51, with the physical block local dropped 51, with the time pointer dropped
// (the field written through the block local) 65; ONE block variable declared at the top of the guard and assigned in
// the loop and again before the tail 51, with the physical block local dropped 51, with the time pointer dropped 65;
// the loop read at each use with that shared variable for the tail only 51; the base body with the time pointer
// dropped 45 (17 aligned against the control's 18: the tail's copy goes, the time test reorders). Grid on the
// each-use loop: arm base as accessor-with-table / three named locals / the shift named first, tail block local or
// direct, time pointer kept or dropped: 51/65/51/65/51/65 and 27/45/27/45/27/45 (the arm spelling never matters).
// Diagnostic: 1-6, 8, 10 and 12 dead initialised locals at the top, on the base body 27 each and on the each-use loop
// with a tail block local 51 each (the register ties do not follow the symbol count).
// M3 lane 5 r207 (fast with 0x12e210, which stays matched; control 27): the loop's block local typed as the fixup group
// it is released as, the test casting back 27 (same code); the tail's pointer record cleared by assigning a value-
// initialised record 75 (252 B); a group local for the tail's pointer with the loop's arm reading the field at each use
// 27 (same code); the loop's block local kept for the argument with the test reading the field again, plus a tail block
// local, 51; a tail block local with the loop's arm through a new inline release step taking the cache block 51.
// Diagnostic: an unused block read after the release call 27, with a tail block local 51 (a read after the call does not
// move the tie; the r177/r87 reads stood before it).
// Round 116 (m3 lane 13, fast with 0x12e210, which stays matched; control 27): the physical object and its page shift named
// in the loop's arm ahead of the block lookup 27 (same code), with a tail block local 51 (EDI/EBP swap); the tail block
// local with the loop's argument re-read from the field 51; the loop read at each use with the argument through
// `geometry_cache_block_get(block_index)->block` and the tail block local 115 (293 bytes); the arm's physical block named
// before the call 27 (same code).
// M3 lane 10 r130 (fast with 0x12e210, which stays matched; control 27): the task count named, the block local read, then
// the count stored to the async field 73 (266 bytes: the count takes EDI, the cache block EBP, the 24-byte index EBX); a
// trivial forceinline identity (diagnostic) around the task count, the block read, the busy call's index, the release
// address's index or the time compare 27 each (same code: identities fold before allocation, no rotation step).
// M3 lane 16 r158 (fast with 0x12e210, which stays matched; control 27): the loop's block local passed to the release
// through a `const &` bound after its read 27, bound inside the linked arm 27, the linked flag read through a `bool const
// &` to the field 27 (all the same code); the tail's block read once into a local with a `const &` to it for the pointer
// record 51 (EDI/EBP swap), with the loop's reference as well 51; a second cache-block pointer looked up before the wait
// loop and read in the arm 102 (281 B).
// Round 203 (m3 lane 8, fast with 0x12e210, which stays matched; control 27): READING. With the field read at each use
// (no block local), any second use of the block in the loop's arm before the call gives retail's arm and tail line for
// line (the test's load in EDX, `mov esi, edx` after the page-shift load, the tail's ECX with no copy), and only that
// use's own code differs: `+ block->cache_block_index` on the address 41 (272 B), `+ (dword)block` 36, `+ block->
// block_offset` 40, a probe store of the block ahead of the call 40 (273 B). With a block local none of these split the
// value (42/46/47: it keeps ESI from the test), and a use after the call is a reload (54). So retail's block is the common
// read of the test and the arm with two uses in the arm, the second leaving no code. Forms that add no use, 27 each (same
// code): a `const &` binding of the block local for the test or the argument (four forms), two block locals both read from
// the field, a const reference to the field in the arm, a reference bound to the cast pointer (a temporary), the cast
// through `dword`, the first field's address, the block local assigned again in the arm, the block local declared before
// the loop, `p ? p : NULL` and `linked ? p : NULL` as the argument; a select local (`linked ? block : NULL`, then `if
// (selected)`) 44 (269 B, its own null test); `__assume(block != NULL)` or `__assume(block->runtime_linked)` in the arm 45
// (they move the time test's registers, no split); the count named and stored to g_4e28f0 after a flag read 27 (the store
// moves above the load before allocation); a block local read between the named count and its store 73. Re-measured: the
// count named and stored to the async field after a flag read 18, the arm through a field pointer 14 (the listed forms).
// Round 129 (m3 lane 14, fast with 0x12e210, which stays matched; control 27): the release address from the entry's
// physical block local (no second lookup) 87 (248 bytes: the block pointer is kept, retail re-derives it from the pool);
// the loop's block local bound to a const reference used for the argument 27, used for the linked test 27; the loop's
// block local declared `register` 27; the arm's linked test as `!= false` 27 (all four the same code).
// M3 lane 6 r215 (fast with 0x12e210, which stays matched; control 27): the release through a new inline wrapper taking
// (block, base) 27; the release's group re-read from the field with the test on the loop's block local (no tail local)
// 27; the tail's pointer formed from a second named block read inside its arm 27; `&& local_1` after the arm's linked
// test 27 (all four the same code: the null test after the dereference folds before allocation and is not a second
// use); a group local read before the tail's test and used for its pointer 51 (EDI/EBP swap).
// M3 lane 8 r209 (fast with 0x12e210, which stays matched; control 27): the release call's group re-read from the field
// with the test through the block local 27 (same code); the test reading the field and the block local declared inside
// the linked arm for the argument 27; that first form with a tail block local for the test and pointer 51 (EDI/EBP
// swap, re-measured on the each-use loop as listed); the release address named in the arm ahead of a call that re-reads
// the group from the field 27; the loop read at each use with a tail block local used for every tail access (test,
// pointer, both clears) 55. The texture twin 0x12d200 spells its loop the same way (field test at each use).
// M3 lane 3 r288 (fast with 0x12e210, which stays matched; control 27): the each-use loop with a tail block local
// re-measured 51 (the loop's block still loads straight into ESI, the cache block takes EBP and is pushed at entry), with
// the cache block renamed 51 (names do not move the EDI/EBP tie); the time step-back through a new inline helper taking
// the time field by reference (retail forms the field's address and reads through it) 27 (same code); the each-use loop
// with the release through a new inline helper that tests the linked flag again 44 (269 bytes: the repeated test is
// not folded); the block written back to its field after the loop's read (diagnostic) 51; the guard's block read into a
// named local 27 (same code).
// M3 lane 8 r211: NOT KEPT (M3 review 11-21: a parameter the body never reads and no retail call shows is a steering
// device, banned at review even with the owner's OK; 0x223e00 is also a contributor's function): MATCH (h2m fast, check.py --fast and
// the plain check; all 25 functions of this file and src/unknown_223b60.cpp matched, nothing lost) with the release
// callee taking one more parameter that its body never reads, fed the block, and the loop's test reading the field (no
// block local): `if (cache_block->block->runtime_linked) fixup_group_release_resources((s_fixup_group *)cache_block->
// block, address, cache_block->block);`. The link drops the unread argument, so it leaves no code of its own, but the
// block then has two uses in the arm: the test's load stays in EDX (0x12e31a), the group becomes `mov esi, edx` after
// the page-shift load (0x12e330) and the tail reads ECX with no copy. This is the wanted second use of round 177.
// 0x223e00 keeps its bytes (group ESI, base EAX). The unread parameter declared first instead of last matches as well;
// with main's block local for the test and both arguments 27 (same code as main: a local's two uses do not split).
// Held as a patch (definition, header declaration and this call). Code left as on main.
// M3 lane 1 r145 (h2m fast with 0x12e210, which stays matched; control 27): the guard as an early return for an empty
// cache block 103 (279 B, the release duplicated); the arm's physical object named once for its block table and page
// shift 27 (same code); that with the field read at each use and a tail block local read through the geometry block's
// own section-offset field 51 (EDI/EBP swap); the page shift named first in the arm 27 (same code); the loop's block read
// through a fresh pool lookup of the cache block 114 (291 B).
// M3 lane 8 r216 (h2m fast with 0x12e210, which stays matched; control 27, the each-use loop re-measured 27): the cache
// block's field bound once as `s_geometry_block_info *&` at the top and used for the guard, the loop and the tail 81 (first
// difference +0x9); that reference bound only in the loop's arm with the field read through it 27 (same code); the loop's
// release step as a new forceinline helper taking (cache block, block index) and reading the field at each use 27 (same
// code); the loop as `if (busy) do { ... } while (busy);` 27 (same code); the tail's root clear through a new forceinline
// helper taking the group (offset read, count and pointer cleared) 51 (+0x9), with the each-use loop 51.
// M3 lane 4 r243 (h2m fast with 0x12e210, which stays matched; control 27; the reduced image builds 0x223e00 differently,
// so these are screens): round 89's form (the count named, the linked flag read from the field ahead of the count's store,
// the arm re-reading the field) re-measured 18 (266 B: the block loads into EDX as retail, but the store stays after the
// test and the arm reloads ESI where retail copies EDX); the group named from the field ahead of the linked test, the test
// reading the field, 27 (same code); a group local for the tail's pointer with the tail's test on the field 51, that with
// the loop's group form 51, with the loop read at each use 51 (EDI/EBP swap in all three). Diagnostics (a probe global,
// removed): the count stored to a never-address-taken global 27 on main's body and 27 on round 89's form (the store is then
// scheduled ahead of the load and the block goes straight to ESI), so the count's store order is not kept by the async
// aggregate's taken address.
// M3 lane 1 r150 (h2m fast with 0x12e210, which stays matched; control 27): the arm as `if (!local_1->runtime_linked)
// continue;` then the release 27 (same code); the block read ahead of the task-count store 71 (first difference +0x9);
// the busy result in a named flag re-tested at the loop's end 27 (same code); a second named pointer `group` copied from
// the block local and passed to the release 27 (same code: the copy folds, no second use); the loop test as `busy(...)
// == true` 28.
// M3 lane 6 r226 (h2m fast with 0x12e210, which stays matched; control 27): `__assume(local_1 == cache_block->block);`
// in the loop's arm 45 (first difference +0x23: the time test's registers move, the block still goes straight to ESI);
// `__assume(local_1->cache_block_index == block_index);` there (diagnostic) 45; the page shift named ahead of the
// linked test 27, the arm's physical offset named there 27 (both sink into the arm, same code); the block bound as an
// object reference for the test and `&block` 27 (same code).
// M3 lane 7 r213 (h2m fast with 0x12e210, which stays matched; control 27; screened on a multi-object LTCG harness that
// reproduces this function exactly): 540 combinations of the pre-loop time fix, the loop's block spelling (named, per
// use, a group local, `continue`, declared ahead of the task store), the release address and the tail spelling. Every
// loop spelling gives the same code; the tail comes out retail's (the block straight into ECX, no copy) whenever the
// time pointer local is gone, but retail's pre-loop `lea eax, [edx+ebp+0x14]` needs that pointer (or a reference).
// Forms: the time fix through the field 45 (tail retail's, pre-loop and scratch rotation shift); that with a group local
// in the tail 45; the time fix as `physical_block->time--` 55; the loop's offset read through the physical block local
// 87 (248 B); the tail's offset through the geometry block's own +0x1c field 27 (same code, the copy stays).
// M3 lane 2 r137 (h2m fast with 0x12e210, which stays matched; control 27): the time fix as `*local_0 = *local_0 - 1;`
// 57 and as `*local_0 -= 1;` 57 (first difference +0x23: the field is reloaded); the release address summed base first
// 27, as one integer sum cast once (0x12e3a0's spelling) 27, base first with the loop reading the field at each use 27
// (the three the same code).
// M3 lane 14 r144 (h2m fast with 0x12e210, which stays matched; control 27, round 85's field-pointer form re-measured 14): the
// release address as one integer sum cast at the call 27, as `(byte *)g_4e6494 + (offset << shift)` 27, that on the 14 form
// 14; on the 14 form a new forced-inline release step taking (physical index, group) 14 (the arm's own load still comes
// after the pool data and offset loads); the group or the linked test through a `const &` bound to the block local 27/27
// (all the same code as their bases).
// M3 lane 8 r227 (h2m fast with 0x12e210, which stays matched; control 27): a null test ahead of the arm's linked test
// (`local_1 && local_1->runtime_linked`) 45 (269 B: the calls in the loop keep the test); a group pointer named from the
// field ahead of the test, the test on the field and the release base named in the arm 27; the release base named ahead
// of the linked test 27 (both the same code: the base's loads sink into the arm); the busy function's spelling (test on
// the local, the group through a fresh `geometry_cache_block_get(block_index)->block`) 115 (293 B); 0x12de70's apply
// spelling for the base (`physical_block_get(local_1->cache_block_index)`) 71.
// M3 lane 4 r250 (h2m fast with 0x12e210, which stays matched; control 27, round 85's field-pointer form re-measured 14
// at 266 B): the arm's block through a `s_geometry_block_info *const &` bound to the field before the loop 14 (the same
// code as the field pointer, match-only); the field pointer declared inside the loop for the arm only 27; the loop's
// block local declared `*const` 27; the linked test as `!= false` 27; the loop's block read through the cache-block
// getter 114 (291 B).
// M3 lane 13 r146 (h2m fast with 0x12e210, which stays matched; control 27): the release callee's two parameters declared
// (base, group) at its definition, declaration and this call (retail sets the group register up first; diagnostic only, the
// callee is a contributor's) 27 (the same code; the callee 0x223e00 and 0x12de70/0x223c70/0x223d80 stay matched); the time
// fix through a `now` local read once, with the field pointer 27 (same code), with the field written at both uses and no
// pointer 45; an identity forceinline pointer view (no code) around the arm's group argument 48 (272 B), around the arm's
// linked test 48 (272 B).
// M3 lane 1 r169 (h2m fast with 0x12e210, which stays matched; control 27): a forced-ranking search over 183 single
// allocator decisions on this body and 60 on round 85's field-pointer form (14) finds nothing below either count, so
// what is left is not a ranking tie but the arm's missing second use of the block. Forms: the task count named and
// stored at the end of the loop body 68 (266 B); the release's physical block named inside the arm 27; the arm's
// release reading the guard's physical block local re-fetched in place 27; one physical-object local at the guard's
// top for the time fix and the arm's page shift 84 (266 B); the loop's block local as a const pointer to const 27.
// M3 lane 4 r262 (h2m fast with 0x12e210, which stays matched; control 27, round 85's field-pointer form re-measured 14
// at 266 B). Tracer reading: on this body the loop's block (one value for the test and the release) is coloured after
// the task count (56 against 44) and takes ESI by its call-argument preference, as the count is dead by then. On the 14
// form the arm's second load is a value of its own, and the code generator emits it after the address chain (last in
// its scheduler region), when EDX already holds the pool data, so it stays a load; retail's `mov esi, edx` before
// `mov edx, [eax + 0x44]` reads as a copy made before that chain (it delays the data load by an anti-dependence).
// Forms: the count named and stored after the block read (the count then live across it) 73 (266 B: the block's ESI
// preference pushes the count to EDI and the cache block to EBP), that with the flag read into a named bool ahead of
// the store 73; the count stored after the read with the arm on the field pointer 39 (268 B: count ESI as retail, the
// test's block in EAX and its flag in CL, the store still after the read), with the arm reading the field directly 39;
// the arm's block through the cache-block getter (0x12e210's spelling) 115 (293 B), with the count stored after the
// read 115. The release callee is a contributor's /Ob1 function: an inlined callee taking the block (whose parameter
// copy would be retail's `mov esi, edx`) is not available.
// M3 lane 2 r153 (h2m fast with 0x12e210, which stays matched; control 27): the release base from the guard's physical
// block local 87 (248 B, the pointer is held across the loop); the time fix reading the physical block getter at each use
// with no local 27 (same code); a physical block local inside the release arm 27 (same code); the loop reading the block
// field at each use with the base named in the arm and the tail through one block local 51 (EDI/EBP swap); that with a
// group named in the arm instead 51.
// M3 lane 12 r194 (h2m fast with 0x12e210, which stays matched; control 27): the arm's group and base both named inside
// it, group first, then the call on the two names 27; the loop's test and argument both read from the field (no block
// local) with the tail unchanged 27; one physical object local at the guard's top for the time test and its store 27;
// the arm's page shift read from the physical object global directly 27; the block local declared bare at the loop
// top and assigned after the count's store 27 (all five the same code).
// M3 lane 5 r254 (reduced-image screen with 0x12e210, which stays matched; control 27). Back-end trace of this body:
// the task count is coloured first (56) and takes ESI; the loop's block (44) then finds EDX and ESI both free and takes
// ESI for its call-argument preference, the count being dead after its store; without that preference it would take
// EDX, the first free register, as retail's does. The scheduler runs on allocated code: retail's arm order (object,
// pool and page-shift loads, then `mov esi, edx`, then the data load into EDX) is what it gives when the block sits in
// EDX and the argument is set up by a copy that the data load cannot cross. Forms: the busy loop as `if (busy) do { }
// while (busy);` 27; the count stored through a `long *` to the aggregate's field 27; the linked flag through a `bool
// const *` taken from the block local 27, or from the field with the argument re-read 27 (all the same code); the
// test's block through the cache-block getter with the argument from the kept cache block 114; the count named and
// stored after the block read re-measured 73. Diagnostic (the callee is a contributor's; measured and put back): the
// release callee given an unread third parameter that receives the block, last, first or second, 27 each (the same
// code: an unread register argument leaves no trace at the call).
// M3 lane 6 r253 (reduced-image screen with 0x12e210, which stays matched; control 27, the each-use loop with a tail
// block local re-measured 51). The release through a new null-safe inline wrapper (`if (block)` around the call) taking
// the field read: on the each-use loop 44 (269 B: the null test stays in the code and the block goes to EDX, but the
// arm reloads), with the tail block local 53 (267 B), on main's block local 27 (same code, the test folds); the arm's
// test written `linked && block` on the each-use loop with the tail local 53 (267 B, the null test is kept). A
// forced-ranking search over 60 single allocator decisions on the 51 form finds no match (the search's best 39: the
// index product picked into EBP, the loop's block still straight in ESI). Rank reading on that form: the index product
// 18 is coloured ahead of the cache block 16 (6 references against main's 7 and 22), which is the EDI/EBP swap; the
// loop's block (44) still sees ESI free with its argument preference. Still BLOCKED-BY 0x223e00 (the arm's second use).
// M3 lane 16 r200 (fast screen with 0x12e210 and 0x223e00, both MATCH each run; control 27). Rank reading: with the count
// named and stored after the block read the count is live across the load, but the allocator charges it ESI +1 for the
// block's call-argument preference, so the count takes EDI and the block still ESI (73). Forms: the block held as the
// fixup group it is released as, the linked test through a geometry view cast, 27 (same code); the count named, the block
// read, its linked flag read into a bool, then the count stored and the arm on the flag 73 (266 B); both loop reads from
// the field (the busy sibling's arm spelling with the cache block kept) 27 (same code); the count stored after the block
// read with the time fix through the field and no time pointer 79; the time test as the sibling's age (object time
// minus block time, tested against zero) 59.
// M3 lane 12 r201 (fast screen with 0x12e210 and 0x223e00, both MATCH; control 27; still BLOCKED-BY 0x223e00): the loop's
// release arm as a new forceinline helper taking (block, block index), called with the field read, 27; the same helper as
// a plain static inline 27; the guard's physical block local declared above the guard 27; the guard's block named in a
// local for the test 27; the time fix through a `long &` bound to the physical block's time 27 (same code each).
// M3 lane 13 r171 (fast screen with 0x12e210 and 0x223e00, both MATCH; control 27): the loop arm's base from the guard's
// physical block local 87 (248 B: the pointer is kept across the busy calls); the release base named before the linked
// test 27 (its loads sink into the arm); the linked test as `local_1 && local_1->runtime_linked` 45 (269 B); the arm as
// `if (!linked) continue;` then the call 27; the base as `g_4e6494 + (offset << page_shift)` 27 (same code each but the
// first and third). Still BLOCKED-BY 0x223e00.
// M3 lane 13 r173 (fast screen with 0x12e210 and 0x223e00, both MATCH; control 27). HELD (held as a patch, code back to
// main; needs the user's OK: a new one-member record type): the loop's linked test reading `cache_block->block` plainly
// and the release call's group read through a file-local inline accessor that returns the cache block's block pointer as
// a one-pointer record by value (`cache_block_group(cache_block).group`) MATCH, in the fast check of all 16 functions of
// this file and in a full check (0x12e290 gained, nothing lost). The record copy is not merged with the test's read, so
// the test's block goes to EDX and the copy is forwarded as retail's `mov esi, edx` after the page-shift read; the tail
// then matches as it stands. Retail shows no store and reload of the pointer, so the form is the user's decision. Also:
// the block local kept for the test with the record read for the release MATCH (same code); the record read named in a
// group local inside the arm MATCH (same code); the record read at both the test and the release 30 (267 B, two loads);
// the record read at the test with a plain read for the release 38 (268 B).
// M3 lane 16 r207 (fast screen with 0x12e210 and 0x223e00, both MATCH; control 27): the tail's pointer formed offset
// first (`pointer_offset + (byte *)block`) 27, as `&((byte *)block)[pointer_offset]` 27 (same code each); the loop's
// release address named at the top of the loop body ahead of the count's store 90 (271 B: the address is held across
// the busy calls); re-measured: a group local inside the tail's arm 27, a physical block local inside the release arm 27.
// M3 lane 1 r188 (fast screen with 0x12e210, 0x223e00 and 0x12de70, all MATCH; control 27). Allocator reading: retail's
// tested block is a one-block scratch value in rotation (EDX) and the argument a second load that a late pass turns
// into `mov esi, edx`; here every second read the optimiser can see through joins the tested value before allocation
// (one candidate with three references, ESI by its argument preference). Forms for the release call's group, the test
// keeping the block local: a 64-bit read of the field truncated back to a pointer (the form that matched 0xbd090's
// index) at the field's address 27, at the cache block's byte offset 27, through a byte-pointer cast of the field's
// address 27, named in a long first 27, with the test reading the field 27 (all the same code as the base); a 64-bit
// read of the job and block fields shifted down 32 bits, signed or unsigned, 126 (298 B: a real 64-bit shift), with
// the test reading the field 126; a 4-byte `memcpy` of the field into a group local 27 (same code); round 85's field
// pointer taken before the loop re-measured 14 (266 B), with the wide read through that pointer 14, with the group
// and the base named in that order in the arm 14 (same code each: the arm's own load still follows the pool data load);
// the roles reversed, the linked test through the wide read with the argument reading the field 27, with the block
// local kept for the argument 27 (same code as the base).
// M3 lane 4 r281 (fast screen with 0x12e210, 0x223e00 and 0x12de70, all MATCH each run; control 27): the loop as
// `for (;;)` with the busy test as a break 27 (same code); the release through a file-local inline taking the block
// index and fetching the block again through the pool (the busy sibling's spelling), the test on the field, 115
// (293 B); the arm's test and argument both through the cache-block getter 114 (291 B); an inline linked-test predicate
// taking the cache block, for the arm and the tail, with the argument read from the field 27 (same code); the release
// base named as a dword sum in the arm with the call on the field 27. No callee under this function is built outside
// link-time code generation except library code. Still BLOCKED-BY 0x223e00.
// Cleanup via the geometry section offset 27, via one geometry block 51. Whole cache entry
// at release 115, also 115 with the typed offset. One entry for test and release 113. Entry
// returned by value for release 115, for test and release 139. Typed section-clear operation
// 51, with returned release entry 115. Linked group/base output query 41 with either offset
// spelling. Wait returning the block for cleanup 51. The whole-entry copy allocates stack space.
// The linked-group test still loads ESI directly. Salt-checked cache and physical lookups 145/208, physical
// lookup by absolute slot 170. Resource base from the installed section root 101, with the group read at
// each use 101, with a common section accessor for release and cleanup 101. Pool iterator for the cache
// entry 72, also using its handle for the busy test and release 85. Salt-checked physical lookup by the
// geometry handle 164.
// The root with a fresh group read gives the EDX test, EDX-to-ESI copy and ECX cleanup load, but uses
// the section offset for the base instead of the allocator's page offset (233 bytes).
// Polling by the installed geometry handle or using it for all physical operations 99/85.
// Polling the allocator callback with incoming or installed handle 64/104. Cache-salted release 100,
// also polling that cache handle 97. Paired physical slot from the cache position 115.
// Physical-pool salt at entry 119. Consume the installed handle at detach 73.
// Detaching by the installed handle recovers the cleanup ECX test and EDX flag clear. The loop still loads ESI directly.
// A linked-group pass that releases while busy and clears the root on the terminal poll 98. Deferring the
// selected section clear 101. Draining only nonempty groups in the original or terminal-poll loop 49/112.
// Scaling the page number by page size in the original, nonempty or terminal-poll loop 55/72/110.
// Deferring the section owner or clearing the whole section pointer record on the final poll 102/95. All
// still test the linked group in ESI. The shared terminal pass emits just one linked-flag read.
// Returning the group with its base, first page or allocation after the linked test scored
// 54/53/56. Moving the linked test into those lookups scored 55/90/64. Resolving the base or
// allocation from the cache entry in the arm scored 54/56, the optional base with a terminal owner 64.
// Forming the three pairs at the call scored 41/41/35. Inlining the optional base or page lookup
// scored 55/90. Returning the base or allocation before the group scored 54/56. The base pair with
// a terminal owner, field-based aging, a clock snapshot or field aging and a terminal owner scored
// 50/83/54/80. Returning the group and base recovers the EDX test and EDX-to-ESI copy, but swaps
// the cache and page-offset register homes and delays the copy until after the shift.
// Accessing the installed header as geometry or as a fixup group scored 27, with the same views
// in cleanup 51. Returning the owner and linked flag together scored 94, also in cleanup 107.
// A boolean owner query scored 27, in both phases 51, returning only a linked owner 51.
// The two header views in the returned link state scored 94/107. Returning the group and
// installed section for the two phases scored 134. The owner and flag return adds an eight-byte frame.
// Carrying the linked group, owning cache entry, physical allocation, or group and resource
// address across task-count publication scored 78/51/84/86. Clearing an optional terminal
// section with those forms scored 77/63/83/89. The entry reaches EDX on the 51 form, but
// the linked flag is read before the count store.
// Using each busy poll to supply a cache entry for the link test and release scored 89, also 89 with a
// fresh installed-group read. Draining the last observed group or cache entry before the next poll scored
// 85/69, carrying its first page, allocation, or completed base 92/94/92. Using the cache entry as the
// polling cursor gave 85/69 for a pending group or entry, or 77 returning the terminal geometry. The
// pending entry gives the ECX cleanup load but adds a null test before the release.
// Scanning busy polls up to the next linked group scored 115/72/76/84 with the busy result, geometry,
// cache entry or physical allocation. Carrying its address or first page out of the scan 85/82, testing
// the selected group in the scan condition 111, using the idle header for the section clear 79.
// Returning the linked group with an address, first-page or allocation output 58/57/55, returning the
// allocation with a group output 40. Testing linkage in the caller before returning either release input
// 27 in all four forms. Linked entry with address output 41, allocation with entry output 40.
// Sharing the absolute slot between the two pools 27. Geometry paired with the full handle or the slot
// at release 27/27, returned together 73/95. Cache entry paired with the handle 27, returned with the
// slot 114. Keeping that entry from callback entry with its handle or slot 87/97.
// Group paired with the backing window, page shift, byte displacement or first-page field address
// 42/46/45/42, returned together 60/44/54/55. Returning shift first 44, using the returned geometry
// for the link test in either field order 34/34. Returning the allocator before or after the geometry
// 42/42, also testing linkage through the returned geometry 38. The displacement return copies EDX
// to ESI after the shift. The shift return copies EAX to ESI before the pool data load.
// Admitting the physical pool or its rows by the link flag scored 50/52 with either group read.
// Capturing the pool or rows with the group in the arm scored 50/51, returning either pair in
// either order 26, returning it before the link test 42. Returning the tested group or using
// one allocator for the pool and shift scored 26 in all three forms. Returning pool and shift
// with a retained or reloaded group scored 56/56, with row storage and shift 52/52. Returning
// geometry with pool and shift or with rows and shift scored 56/52, direct captures 53/53.
// Keeping the physical row displacement from the clock scored 27, also 27 in a local group
// and displacement pair. Returning the displacement with the installed or tested group, or
// computing it from the handle on return, scored 53/53/53. Returning the pool position scored
// 41, capturing or returning the pool, group and row displacement 50/53.
// NOT kept: the 26 forms exchange the cache entry and row displacement between EBP and EDI,
// and copy EAX to ESI after the pool data load. Retail copies EDX before that load.
// Addressing the group by slot in the captured cache array scored 24 in either direction of the two reads.
// Recovering the slot from the cache row, clock row or release row scored 150/164/157, using the installed
// handle 131, and resolving both release inputs through paired rows 170/147. Capturing the cache storage
// with the clock scored 113/166. Capturing it after the entry lookup scored 111, before the lookup 14.
// NOT kept: the 14 form uses two paths to the same group and is one byte long. It tests EDX and reloads
// ESI from the row after the physical table load. Retail copies EDX to ESI before that load.
// Publishing a task count paired with geometry, the cache row or the handle scored 121/123/142. Reading
// the group again after that publication scored 129, through the captured table 147. A paired allocator,
// linked flag or independently tested owner scored 122/132/127. Constructing the indexed group with a
// base, allocation, physical pool or allocator scored 136/135/118/134, returning those pairs 131/127/127/131.
// Selecting the physical slot by linkage at the test, cache lookup or clock lookup scored
// 93/93/93, using it for both release rows 97. Selecting the row displacement there scored
// 58/58/58/48. Guarding release by the first-page field, physical row or allocator scored
// 59/51/43 with either the tested or installed group. Selecting the cache owner for release
// scored 49 from either installation path, for release and unlink 56/56. Selecting the
// installed geometry field scored 61/64 for release and 67/85 for both phases. The 61 loads
// the geometry into EDX but tests the installation pointer too.
// Testing a linked section pointer with the tested or reloaded owner scored 50/50, also using
// the pointer for cleanup 62/62. A signed displacement with an absence value scored
// 53/53/71/71. A snapshot of the displacement and linked flag scored 27/27/27/27.
// The paired cleanup keeps the cache row in EDI and the terminal owner in ECX but loads the
// short before the branch. Selecting the displacement field's address scored 49/49/67/67,
// taking a value copy of the complete geometry header 121/121/153/153 with a 0x24 frame.
// Publishing the task count and returning the tested owner, the owner for a separate group
// read, the linked flag or the linked group scored 27/27/27/46. Supplying the count to the
// observation scored 27/27/27/46. A guarded short displacement, an eager or guarded long,
// and an offset-field pointer paired with the flag scored 39/124/148/127. A terminal link
// query with a short or long displacement output scored 51/50.
// M3 lane 5 r289 (fast screen with 0x12e210 and 0x223e00, both MATCH each run; control 27; round 85's field-pointer
// form re-measured 14 at 266 B). On the field-pointer form: the arm's pool and page shift named in locals in retail's
// read order (pool, shift, then the rows) 14 (same code: the rows are still loaded ahead of the shift and the group
// is a second load into ESI); the test's block in a named local with the arm reading through the pointer 14 (same
// code); the field bound to a reference instead of the pointer 14 (same code). The test and the arm both through
// the pointer 27 (the two reads merge again, main's code). On main: the loop's block local declared at function
// scope and assigned in the loop 27 (same code). Left on the 14 form: retail copies EDX to ESI after reading the
// shift and before loading the rows, ours loads ESI from the field after the rows. Body unchanged.
// M3 lane 14 r199 (fast screen with 0x12e210 and 0x223e00, both MATCH; control 27). Allocator view: the loop's block
// local ranks 44 under the task count (56); both take ESI, the local by its call-argument preference (ESI scores -1 with
// EDX, ESI, EDI, EBX and EBP free), so it loads straight into ESI, where retail loads EDX and copies it to ESI, as if ESI
// were not free there or EDX were preferred. Forms: the task count named and stored at once 27; the count declared bare
// ahead of the loop and assigned in it 27; the loop's block local renamed for its role 27; the local as a pointer to
// const (the cast at the release drops it) 27; the guard as `!= NULL` 27 (all five the same code). Re-measured (listed
// above): the local as a const pointer 27; the release argument re-read from the cache block 27; the local typed as the
// fixup group 27; the block read ahead of the task count's call and store 71 (the local holds ESI across the count loop
// and the count moves to EDI). Body unchanged.
// M3 lane 11 r210 (fast screen with 0x12e210 and 0x223e00, both MATCH each run; control 27): the release base's physical
// block indexed by the block's own cache block index (the apply sibling's spelling) 71; the physical block fetched
// beside the cache block ahead of the guard 27 (same code); that with the time fix written on the field 67; the loop's
// linked flag read into a named bool before its test 27 (same code); re-measured: the time fix on the field alone 45.
// Body unchanged.
// M3 lane 7 r285 (fast screen with 0x12e210 and 0x223e00, both MATCH each run; control 27, round 85's field-pointer form
// re-measured 14 at 266 B). Reading of retail's arm: its `mov esi, edx` is a register copy present when the code was
// scheduled (the pool data load into EDX waits for it, and the page shift and the blocks pointer loads are hoisted above
// it), so the release call's group was a separate value copied from the test's block before the base was computed; ours
// gives the block one value in ESI, and the field-pointer form a second load after the base. A forced-ranking search of
// 24 single decisions on main: none below 27 (the block local in EDX alone 40). Forms: the test on the field and the
// call reading the field again with the base named in the arm 27; the loop as a do-while under an if on the same test
// 27; on the field-pointer form the base named ahead of the call 14 (same code); the arm as `if (!linked) continue;`
// 27; the base as `g_4e6494 + (offset << shift)` 27 (the 27s the same code). Body unchanged.
// M3 lane 8 r293 (fast screen with 0x12e210, 0x223e00 and 0x12de70, all MATCH each run; control 27, the each-use loop
// with a tail block local re-measured 51). On that 51 form: the release argument under its own null select (`block ?
// group : NULL`) 51; the release base named first, then the group named from a second read 51; the arm as a
// conditional-expression statement 51; the page shift named in the arm 51 (the four the same code: none is a second
// use that survives). On main: the release base named in the arm ahead of the call 27; the loop's local typed as the
// fixup group with its linked byte tested by offset 27 (same code each). Body unchanged; still BLOCKED-BY 0x223e00.
// M3 lane 6 r303 (fast screen with 0x12e210 and 0x223e00, both MATCH each run; control 27): the object time read once
// into a local for the compare and the step-back store 27; that with the guard's time field taken straight from the
// physical-block getter (no physical-block local) 27; the getter form alone 27; the time local with the loop's test and
// release argument read from the field at each use 27; no physical-block local with the each-use loop 27 (all the same
// code: the loop's block still loads straight into ESI). Body unchanged; still BLOCKED-BY 0x223e00.
// M3 lane 12 r244 (fast screen with 0x12e210, 0x223e00 and 0x12de70, all MATCH each run; control 27): the loop's block
// local declared ahead of the loop and assigned in it 27; the busy loop as `for (; busy; )` 27 (both the same code); the
// guard's compare with the object time first 28; the tail's pointer written out at each of its two stores 46 (272 B); the
// time fix as `*local_0 - 1` 57. Body unchanged; still BLOCKED-BY 0x223e00.
// M3 lane 6 r304 (fast screen with 0x12e210, 0x223e00 and 0x12de70, all MATCH each run; control 27): the guard's
// step-back as `(*local_0)--` 57; that with round 85's field-address read for the loop's release argument (the test
// on the field) 62 (267 B); the loop's test and release argument both through the cache-block getter, as matched
// 0x12e210 reads its block, 114 (291 B: the pool reloads after the calls), with the guard through the getter too 94
// (273 B); the loop reading the field at each use with the `(*local_0)--` step-back 57. Body unchanged; still
// BLOCKED-BY 0x223e00.
// M3 lane 12 r245 (fast screen with 0x12e210, 0x223e00 and 0x12de70, all MATCH each run; control 27): the release
// argument alone through the cache-block getter, as the busy sibling 0x12e210 passes its block (the test on the block
// local) 115 (293 B, +0x1); the tail's linked test through the getter 113 (289 B, +0x1); the release base's physical
// object named in the arm 27; the time fix's physical object named once for the compare and the store 27; the busy
// loop with its result in a `for` variable 27 (the 27s the same code). Body unchanged; still BLOCKED-BY 0x223e00.
// M3 lane 2 r212 (fast screen with 0x12e210 and 0x223e00, both MATCH each run; control 27). Round 177's reading (the
// arm uses the block twice) taken further: a second arm use that leaves no instruction of its own. On the each-use
// loop with a tail block local (re-measured 51) the release base with an added term: the block's own index field
// (round 177's diagnostic, wrong code) 41 at 272 B, the test's block in EDX and `mov esi, edx` in retail's place; the
// pointer difference of two reads of the block field 18 at 266 B (the term folds, the test's block goes to EDX, but
// the arm then loads ESI from the field again after the pool data, as round 85's form does); the index field times
// zero 51; `(block == block ? 0 : 1)` 51; `(block ? 0 : 0)` 51; the group argument behind a comma expression that
// reads the block first 51; the base through a new inline helper with an unread block parameter 51 (the five the same
// code as the 51 form: each second read is gone before the arm's value is formed); the linked test as `linked &&
// block` 53 (267 B); `__assume(block != NULL)` in the arm 65 (EDI/EBP swap). On main's tail: the pointer-difference
// term 14 at 266 B (the same code as round 85's form), the index-field term 41 (272 B), and on main's loop local the
// difference between the local and a fresh read of the field 46 (271 B, a real `sub`/`add` pair). So a folded second
// read either vanishes early (one value, straight into ESI) or leaves a second load (two values, no copy); only a use
// that is still an instruction makes the copy. Body unchanged; still BLOCKED-BY 0x223e00.
// M3 lane 8 r297 (fast screen with 0x12e210, 0x223e00 and 0x12de70, all MATCH each run; control 27): the loop's block
// local assigned inside the linked test (`if ((local_1 = cache_block->block)->runtime_linked)`) 27; the same as a comma
// expression in the test 27 (both the same code as main: the assignment's value and the local are one value); one
// function-scope block variable assigned inside the loop's test and again inside the tail's test, the tail's pointer
// through it, 51; the each-use loop with the arm as `if (!linked) continue;` and a tail block local 51; one
// function-scope block variable for the loop's test and the tail with the release argument read from the field 51
// (the three 51s are the listed EDI/EBP swap with the loop's block straight into ESI). Body unchanged; still
// BLOCKED-BY 0x223e00.
// M3 lane 4 r323 (fast screen with 0x12e210, 0x223e00 and 0x12de70, all MATCH each run; control 27). Listing reading:
// the two builds have the same 265 bytes because each has one 2-byte copy, retail's in the loop arm (`mov esi, edx`)
// and ours in the tail (`mov ecx, edx`), where retail reads ECX once. Forms: the arm's group through a local two-view
// overlay (geometry block and fixup group pointers sharing one cell) written from the field, the test on the field, 27
// (same code: a scalar overlay folds like a cast, it is not a stored record); the arm's group through a pointer to
// member of the cache block 27 (same code); the each-use loop with the tail's block bound as an object reference for
// its test and pointer 51; the overlay form with a tail block local 51 (both the listed EDI/EBP swap); the arm also
// guarded by the block local's resource count (a second real use) 49 (272 B: the local keeps ESI, no split). Body
// unchanged; still BLOCKED-BY 0x223e00.
// M3 lane 16 r255 (fast screen with 0x12e210, 0x223e00 and 0x12de70, all MATCH each run; control 27): the whole
// guarded body as a new file-local inline routine taking (cache block, index) 285 (59 B: kept out of line, a call);
// that routine with the loop read at each use 285 (the same); the routine taking the index alone and looking the cache
// block up itself 319 (28 B, a call); the busy loop alone as a new file-local inline routine taking (cache block, index)
// 217 (128 B, a call); the each-use loop in that routine with a tail block local 219 (126 B, a call). The same five as
// `__forceinline` routines: 27, 27, 27, 27 (the same code as main) and 51 (the listed EDI/EBP swap). A routine boundary
// around the guard or the loop does not split the loop's block. Body unchanged; still BLOCKED-BY 0x223e00.
// M3 lane 6 r308 (fast screen with 0x12e210, 0x223e00 and 0x12de70, all MATCH each run; control 27): the time field
// bound as `long &` in place of the field pointer 27; the root record cleared by an aggregate zero assignment 75 (252 B);
// the guard written `cache_block->block != NULL` 27; the root record bound as a reference for its two stores 27; the
// loop's block and the time pointer given role names (`block`, `time`) 27 (the 27s the same code). Body unchanged; still
// BLOCKED-BY 0x223e00.
// M3 lane 6 r309 (fast screen with 0x12e210, 0x223e00 and 0x12de70, all MATCH each run; control 27): the time pointer and
// its fix in a `{}` block of their own 27; the physical block, the time pointer and the fix all in one `{}` block 27; the
// physical-block local `const` 27; the time pointer `const` 27; the time pointer taken straight from the getter with no
// physical-block local 27 (all the same code: the loop's block still loads straight into ESI). Body unchanged; still
// BLOCKED-BY 0x223e00.
// M3 lane 13 r221 (fast screen with 0x12e210, 0x223e00 and 0x12de70, all MATCH each run; control 27): the object's time
// read once into a `long` for the time fix's compare and store 27; the loop's test through the block local and the
// release call reading the field 27; the time fix as `--*local_0` 57 (first +0x23); the loop's block local declared
// at the guard's top and assigned in the loop 27 (the 27s the same code); one block local for all four tail uses
// (test, pointer, flag clear, index clear) 55 (first +0x9: the tail no longer re-reads the field after its stores).
// Body unchanged; still BLOCKED-BY 0x223e00 (the arm's missing second use of the block).
// M3 lane 5 r316 (reduced-image screen with 0x12e210, 0x223e00 and 0x12de70, all MATCH each run; control 27), looking
// for an argument value the loop's block is not merged with (what the held record copy gives): the release's group
// passed as the address of the block's first member 27; as the address of the re-read field's first member 27;
// through a `void *` cast 27; as `&local_1[0]` 27; as `&*local_1` 27 (all the same code: each folds back into the
// block). Body unchanged; still BLOCKED-BY 0x223e00.
// M3 lane 2 r223 (fast screen with 0x12e210, which MATCHES each run; control 27): the arm's block local declared
// `const` 27; the time fix as `*local_0 = *local_0 - 1` (the time pointer's own value) 57 (first +0x23); the arm's physical
// block named in a local for the release base 27; the tail's pointer record bound as a reference for its two stores 27;
// the arm's test on the field with the block local declared inside the arm for the call 27 (the 27s the same code).
// Body unchanged; still BLOCKED-BY 0x223e00.
// Filling the release inputs across the link test, geometry first, then the byte address, first page,
// allocation, page pool, allocator or page shift scored 41/41/35/50/27/46. Taking that physical input
// before the test and adding the group on success scored 48/44/38/42/30/34. The allocation gives the
// terminal ECX load but swaps EDI and EBP. The link test still uses ESI directly.
// M3 lane 11 r236 (reduced-image screen with 0x12e210, 0x223e00 and 0x12de70, all MATCH each run; control 27): the
// task count named in a `long` and stored from it 27 (same code); the tail's test, pointer and flag clear through one
// block local, the index clear reading the field, 53; the arm's release base from the guard's physical-block local in
// place of a fresh lookup 87 (the pool data is no longer re-read); the loop's and the arm's tests written `!= false` 27;
// the object time read once for the time fix's compare and store 27 (both the same code). Body unchanged; still
// BLOCKED-BY 0x223e00 (the arm's second use of the block).
// M3 lane 8 r310 (reduced-image screen with 0x12e210/0x223e00/0x12de70, all MATCH each run; control 27). Ranking: here
// the cache block ranks 22 (EDI) over the index*24 product 18 (EBP), as retail; on the each-use loop with a tail block
// local (re-measured 51; its tail is retail's exactly) the cache block drops to 16 (the tail's two pointer reads are
// gone: +6 and +8 in the last two blocks against +4/+16) and the product takes EDI. On that form, aiming at one more
// weight for the block or one less for the product: the physical block looked up at entry 51; the tail's block local
// declared bare at the guard's top 51; one block local read at entry and refreshed after the loop 51 (16/18 unchanged);
// the object time read once into a `long` 51; the time pointer taken straight from the getter 51. Body unchanged; still
// BLOCKED-BY 0x223e00 (the arm's second use of the block).
// M3 lane 15 r223 (reduced-image screen with 0x12e210/0x223e00/0x12de70, all MATCH each run; control 27): the loop's
// block local typed as the fixup group, cast back for the linked test, 27; the same local declared `register` 27; the
// block bound as an object reference, its address passed, 27 (the 27s the same code); the arm's physical block looked
// up through the block's own index field, as matched 0x12de70 does for its apply, 71 (265 B, first +0x9: a real load
// and mask, the loop's block still straight into ESI, the tail then retail's); the time fix's compare written
// object time first 28 (first +0x41). Body unchanged; still BLOCKED-BY 0x223e00 (the arm's second use of the block).
// @retail 0x12e290
void __stdcall function_12e290(long block_index)
{
	s_cache_block *cache_block = geometry_cache_block_get(block_index);

	if (cache_block->block)
	{
		s_physical_block *physical_block = physical_block_get(block_index);

		long *local_0 = &physical_block->time;
		if (*local_0 == physical_object_get()->time)
		{
			*local_0 = physical_object_get()->time - 1;
		}
		while (geometry_cache_block_busy(block_index))
		{
			async_globals.tasks_added = function_120bf0();
			s_geometry_block_info *local_1 = cache_block->block;
			if (local_1->runtime_linked)
			{
				fixup_group_release_resources((s_fixup_group *)local_1, (byte *)(physical_block_get(block_index)->offset << physical_object_get()->page_shift) + g_4e6494);
			}
		}
		if (cache_block->block->runtime_linked)
		{
			s_fixup_pointer *pointer = (s_fixup_pointer *)((byte *)cache_block->block + ((s_fixup_group *)cache_block->block)->pointer_offset);

			pointer->count = 0;
			pointer->pointer = NULL;
			cache_block->block->runtime_linked = false;
		}
		cache_block->block->cache_block_index = NONE;
	}
	record_pool_release(g_4e648c, block_index);
}

bool game_loop_running();
bool function_138840();
struct s_unknown_13bf00_flags_view
{
	byte unknown00[5];
	bool flag5;
};
struct s_unknown_13bf00;
extern s_unknown_13bf00 *g_510c50;

bool g_47ff3c = true;

/* once the geometry cache has run low while playing a campaign, at most once
   a minute: tells the players and frees the cache */
// @retail 0x12e480
void function_12e480(void)
{
	if (g_47ff3c && g_4e64b0)
	{
		if (g_4e64a0 <= 0 && (!g_510c50 || !((s_unknown_13bf00_flags_view *)g_510c50)->flag5) && game_loop_running() &&
			g_4e6948->state == 1 && !function_138840())
		{
			dword time = GetTickCount();

			if (!g_4e64ac || time - g_4e64ac >= 60000)
			{
				long page_count = g_4e649c->page_count;

				if ((real)physical_memory_used_pages(g_4e649c, 5) / (real)page_count < 0.85f)
				{
					if (g_4e6948->state == 1)
					{
						function_24cdaf();
						main_print_message(local_player_first_index(), 0xf0006a3);
					}
					function_12e0c0();
					g_4e64a4 = 0;
					g_4e64a0 = 3;
					g_4e64ac = time;
				}
			}
		}
		g_4e64b0 = false;
	}
}

/* the geometry cache's frame: its memory's clock, the predicted blocks'
   requests and the low-memory message */
// @retail 0x12dd80
void geometry_cache_update(void)
{
	s_physical_object *physical = g_4e649c;

	if (physical)
	{
		if (physical->time == 0x7fffffff)
		{
			physical_memory_reset_time(physical);
		}
		else
		{
			physical->time++;
		}
		for (short i = 0; i < 8; i++)
		{
			physical->limits[i] = 0x7fffffff;
		}
		function_12dc10();
		function_12e480();
	}
}
