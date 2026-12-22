#include "unknown_11c920.h"
#if GAME_BUILD
#include "unknown_234c64.h"
#endif
#include "globals.h"
#include "unknown_19c1d0.h"
#include "data_array.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

// @flags /O2 /Gr

struct s_entry_b
{
	byte unknown00[4];
	long key;
	byte unknown08[0xb50 - 8];
};

struct s_entry_c
{
	long key;
	byte unknown04[0xc50 - 4];
	byte flags;
	byte unknownc51[0xc64 - 0xc51];
};

struct s_table_b
{
	long unknown00;
	long unknown04;
	long count;
	s_entry_b *data;
};

struct s_table_a
{
	long count;
	s_entry_a *data;
};

struct s_table_c
{
	long unknown00[4];
	long count;
	s_entry_c *data;
};

static s_table_b *get_table_b()
{
	s_tag_header_globals *globals = g_4e034c;
	s_table_b *table;
	if (globals->b_valid)
		table = globals->b;
	else
		table = 0;
	return table;
}

static s_entry_b *get_entry_b(s_table_b *table, long index)
{
	s_entry_b *entry = 0;
	if (table && table->count > 0)
		entry = table->data + index;
	return entry;
}

static s_table_a *get_table_a()
{
	s_table_a *table = 0;
	if (g_4e0350 && g_4e034c)
	{
		s_tag_header_globals *globals = g_4e034c;
		if (globals->a_valid)
			table = globals->a;
		else
			table = 0;
	}
	return table;
}

static s_entry_a *get_entry_a(s_table_a *table, long index)
{
	s_entry_a *entry = 0;
	if (table && table->count > 0)
		entry = table->data + index;
	return entry;
}

static s_table_c *get_table_c()
{
	s_tag_header_globals *globals = g_4e034c;
	s_table_c *table;
	if (globals->b_valid)
		table = (s_table_c *)globals->b;
	else
		table = 0;
	return table;
}

static s_entry_c *get_entry_c(s_table_c *table, long index)
{
	s_entry_c *entry = 0;
	if (table && table->count > 0)
		entry = table->data + index;
	return entry;
}

// @retail 0x19c1d0
void function_19c1d0()
{
	g_4ee4e8->valid = 0;
	g_4ee4e4->valid = 0;
}

// @retail 0x19c1f0
s_entry_b *function_19c1f0(long key)
{
	s_table_b *table = get_table_b();
	s_entry_b *result = 0;
	if (table)
	{
		long count = table->count;
		for (long i = 0; i < count; i++)
		{
			s_entry_b *entry = get_entry_b(get_table_b(), i);
			if (entry->key == key)
			{
				result = entry;
				break;
			}
		}
	}
	return result;
}

// @retail 0x19c270
s_entry_a *function_19c270(long key0, long key1)
{
	s_table_a *table = get_table_a();
	s_entry_a *result = 0;
	if (table)
	{
		long count = table->count;
		for (long i = 0; i < count; i++)
		{
			s_entry_a *entry = get_entry_a(get_table_a(), i);
			if (entry->key1 == key1 && entry->key0 == key0)
			{
				result = entry;
				break;
			}
		}
	}
	return result;
}

// @retail 0x19c320
s_entry_a *function_19c320(const char *name)
{
	s_table_a *table = get_table_a();
	s_entry_a *result = 0;
	if (table)
	{
		for (long i = 0; i < table->count; i++)
		{
			s_entry_a *entry = get_entry_a(get_table_a(), i);
			const char *a = strrchr(name, 0x5c);
			a = a ? a + 1 : name;
			const char *b = strrchr(entry->name, 0x5c);
			b = b ? b + 1 : entry->name;
			if (!strcmp(b, a))
			{
				result = entry;
				break;
			}
		}
	}
	return result;
}

// @retail 0x19c440
long function_19c440(long key0, long key1)
{
	s_table_a *table = get_table_a();
	long result = NONE;
	if (table)
	{
		long count = table->count;
		for (long i = 0; i < count; i++)
		{
			s_entry_a *entry = get_entry_a(get_table_a(), i);
			if (entry->key0 == key0 && entry->key1 > key1)
			{
				if (result == NONE || entry->key1 < result)
					result = entry->key1;
			}
		}
	}
	return result;
}

// @retail 0x19c4e0
long function_19c4e0(long key0)
{
	s_table_a *table = get_table_a();
	long result = NONE;
	if (table)
	{
		long count = table->count;
		for (long i = 0; i < count; i++)
		{
			s_entry_a *entry = get_entry_a(get_table_a(), i);
			if (entry->key0 == key0 && entry->key1 != NONE && result <= entry->key1)
				result = entry->key1;
		}
	}
	return result;
}

// @retail 0x19c580
long function_19c580()
{
	long result = NONE;
	s_table_c *table = get_table_c();
	if (table)
	{
		long count = table->count;
		for (long i = 0; i < count; i++)
		{
			s_entry_c *entry = get_entry_c(get_table_c(), i);
			long key = entry->key;
			if (key != NONE && (result == NONE || key < result))
				result = key;
		}
	}
	return result;
}

// @retail 0x19c5f0
s_entry_c *function_19c5f0(long key)
{
	s_table_c *table = get_table_c();
	s_entry_c *result = 0;
	if (table)
	{
		long count = table->count;
		for (long i = 0; i < count; i++)
		{
			s_entry_c *entry = get_entry_c(get_table_c(), i);
			if (entry->key == key)
			{
				result = entry;
				break;
			}
		}
	}
	return result;
}

// @retail 0x19c670
s_record_pool *function_19c670()
{
	s_table_b *table = get_table_b();
	s_record_pool *result = 0;
	if (table)
		result = g_4ee4e8;
	return result;
}

// @retail 0x19c6a0
s_record_pool *function_19c6a0()
{
	s_table_b *table = get_table_b();
	s_record_pool *result = 0;
	if (table)
		result = g_4ee4e4;
	return result;
}

// @retail 0x19c7c0
bool __stdcall function_19c7c0(long a, long b, const void *context)
{
	bool result = a > b;
	return result;
}

// @retail 0x19c7d0
long __stdcall function_19c7d0(long a, long b, const void *context)
{
	return a - b;
}

// @retail 0x19c970
const char *function_19c970(long campaign_id, long map_id)
{
	const char *path = 0;
	if (campaign_id == NONE)
	{
		s_entry_c *level = function_19c5f0(map_id);
		if (level)
			path = (const char *)level + 0xb4c;
	}
	else
	{
		s_entry_a *level = function_19c270(campaign_id, map_id);
		if (level)
			path = level->name;
	}
	return path;
}

// @retail 0x19c9a0
int __cdecl function_19c9a0(const void *a, const void *b)
{
	s_entry_c *x = function_19c5f0(*(const long *)a);
	s_entry_c *y = function_19c5f0(*(const long *)b);
	if (*(long *)((byte *)x + 0xc4c) > *(long *)((byte *)y + 0xc4c))
		return 1;
	return *(long *)((byte *)x + 0xc4c) < *(long *)((byte *)y + 0xc4c) ? -1 : 0;
}

/* the sort routines (src/array_sort.cpp) */
#include "array_sort.h"
typedef long (__stdcall *t_search_4byte_compare_function)(long, long, const void *);
long binary_search_4byte(long key, const long *base, long count, t_search_4byte_compare_function compare, const long *context);

/* the elements of the data arrays these functions fill (8 bytes) */
struct s_level_datum
{
	short identifier;
	bool flag;
	byte unknown03;
	long value;
};

static inline s_level_datum *level_datum_get(s_record_pool *data, long index)
{
	return (s_level_datum *)(data->data + index * sizeof(s_level_datum));
}

// @retail 0x19c6d0
void function_19c6d0(s_record_pool *data, long key0)
{
	long values[20];
	s_table_a *table = get_table_a();
	long count = 0;

	if (table)
	{
		for (long i = 0; i < table->count; i++)
		{
			s_entry_a *entry = get_entry_a(get_table_a(), i);

			if (entry->key0 == key0 && entry->key1 != NONE)
				values[count++] = entry->key1;
		}
	}

	c_array_sorter sorter;
	sorter.sort_4byte(values, count, function_19c7c0, 0);
	record_pool_release_all(data);
	for (long i = 0; i < count; i++)
	{
		long datum_index = record_pool_allocate(data);

		if (datum_index != NONE)
			level_datum_get(data, datum_index & 0xffff)->value = values[i];
	}
}

// F575 lead (held, not kept): a second byte match (65 -> 0, 393/393) reads the flagged key into a local ahead of
// the count update and writes the walk as a file-local cursor holding the pool and a signed slot, whose start and
// advance both compare the slot with the stored pool's high_water_index (the bitmap test also through it). Read
// through the local parameter the bound merges again. The cursor re-implements the shared record-pool walk for this
// one site, so it is held as a per-site twin. Open test: the same cursor as the shared walk in data_array.h at every
// walk that now re-reads the bound through a volatile read (0x123680, 0x1fb510, 0x1fb6f0, 0x6b4a0, 0x6b950,
// 0x12ddd0); if those still match with the volatile reads gone, the walk is a real form. Body unchanged at 65.
// AC708 lead (held, not kept): a byte match (65 -> 0, 393/393) comes from reading the flagged key before the count
// update plus a scan whose bound is read from the field on entry and, after each free slot, through a pointer to
// the same field captured before the loop. Reading the field directly at both points scores 51 (+0x11d); the
// pointer only shapes the reload, so the match is held as a steering form. A real-form cause for retail's reload
// after a free slot is the open question.
// score 65 (was 108): GB r28 kept a two-field counted stack `s_flagged_keys` (`long count; long elements[50];`) with
// `long index = flagged.count; flagged.count = index + 1; flagged.elements[index] = entry->key;` and the callers'
// `long temporary;` for `sort_4byte` (108 -> 65, +0x91, 400/393 B, sub esp 0x198, ret 4, all peers including 0x19c190
// and 0x19c6d0 MATCH). The struct places `flagged.count` at [esp+0x14] directly ahead of `flagged.elements` at
// [esp+0x18] (below `keys` at [esp+0xe0]), prevents caching `flagged.count` across `sort_4byte`/`binary_search_4byte`
// (freeing ESI in Loop 3), and borrows EBX in Loop 1 with a `[esp+0x1ac]` reload of `data` so `data` wins EBX from
// entry while staying a stack parameter (`ret 4`). Remaining diffs: 4-instruction order of `entry->key` load vs
// `flagged.count++`, `ecx`/`edx` swap at `qsort`/Loop 2/`sort_4byte`, and Loop 3 hoisting `data->high_water_index`
// into EDI where retail reloads `[ebx+0x38]` inside the inner bitmap loop.
// Earlier at 108 (was 119): retail keeps the pool parameter in EBX from entry (the allocator's first pass; ours
// colours it only in its second pass, from the release call on, after its first-pass priority ends at -40 with -72 of
// live-not-referenced blocks across the first loop), borrows EBX for the flagged count (kept in memory, so a zero
// register serves the zero store and tests), passes sort_4byte a separate scratch slot shared with the spilled valid
// flag, and places the flagged keys below the sorted keys in the frame. M3 lane 13 r160 (fast; control 108): the
// flagged keys renamed to sort after the sorted keys 108 (same code: the frame order does not follow the names); the
// walk's iterator declared and set up at the top 123 (frame 0x1a4: the iterator goes to memory); a `long scratch;`
// declared at the sort_4byte call and passed in place of the count's address 149 (375 B); the two array stores split
// from their increments 108 (same code); the counts declared ahead of the table lookup 156 (371 B). All restored.
// M3 lane 6 r247 (fast): the callers' idiom for sort_4byte's unused first argument, an uninitialised `long
// temporary;` in its own block, 149 (375 B: frame 0x194; the flagged count is then spilled as in retail, but the
// hoisted valid flag takes EBX), the same declared bare at the call or at the top 149, with the counts declared ahead
// of the table lookup 157 (370 B); the two arrays declared the other way round 108 (same code; with the scratch
// 149). The allocator ranks the pool's first-pass candidate at -40 under the flagged count's -30 (with the scratch
// argument: -43 under the valid flag's -35); a forced raise to -34 changes nothing.
// GB r25 (fast with 9 peers MATCH, 18 fresh trials): data_find_index walk 200 (with temporary 188); direct
// data_next_absolute_index_inlined walk 125 (with temporary 146); shared loop index i 108 (with temporary 149, al=36;
// &i as sort_4byte arg 135, 393 B); long temporary = 0 at top 131 (393/393 B, frame 0x198, al=43: b_valid still takes
// EBX and flagged_count moves into EBX after loop 1); while loop 1/2 with temporary 149; data_iterator_new inline 149;
// iterator declared at top initialized late 149; interleaved flagged/keys 157; __stdcall with temporary 149; indexed
// datum store 149; for(table && i<table->count) / if(table=get_table_c()) 157; dword flagged 149. Body unchanged.
// M3 lane 1 r173 (fast with 0x19c6d0, 0x19c190; control 108): on the callers' `long temporary;` form (re-measured 149,
// 375 B) the allocator ranks the hoisted valid flag -35 and the globals pointer -36 above the pool -43; a forced-ranking
// search putting the pool at -34 gives retail's frame (0x198) and a shorter instruction distance but 152, because the pool
// then becomes a register parameter (no entry load from the stack, `ret` without 4) where retail keeps the stack parameter
// and loads it into EBX at entry. The two arrays have equal frame density (3 references each); retail's slot order needs
// its scratch slot at least as dense as the flagged count's. Forms: on the temporary form, the walk's datum declared in the
// while condition 149, the flagged count `unsigned long` 149, the entry key read once into a named local 152 (371 B); on
// this body the flagged count `unsigned long` 108 (same code), the named entry key 134.
// M3 lane GA r25 (25 fast trials with 0x19c6d0/0x19c190/0x19c5f0/0x19c580/0x19c7c0/0x19c7d0/0x19c9a0/0x19c120 MATCH unless
// noted; control 108 at 393/393 B, +0x11, al 43, mk 27; body unchanged): s_data_datum_iterator-style walk struct 108 (with
// temporary 149); sort_4byte(&datum_index, ...) 133 (393 B); sort_4byte(&data, ...) 142 (406 B, keeps ret 4 and 0x19c190
// MATCH but reloads data in loops 2-3); direct/ternary get_table_c 154/132 (breaks 0x19c5f0/0x19c580; direct+temp 153);
// PRIVATE linkage 108 (+temp 149); for(;;) break walk+temp 149; for(datum=next;datum;datum=next) walk 226 (476 B: hoists
// data at entry and xor edx,edx as retail, but changes data to register arg EAX and breaks 0x19c190 to 6); if(table &&
// table->count > 0) 108; entry->flags bitfield 108; direct datum store 108; 2x50 array frame order+temp 137 (383 B);
// unsigned long count 108 (breaks 0x19c6d0 to 2); data_find_index direct/in iterator helper 109/108 (+temp 149/149);
// drop dead iterator.datum_index init 108 (+temp 149); out-of-line record_pool_iterator_step 151 (368 B); if(table)+temp
// +find 157 (370 B); diagnostic high_water_index reload+temp 177 (348 B: promotes data to incoming EBX, breaking 0x19c190).
// GB r28 (58 fast trials with 8 peers MATCH unless noted; control 108 at 393/393 B, +0x11, al=43, mk=27; kept 65 plain-confirmed):
// `long temporary;` alone 149 (375 B), + early-return / while / direct `iterator->data` bitmap helpers 149/151/151, + scoped `keys` 147 (148 without temp), + table-first 149, + `continue` 149, + split `flagged_count` inc 137 (393 B, frame 0x198, ret 4, 0x19c190 MATCH; without temp 125), + Loop 2 `data->size` 136 (383 B, ret, breaks 0x19c190; with split inc 111 at 417 B, +0x33, ret 4, 0x19c190 MATCH), + `datum_get_absolute_inlined` 186, + `for` iter 230, + `data_iterator_next_calling` 153, + keys after flagged 135;
// counted stack `s_flagged_keys` + `long temporary;`: post-inc `flagged.elements[flagged.count++]` 153 (methods / flagged-first / table-first 153, without temp 154, pre-inc 152, Loop 2 `data->size` 142 breaking 0x19c190); kept split `long index = flagged.count; flagged.count = index + 1; flagged.elements[index] = entry->key;` **65** (400/393 B, +0x91, al=50, mk=9, all peers MATCH; `push_index()` / `push_ptr()` / `push_ref()` / `push_cref()` 65; 3-use `long key` 97 at 393 B); value-taking `s_flagged_keys::push(long)` (one-caller method, not kept) **51** (400/393 B, +0x11d: first 285 B through `sort_4byte` + epilogue + search tail byte-exact, al=39, mk=5; `data_find_index` / double-guard / inline-Loop-3 / `s_data_datum_iterator` / early-ret / `bitmap` local 50-51; `iterator->index` in loop 145; `while &&` 138; `for (index>=0 && ...)` 131; `>>` shift test 79); diagnostic non-hoisted `high_water_index` read on `s_flagged_keys::push` **0** (MATCH, all 9 match; not kept: `volatile` forbidden).
// M3 lane GA r30 (18 fast trials across 2 batches with 8 matched peers MATCH + 32 standalone CL.Exe/LTCG probes; control
// 65 at 400/393 B, +0x91; body unchanged): clean push-order variants without one-caller method: `flagged.count++` 65,
// `long *slot` 66, `flagged.elements[flagged.count] = entry->key; flagged.count++` / `++flagged.count` / `+= 1` 153
// (370 B), `index` store-then-inc 97 (393 B), 3-use `key` + store-then-inc 154, 2-use `key` inside `if` 97, both stacks
// as `s_flagged_keys` 198 (454 B); on GB28's `s_flagged_keys::push(long)` (51): `iterator` at top / `pool_iter_new` /
// `found` local 51, `bitmap` local 50, `while &&` / flat iter / `iterator->index` update 82 (outlined, 368 B), `index+1`
// latch 170 (350 B, breaks 0x19c190), bool out-param 58 (405 B). Standalone CL.Exe/LTCG probes confirmed all 14 flag
// sets (`/O2`, `/O1`, `/Ox`, `/Os`, `/Oa`, `/Ow`, `/G5`-`/G7`, `/Op`, `/Oy-`, `/arch:SSE`, `/Ob1`), cross-TU LTCG
// (`/O2`, `/O1`) and 18 non-volatile iterator/loop forms hoist `data->high_water_index` once `iterator` is scalar-promoted.
// GB r30 (21 valid fast trials + 1 diag, 8/8 peers MATCH unless noted; control 65 at 400/393 B, +0x91; body unchanged): on 65 base, store-before-inc `flagged.elements[flagged.count] = entry->key; flagged.count++;` 153 (370 B), split store-first 97 (393 B), one-use `long key = entry->key;` inside `if (entry->flags & 1)` 51 (+0x11d, 400 B, same 285 B prefix as `push`, not kept: one-use local), `s_static_stack<long, N>` shared with `0x19c6d0` 140 (breaks `0x19c6d0`); on `s_flagged_keys::push` (51), out-of-line `record_pool_iterator_step` 82 (368 B), non-inline `static` helpers defined after caller / `__forceinline` direct `iterator->data->high_water_index` / `bit_vector_test` / `for (;; index++)` break / `while` / `while-else` / `data_iterator_new` / `for (;;)` walk / `(unsigned long)` bound / `do ... while (++index < ...)` / iterator-class method all 51 (all still hoist `[ebx+0x38]` into `edi`), `for (datum = next; datum; datum = next)` 242 (476 B, breaks `0x19c190`), bool+out-param next 31 (395 B, drops retail's `cmp eax, -1; je` while still hoisting `edi`), diag `#pragma optimize("w", on)` 51. Retail scan confirms only 10/178 game bitmap loops reload `[reg+0x38]` (`0x19c7e0` is the sole unmatched one; 8 of the 9 matched ones rely on pre-existing `volatile` reads).
// GB r32 (14 valid fast trials, 8/8 peers MATCH; control 65 at 400/393 B, +0x91; body unchanged): on 65 base, `flagged.count = 0` before `count = 0` / `long temporary;` at top or before `qsort` or bare before `sort_4byte` / `{ datum; iterator; }` walk struct / direct Loop 2 datum pointer all 65; on `s_flagged_keys::push` (51): `{ datum; iterator; }` walk struct / `do { ... if (!datum) break; } while (true)` / `if (== NONE) continue` / named `mask`+`word` locals / `datum = NULL` all 51, `0x16b840`-style `high_water` local 53 (+0x117, hoists into `edx`), `&iterator.index` as `sort_4byte` arg 115 (437 B).
// M3 lane 3 r320 (h2m fast with 0x19c6d0 and 0x19c190 MATCH; control 65). Reading: retail's own out-of-line scan
// (0x16bc00) keeps the high-water index in a register, and its matched 0x16b840 re-reads it at the scan's latch while
// EDI already holds the same value, so retail's re-read here is the allocator not keeping the hoisted value (it reads
// the unchanged field again) rather than a missing hoist; ours ranks that value +20 and gives it EDI, and a forced
// decision to the bottom only moves it to ESI (65). Forms: the earlier separate flagged array and count re-measured
// 108 (still hoisted); `long index = flagged.count++;` 65; the iterator set up by an aggregate initialiser 65; the
// element store through `*(flagged.elements + index)` 65; the flagged arm storing `flagged.elements[index] =
// keys[count++] = entry->key` with the keys store in an else 106 (403 B); the flag test as `!= 0` 65.
// M3 lane 8 r249 (fast screen with 0x19c6d0 and 0x19c190 MATCH; control 65). Reading: retail's matched 0x16b840 re-reads
// the high-water index at its scan latch because all seven registers are busy in that loop; here
// a forced-ranking search taking the hoisted high-water value to -4 or -8 leaves 65 (a later pass still colours it), so the re-read
// needs the latch read not to be hoisted at all, not a lower rank. Forms: the walk's datum declared with a NULL
// initialiser 65; the search result named as a `long found` 65; the datum declared in the loop body 65 (same code);
// the dead `iterator.datum_index = NONE` store dropped 65; the iterator set up ahead of the sort_4byte block 67.
// M3 lane GA r37 (21 valid untried fast trials across 2 batches with 8/8 peers MATCH unless noted; control 65 at
// 400/393 B, +0x91; body unchanged): on 65 base, `flagged.count++; flagged.elements[flagged.count - 1] = entry->key`
// 152 (371 B), `flagged.elements[++flagged.count - 1]` 152, `*(flagged.elements + flagged.count++)` 153 (370 B),
// `keys[count++]` after flagged `if` 107 (393 B), `s_entry_c` 1-bit flag bitfield 65, iterator/datum declared before
// `sort_4byte` 65, `s_flagged_keys` constructor zeroing `count` 134 (393 B), Loop 2 datum address via `data->size` 76
// (401 B); on `s_flagged_keys::push(long)` (51, +0x11d, al=6, mk=5), `next_abs` taking `long &index` / non-inline
// `static next_abs` / early-return `while` / nested `if` `do-while` / `goto` scan / `s_record_pool const *` / `!(index
// >= high_water_index)` / direct `iterator->data` all 51 (still hoisting `[ebx+0x38]` into `edi`), `while (++index >= 0
// && ...)` 131 (breaks `0x19c190`), single outer `for` loop 151 (breaks `0x19c190`), pre-reading `data->data`+`data->size`
// before bitmap loop 147 (saturates all 7 registers yet still hoists `[ecx+0x38]` into `edi` and spills `data`),
// caching `flagged.count` before Loop 3 135, flat `result = NULL` init 132.
// GB r37 (12 untried fast trials with all 8 peers MATCH unless noted; control 65 at 400/393 B, body unchanged): on 65
// base, flagged declared before keys 65, slot ptr + flagged.count++ 66, unsigned long flagged.count 65, second
// get_entry_c call in flagged arm 201 (448 B), Loop 2 datum local 65, datum declared before iterator 65, ref-param
// iterator with direct return inside for 65; on s_flagged_keys::push(long) (51): 1u<< / div-mod-32 non-forced helpers
// outlined 82 (368 B), early-NONE return helper 47 (398 B, folds add edi,[ebx+0x44] while still hoisting edi),
// data_iterator_next_calling 170 (350 B, breaks 0x19c190), for-loop datum walk 242 (476 B, breaks 0x19c190).
// M3 lane 6 r257 (fast screen with 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0, 0x19c120, all
// MATCH; control 65). The one-use entry key local in the flagged arm re-measures 51 (+0x11d: the first 285 bytes then
// retail's; left only the scan, whose high-water read ours hoists into EDI where retail compares it from memory at the
// guard and reloads it at the latch, though EDI is free in retail's loop too). On it, all 51 (the scan unchanged):
// the iterator's data field set after its index fields; the flagged count zeroed ahead of the key
// count; one function-scope index for the first two loops; the walk's datum declared at the top.
// andrewnakas (#1617, 11-28; reduced image with stand-in headers, only this function changed; control 65): the walk's
// one difference left is the scan's bound. Retail compares [ebx+0x38] in the guard and loads it again at the latch (mov
// ecx, [ebx+0x38]; inc eax; cmp eax, ecx) with the bitmap pointer in EDX. Of about 200 retail scan loops of this shape,
// ten reload the bound at the latch: 0x16b840 in plain source (all seven registers busy there), and 0x6b800, 0x6b890,
// 0x123680, 0x12c530, 0x12d0a0, 0x12ddd0, 0x1fb6f0 and 0x1fb760 through main's older volatile iterator copies. A
// file-local copy of that iterator with a volatile high_water_index read gives 14; with the flagged key also read into
// a named local ahead of the count it is a MATCH (the local declared first or after index). Not kept: a new volatile
// copy of an existing helper is reverted, and the key local is match-only. Other steps: record_pool_iterator_step
// called directly 92, data_iterator_next_calling 169; on the volatile copy, elements[count++] = key with the key local
// 152, a push(long) method with elements[count++] 152 (taking const long & 152), a push(long) method with the
// three-statement body MATCH. Reading: the key's second read was a scratch temporary; as a named local it takes no turn
// in the eax/ecx/edx rotation, so the later temporaries move to retail's (edx at qsort, ecx then edx in loop 2, eax at
// sort_4byte). A compiler read/write barrier inside the scan gives the per-step bound read but also reloads the bitmap
// pointer each step, which retail does not. Their rework (#1617, 11-28): the walk written in the body, the scan as a
// guard plus do-while whose guard reads data->high_water_index and whose latch reads the same field through a one-use
// pointer (so the two loads are not merged), with the key local: MATCH; with the iterator kept and the pointer taken as
// &iterator.data->high_water_index also MATCH; with both reads through the pointer the load is hoisted again. Not kept:
// the guard plus do-while is the helper's for loop inverted by hand, and the two spellings of the bound steer the
// compiler. A match that keeps the helper's for-loop shape with one spelling of the bound would land.
// M3 lane GB r92 (14 compiled untried fast trials + 1 diagnostic with 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580,
// 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 all MATCH; control 65 at 400/393 B, +0x91; body unchanged): on 65 base,
// `int` `s_entry_c::key` 65, `int` `s_flagged_keys::count` 65, `dword` `flagged.elements` 65, `flagged.count++` after
// `index = flagged.count` 65, copying flagged value from `keys[count]` before `count++` 139 (384 B, +0x12). On the
// one-use key-local 51 base (+0x11d): `for` with body `index++` 51, `else { index++; }` 51, early-return `for` with
// body `index++` 51, `s_record_pool const &` parameter 51, single-arg `next_abs(iterator)` 51, non-forced inline
// `bit_is_set` helper 51, `for (;;)` with loop-scoped `datum` 51, negated bitmap test with `continue` in `for` 51 or
// `while` 51, diagnostic `#pragma inline_depth(1)` 51 (all still hoist `[ebx+0x38]` into `edi`).
// M3 lane GA r94 (20 compiled untried fast trials across 2 batches with all 8 peers 0x19c6d0, 0x19c190, 0x19c5f0,
// 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH each run; control 65 at 400/393 B, +0x91; body unchanged):
// on 65 base, bare `c_array_sorter`, top-declared `sorter`, split `keys[count]` + `count++`, `const` table/entry
// pointers, comma-subscript `flagged.count = index + 1`, prefix `++i` in Loops 1-2, and Loop 1/Loop 2 `continue`
// guards all tie 65 (same code); embedded `(flagged.count = index + 1) - 1` subscript 152 (371 B); Loop 2
// `(word)datum_index` 41 (393 B, NOT kept: width cast emits `movzx` instead of retail's `and eax, 0xffff` and drops
// the Loop 3 alignment pad). On the one-use key-local 51 base (+0x11d): reversed `high_water_index > index`, separate
// `long i` loop var, `s_record_pool *&` ref param, named `mask`, Loop 3 `continue`, and `for (index++; ...)` all tie
// 51 (still hoisting `[ebx+0x38]` into `edi`); `index - high_water_index < 0` 50 (399 B, strength-reduced);
// `result == NONE` in `for` condition 164 (432 B); `index != high_water_index` 140 (393 B); `while (++index < ...)` 52.
// Body unchanged at 65.
// M3 lane GB r95 (14 compiled untried fast trials with 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580, 0x19c7c0, 0x19c7d0,
// 0x19c9a0 and 0x19c120 all MATCH unless noted; control 65 at 400/393 B, +0x91; body unchanged): on 65 base,
// `(bool)(entry->flags & 1)` and `long *pcount = &flagged.count` tie 65, `long *slot = &flagged.elements[flagged.count++]`
// 66, hoisted `long *flagged_dst = flagged.elements` 122 (393 B). On the one-use key-local 51 base (+0x11d): `thiscall`
// subclass `next_abs`, non-static `inline` scan/iterator, `__forceinline` `bit_test(bitmap, index)`, direct-return `for`
// (no `result` local), `__forceinline` `get_hwm` getter, `while (true)` + `if (!datum) break;`, and single-spelling
// `long const *hwm` parameter all tie 51 (still hoisting `[ebx+0x38]` into `edi`); `while` + post-loop bound check
// and `while (index < high_water_index && !bit)` 138 each (393 B); template scan helper outlines at 170 (350 B, breaks
// 0x19c190). Body unchanged at 65.
// M3 lane GA r96 (20 compiled untried fast trials across 2 batches with all 8 peers 0x19c6d0, 0x19c190, 0x19c5f0,
// 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH throughout; control 65 at 400/393 B, +0x91; body unchanged):
// on 65 base, `s_entry_c const &entry`, `flagged.count += 1`, `++flagged.count`, and `long &cnt = flagged.count` all tie
// 65; `entry != NULL && entry->key != NONE` 112 (401 B); `s_flagged_keys *f = &flagged` 122 (393 B). On the one-use
// key-local 51 base (+0x11d): early `return` on NULL in Loop 3, cached `long *elems = flagged.elements`, byte-pointer
// flag write, `__forceinline` `dword bit` / `word_index`+`bit_index` / `const` slot-used helper / unsigned-index scan
// all tie 51 (still hoisting `[ebx+0x38]` into `edi`); plain `static inline` copies of those 4 helpers stay outlined at
// 82 (368 B); `__forceinline` compound `for (... && !bit)` scan 138 (393 B); early-return `data_iterator_next_inlined` on
// `index == NONE` or `index != NONE` 47 each (398 B, still hoisting `edi`, NOT kept). Body unchanged at 65.
// M3 lane GD r37 (11 compiled untried fast trials + 1 flag diag with all 8 peers 0x19c6d0, 0x19c190, 0x19c5f0,
// 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH unless noted; control 65 at 400/393 B, +0x91; body
// unchanged): on 65 base, precomputed `next_count = flagged.count + 1` before store 97 (393 B), `count++` after
// flagged `if` reading `entry->key` in both 87 (393 B, +0x35, al=17, mk=9). On the one-use key-local 51 base (+0x11d):
// 2-arg `next_abs(iterator->data, pool, index)` 53 (400 B), `index <= high_water_index - 1` 51, `has_bit(data, index)`
// 51, `long *index_ptr` scan param 51, `still_in_range(data, index)` 51, separate `start` guard then `index` loop 51,
// ternary `next_index = bit ? index : NONE` 133 (393 B), `bool next_abs_ref(data, start, long &out_index)` 41 (393 B,
// drops retail's `cmp eax, -1; je` while still hoisting `edi`, NOT kept), `binary_search_4byte(...) >= 0` 50 (399 B);
// diagnostic `/O2 /Ob1 /Gr` 210 (317 B, breaks 5 peers). Every non-volatile `for`-loop form still hoists `[ebx+0x38]`
// into `edi`. Body unchanged at 65.
// M3 lane GD r40 (29 compiled untried fast trials across 3 batches with all 8 peers 0x19c6d0, 0x19c190, 0x19c5f0,
// 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH unless noted, 0 caveats; control 65 at 400/393 B, +0x91;
// body unchanged): on 65 base (11 trials), 2-use `key` before `if` re-reading `entry->key` in flagged arm, comma RHS
// `(flagged.count = index + 1, entry->key)`, 2-use `long const &entry_key`, `level_datum_get(s_record_pool const *,
// long)`, explicit `(size_t)`/`sizeof(keys[0])`/`(unsigned long)` sort args, `TEST_FIELD_BIT(entry->flags & 1)`, split
// `cur_table = get_table_c()` local, and `PRIVATE` linkage all tie 65; `slot = &flagged.elements[flagged.count];
// flagged.count = flagged.count + 1; *slot = entry->key` 66; `s_flagged_keys flagged = { 0 }` 144 (401 B); store before
// `flagged.count++` 153 (370 B). On `s_flagged_keys::push(long)` 51 base (+0x11d, 18 trials): `c_bit_vector_view`
// wrapper 50 (400 B, moves `[ebx+0x48]` before `jge` while still hoisting `edi`); derived `hwm()` const method,
// pointer-to-member `data->*hwm_member`, `s_record_pool **pdata`, `iterator->index = index` in scan, `if (index >= 0 &&
// index < hwm)` wrapping `for`, direct `data` walk without iterator struct, `PRIVATE` linkage, moving `0x19c190` and
// `0x19c120` ahead of `0x19c7e0` (retail order), `index += 1` with `bool bit`, and `union`/`: 32` bitfield/sub-struct
// pool views all tie 51 (still hoisting `[ebx+0x38]` into `edi`); `high_water_index - index > 0` 53 (401 B);
// `__forceinline` `data_index_valid` in `for` condition 140 (380 B, emits `gcmp=1` by skipping loop inversion and
// reloading `bitmap` each step, breaks `0x19c190`); `switch` bit test 142 (384 B); `__forceinline` template typed
// iterator outlines at 161 (366 B); `bool found` in `for (... && !found)` 166 (429 B). Standalone CL.Exe/LTCG probes
// confirmed real 17-function `unknown_16b570.cpp` cross-TU LTCG without `/Ob1`, 19 cross-TU flag pairs, 18 extra CL
// flags (`/J`, `/GA`, `/GF-`, `/Gy-`, `/G3`/`/G4`, `/Zc:forScope`, `/Zp1`/`2`/`4`, `/QIfist`, `/Gs`, `/Oy-`, `/Ox`,
// `/O1 /Ot`, `/Og /Oi /Ot|/Os`), and non-store pointer ops (`&data`, reassignment, calls, two ptr locals) all still
// hoist `[pool+0x38]`, while C2 sets its per-base `has_const_offset_store` CSE-disable flag before redundant-store
// elimination (a forbidden self-store vanishes to 0 bytes yet reproduces `0x1fb6f0` verbatim without `volatile`).
// Full-binary scan across 11,162 matched game functions confirms 0 non-pool zero-call/zero-store loops have `gcmp=1` +
// latch reload. Body unchanged at 65.
// M3 lane GA r100 (16 compiled untried fast trials with all 8 peers 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580, 0x19c7c0,
// 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH unless noted; control 65 at 400/393 B, +0x91; body unchanged): on 65 base,
// `keys[count - 1]` 134 (393 B, +0x12); 4-byte `memcpy` into `flagged.elements[index]`, direct Loop-2 datum store,
// `flagged` declared after `table`/`count`, and `s_record_pool * const data` all tie 65 (same code); 2-caller
// `key_stack_push(&count, elements, value)` drops 0x19c7e0 to 51 (+0x11d) but breaks 0x19c6d0 (43, emitting `lea ecx,
// [ebp*4]; inc ebp` where retail 0x19c6d0 stores before increment). On the one-use key-local 51 base (+0x11d):
// `iterator->index++` ahead of scan, Loop-3 `pool` local, `__cdecl` and `__stdcall` `__forceinline` scan/iterator
// helpers, reversed `(1 << (index & 0x1f)) & *(data->bitmap + (index >> 5))`, early `if (index < 0) return NONE`, and
// `void *` pool parameter all tie 51 (still hoisting `[ebx+0x38]` into `edi`); `__forceinline` `iterator->index` loop
// 145 (382 B), outer `if`/`do-while` walk 242 (476 B, breaks 0x19c190), inlined `record_pool_next_used` walk 193
// (438 B). Body unchanged at 65.
// M3 lane GB r98 (32 compiled untried fast trials across 2 batches + 1 diagnostic + 608s permuter run, 64 tries; all 8
// peers 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH on every clean trial;
// control 65 at 400/393 B, +0x91; body unchanged): standalone compiler/LTCG probes disproved the earlier register-pressure
// hypothesis for matched 0x16b840 and isolated the exact C2 non-CSE rule: LICM never hoists from the conditional latch
// block after `break`, and any direct constant-offset store `[base+const] = ...` anywhere in the function (even before
// the loop or in an `else` branch, even under `/Oa`, and with free registers) disables Global CSE across `guard -> latch`
// on `base`, emitting `cmp idx, [base+0x38]` at the guard and `mov ecx, [base+0x38]; inc idx; cmp idx, ecx; jl` at the
// latch while still hoisting `[base+0x48]` (confirmed inside 0x19c7e0 via diagnostic `data->valid = 1` + direct scan:
// `gcmp=1`, latch reload emitted, 130 at 393 B, breaks 0x19c190, not kept); variable-offset stores, `memset`, stores via
// another pointer or `data->data`/`data->bitmap`, out-of-line calls under LTCG, and `it.data` copies all still hoist.
// Full-binary scan confirms all 9 retail `record_pool_iterator_step` reload loops share `gcmp=1` (0/158 hoisted loops do),
// including 4 zero-call/zero-store functions (0x6b800, 0x6b890, 0x123680, 0x1fb6f0). On 65 base: hoisted uninit `index`,
// renamed locals, `&keys[0]`/`&flagged.elements[0]`, `(entry->flags & 1) == 1`, shared function-scope `i`, typed
// `s_level_datum *` Loop 2 store, and Loop 1/Loop 2 `while` loops all tie 65; `long &slot` 66; anonymous
// `c_array_sorter()` 75 (frame 0x19c); Loop 2 pointer walk 84 (403 B); Loop 1 `do-while` 139 (393 B); counts before
// table or `if (s_table_c *table = ...)` 140 (393 B). On `s_flagged_keys::push(long)` 51 base (+0x11d): non-template
// 2-field/3-field iterator structs, `const`-method pool view, `void *` iterator, `for (;;)` top-break, macro `while`
// bit test, extracted `datum_at`, `!(high_water_index <= index)`, `do-while (datum != NULL)`, `const` pool local,
// `(data, datum_index, index)` init order, non-const `s_record_pool &` param, and `for`-init outer walk all tie 51
// (still hoisting `[ebx+0x38]`); `!(binary_search_4byte(...) < 0)` 50 (399 B, `js` vs retail `cmp -1`); template
// 2-field/3-field iterators outline at 156/161; `result = NULL` before `if` 132; ternary flag store 138. A 608s
// `--fast --anneal` permuter run (64 tries) found no valid body improvement (its 42-diff best relied on `volatile`,
// `word datum_index`, and constant locals, rejected). Body unchanged at 65.
// M3 lane GA r105 (28 compiled untried fast trials across 2 batches + 55 standalone CL.Exe/LTCG probes; all 8 peers
// 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH unless noted, 0 caveats;
// control 65 at 400/393 B, +0x91; body unchanged): on 65 base (12 trials), inherited `s_flagged_keys` header,
// `(signed char)entry->flags`, `int count`/`int i`, Loop 2 `if ((datum_index = record_pool_allocate(data)) != NONE)`,
// comma subscript `flagged.elements[(flagged.count = index + 1, index)]`, `table` declared before `keys`/`flagged`,
// and `flagged.count = flagged.count + 1` after `index` all tie 65; `c_array_sorter *ps = &sorter` 75 (400 B), Loop 2
// `datum_get_absolute_inlined` 130 (422 B), `if (count > 0)` Loop 2 133 (393 B), `flagged.count = 0` alone before
// `get_table_c()` 134 (393 B), Loop 1 `long *next_key` walk 155 (417 B). On `s_flagged_keys::push(long)` 51 base
// (+0x11d, 16 trials): inherited `c_level_iter` with ctor/dtor/`next()`, `s_record_pool_iterator &` ref scan/step,
// single-spelling `do-while` direct `return index`, `iterator->index` read before `iterator->data` (matching 0x16bb70),
// `(unsigned long)index >> 5` with `1u <<`, `*(byte *)&datum->flag |= 1`, `bool step_out_datum(iterator, &datum)`,
// `s_level_datum &d = *datum`, and `bool found = (binary_search_4byte(...) != NONE)` all tie 51 (still hoisting
// `[ebx+0x38]` into `edi`); `(unsigned long)index < (unsigned long)high_water_index` without `index >= 0` 47 (393 B,
// drops `test eax, eax; jl` for `jae`/`jb`, still hoists `edi`, NOT kept); `binary_search_4byte(...) + 1 != 0` 49
// (398 B, `inc eax; je` vs `cmp eax, -1`, still hoists `edi`, NOT kept); iterator init before `sort_4byte` 53;
// by-value iterator factory 67; `index / 32` & `index % 32` 71; Loop 3 `datum_get_absolute_inlined` 139; operator-based
// `for (c_pool_iter_op it(data); it; ++it)` 242 (476 B, breaks 0x19c190). Standalone probes confirmed 8-live-value max
// register pressure (and non-volatile 0x6b800/0x123680/0x12c530 models), cross-TU LTCG with `/d2inlT81` + `/O1`
// out-of-line callers for 0x19c7e0/0x1fb6f0 in both link orders, 17 more CL flag sets (`/GX`, `/EHa`, `/GS`, `/GR`,
// `/GT`, `/Op`, `/Ob0`, `/Oi-`, `/Og-`, `/Gd`, `/Gz`, `/Za`, `/Zp8`/`16`, `/arch:SSE2`, `/Zi`, `/vmg`), and 25+ alias/
// escape/pointer/inheritance/mutable/register constructs all still hoist `[base+0x38]`, while full-binary scan of all
// 11,326 retail game functions confirms 0 non-pool call-free/store-free loops emit `gcmp=1` + latch reload (either
// `mov+inc+cmp` or direct `inc+cmp [mem]`). Body unchanged at 65.
// M3 lane 14 r211 (fast screen with 0x19c6d0 and 0x19c190 MATCH; control 65): the flagged keys in a nested block of
// their own 65; the sorter, iterator and datum declared in one block for the sort and the walk 65; the flagged count
// and keys as a separate scalar and array (with the sorter member call) 149 (375 B: the key load then moves ahead of
// the count as in retail, but the frame is 0x194 and the pool loses EBX); the collection loop as a file-local inline
// helper filling the caller's arrays 277 (outlined, 0x19c190 then 6), as `__forceinline` 65 (same code); the walk through
// the real iterator step with `inline` on 0x16bb70's and 0x16bc00's definitions (both still MATCH) 65 (same code: the
// link's inlined copy keeps the bound in EDI like the header copy). Diagnostics: the walk's search call replaced by a
// plain compare 79 (the bound still in EDI); the header walk calling 0x16bc00 with `inline` on its definition 65.
// Body unchanged at 65.
// M3 lane GB r100 (14 compiled untried fast trials with all 8 peers 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580,
// 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH unless noted, 0 caveats; control 65 at 400/393 B, +0x91, al=14,
// mk=6; body unchanged): 2-caller `key_list_append` helpers shared with `0x19c6d0`: `long index = (*count)++;
// elements[index] = value` hits 51 (+0x11d, al=5, mk=4) on `0x19c7e0` but breaks `0x19c6d0` to 43 (`lea ecx,
// [ebp*4]; inc ebp` vs retail store-before-inc; also used for `keys` 132, `0x19c6d0` 43; `elements` first split 132,
// `0x19c6d0` 43); `key_list_next_index` ties 65 (`0x19c6d0` 43); value-returning `elements[count] = value; return
// count + 1` (and split `next`) keep `0x19c6d0` MATCH while scoring 97 (`393 B`) on `0x19c7e0`; direct
// `elements[(*count)++] = value` keeps `0x19c6d0` MATCH while scoring 153 (`370 B`) on `0x19c7e0` (confirming
// `0x19c6d0` and `keys` store before increment while `flagged` increments before store). Shared 2-caller
// `level_pool_populate` (Loop 2), 3-caller `entry_c_key` (`0x19c580`/`0x19c5f0`/`0x19c7e0`), and raw Loop-2 indexing
// all keep all 8 peers MATCH and tie 65. On `s_flagged_keys::push(long)` 51 base (+0x11d): two-pool iterator
// `(it, data)` without `volatile` and `level_iterator_new` tie 51 (still hoisting `[ebx+0x38]` into `edi`);
// early-return `iter_next_ws` 47 (`398 B`, folds `add edi, [ebx+0x44]`, still hoists `edi`); `s_flagged_keys`
// `sort()`/`contains()` methods 140 (`393 B`). Body unchanged at 65.
// M3 lane GA r110 (32 compiled untried fast trials across 2 batches + 1 restored cross-TU diagnostic + standalone
// CL.Exe/LTCG probes across 7 suites; all 8 peers 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580, 0x19c7c0, 0x19c7d0,
// 0x19c9a0 and 0x19c120 MATCH unless noted, 0 caveats; control 65 at 400/393 B, +0x91; body unchanged): on 65 base
// (13 trials), chained `count = flagged.count = 0` and `flagged.count = count = 0`, `long *slot = flagged.elements +
// index` after inc, `long *pcount = &flagged.count` with `index`, Loop 2 `*(keys + i)`, Loop 1 and Loop 2 `i += 1`,
// `byte flag` with `datum->flag = 1`, 4-field signature iterator (`signature = data->signature`), `&table->data[index]`
// in `get_entry_c`, and `qsort((void *)keys, (size_t)count, 4, ...)` all tie 65 (same code); iterator initialized
// before `record_pool_release_all` 78 (393 B, +0x12); template `c_static_stack_t<long, 50>` with `clear`/`count`/
// `get_elements`/`push` outlines its methods at 141 (402 B). On `s_flagged_keys::push(long)` 51 base (+0x11d, 19
// trials + 1 diag): non-template `s_flagged_keys` `clear`/`get_count`/`get_elements`/`push`, 4-field signature
// iterator, split guard `it->data->high_water_index` + `do-while` scan body, reference-member iterator
// (`s_record_pool &data`), inherited pool header base/derived split, `__based(data)` pointer to `+0x38`, `goto found`
// scan, `do { if (index >= hwm) return NONE; ... } while (1)`, `while` with `else { index++; }`, `byte flag = 1`,
// reversed `index * data->size`, and single-call `for` in Loop 3 all tie 51 (400/393 B, +0x11d, still hoisting
// `[ebx+0x38]` into `edi`); iterator init before `record_pool_release_all` 69 (393 B); `for (... && result == NONE)`
// with hoisted `bitmap` 138 (395 B); `for (... && index >= 0)` 130 (393 B, breaks `0x19c190`); `while (index >= 0 &&
// index < hwm)` 131 (393 B, breaks `0x19c190`); ternary `index < (data ? hwm : 0)` 131 (393 B, breaks `0x19c190`);
// nested `if (word)` 136 (393 B); ternary `(index >= 0 ? index < hwm : false)` 140 (380 B, breaks `0x19c190`, skips
// loop inversion). Restored diagnostic removing `/Ob1` from `src/unknown_16b570.cpp` and calling real
// `record_pool_iterator_step(&iterator)` in the reduced image keeps `0x16bb70`/`0x16bc00` and all 8 peers MATCH and
// ties 51 (gcmp=0). Standalone probes confirmed out-of-line `thiscall` `c_iter::next` reloads via `this` stores (lost
// on scalar promotion), and compound `&&` loops only rematerialize `[base+0x38]` under 7-reg saturation when `bitmap`
// is unhoisted; full-binary scan across all 11,326 retail game functions over all `jCC` and direct/indirect latch forms
// confirms 0 non-pool call-free/store-free `gcmp=1` latch-reload loops vs the 9 pool bitmap loops. Body unchanged at 65.
// M3 lane 7 r287 (fast screen with 0x19c6d0 and 0x19c190, both MATCH each run; control 65). Retail's walk re-reads the
// bound at the latch like the nine matched pool loops that do (eight of them through an older volatile read, which
// this round's rules no longer allow), so the forms here only aim at the first loop and the call setups: the flag
// test as `(entry->flags & 1) != 0` 65; the sorted-key store split from its increment 65; the flagged keys declared
// ahead of the sorted keys 65; `long index = flagged.count++;` 65 (all the same code); the second loop's handle
// tested as it is allocated 65 (same code); the table count read once into a local for the first loop's test 156
// (371 B, first +0x0). Body unchanged.
// M3 lane GD r45 (12 compiled untried fast trials with all 8 peers 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580, 0x19c7c0,
// 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH each run, 0 caveats; control 65 at 400/393 B, +0x91; body unchanged): on 65
// base, subscript-comma `flagged.elements[(flagged.count = index + 1, index)]` and Loop 2 `((s_level_datum *)data->data)`
// array cast tie 65, block-local `long *dst = flagged.elements` 122 (393 B), Loop 1 `long *dst_key = &keys[count]` 141
// (404 B); on `s_flagged_keys::push(long)` 51 base (+0x11d), iterator C++ ctor, `memset(&iterator, 0, sizeof)`, base-class
// subobject projection, `long const &hwm` local ref, swapped iterator `datum_index`/`index` stores, early-return `do-while`,
// and `s_record_pool *const data` iterator member all tie 51 (still hoisting `[ebx+0x38]` into `edi`), while by-value
// `make_pool_iterator(data)` scores 67 (401 B, +0xd). Body unchanged at 65.
// M3 lane 1 r226 (reduced-image screen with 0x19c6d0/0x19c190/0x19c5f0/0x19c580, all MATCH each run; control 65): the
// walk's datum declared in the while condition (`while (s_level_datum *datum = ...)`) 65; the first loop's entry from
// the local table (`get_entry_c(table, i)`, no second table lookup) 164 (353 B); the key test written `NONE !=
// entry->key` 65; the flagged index `long const` 65; the search test written `NONE != binary_search_4byte(...)` 65 (the
// 65s the same code). Body unchanged.
// M3 lane GB r110 (16 compiled untried fast trials with all 8 peers 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580,
// 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH each run, 0 caveats; control 65 at 400/393 B, +0x91, al=17,
// mk=9; body unchanged): on 65 base (11 trials), `flagged.elements[++flagged.count - 1]`, `flagged.count++;
// flagged.elements[flagged.count - 1]`, `flagged.elements[(flagged.count += 1) - 1]`, and `flagged.count =
// flagged.count + 1; flagged.elements[flagged.count - 1]` all score 152 (371 B, +0x12, promoting `flagged.count`);
// 2-use `long key = entry->key` inside `if (entry->key != NONE)` 97 (393 B, +0x35, al=14; with `++flagged.count - 1`
// 154 at 369 B); `unsigned long count` in `s_flagged_keys`, `s_entry_c const *entry`, `c_array_sorter sorter` at
// function top or without inner block, and aggregate `s_record_pool_iterator iterator = { data, NONE, NONE };` all
// tie 65 (same code). On `s_flagged_keys::push(long)` 51 base (+0x11d, al=6, mk=5; 5 trials): aggregate iterator
// init, reversed iterator init with `while`-declared `datum`, non-const `s_record_pool` subclass method scan, and
// top-level `sorter` all tie 51 (still hoisting `[ebx+0x38]` into `edi`); `iterator->index >= NONE` guard 52 (+0x117,
// `inc` vs `lea`, still hoisting `edi`). Body unchanged at 65.
// M3 lane GD r49 (11 compiled untried fast trials with all 8 peers 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580, 0x19c7c0,
// 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH each run, 0 caveats; control 65 at 400/393 B, +0x91; body unchanged): on 65
// base, `long const *key_ptr = &entry->key` at all 3 reads ties 65, `bool is_flagged = (entry->flags & 1) != 0` before
// `keys[count++]` 135 (400 B, +0x12), Loop 3 flag store via `level_datum_get(data, iterator.index)->flag = true` 57
// (393 B, NOT kept: recomputes `[ebx+0x44]+index*8+2` instead of retail `mov byte ptr [edi+2], 1` and still hoists
// `high_water_index`). On `s_flagged_keys::push(long)` 51 base (+0x11d): `level_datum_get(data, iterator.index)->flag`
// 43 (393 B, same non-retail recompute), `s_record_pool`-derived `thiscall` `next_abs`/`iter_step`, clearing
// `iterator->data = NULL` in `else`, 4-field `c_level_datum_iterator` (`begin` + `bool next`), loop-scoped `words =
// data->bitmap`, and `long &idx = iterator->index` + `dword bit <<= (index & 0x1f)` all tie 51 (still hoisting
// `[ebx+0x38]` into `edi`); `s_flagged_keys::find(long)` 140 (393 B); `while (index < hwm && !bit)` + post-loop `if
// (index < hwm)` 138 (393 B, still hoisting `high_water_index`). Body unchanged at 65.
// M3 lane GA r116 (26 untried compiled fast trials + 1 repro across 2 batches with all 8 peers 0x19c6d0, 0x19c190,
// 0x19c5f0, 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH unless noted, 0 caveats; control 65 at 400/393 B,
// +0x91; body unchanged): on 65 HEAD base (9 trials), `long const key` in `s_entry_c`, `const` `get_table_c`/`get_entry_c`,
// `struct` wrapper around `keys[50]`, `union { long count; dword ucount; }` in `s_flagged_keys`, `flagged` declared and
// zeroed before `keys`/`count`, macro Loop-2 datum address, `memcpy` Loop-2 store, `s_flagged_keys::operator[]`, and
// `do-while(0)` push macro all tie 65 (same code). On `s_flagged_keys::push(long)` 51 base (+0x11d repro, 17 trials):
// Loop-3 `memset(&datum->flag, 1, 1)`, Loop-2 `memcpy`, swapped `(index, data)` scan param order, `data[0].high_water_index`,
// raw `((long *)data)[14]` diag, `!(index < 0)`, single-spelling `s_record_pool *const *` via `&data` or `&iterator.data`,
// `hwm` functor, `void *`/`byte *` datum walks, and `s_record_pool &pool = *data` all tie 51 (gcmp=0, still hoisting
// `[ebx+0x38]` into `edi`); `index > NONE` 51 (+0x11a, gcmp=0); `memset(&iterator, -1, sizeof)` 66 (401 B, gcmp=0);
// by-value `struct { long index; bool ok; }` scan return outlines at 162 (420 B, gcmp=0); in-loop `k < 0 || k >= hwm`
// 131 (393 B, breaks `0x19c190`, gcmp=0); in-out `long *io_index` scan 31 (395 B, drops retail's `cmp eax, -1; je` while
// still hoisting `edi`, gcmp=0). Body unchanged at 65.
// M3 lane GD r51 (12 compiled untried fast trials with all 8 peers 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580, 0x19c7c0,
// 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH unless noted, 0 caveats; control 65 at 400/393 B, +0x91; body unchanged): on 65
// base, `__stdcall`, `unsigned long index`, comma test `(keys[count++] = entry->key, (entry->flags & 1) != 0)`, and
// single-field `s_flagged_key_elem` struct elements all tie 65 (same code), while `short index` scores 73 (+0x35). On
// `s_flagged_keys::push(long)` 51 base (+0x11d): `pool_hwm_ref` returning `long const &`, empty-step `for` with body
// `++index`, `__stdcall`, and iterator `long const *limit` member (single spelling `*iterator->limit`) all tie 51 (still
// hoisting `[ebx+0x38]` into `edi`); `index + 1 <= high_water_index` 53 (401 B); `s_record_pool *&data` iterator member
// 157 (416 B, still hoisting `[edi+0x38]`); tail-recursive `next_abs_rec` outlines at 132 (393 B, breaks `0x19c190`).
// Body unchanged at 65.
// M3 lane GA r119 (17 untried compiled fast trials + 1 repro with all 8 peers 0x19c6d0, 0x19c190, 0x19c5f0,
// 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH unless noted, 0 caveats; control 65 at 400/393 B, +0x91;
// body unchanged): on 65 HEAD base (10 trials), `word` and `dword` `s_entry_c::flags`, `keys[50]` declared after
// `flagged.count = 0`, and Loop 2 `datum_index & 0xffffu` all tie 65 (400/393 B, same code); `for (long i = 0; table
// && i < table->count; i++)` 134 (384 B); Loop 2 `datum_get_inlined` 181 (431 B, breaks 0x19c190); Loop 2 out-of-line
// `record_pool_lookup` 37 (393 B, +0x91, NOT kept: emits a call where retail inlines `level_datum_get` and still
// hoists `[ebx+0x38]` into `edi`); Loop 3 `data_find_index` 136 (449 B); Loop 3 `data_datum_iterator_next` 158 (368
// B); Loop 3 `record_pool_next_used` 159 (360 B, breaks 0x19c190). On the one-caller value-taking push 51 base
// (+0x11d repro, 7 trials): `__forceinline` class-template static stack still outlines its methods at 141 (402 B);
// Loop 3 `long value = datum->value` 140 (393 B); iterator init between `record_pool_release_all` and Loop 2 69 (393
// B); Loop 3 word-local `while` bitmap scan 138 (393 B); Loop 3 zero-word-skipping bitmap scan 140 (396 B); Loop 2
// `datum_get_inlined` 181 (breaks 0x19c190); scoped Loop 3 block ties 51 (400 B). Every trial still hoists
// `[ebx+0x38]` (`gcmp=0`). Body unchanged at 65.
// M3 lane GD r54 (19 compiled untried fast trials with all 8 peers 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580,
// 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH unless noted, 0 caveats; control 65 at 400/393 B, +0x91; body
// unchanged): on 65 base (10 trials), `flagged.count = (index = flagged.count) + 1`, raw `*(long *)entry`,
// composition `s_key_buf` inside `s_flagged_keys`, `union { long elements[50]; byte raw[200]; }`, Loop 2
// `s_level_datum &d` ref, explicit `&` comparator function pointers, ternary `(entry->flags & 1) ? true : false`,
// `((dword)entry->flags >> 0) & 1`, and `__forceinline` `get_table_c`/`get_entry_c` all tie 65 (same code);
// `flagged.elements[index = flagged.count] = (flagged.count = index + 1, entry->key)` 127 (393 B, +0x12). On
// `s_flagged_keys::push(long)` 51 base (+0x11d, 9 valid trials): functor iterator `operator()()`, smart-pointer
// `operator->()` pool wrapper, typed `s_level_datum *` next helper, and `datum->flag |= true` all tie 51 (still
// hoisting `[ebx+0x38]` into `edi`); `high_water_index - index >= 1` 54 (402 B), countdown `rem = high_water_index -
// index` 53 (401 B), hoisting `bitmap` ahead of `index >= 0` 53 (400 B, +0x117), conditional-assign `datum->flag`
// 138 (393 B, +0x0), and `s_data_datum_iterator` + free `__forceinline` step 137 (382 B, breaks `0x19c190` to 6).
// Body unchanged at 65.
// M3 lane 3 r370 (fast screen with 0x19c6d0 and 0x19c190, both MATCH each run; control 65): the flagged key stored
// at `elements[count]` then `count++` 153 (370 B, the count goes to a register); the flagged element stored ahead of
// the count store, `index` kept, 97 (393 B); the walk's search test negated with `continue` 65 (same code); loop 1's
// two tests as `continue` guards 65 (same code); the flagged push ahead of the sorted-key store 107 (393 B). Body
// unchanged.
// M3 lane 6 r305 (fast screen with 0x19c6d0 and 0x19c190, both MATCH each run; control 65). A forced compile that
// leaves the hoisted bound uncoloured on the one-use key-local form gives 56 and keeps the bound in a stack cell, not
// in a second read of the pool field, so retail's latch read is a load the optimiser never merged with the guard's
// (not a register that ran out). A survey of retail's 419 bitmap scans finds the ten re-reading ones beside hoisted
// walks of the same pool in the same file (0x123970 against 0x123680, 0x6b4a0 and 0x6b950 against 0x6b800 and
// 0x6b890, 0x12dba0 against 0x12ddd0, 0x1fb510 against 0x1fb6f0 and 0x1fb760), so the cause sits in the walking
// function, not in the pool or the file. Forms, all on the key-local 51 form: `data->valid = true;` through the
// function's own parameter ahead of the walk (diagnostic) 55 (401 B, the bound still merged); the same store through
// `iterator.data` in the walk (diagnostic) 54 (401 B, still merged); the same store through the step's own pool
// local, in the finished arm of a file-local copy of the header step (diagnostic) 32 (397 B: retail's guard compare
// from memory and its latch re-read appear, the store itself is the 4 bytes over); an iterator with its two indices
// as an array member and the bound read through the iterator 82 (368 B, the step outlined); the header iterator
// passed through one pointer local 51 (same code). Reading: only a constant-offset store through the very pointer
// local the scan reads its bound through stops the merge; the parameter and the iterator's field count as other
// symbols. Body unchanged at 65.
// M3 lane 11 r224 (fast screen with 0x19c6d0 and 0x19c190, both MATCH each run; control 65, the one-use key-local form
// re-measured 51). On the key-local form: the found arm's flag set through `level_datum_get(data, iterator.index)` 43
// (393 B; the bound still hoisted, the datum recomputed and the index in EDI), through `level_datum_get(iterator.data,
// iterator.index)` 43 (same code); diagnostics: the key count kept live across the walk 51 (the same scan: extra
// pressure does not stop the hoist), the pool passed to a call in the walk 66 (412 B, still hoisted). On main: the
// entry key read once into a local at the top of loop 1 for the test and both stores 97 (393 B: retail re-reads it
// for the flagged store); the flag set through `level_datum_get(data, iterator.index)` 57 (393 B, the scan still
// hoisted; a second path to the datum the step returned, a lead only). Body unchanged at 65.
// M3 lane 13 r216 (H2M_FAST with 0x19c6d0 and 0x19c190, both MATCH unless noted; on the one-use key-local 51
// form). The bound re-read is decided inside the walk's step: a store through the step's own pool pointer stops the
// merge, wherever it stands in the step (at its top or in its found arm the pool also becomes a register argument:
// 130 and 135, 0x19c190 6). A store there that the optimiser later deletes as redundant gives a byte MATCH (the fast
// check agrees) in a file-local copy of the header step: `data->valid = data->valid;` in the finished arm, the same
// with a bitfield or another field, or `data->maximum_count = iterator->index;` after the arm reads it. Not kept: a
// do-nothing statement in a copied helper, held as a patch; it says retail's step wrote through its pool pointer
// something the optimiser found redundant. Other forms: a store through the parameter or the iterator's pool field
// after the walk 56 and 56, a self-copy through either 51 and 51, a pool allocation call after the walk (either
// pointer) 60, a release call in the copy's finished arm 60, an empty inline taking the pool 51, a field address
// passed to an empty inline 51, the pool passed to the copy as its own parameter 51; the copy as plain `static
// inline` is outlined (82). Body unchanged at 65.
// M3 lane 16 r254 (fast screen with 0x19c6d0 and 0x19c190, both MATCH unless noted; control 65; on the one-use
// key-local 51 form). A `data->actual_count++` / `data->actual_count--` pair around the scan in a file-local copy of
// the header step (diagnostic) 151 (409 B, 0x19c190 6: the pair stays in the code and the pool becomes a register
// argument, so a paired update is not the store the optimiser deleted). On the 51 form, 51 each (the same code, the
// bound still in EDI): the step and its scan reading the pool through the iterator pointer at every use, with the walk
// holding the iterator through a pointer local; the finished arm taking its end index from the bound itself
// (diagnostic); the walk's flag store through a file-local inline setter taking the datum; that plus the second
// loop's value store through an inline setter taking the pool and the handle. Reading from retail's other walks: the
// re-reading walks sit beside walks in the same files that merge the bound (the two pending-read counters 0x123970
// and 0x12dba0 match with the plain header step), and 0x1fb6f0 with a plain bound read (diagnostic, its file
// restored) takes EBX for the pool and keeps the constant 1 in EAX (41), so retail's re-read there is not a register
// shortage either. Body unchanged at 65.
// M3 lane 1 r229 (H2M_FAST with 0x19c6d0 and 0x19c190, both MATCH each run; control 65 at 400 B). On main's body, 65
// each and identical code: the walk's iterator set up through a reference to it (`walk.data = data;` and the two NONE
// stores through the reference), the walk (iterator, datum and loop) in a block of its own, the iterator declared at
// the top ahead of `keys`, loop 1's NONE test as `if (entry->key == NONE) continue;`, the entry pointer typed const.
// None of them moves the bound merge or loop 1's key load. Body unchanged at 65.
// M3 lane 7 r291 (fast screen with 0x19c6d0 and 0x19c190, both MATCH unless noted; control 65 at 400/393 B). Forms: the
// walk through the existing datum iterator (data_iterator.h) with its scan inlined 65 (same code: the do-while scan
// still merges the bound); with its scan called 169 (350 B, 0x19c190 6); the existing calling step
// data_iterator_next_calling 169 (the same); the counted stack declared ahead of the key array 65 (same code);
// diagnostic, restored: the flagged element copied from the key array's new entry 134 (393 B). Body unchanged at 65.
// M3 lane 4 r325 (H2M_FAST with 0x19c6d0 and 0x19c190, MATCH unless noted; control 65). On the one-use key-local
// form: the walk through the remembering datum iterator (data_iterator.h, scan inlined) 51 (same scan, bound still
// hoisted); the second loop's handle narrowed as `(word)datum_index` 28 (393 B: the walk's alignment pad and jump go,
// leaving retail's latch re-read and the `movzx` for retail's `and eax, 0xffff`; two match-only forms, a lead only);
// the walk by absolute index through data_next_absolute_index_inlined with level_datum_get 193 (435 B); the walk's
// search and flag both through `level_datum_get(data, iterator.index)` 128 (393 B, 0x19c190 6); that with the narrowed
// handle 125 (0x19c190 6). Body unchanged at 65.
// M3 lane 11 r227 (H2M_FAST with 0x19c6d0 and 0x19c190, both MATCH each run; control 65). Forms: the flagged push as
// `long index = flagged.count++;` ahead of the element store 65 and loop 1's key store and count increment as two
// statements 65 (both the same code); `long count = 0;` declared ahead of the table lookup 90 (393 B); the flagged
// count cleared ahead of it 65 (same code); diagnostics, restored: the count member after the elements 98 (419 B),
// the iterator started on the global pool the only caller passes 141 (the bound still merged, in ESI). Every matched
// walk that re-reads the bound (0x123680, 0x1fb510/0x1fb6f0, 0x6b4a0, 0x6b950, 0x12ddd0) does it through a `volatile`
// read already on main, and 0x123970 merges it in retail too, so the bound needs a ruling, not a spelling. Body
// unchanged at 65.
struct s_flagged_keys
{
	long count;
	long elements[50];
};

// M3 lane AO r13 (fast with 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120, MATCH
// each run; control 65): the entry key in a local used for the test and both stores 97 (393 B, +0x35); the flagged
// index taken as `flagged.count++` 65 (same code); `flagged.count = 0` ahead of `count = 0` 65; the walk's datum
// declared in the while condition 65; the pool released ahead of the qsort 72; the iterator's data set last 65; the
// allocation test as `== NONE` with `continue` 65; the entry test as `== NONE` with `continue` 65 (all same code but the
// qsort move). Body unchanged.
// M3 lane 12 r251 (fast screen with 0x19c6d0 and 0x19c190, both MATCH each run; control 65 at 400 B, aligned 20,
// register-masked 12). On main's body: the second loop's handle narrowed as `(word)datum_index` 41 (393 B, aligned 19,
// masked 13; NOT kept: a cast, and its own row becomes `movzx` where retail has `and eax, 0xffff`; the two bytes it
// saves offset the hoisted bound's two, so the walk's alignment pad and jump go and the gain is positional); the
// handle masked in place with `&=` ahead of the store 65 (same code); the flagged element read through the entry
// lookup again 201 (448 B); the flagged element stored ahead of the count update 97 (393 B, first +0x11: the count
// moves to a register across the arm); that with the narrowed handle 103. Body unchanged.
// M3 lane AO r15 (fast with 0x19c6d0 and 0x19c190, MATCH each run; control 65 at 400/393 B). Retail's scan keeps EDI
// and EBP free inside the bitmap loop (both dead there) and still reads the bound from memory, so the re-read is not
// register pressure. Forms, all 65 with the same code: the flag test as `(entry->flags & 1) != 0`; the sort and the
// search passed `&flagged.elements[0]` with a NULL context; qsort's size as `sizeof(keys[0])`; the second loop's
// element through a pointer to the datum; the search's miss as `== NONE` with `continue`; the walk's test without
// `!= NULL`; the table test as `!= NULL`. The entry looked up through the cached table (no second table read) 164
// (353 B). Diagnostics, restored: an __forceinline copy of the walk step with the scan written as a guard around a
// do-while (the bound read after the bit test's exit) 65, and that storing the iterator's index on every step 65
// (both the same code: the guard's and the latch's bound loads still merge into EDI, where retail reads memory at
// both); the same copy left plain inline stays out of line 92 (368 B). Body unchanged.
// M3 lane 15 r217 (H2M_FAST with 0x19c6d0 and 0x19c190, MATCH each run; control 65 at 400 B). Retail's walks that
// re-read the scan bound (0x123680 and this one) also leave both walk loops unaligned, while the hoisting walk
// 0x123970 aligns them. Forms: a size preference around the function (diagnostic, restored) 266 (260 B; inlining
// changes throughout, 0x19c190 at 6), so the unaligned re-reading walk is not a size build; the flagged keys as a
// container with forceinline `new_element_index()` and `element(index)` (a two-step push) 65 (same code); that with
// the key named just ahead of the push 51 (first difference +0x11d, all before the walk retail's; the known one-use
// local lead); the accessor returning a pointer 65 (same code); the sort, release and refill as one forceinline helper
// shared with 0x19c6d0 (a flag picks the sorter) 65 (same code, 0x19c6d0 MATCH). Body unchanged.
// M3 lane 6 r313 (H2M_FAST with 0x19c6d0 and 0x19c190, MATCH each run; control 65 at 400 B). A forced-ranking search
// that leaves the hoisted bound without a register spills it to a frame cell (no reload from the pool, the scan still
// aligned), so retail's two bound reads are never hoisted at all: an optimizer decision, not a register pick. Forms:
// a file-local walk step (diagnostic) with the bitmap read into a local ahead of a guarded do-while 65; the walk's
// datum and iterator as one record, the found datum first (0x123680's walk) 65; the flagged push as one statement
// through forceinline new-index and element accessors (the right side evaluated first in the slower build) 65; the
// walk in its own block 65 (all four the same code); a file-local walk step with its result started NULL and set
// only on the found path (diagnostic) 65; the flagged count read into a local ahead of the walk (a seventh value
// live across the scan, diagnostic) 134 (393 B: the bound still hoisted with every register in use, but the scan's
// alignment pad goes). Body unchanged.
// M3 lane 3 r379 (fast screens with 0x19c6d0 and 0x19c190, MATCH each run; control 65 at 400/393 B, +0x91). Still
// blocked by the scan bound: retail reads it at the guard and again at the latch, ours keeps one load in EDI. Retail's
// out-of-line scan 0x16bc00 hoists it (EDI) and 0x16b840 re-reads it beside a named copy with every register busy.
// Forms, the first four in the shared scan helper (every user of it then rebuilt): the found index returned inside
// the loop with NONE after it 65; that loop as a `while` with the increment at its end 65; the scan given the iterator's
// pool field directly 65; the bitmap pointer named ahead of the loop 64 (the bound still merged); in the body, the
// iterator's pool set through a read of the parameter by its address 65 (the same code). Body unchanged.
// AC r677 (fast, key snapshot in the flagged arm): data_find_index and data_next_absolute_index_inlined
// with data_datum_iterator_set_current both give 51 carrying the iterator index or a separate previous index,
// 26 carrying the next candidate from zero (393 B, first +0x114). The latter saves index + 1 and loses the
// alignment jump but still holds the bound in EDI. Both scans with the pool stride and next candidate updated
// before or after the search give 137/142. NOT kept: one-use key and different walk position.
// M3 lane 1 r240 (H2M_FAST with 0x19c6d0 and 0x19c190, both MATCH each run; control 65 at 400/393 B, +0x91). Forms:
// the flagged arm's key read through a `long const &` bound to the entry's key 65; the flagged count passed to the sort
// and the search through a `long const &` bound to it 65 (both the same code: the reference folds back to the field);
// a redundant `if (0 < count)` guard around the refill loop 139 (393 B, first +0x0: the globals pointer takes EBX for
// the whole first loop and the pool moves to ESI, the bound still hoisted into EDI); the search result named and
// tested through a `long const &` 139 (the same code); both the key reference and the guard 139. Body unchanged.
// M3 lane 2 r226 (reduced-image screens with 0x19c6d0, 0x19c190, 0x19c7c0, 0x19c9a0 and 0x19c120, all MATCH each run;
// control 65 at 400/393 B, +0x91, aligned 14). Forms: the flagged sort through a file-local four-argument sort
// function that owns the sorter object 65; that function used by 0x19c6d0 as well 65; the sort, release and refill
// as one helper taking the keys, the count, the pool and a flag that picks qsort or that sort function, used by
// both 65 (all three the same code, 0x19c6d0 MATCH); the last two with the entry key read into a local in the
// flagged arm (diagnostic) 51 each (first difference +0x11d, aligned 5: only the walk's bound is left). Reading from
// retail's other walks that re-read the bound: 0x6b800 and 0x123680 hold seven values across the scan (every
// register in use), 0x12c530 would need a register the function does not save, but 0x12d0a0 and this walk both
// leave a saved register unused across the scan (EBP there, EDI here) and still compare from memory at the guard
// and load again ahead of the latch's increment; the walks that keep the bound in a register (0x6b4a0, 0x123970)
// load it at the same guard. Body unchanged.
// M3 lane 16 r267 (H2M_FAST with 0x19c6d0 and 0x19c190, MATCH each run unless named; control 65 at 400/393 B, +0x91).
// Forms: the flag set through `level_datum_get(data, iterator.index)` 57 (393 B, same first difference: the scan still
// holds the bound in a register, the walk index moves to EDI and the flag store re-reads the pool's base); the same
// store through the pool base plus the index times the element size 57 (the same code; both re-fetch the datum, so
// they are not kept); the walk as a `for` with the iterator step in its header and latch 241 (476 B, first +0x0, and
// 0x19c190 lost at 6); the flagged key taken from `keys[count - 1]` 134 (first +0x12); the key count bumped after the
// flagged arm instead of in the store 87 (first +0x35); the sorter declared at function scope 65 (the same code).
// Body unchanged.
// AC r698, key read before the flagged append, pool / remembering iterators. Returning the updated cursor
// by value with data_next_absolute_index_inlined or data_find_index gives the memory compare and latch
// reload but saves the old handle, frame 0x1a8, 142 each. A fresh cursor from the previous one, its two
// fields or a const pointer also reloads, 121 each (frame 0x1b8). From pool and slot 223. Clearing the handle,
// whole position or returning an empty cursor on exhaustion 165/172/172, returning the remembering step 151.
// Slot in and out 64/64, by-value input and cursor output 132/139, commit on success 123/139, cursor result
// with datum output 283/290. Slot result with either scan 137 (0x19c190 at 6), slot updated only on success
// 139/64 or after the flag store 145/145. The short slot forms keep the bound in a register.
// Taking only the datum from the returned cursor and saving the slot in the step 229, on success 217.
// Consuming its slot before or after the flag update 223/208. NOT kept: one-use key, larger frames.
// Returning just the slot and datum or writing them together keeps 0x198 but hoists the bound
// into EDI. Pool step 67/67, remembering step 143/143, either index scan with the setter 138/138.
// M3 lane GD r61 (12 compiled untried fast trials with all 8 peers 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580, 0x19c7c0,
// 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH unless noted, 0 caveats; control 65 at 400/393 B, +0x91, al=17, mk=6; body
// unchanged): on 65 base, a key-pointer push method, an entry-pointer push helper, a `long &` slot-returning method, and
// a `long const &` push helper all evaluate `entry->key` after `flagged.count` and tie `65` (same code each); wrapping
// `keys` in `s_flagged_keys` too `179` (`439 B, +0xd`). On the match-only value-taking push `51` base (`+0x11d, al=8,
// mk=4`): `counts[2]` array view at `+0x38`, existing `bit_vector_test` (`include/bit_vector.h`) inside a file-local
// step copy, `byte flag` with `datum->flag = 1`, `for (long next = iterator->index + 1; ...)` scan, and an inline
// iterator-begin helper all tie `51` (still hoisting `[ebx+0x38]` into `edi`); inlining `get_table_c`/`get_entry_c`
// `140` (`393 B, +0x0`); a datum-storing iterator class (`while (walker.next())`) `137` (`382 B`, breaks `0x19c190`).
// Body unchanged at 65.
// AC r700, key read before advancing the flagged count. Returning pool and slot by member, value or const
// reference, replacing both, replacing on success or changing only the slot with the existing datum setter
// 73/73/73/84/81/132 for either index scan. Keeping the datum with the pool and slot, return / replace /
// replace on success, either scan 93/93/96, pool step 71/71/71, remembering step 71/71/71.
// The two 96s grow the frame to 0x1a4, the rest keep 0x198. All save the bound across the bitmap
// loop, even the 393-byte slot updates. Body unchanged.
// With the flagged key read before the count, constructing each occupied position
// from the last slot with the pool step / remembering step / either index scan
// gives 145 each. From the previous iterator 73/136/86/86, frame 0x1a8 with
// the salted handle still live. In-place increment / returning the datum / assigning
// the found slot through data_datum_iterator_set_current 51 each with either scan.
// Typed pool cursor at the pool stride 47 with either scan (398 bytes, datum base
// folded into the add). All eight in-place walks still save the bound in EDI.
// On 65, a write cursor for the flagged subset / both outputs with count from
// the end at collection 97/138, separate arrays 83/141, count at sort 141/140.
// NOT kept: one-use key and one-caller helpers. The guard and latch still share a load.
// AC706, key read in the flagged arm before the count. Passing and returning the remembering iterator
// with fieldwise copy construction / assignment / both / direct construction then assignment scored
// 106/137/180/158 with the scan and setter, 107/172/99/99 with the remembering step and null owner at end.
// The 106 has both bound reads and the 0x198 frame, but carries the salted handle and takes 423 bytes.
// Clearing the handle / ending at capacity / resetting / returning an empty or detached iterator gave
// 116/114/103/124/131. Copying only owner, slot and typed datum, retaining / resetting / detaching at end
// gave 108/88/74. Testing for end, vacancy or occupancy per bit with the count by value / reference /
// pointer gave 56 each (403 bytes, bound in EDI). Searching that bitmap view by for or while 123/125/125
// each (0x19c190 at 6). NOT kept: one-use key, one-caller helpers and no improvement over the key alone.
// AC r700, key read before advancing the flagged count. Returning pool and slot by member, value or const
// reference, replacing both, replacing on success or changing only the slot with the existing datum setter
// 73/73/73/84/81/132 for either index scan. Keeping the datum with the pool and slot, return / replace /
// replace on success, either scan 93/93/96, pool step 71/71/71, remembering step 71/71/71.
// The two 96s grow the frame to 0x1a4, the rest keep 0x198. All save the bound across the bitmap
// loop, even the 393-byte slot updates. Body unchanged.
// M3 lane GB r124 (12 untried compiled fast trials with all 8 peers 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580, 0x19c7c0,
// 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH each run, 0 caveats; control 65 at 400/393 B, +0x91, al=17, mk=9; body
// unchanged): on 65 base, `s_flagged_keys` constructor zeroing count 134 (`393 B, +0x0`), pointer-returning slot
// method 66 (`+0x90`, still reads key after count), `binary_search_4byte(...) >= 0` 64 (`399 B`, -1 under bar),
// 12-byte iterator class with constructor, sorter declared after `flagged`, and `keys` array struct wrapper all tie
// 65 (same code). On the match-only value-taking push 51 base (`+0x11d, al=6, mk=5`): guard reading `data` and latch
// reading `iterator->data`, pointer-stepped scan index (`long *`), `s_record_pool &` scan parameter, and naming the
// search result all tie 51 (still hoisting `[ebx+0x38]` into `edi`); `for (;;)` with inner bound break 74 (`416 B`);
// early datum return inside the scan loop 41 (`393 B, +0x11d, al=11, mk=10`, drops `cmp eax, -1` while still hoisting
// the bound into `edi`). Body unchanged at 65.
// M3 lane GD r68 (14 compiled untried fast trials with all 8 peers 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580, 0x19c7c0,
// 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH unless noted, 0 caveats; control 65 at 400/393 B, +0x91; body unchanged): on
// 65 base, a 2-caller shared inline or `__forceinline` key-append helper used by both 0x19c6d0 and 0x19c7e0 reaches 51
// (`400 B, +0x11d`) on 0x19c7e0 but breaks 0x19c6d0 to 43 (`236/234 B`, confirming 0x19c6d0 uses `values[count++]`),
// and used for both arrays in 0x19c7e0 gives 132 (breaks 0x19c6d0 to 43); comma-LHS index assignment, a 3-use pointer
// to `entry->key`, and plain-inline two-step index-plus-subscript accessors all tie 65 (same code). On the match-only
// key-before-count 51 base (`+0x11d`): iterator setup ahead of `record_pool_release_all` 69 (`393 B, +0x12`), ahead of
// `sort_4byte` 53 (`400 B, +0x10f`), a pool pointer local across Loops 2-3, member scan and step methods on pool/iterator
// views, and a reference-to-pool-pointer scan parameter all tie 51; assigning `iterator->index` ahead of the datum
// address 47 (`398 B, +0x11d`, folds `add edi, [ebx+0x44]` while still hoisting `edi`); initializing `result = 0` at
// declaration in a file-local step copy 132 (`393 B, +0x0`, and 138 with an early-return scan). Body unchanged at 65.
// F576: a shared cursor checks the signed slot against its stored pool on entry and advance, tests
// the bitmap there and returns the occupied slot for data_datum_iterator_set_current. Reading the
// flagged key before the count update gives 0 at 393/393 with the first slot, previous slot or iterator
// as input. Returning a pointer and slot also gives 0 but loses the cache walks. Returning the full
// iterator step with or without the end stores gives 82 (outlined). The shared slot search keeps
// 0x123680, 0x1fb6f0 and 0x12ddd0 matched without their volatile limit reads. The full check loses
// 0x41640 (4), 0x54590 (2) and 0x24cf66 (2 at +0x3bd, EDI and ECX loads reversed), and raises
// 0x22850 from 124 to 126. Held as a patch. Body unchanged at 65.
// M3 lane GB r133 (16 compiled untried fast trials with all 8 peers 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580,
// 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH each run, 0 caveats; control 65 at 400/393 B, +0x91; body
// unchanged): on clean 65 base, `unsigned long` flagged count, `const` key field, `const` table/entry locals,
// `s_entry_c const &` ref, `memcpy` of the flagged key, and non-inline two-step slot-allocate + pointer/reference
// accessors defined after the function all tie 65 (same code); `unsigned long` count with post-inc 153 (`370 B`).
// On the one-use key-before-count 51 base (`+0x11d`): direct `do-while` on `iterator.index` 145 (`382 B`), plain
// inline start/advance helpers on `s_record_pool_iterator *` 82 (`368 B`, outlined), `__forceinline` or out-of-line
// start/advance helpers mutating `iterator->index` directly 49 (`393/393 B, +0x115`: re-reads both `[ebx+0x38]`
// bounds but uses `inc edi; js`), and `__forceinline` start/advance helpers on a local `s_record_pool_iterator` copy
// (no new cursor struct) reach 0 (`MATCH 393/393 B`; 14 at `+0x91` without the one-use key; held as a patch, NOT
// kept: per-site twin + one-use key), whereas inlining that same local copy without the separate start/advance calls
// hoists the bound back into `edi` at 51. Moving that start/advance scan into the existing shared
// `data_next_absolute_index_inlined` in `include/data_array.h` matches 0x19c7e0 and keeps 0x123970 matched, but
// breaks 0x293830 to 29 (restored). Body unchanged at 65.
// M3 lane GA r135 (16 compiled untried fast trials across 2 batches with all 8 peers 0x19c6d0, 0x19c190, 0x19c5f0,
// 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH unless noted, 0 caveats; control 65 at 400/393 B, +0x91;
// body unchanged): on clean 65 base, 3-use `long const &` to `entry->key`, explicit `count = count + 1`, hoisted Loop-2
// `datum_index`, and a 2-caller non-inline sort-and-refill helper shared with `0x19c6d0` all tie 65 (same code); chained
// `keys[count++] = flagged.elements[index] = entry->key` 106 (`403 B`); `s_data_datum_iterator` +
// `data_next_absolute_index_inlined` + `data_datum_iterator_set_current` 136 (`382 B`, breaks `0x19c190` to 6);
// start-and-advance pointer-index helpers on clean base 65. On the one-use key-before-count 51 base (`+0x11d`): pointer-
// index advance alone, start+advance pointer-index pair, and scalar-index start+advance pair all tie 51 (still hoisting
// `[ebx+0x38]`); copying `*iterator` (including `datum_index`) with only advance or only start 151 each (`407 B`, breaks
// `0x19c190` to 22); copying only `data`+`index` into a local `s_record_pool_iterator` with only a file-local advance
// helper ties 51, whereas with only a file-local start helper (or both start and advance) it reaches 0 (`MATCH 393/393
// B`, all 8 peers `MATCH`; held as a patch, NOT kept: per-site twin + one-use key). Moving that local-copy start/advance
// scan into the existing shared `data_find_index` in `include/data_array.h` with `data_datum_iterator_next_inlined` in
// `0x19c7e0` matches `0x19c7e0` (`0`) and keeps `0x293830`, `0x123970`, `0x152450`, `0x18d290` and `0x17b850` matched,
// but breaks `0x1406b0` to 59 (restored). Body unchanged at 65.
// M3 lane 8 r316 (H2M_FAST with every function of this file, all others MATCH each run; control 65 at 400/393 B,
// +0x91). Forms, all 65 with the same code: the walk as `for (;;)` with the datum declared in the body and a
// `break` on NULL; loop 1's key store and count increment as two statements; loop 2's store through a named datum
// pointer; `__forceinline` on the datum accessor; `__forceinline` on the table and entry accessors. Body unchanged.
// M3 lane GB r138 (17 valid untried compiled fast trials across 2 batches with all 8 peers 0x19c6d0, 0x19c190,
// 0x19c5f0, 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH unless noted, 0 caveats; control 65 at
// 400/393 B, +0x91; body unchanged): on 65 base, comma-operator Loop-1 test, plain `static inline` on table/entry
// accessors, 1-bit `TEST_FIELD_BIT` entry flag, early `continue` on missing key or clear flag, literal `4`/`NULL`/`1`
// sort and flag forms, and `s_data_datum_iterator` with `data_datum_iterator_next_inlined` all tie 65. On the
// one-use key-before-count 51 base (+0x11d): `s_data_datum_iterator` with `data_datum_iterator_next_inlined` and an
// iterator-pointer local both tie 51; direct `while` over `data_next_absolute_index_inlined` or `data_find_index`
// 55 (`403 B`), `for` over `data_find_index` 122 (`449 B`); inline pointer-indirected cursor and direct iterator scan
// without a start helper 136/131 (`383/384 B`, breaking `0x19c190` to 6); moving the local-copy start scan into
// shared `data_iterator_next_inlined` outlines as plain `inline` (82, breaking `0x291670` to 116) and as
// `__forceinline` matches `0x19c7e0` (`0`, keeping `0x13d170`, `0x173b90`, `0x225f80`) but breaks `0x291670` to 61;
// moving it into shared `data_datum_iterator_next_inlined` as `__forceinline` matches `0x19c7e0` (`0`, keeping
// `0x14b560`, `0x293070`) but breaks `0x1406b0` to 59 (both headers restored). Body unchanged at 65.
// M3 lane GB r140 (14 valid untried compiled fast trials across 2 batches with all 8 peers 0x19c6d0, 0x19c190,
// 0x19c5f0, 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH unless noted, 0 caveats; control 65 at
// 400/393 B, +0x91; body unchanged): on 65 base, `s_table_c`/`s_entry_c` member accessors (3 callers), embedded key
// sub-struct in `s_entry_c` (3 callers), `memset(&flagged.count, 0, sizeof(flagged.count))`, and initializing
// `iterator.data` ahead of `record_pool_release_all` for Loops 2-3 all tie 65 (same code); `keys` inc-before-store
// 132 (`401 B, +0x12`); Loop 1 bound via `get_table_c()->count` 129 (`401 B, +0x0`). On the one-use key-before-count
// 51 base (+0x11d): `iterator.data` across Loops 2-3, a file-local start helper directly on `&iterator` (`for`) or
// `*iterator` by reference (`do-while`, no local copy), and a local `s_record_pool_iterator` copy with a start helper
// and either a `for` loop or a `while` loop all tie 51 (still hoisting `[ebx+0x38]`), whereas the local copy with a
// reference start helper and a `do-while` loop reaches 0 (`MATCH 393/393 B`, all 8 peers `MATCH`; held as a patch, NOT
// kept: hand-inverted loop + per-site twin + one-use key), confirming the local-copy reload needs the hand-inverted
// `do-while` shape; moving the `for`-loop local-copy start scan (`__forceinline` or plain `inline` start) into shared
// `data_next_absolute_index_inlined` outlines `data_iterator_next_inlined` at 82 (`368 B`, breaking `0x123970` to 63,
// `0x291670` to 120, `0x293830` to 101; header restored). Body unchanged at 65.
// M3 lane GA r141 (14 valid untried compiled fast trials with all 8 matched peers 0x19c6d0, 0x19c190, 0x19c5f0,
// 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH unless noted, 0 caveats; control 65 at 400/393 B, +0x91;
// body unchanged): on clean 65 base (7), `word` entry flags, pre-increment `++i` in Loops 1-2, and `operator[]` with a
// forceinline slot-adding method on `s_flagged_keys` all tie 65 (same code); `++flagged.count - 1`, `next = count + 1`,
// and `(flagged.count += 1) - 1` all score 152 (`371 B, +0x12`); outer `if (table && table->count > 0)` 148 (`416 B`).
// On the one-use key-before-count 51 base (+0x11d, 7): local `s_record_pool_iterator` copy with a forceinline
// bounds-check helper in a `for` loop, local copy with a start helper and body-increment `for`, reading `data` once
// through `&data`, and a forceinline start helper taking `(data, &index)` with a `do-while` loop all tie 51 (still
// hoisting `[ebx+0x38]` into `edi`, proving the local copy's `data` store plus `do-while` are both needed); `for (;;)`
// with bottom `>=` break 74 (`416 B`); cursor struct constructor with `while (!occupied && next)` 130 (`393 B`, breaks
// `0x19c190`); local copy with bounds-check helper in a `while` loop 140 (`380 B`, breaks `0x19c190`). Body unchanged
// at 65.
// M3 lane GD r82 (14 valid untried compiled fast trials with all 8 matched peers 0x19c6d0, 0x19c190, 0x19c5f0,
// 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH every run, 0 caveats; control 65 at 400/393 B, +0x91;
// body unchanged): on clean 65 base (8), direct `((s_level_datum *)data->data)[datum_index & 0xffff]` indexing,
// a flagged-elements pointer local, and a post-store flagged bool after `keys[count++]` tie 65 (same code); slot
// pointer before inc and slot reference with post-inc 66 each (`+0x90`); single `for (long i = 0; table && i <
// table->count; i++)` 134 (`384 B`); two-statement `flagged.count++; flagged.elements[flagged.count - 1]` and
// incremented-count `[next - 1]` 152 each (`371 B`). On the one-use key-before-count 51 base (+0x11d, 6): a search-
// result local, guarded `while` scan, local-copy start helper with plain `while`, and `s_record_pool *&` reference
// scan all tie 51 (still hoisting `[ebx+0x38]` into `edi`); in-place index start/advance with `do-while` drops GB
// r133's 49 to 34 (`393/393 B, +0x115`, `test edi, edi` + both `[ebx+0x38]` reads without a local copy, held as a
// diagnostic lead; plain `while` variant 143 at `382 B`). Body unchanged at 65.
// M3 lane GD r85 (21 valid untried compiled fast trials across 2 batches with all 8 matched peers 0x19c6d0, 0x19c190,
// 0x19c5f0, 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH every run, 0 caveats; control 65 at 400/393 B,
// +0x91; body unchanged): on clean 65 base (11), a 4-byte element struct with `operator=` (plain `inline`,
// `__forceinline`, split index, or `long const &` parameter) plus an index-adding method, a 2-argument index-and-value
// setter method, 5-use `long &` to `flagged.count`, 3-use `long (&)[50]` to `flagged.elements`, Loop-2 `<< 3` datum
// indexing, Loop-2 pointer to `datum->value`, and `c_array_sorter` declared ahead of `qsort` all tie 65 (same code);
// Loop-1 `if (!(entry->flags & 1))` / `else` scores 101 (`400 B, +0x35`). On Loop 3 (10): a local
// `s_record_pool_iterator` copy initialized by a file-local `__forceinline` start helper reaches 0 (`MATCH 393/393 B`,
// all 8 peers `MATCH`) on the one-use key-before-count 51 base with a plain `for` loop and advance helper, a plain
// `while` loop and advance helper, or a plain `for` loop with inline `++cur.index < cur.data->high_water_index` (and
// 14 at `393/393 B, +0x91` on the clean 65 base; held as a patch, NOT kept: per-site inline twin of the shared walk,
// and disproving that a hand-inverted `do-while` is needed); in-place plain `for` start/advance without a local copy
// hits 49 (`393 B, +0x115`, `index++`) and 34 (`393 B, +0x115`, `index + 1`), while in-place start/advance with a
// local index reference, a no-copy bounds helper with `do-while`, and a scoped Loop-3 pool local all tie 51 (`gcmp=0`),
// and peeling the first bit check scores 178 (`429 B, +0x0`). Body unchanged at 65.
// M3 lane GC r84 (18 valid untried compiled fast trials with all 8 matched peers 0x19c6d0, 0x19c190, 0x19c5f0,
// 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH every run, 0 caveats; control 65 at 400/393 B, +0x91;
// body unchanged): on clean 65 base (9), a value-taking `operator+=` member on `s_flagged_keys` reaches 51 (`400 B,
// +0x11d`, NOT kept: one-caller member helper, same prefix as the value-taking push); a value-first 2-argument setter
// (`__forceinline` or `inline`), a `const` pool pointer across Loops 2-3, and hoisting `entry` outside Loop 1 all tie
// 65 (same code); a `bool` search-result local `>= 0` scores 64 (`399 B, +0x91`, -1 under bar); `dword` count/index
// in Loops 1-2 scores 67 (`400 B`); a slot-proxy struct with `operator=` (`__forceinline` or `inline`) scores 99
// (`401 B, +0x35`). On the one-use key-before-count 51 base (9, all `gcmp=0` still hoisting `[ebx+0x38]` into `edi`):
// calling existing `data_next_absolute_index_inlined` or `data_find_index` on a local iterator copy after a file-local
// start helper scores 57 each (`404 B`), calling existing `data_iterator_next_inlined` on a local iterator copy (inline
// or via a copy helper) scores 64 each (`409 B`), and a local copy without a separate start helper, a two-path no-copy
// scan, a cursor constructor + validity method, a late non-inline static start helper, and reading `cur->data->high_water_index`
// in both the start helper and the `for` loop all tie 51 (`400 B`), proving the local-copy reload requires a separate
// `__forceinline` start helper reading the bound via its pool parameter while the loop reads through the local copy.
// Body unchanged at 65.
// M3 lane GB r149 (14 compiled untried fast trials with all 8 matched peers 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580,
// 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH unless noted, 0 caveats; control 65 at 400/393 B, +0x91, al=17,
// mk=9; body unchanged): on clean 65 base (8), declaring `index` inside `if (entry->key != NONE)`, `flagged.count += 1`
// with `*(flagged.elements + index)`, `sizeof(*keys)` with a late `flagged.elements` pointer for sort/search, Loop-3
// `do ... while (datum)` with NULL break, and a Loop-3 iterator pointer local all tie 65 (`400 B`, same code); a
// 2-caller counted-key struct template shared with `0x19c6d0` ties 65 while breaking `0x19c6d0`; Loop-2 `i != count`
// scores 67 (`400 B, al=19, mk=11`); `memset(&flagged, 0, sizeof(flagged))` scores 142 (`401 B, +0x0`). On the
// match-only one-use key-before-count 51 base (+0x11d, 6 trials, all `gcmp=0` still hoisting `[ebx+0x38]` into `edi`):
// two separate `if` bounds guards before the `for` scan, a constructor-initialized 2-field cursor struct with a plain
// `for` loop, a `__forceinline` bool-returning start helper (`s_record_pool *` or `s_record_pool *const &`) storing
// into a local iterator copy before checking `start < pool->high_water_index` with a plain `for` loop, an iterator-
// guarded `do-while` with only an advance helper on a local copy, and a Loop-3 inline search-and-flag helper all tie
// 51 (`400 B, +0x11d`). Body unchanged at 65.
// M3 lane GA r149 (15 compiled untried fast trials with all 8 matched peers 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580,
// 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH unless noted, 0 caveats; control 65 at 400/393 B, +0x91; body
// unchanged): on clean 65 base (10), nested `__forceinline` add-inside-set member or free `__cdecl` helpers,
// split `index` + `long &slot` before count increment, Loop-1 `++i` with `keys[count] = entry->key; ++count;`, and
// Loop-2 `== NONE` `continue` with a `datum` pointer all tie 65 (`400 B`, same code); out-of-line `datum_get_absolute`
// in Loop 2 scores 77 (`401 B`); a 2-caller pointer-count store-before-inc helper shared with `0x19c6d0` keeps
// `0x19c6d0` MATCH and scores 97 (`393 B, +0x11`); `if/else` splitting `keys[count++]` on `entry->flags & 1` scores
// 104 (`400 B, +0x35`); a 2-use `flagged_count` local across `sort_4byte` and `binary_search_4byte` scores 135 (`393
// B, +0x0`); pointer-difference count update scores 154 (`417 B`). On the match-only one-use key-before-count 51 base
// (+0x11d, 5 trials): omitting `iterator.datum_index = NONE` (with `data` or `index` first) ties 51 (`400 B`);
// `for (;;)` over `data_next_absolute_index_inlined` (with `iterator` fields or an outer `start < data->high_water_index`
// guard) scores 137 each (`382 B`, breaking `0x19c190` to 6); peeled `while` over `data_iterator_next_inlined` scores
// 242 (`476 B`, breaking `0x19c190` to 6). Body unchanged at 65.
// M3 lane GB r153 (12 compiled untried fast trials with all 8 matched peers 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580,
// 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120 MATCH every run, 0 caveats; control 65 at 400/393 B, +0x91; body
// unchanged): on clean 65 base (7 trials): `memcpy` into `flagged.elements[index]`, a 2-use `long const &` binding
// for `entry->key`, inline `s_entry_c` member getters, and Loop-2 pre-increment `++i` with a `s_level_datum *slot`
// local all tie 65 (`400 B`, same code); `&flagged.elements[flagged.count++]` or `long &slot` bound before
// `flagged.count++` scores 66 each (`400 B, +0x90`); zero-initializing `flagged.count` in a default constructor on
// `s_flagged_keys` scores 134 (`393 B, +0x0`, moving `data` out of `ebx` into `esi`). On the match-only key-before-
// count 51 base (+0x11d, 5 trials): default constructor on `s_flagged_keys` scores 135 (`393 B, +0x0`); a `const`
// pool scan helper with reversed `high_water_index > index`, a guarded `do-while` scan with captured `bitmap` pointer,
// a `bool *flag = &datum->flag` local in Loop 3, and `s_record_pool *const data` parameter all tie 51 (`400 B, +0x11d`,
// still hoisting `data->high_water_index` into `edi`). Body unchanged at 65.
// M3 lane GA r155 (14 untried compiled fast trials with all 18 matched peers in this file MATCH unless noted, 0
// caveats; control 65 at 400/393 B, +0x91; body unchanged): on clean 65 base (8), `size_t index` in the flagged push
// and Loop-2 `while` tie 65 (`400 B`, same code); `size_t count` scores 67 (`400 B`); Loop-3 out-of-line
// `record_pool_iterator_step` scores 92 (`368 B, +0xd`); Loop-1 `if (entry && entry->key != NONE)` scores 112 (`401
// B`); Loop-3 `datum_get_absolute_inlined` scores 118 (`440 B`); Loop-3 `data_iterator_next_calling` scores 169 (`350
// B`, breaking `0x19c190`); Loop-2 `datum_get_inlined` scores 181 (`431 B`, breaking `0x19c190`). On the match-only
// key-before-count 51 base (+0x11d, 6): an iterator pointer initialized before `record_pool_release_all` and a
// `s_record_pool *pool = data;` local across Loops 2-3 tie 51 (`400 B, +0x11d`, still hoisting `high_water_index` into
// `edi`); an outer `if (data->high_water_index > 0)` guard scores 56 (`401 B, +0x114`); `s_data_datum_iterator` calling
// `data_find_index` or `data_next_absolute_index_inlined` via `iterator.data` + `data_datum_iterator_set_current`
// scores 137 each (`382 B`, breaking `0x19c190`); `data_datum_iterator_next_called` scores 170 (`350 B`, breaking
// `0x19c190`). Body unchanged at 65.
// M3 lane GC r95 (14 untried compiled fast trials with all 18 matched peers in this file MATCH every run, 0 caveats;
// control 65 at 400/393 B, +0x91; body unchanged): on clean 65 base (8), `dword` entry flags, omitting
// `iterator.datum_index = NONE`, a file-local inline iterator initializer, and `byte` datum flag (`= 1` or `|= 1`) all
// tie 65 (`400 B`, same code); temporary `c_array_sorter().sort_4byte(...)` scores 75 (`400 B, +0xd`); 2-use `long key`
// inside `if (entry->key != NONE)` scores 97 (`393 B, +0x35`, dropping the alignment padding by shifting Loop-1
// registers); `short` loop counters in Loops 1-2 score 138 (`402 B, +0x0`). On the match-only key-before-count 51 base
// (+0x11d, 6): unsigned bit shift/index, the file-local inline iterator initializer, and `const` pool/start locals with
// pre-increment `++idx` all tie 51 (`400 B, +0x11d`, still hoisting `high_water_index` into `edi`); temporary
// `c_array_sorter().sort_4byte(...)` scores 66 (`400 B, +0xd`); `while (!(bit))` with an inner bound break scores 74
// (`416 B, +0x11d`); right-shift bit test `(bitmap[i >> 5] >> (i & 0x1f)) & 1` scores 79 (`397 B, +0x19`). Body
// unchanged at 65.
// M3 lane GB r161 (14 untried compiled fast trials with all 18 matched peers in this file MATCH unless noted, 0
// caveats; control 65 at 400/393 B, +0x91; body unchanged): on clean 65 base (8), masking `datum_index & 0xffff`
// inside the shared 2-caller `level_datum_get`, array-subscript `&table->data[index]` with ternary `get_table_c`,
// declaring `long index;` at Loop-1 body top, declaring `flagged` after `long count = 0`, `int` flagged count and
// index, a shared 2-caller release-and-refill-only inline helper with `0x19c6d0`, and `byte *` walk datum cast inside
// the Loop-3 body all tie 65 (`400 B`, same code); evaluating `(entry->flags & 1) != 0` into a bool ahead of
// `keys[count++]` scores 135 (`400 B, +0x12`). On the match-only key-before-count 51 base (+0x11d, 6, all still
// hoisting `data->high_water_index` into `edi`): `byte *` walk datum cast in body ties 51 (`400 B`); `binary_search_4byte(...) >= 0`
// scores 50 (`399 B`); a file-local start helper writing `cur->index` before checking `start < pool->high_water_index`
// and `cur->data` after, and a no-copy file-local scan reading `data->high_water_index` at the guard and
// `iterator->data` at the latch score 47 each (`398 B`, folding `add edi, [ebx+0x44]`); a file-local bool-returning
// scan with an index out-parameter scores 41 (`393 B`, dropping `cmp eax, -1; je` and folding `add edi, [ebx+0x44]`);
// direct `for (;;)` over `data_next_absolute_index_inlined(iterator.data, ...)` scores 137 (`382 B`, breaking
// `0x19c190`). Body unchanged at 65.
// M3 lane GC r99 (16 untried compiled fast trials with all 18 matched peers in this file MATCH unless noted, 0 caveats;
// control 65 at 400/393 B, +0x91; body unchanged): on clean 65 base (9 trials): file-local free two-step slot-allocate
// and slot-address helpers (fastcall or cdecl), Loop-1 `while`, and a 2-caller `__forceinline` sort-and-refill helper
// shared with `0x19c6d0` all tie 65 (`400 B`, same code); Loop-1 `do-while` and Loop-2 `do-while` score 139 each (`393
// B, +0x0`); declaring `table` inside `if (...)` scores 140 (`393 B, +0x0`); aggregate zero-initializing `flagged`
// (`= { 0 }`) scores 144 (`401 B, +0x0`); caching `table->count` before Loop 1 scores 156 (`371 B, +0x0`). On the
// match-only key-before-count 51 base (+0x11d, 7 trials, all still hoisting `data->high_water_index` into `edi`): a
// plain-inline start helper, a plain-inline member start method on a local cursor struct, and a `__forceinline` start
// helper with a plain `while` loop on a local `s_record_pool_iterator` copy score 47 each (`398 B`, folding
// `add edi, [ebx+0x44]`); a two-pool-parameter `__forceinline` scan scores 50 (`398 B`); a `for` loop directly over
// `data_next_absolute_index_inlined` without an iterator scores 122 (`449 B, +0x114`); inline `for` directly over
// `iterator.data` scores 134 (`393 B`, breaking `0x19c190`); peeled `if` + `do-while` over `data_iterator_next_inlined`
// scores 242 (`476 B`, breaking `0x19c190`). Body unchanged at 65.
// M3 lane 16 r276 (fast screen with 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0 and
// 0x19c120, all MATCH unless noted; control 65 at 400/393 B, +0x91): on 65 base, the walk's flag store through
// loop 2's own spelling `level_datum_get(data, iterator.datum_index & 0xffff)->flag` 132 (400 B, +0x0) and with
// `iterator.data` as the pool 132 (both break 0x19c190 to 6); the search key and the flag both through that lookup
// 148 (411 B, breaks 0x19c190); the search key through `level_datum_get(data, iterator.index)->value` 131 (393 B,
// breaks 0x19c190); loop 1 as `if (entry->key == NONE) continue;` 65 (same code). Body unchanged at 65.
// M3 lane 5 r329 (5 fast trials with 0x19c6d0 and 0x19c190 MATCH every run; control 65 at 400/393 B, +0x91): on
// HEAD, the walk's search result named and tested through a `long const &` 139 (`393 B, +0x0`); the flagged arm's key
// read through a one-use `long const &`, the walk datum through a `s_level_datum *const &`, the first loop's entry
// pointer through a `s_entry_c *const &` and the second loop's handle through a `long const &` all tie 65 (same code).
// The two causes stand: the flagged key reload after the count store (only a one-use local fixes it, match-only 51)
// and the walk bound hoisted into EDI. Body unchanged at 65.
// M3 lane GB r167 (12 untried compiled fast trials with all 18 matched peers in this file MATCH unless noted, 0
// caveats; control 65 at 400/393 B, +0x91; body unchanged): on the clean 65 base (9 trials): function-scope `i` and
// `entry`, `if (!(entry->flags & 1)) continue;`, and plain-inline member setter taking the slot-adding method and
// `entry->key` (in either argument order) all tie 65 (400 B, same code); single force-inline pointer-returning
// slot-allocator member scores 66 (400 B, +0x90); Loop-2 `data->size` stride scores 76 (401 B, +0x91); member sort
// and search methods on `s_flagged_keys` score 139 (393 B, +0x0); assigning `table = get_table_c()` after clearing the
// counts scores 140 (393 B, +0x0); a write pointer for `keys` scores 155 (417 B, +0xd). On the match-only key-before-
// count 51 base (+0x11d, 3 trials): `while (true)` walk with `if (!datum) break;` and declaring `iterator.data = data`
// ahead of `qsort` (used across Loops 2-3) both tie 51 (400 B, +0x11d, still hoisting `data->high_water_index` into
// EDI); re-indexing `data->data + data->size * iterator.index` inside the walk scores 135 (399 B, breaking 0x19c190 to
// 6). Body unchanged at 65.
// M3 lane 15 r237 (H2M_FAST with 0x19c6d0, 0x19c190, 0x19c5f0, 0x19c580, 0x19c7c0, 0x19c7d0, 0x19c9a0 and 0x19c120,
// all MATCH; control 65): the flagged arm's key read back from the sorted-keys slot just written (`keys[count - 1]`)
// 134 (393 B, +0x12); the walk's iterator set up index first and pool last 65 (same code); the datum value named
// before the search (`long value = datum->value;`) 139 (393 B, +0x0); the flagged stack declared ahead of the key
// array 65 (same code); one `index` local for both appends 132 (401 B, +0x12). Body unchanged at 65.
// M3 lane GA r169 (13 untried compiled fast trials with all 18 matched peers in this file MATCH every run, 0 caveats;
// control 65 at 400/393 B, +0x91; body unchanged): on clean 65 base (9 trials), chained `count = flagged.count = 0`,
// `flagged.count = count`, signed `char` entry flags, Loop-2 `s_level_datum &` reference, Loop-2 `value = keys[i]`
// local, `bool found = (binary_search_4byte(...) != NONE)`, and `s_record_pool *const data` parameter all tie 65
// (`400 B`, same code); `entry->key + 1 != 0` scores 113 (`401 B, +0x34`); ternary flagged index scores 140 (`401 B,
// +0x11`). On the match-only key-before-count 51 base (+0x11d, 4 trials, all still hoisting `data->high_water_index`
// into EDI): `bool found != NONE` and conditional pool pointer assignment inside an inline guard without a helper or
// local iterator copy both tie 51 (`400 B`); a force-inline guard setting `iterator->data` directly without a local
// copy scores 50 (`398 B`, folding `add edi, [ebx+0x44]`); an outer `iterator.index + 1 < data->high_water_index`
// `while` guard scores 82 (`419 B, +0x114`). Body unchanged at 65.
// M3 lane GB r174 (12 untried compiled fast trials with all 18 matched peers in this file MATCH every run, 0 caveats;
// control 65 at 400/393 B, +0x91; body unchanged): on clean 65 base (8 trials), plain-inline slot-add + `operator[]`,
// plain-inline slot-add + slot-pointer dereference, plain-inline reference-returning slot allocator, plain-inline
// count-clearing member, `TEST_FIELD_BIT` on a 1-bit `s_entry_c` flag bitfield, `const` `table`/`entry` pointers, a
// shared 2-caller plain-inline `bool`-dispatched sort-and-refill helper with `0x19c6d0`, and aggregate-initialized
// `s_record_pool_iterator` (`{ data, NONE, NONE }`) all tie 65 (`400 B`, same code). On the match-only key-before-
// count 51 base (+0x11d, 4 trials, all still hoisting `data->high_water_index` into EDI): aggregate-initialized
// `s_record_pool_iterator`, a scoped iterator wrapper with an inline destructor, and Loop-2 pointer arithmetic
// `(s_level_datum *)data->data + slot` all tie 51 (`400 B, +0x11d`); walking via `data_next_absolute_index_inlined`
// plus `data_datum_index` scores 122 (`449 B, +0x114`). Body unchanged at 65.
// M3 lane 1 r260 (fast screen with 0x19c6d0 and 0x19c190; control 65 at 400/393 B, +0x91). Re-measured, the one-use
// `long key = entry->key;` ahead of the count store 51 (+0x11d, match-only). On that form the hoisted bound is an
// allocator candidate at priority 20, and a forced-ranking search over 140 ranking and reload decisions and 237 pick
// and cut decisions finds nothing under 45 and no match, so the bound's hoist into EDI is the optimizer's
// loop-invariant load, not a register choice. The walk in its own `{}` block 65 (51 on the key form); the walk under a
// folded `if (iterator.index == NONE)` 51 on the key form (diagnostic); the iterator declared first 65 (51 on the key
// form). Body unchanged at 65.
// M3 lane AO r19 (fast with 0x19c6d0 and 0x19c190, MATCH each run; control 65 at 400/393 B, +0x91). Forms: the flag
// bit compared `== 1` 65; the sorted keys as `dword` 65; loop 1's bound written count-first 67; the key count declared
// after the flagged count's clear 65; `&keys[0]` and a `size_t` count for qsort 65 each; the iterator's two NONE
// fields chained 65; `NONE != entry->key` 65 (all the same code). Re-measured: `(flagged.count += 1) - 1` 152, the
// search `>= 0` 64, the word-cast handle 41. Body unchanged at 65.
// M3 lane 1 r262 (reduced-image screens with 0x19c6d0 and 0x19c190, MATCH each run unless given; control 65 at
// 400/393 B, +0x91; the one-use key lead re-measured 51 at +0x11d). Survey of retail's inlined bitmap scans: 154
// hold the bound in a register, 9 read it again ahead of the latch's increment (0x6b800, 0x6b890, 0x123680,
// 0x12c530, 0x12d0a0, 0x12ddd0, 0x1fb6f0, 0x1fb760 and this one; main matches the other eight through a volatile
// read), and 0x14c090 keeps a merged bound that lost its register in a frame cell. So the nine are not a lost
// register: the optimizer never merged their two reads. It is also not register pressure here (EDI and EBP are idle
// in this scan), not a store or a call in the walk's body (0x1073c0 merges with a call and a byte store to its datum
// there, 0x209290 with the pool passed to a release call there), and not a break out of the walk (0x6b4a0 breaks and
// merges). Probes on the key lead with a file-local copy of the step (diagnostic; the copy alone 51): a self-store
// through the step's own pool local (`data->valid = data->valid`, or the same of the maximum count) in the not-found
// arm, or in the found arm, 0 each (MATCH 393/393 B: the known redundant-store lead; not kept, a store that emits
// nothing in a copy of the shared step); that self-store at the top of the step 135 (401 B, 0x19c190 lost); through
// the function's parameter in the walk's body 51; through the iterator's pool field in the body 51; the scan reading
// the bound, the bitmap, or both through the iterator's pool field 51 each; both through the field with the
// self-store through the local 51; no pool local at all (every read through the field) 51, and that with the
// self-store through the field in the not-found arm 51, with the parameter self-store in the body 51 or after the
// walk 51, or with the field self-store in the body 51; the local scan with the field self-store in the not-found
// arm 51; the pool local assigned a second time ahead of the element address 51, or right after the scan 51, or
// first assigned through a pointer to itself 51. So only a store through the very local the scan reads its bound
// through keeps the two reads apart, wherever it stands after the scan; a second definition of that local, or the
// same store through another name for the pool, does not. New natural form: the walk through an iterator wrapper
// holding the found datum ahead of the iterator (0x123680's layout) with begin, next and datum members around the
// shared step 65, and 51 on the key lead (the same code both times); that wrapper around a step copy with no pool
// local 51 on the key lead. The step copy declared ahead of the function and defined after it (expanded only when
// the whole image is built), kept forceinline 51 on the key lead (the same code as the copy defined first); left a
// plain file-local function 82 (368 B, first +0xd: it stays a call), and with external linkage 82 (the same code).
// The step copy given the function's own pool parameter as a second argument: the scan through it 51, every read
// through it 51 (the release and allocate calls that take the same parameter do not count as stores), and each of
// those with the parameter self-store in the walk's body 0 (MATCH 393/393 B, diagnostic): the test is by symbol, a
// store through the name the scan reads through, in the step or in the caller. Body unchanged at 65.
// M3 lane 16 r288 (fast screens with 0x19c6d0 and 0x19c190 MATCH each run; control 65 at 400/393 B, +0x91): the
// entry key in a local used for the empty test and the sorted-keys store (the flagged store still reading the
// field) 65; the sort element size as `sizeof(keys[0])` 65; the walk's flag set after `if (search == NONE)
// continue;` 65; the walk stepping through a const pointer to the iterator 65; the entry bound by reference
// (`s_entry_c &entry = *get_entry_c(...)`) 65 (all the same code). The F575 cursor's open test (the same scan at
// every walk that now re-reads the bound through a volatile read) cannot be finished from machine 3: four of
// those walks (0x6b4a0, 0x6b800, 0x6b890, 0x6b950) are contributor code. Body unchanged at 65.
// M3 lane GA r174 (12 untried compiled fast trials with all 18 matched peers in this file MATCH every run, 0 caveats;
// control 65 at 400/393 B, +0x91; body unchanged): on clean 65 base (6 trials), `s_data_datum_iterator` with
// `data_datum_iterator_next_inlined` and no datum local ties 65 (`400 B`, same code); a 16-bit index/salt handle
// union in Loop 2 scores 41 (`393/393 B, +0x91`, NOT kept: emits `movzx` instead of retail's `and eax, 0xffff` and
// still hoists `data->high_water_index` into `edi`, dropping Loop 3's alignment pad); wrapping each flagged element in
// a struct with a converting constructor from `long` moves the key load ahead of the count update and fixes Loop 2 and
// `sort_4byte` registers but shifts Loop 1 `b_valid` hoisting at `+0x1a` (`123` with an index-adding member, `122`
// with an explicit index, both `393 B`); a force-inline function template append outlines at `137` (`393 B, +0x0`); a
// `< 50` capacity check scores `140` (`401 B, +0x11`). On the match-only key-before-count 51 base (`+0x11d`, 6 trials):
// `s_data_datum_iterator` with no datum local, declaring a local `s_record_pool_iterator` copy, a 2-field cursor, or a
// second pool pointer inside `if (start >= 0 && start < data->high_water_index)` without a separate start helper, and
// putting `if (index == NONE)` first in the step all tie 51 (`400 B`, still hoisting `high_water_index` into `edi`);
// passing a 2-field cursor by value into a force-inline scan helper after the guard emits retail's memory guard compare
// plus a redundant inner loop compare at `52` (`400 B, +0x11d`). Body unchanged at 65.
// M3 lane GA r176 (12 untried compiled fast trials with all 18 matched peers in this file MATCH unless noted, 0
// caveats; control 65 at 400/393 B, +0x91; body unchanged): on clean 65 base (7 trials), inline key and flag
// predicate members on `s_entry_c` and a shared 2-caller value-setter member on `s_level_datum` (with `0x19c6d0`)
// both tie 65 (`400 B`, same code); a chained-return `operator<<` member on `s_flagged_keys` reaches 51 (`400 B,
// +0x11d`, NOT kept: one-caller member helper, same prefix as value-taking push); `memmove` into
// `flagged.elements[index]` scores 121 (`400 B, +0x0`); a member entry getter on `s_table_c` (shared across
// `0x19c580`, `0x19c5f0` and `0x19c7e0`) scores 139 (`393 B, +0x0`, breaking `0x19c580`, `0x19c5f0`, `0x19c970` and
// `0x19c9a0`); a Loop-2 key read pointer stepped in the body scores 139 (`393 B, +0x0`); a `__forceinline` member
// function template append on `s_flagged_keys` outlines at 140 (`384 B, +0x0`). On the match-only key-before-count
// 51 base (`+0x11d`, 5 trials, all still hoisting `data->high_water_index` into `edi`): derived
// `s_record_pool_iterator` wrappers (calling `data_iterator_next_inlined(this)` or constructor-initialized with an
// inline member scan) and a file-local `__forceinline` bound predicate called via the pool at the guard and
// `iterator->data` at the latch all tie 51 (`400 B, +0x11d`); bitwise `~x != 0` on `0x19c6d0`'s Loop-2 handle and
// `0x19c7e0`'s Loop-3 search scores 53 (`401 B`, breaking `0x19c6d0` to 20); invoking `c_array_sorter` via a pointer
// local scores 66 (`400 B, +0xd`). Body unchanged at 65.
// M3 lane GA r181 (17 untried compiled fast trials across 2 batches with all 18 matched peers in this file MATCH
// unless noted, 0 caveats; control 65 at 400/393 B, +0x91; body unchanged): on clean 65 base (7 trials), ternary
// statement push, short-circuit `&&` push, a 4-byte POD key struct copied directly from `entry->key` into
// `flagged.elements[index]`, declaring `iterator`/`datum` ahead of the `sorter` block, and `for` with only the walk
// condition all tie 65 (`400 B`, same code); `datum->flag |= (binary_search_4byte(...) != NONE)` scores 72 (`405 B`);
// early-return `get_entry_c` scores 139 (`393 B, +0x0`, breaking `0x19c580`, `0x19c5f0`, `0x19c970` and `0x19c9a0`).
// On the match-only key-before-count 51 base (+0x11d, 10 trials, all without forced inlining): plain-inline step
// helpers wrapping a late-defined start helper, a by-value cursor factory, a plain start-and-advance pair, a step
// copying `*iterator` into a local copy, or a guard-checking cursor constructor all stay out of line at 82/93 (`368
// B, +0xd`); inlining those same five forms directly inside the walk loop (or via a plain-inline scan helper) avoids
// outlining but still hoists `data->high_water_index` into `edi` and moves `data` to a register argument (`131`-`150`,
// breaking `0x19c190` to 6 on four of the five). Body unchanged at 65.
// M3 lane GB r187 (14 untried compiled fast trials with all 18 matched peers in this file MATCH unless noted, 0
// caveats; control 65 at 400/393 B, +0x91; body unchanged): on clean 65 base (8 trials): 4-field aggregate
// `s_data_datum_iterator` (`{ NULL, data, NONE, NONE }`) with `data_datum_iterator_next_inlined`, `word identifier` +
// `byte flag` on `s_level_datum`, plain-inline `__cdecl` (value last or first) and `__stdcall` (value last) 3-argument
// flagged-set helpers calling a plain-inline slot-add helper, and a POD class-template key stack all tie `65` (`400 B`,
// same code, all 18 peers MATCH); `while` directly over `data_next_absolute_index_inlined` or `data_find_index` +
// `data_datum_iterator_set_current` both score `136` (`382 B`, breaking `0x19c190`). On the match-only key-before-
// count 51 base (+0x11d, 6 trials without `__forceinline`, all still hoisting `data->high_water_index` into `edi`):
// 4-field aggregate `s_data_datum_iterator` with `data_datum_iterator_next_inlined` ties `51` (`400 B, +0x11d`, all
// 18 peers MATCH); copying `iterator` into a local copy before calling `data_iterator_next_inlined` or
// `data_datum_iterator_next_inlined` scores `133` / `151` (`441 B`, all 18 peers MATCH); a plain-inline 2-line start
// helper with an inline `for` loop (`131` at `396 B`), `do-while` over `data_find_index` +
// `data_datum_iterator_set_current` (`137` at `382 B`), and an inline `bit_vector_test` walk (`137` at `382 B`) all
// hoist the bound and break `0x19c190`. Body unchanged at 65.
// M3 lane GB r190 (11 untried compiled fast trials across 2 batches with all 18 matched peers in this file MATCH
// unless noted, 0 caveats; control 65 at 400/393 B, +0x91; body unchanged): on clean 65 base (7 trials), existing
// `bit_vector_test` on `entry->flags`, 1-argument `get_entry_c` calling `get_table_c` inside (shared with `0x19c580`
// and `0x19c5f0`), plain-inline post-increment slot-adding and `operator[]` members on `s_flagged_keys`, and declaring
// `table` and `count` ahead of `keys` and `flagged` all tie `65` (`400 B`, same code); `short count` in
// `s_flagged_keys` scores `73` (`403 B, +0x30`); `word` or `short` index parameter on `level_datum_get` (shared with
// `0x19c6d0`) scores `41` (`393 B, +0x91`, breaking `0x19c6d0` via `movzx`); a plain-inline 2-field pool-and-slot
// cursor with start and advance methods inside the walk loop (no `__forceinline`, no `volatile`) reproduces both
// `[ebx+0x38]` bound reads and scores `14` (`393/393 B, +0x91`, NOT kept: per-site cursor copy of the shared walk and
// hand-inverted `do-while`). On the match-only key-before-count 51 base (+0x11d, 4 trials): a shared 2-caller
// plain-inline sort-and-refill helper with `0x19c6d0` ties `51` (`400 B`, `0x19c6d0` MATCH); a plain-inline free start
// helper on a local `s_record_pool_iterator` copy with a `for` loop scores `53` (`400 B, +0x11d`, still hoisting
// `[ebx+0x38]`); the plain-inline 2-field cursor start and advance methods inside the walk loop reach `0` (`MATCH
// 393/393 B`, all 18 peers `MATCH`, without `__forceinline` or `volatile`; NOT kept: per-site cursor copy of the
// shared walk, hand-inverted `do-while` and one-use key). Body unchanged at 65.
// M3 lane GA r193 (12 untried compiled fast trials with all 18 matched peers in this file MATCH every run, 0 caveats;
// control 65 at 400/393 B, +0x91; body unchanged): on clean 65 base (7 trials), non-inline slot-allocating and
// element-pointer or subscript methods on `s_flagged_keys` defined after the function and called in one statement, a
// late non-inline 2-caller sort-and-refill helper shared with `0x19c6d0`, late non-inline `get_table_c` and
// `get_entry_c` defined after the function, and a no-copy plain `for` walk comparing `iterator.data->high_water_index`
// in the guard before loading a local pool pointer inside the `if` all tie `65` (`400 B`, same code); a 2-use
// `long key` for the empty test and flagged store only scores `97` (`393 B, +0x35`); a plain-inline 2-field
// pool-and-slot cursor with start and advance methods and a plain `for` loop (no `__forceinline`, no `volatile`, no
// hand-inverted `do-while`) scores `14` (`393/393 B, +0x91`, NOT kept: per-site copy of the shared walk). On the
// match-only key-before-count 51 base (+0x11d, 5 trials without `__forceinline` or `volatile`): both directions of the
// no-copy guard/loop pool-pointer split tie `51` (`400 B`, still hoisting `[ebx+0x38]` into `edi`), whereas the
// 2-field pool-and-slot cursor with plain `for`, plain `while`, or late non-inline start/advance methods with plain
// `for` all reach `0` (`MATCH 393/393 B`, all 18 peers `MATCH`; NOT kept: per-site copy of the shared walk and one-use
// key). Body unchanged at 65.
// @retail 0x19c7e0
void function_19c7e0(s_record_pool *data)
{
	long keys[50];
	s_flagged_keys flagged;
	s_table_c *table = get_table_c();
	long count = 0;
	flagged.count = 0;

	if (table)
	{
		for (long i = 0; i < table->count; i++)
		{
			s_entry_c *entry = get_entry_c(get_table_c(), i);

			if (entry->key != NONE)
			{
				keys[count++] = entry->key;
				if (entry->flags & 1)
				{
					long index = flagged.count;
					flagged.count = index + 1;
					flagged.elements[index] = entry->key;
				}
			}
		}
	}

	qsort(keys, count, sizeof(long), function_19c9a0);
	record_pool_release_all(data);
	for (long i = 0; i < count; i++)
	{
		long datum_index = record_pool_allocate(data);

		if (datum_index != NONE)
			level_datum_get(data, datum_index & 0xffff)->value = keys[i];
	}

	{
		c_array_sorter sorter;
		sorter.sort_4byte(flagged.elements, flagged.count, function_19c7c0, 0);
	}
	s_record_pool_iterator iterator;
	s_level_datum *datum;

	iterator.data = data;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((datum = (s_level_datum *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (binary_search_4byte(datum->value, flagged.elements, flagged.count, function_19c7d0, 0) != NONE)
			datum->flag = true;
	}
}

/* a path of up to 259 characters */
struct s_level_path
{
	char string[0x104];
};

// @retail 0x19c9e0
char *level_path_print(s_level_path *path, char const *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	_vsnprintf(path->string, sizeof(path->string) - 1, format, arguments);
	path->string[sizeof(path->string) - 1] = 0;

	return path->string;
}

/* retail inlines function_16b790 here (unknown_16b570.cpp is /Ob1) */
static inline void data_make_valid_inlined(s_record_pool *data)
{
	data->valid = 1;
	record_pool_release_all(data);
}

/* the scenario's type at +0x10 */
struct s_level_scenario_view
{
	byte unknown00[0x10];
	short type;
};

/* a found content package: its directory and display name (online_feedback.cpp) */
struct s_content_item
{
	char directory[0x104];
	word display_name[0x80];
};

bool content_find_first(s_content_item *item, void **find_handle);
bool content_find_next(void *find_handle, s_content_item *item);
bool __stdcall function_19bfd0(s_content_item *item);

#if !GAME_BUILD
extern bool g_54e7f8;
#endif

/* reads the map files the disc holds; remembers whether one failed */
// @retail 0x19c120
void function_19c120(void)
{
	g_54e7f8 = false;
	if (((s_level_scenario_view *)g_4e0350)->type == 2)
	{
		void *handle;
		s_content_item item;

		item.directory[0] = 0;
		item.display_name[0] = 0;
		if (content_find_first(&item, &handle) != 0)
		{
			do
			{
				if (!function_19bfd0(&item))
					*(volatile bool *)&g_54e7f8 = true;
			}
			while (content_find_next((void *)handle, &item));
		}
	}
}

/* rebuilds both level lists */
// @retail 0x19c190
void function_19c190(void)
{
	data_make_valid_inlined(g_4ee4e8);
	data_make_valid_inlined(g_4ee4e4);
	function_19c120();
	function_19c6d0(g_4ee4e8, 1);
	function_19c7e0(g_4ee4e4);
}
