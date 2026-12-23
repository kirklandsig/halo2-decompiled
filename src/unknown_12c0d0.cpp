// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_12C0D0.CPP: the texture cache: a data array of entries (one per
   bitmap level in memory) whose memory is a block of the physical memory
   allocator g_4e6464, a data array of predicted bitmaps waiting to be loaded,
   and the cache's scale, raised and lowered with how full it is. Its memory
   is set up in unknown_12d9f0.cpp's neighbour 0x12c1e0. */

#include "unknown_11c920.h"
#include "data_array.h"
#include "data_slot_walk.h"
#include "globals.h"
#include "physical_memory.h"
#include "unknown_12b400.h"
#include "unknown_122870.h"
#include "async.h"
#include <xtl.h>
#include <string.h>
#include "unknown_080e10.h"

/* the part of a bitmap's data block the cache keeps track of */
struct s_bitmap_data
{
	byte unknown00[0xa];
	short type;
	byte unknown0c[2];
	word flags;
	byte unknown10[6];
	byte level_bias;
	byte cache_format;
	byte unknown18[4];
	long data_offsets[3];
	long block_indices[3];
	long field_34[3];
	long unknown40[4];
	D3DTexture *texture;
	long unknown54;
	real minimum_scale;
	/* the hardware texture header, built in place over the bitmap's
	   description of it (an offset into the shared pixel data, its format
	   and its size) */
	long hardware_common;
	dword hardware_data;
	long hardware_lock;
	union
	{
		dword hardware_format;
		struct
		{
			short format;
			short width;
		};
	};
	union
	{
		dword hardware_size;
		struct
		{
			short height;
			short depth;
		};
	};
	long unknown70;
};

/* an entry of the texture cache (0x28 bytes) */
struct s_texture_cache_entry
{
	byte unknown00[2];
	byte flags;
	bool resident;
	long pending;
	byte unknown08[4];
	long hardware_format;
	s_bitmap_data *bitmap;
	D3DResource resource;
	byte unknown20[8];
};

/* a bitmap predicted to be needed soon (8 bytes) */
struct s_texture_cache_request
{
	short salt;
	short unknown02;
	s_bitmap_data *bitmap;
};

/* a block of the cache's memory lent out (bink movies, the simulation world):
   the header sits just below the memory it describes */
typedef void (__stdcall *texture_cache_lock_proc)(void *address, long user_data);

struct s_texture_cache_lock
{
	long block_index;
	dword signature;
	void *address;
	long size;
	long user_data;
	texture_cache_lock_proc update;
	texture_cache_lock_proc release;
	s_texture_cache_lock *previous;
	s_texture_cache_lock *next;
};

s_record_pool *g_4e6454;
s_record_pool *g_4e6458;
s_texture_cache_lock *g_4e645c;
long g_4e646c;
dword g_4e6460;
s_physical_object *g_4e6464;
bool g_4e6479;
bool g_4e647a;
real g_4e647c;
dword g_4e6480;
long g_4e6484;
long g_4e6488;
dword g_55e724;
bool g_468841 = true;

long function_120bf0(void);
void __stdcall texture_cache_block_delete(long datum_index);
byte __stdcall texture_cache_entry_state(long datum_index);
bool __stdcall texture_cache_entry_busy(long datum_index);

static inline s_texture_cache_entry *texture_cache_entry_get(long datum_index)
{
	return (s_texture_cache_entry *)g_4e6454->data + (datum_index & 0xffff);
}

// @retail 0x12c0d0
void texture_cache_initialize(void)
{
	g_4e6454 = data_new_inlined("xbox texture", 0x200, sizeof(s_texture_cache_entry), 0, g_468758);
	g_4e6458 = data_new_inlined("xbox predicted texture", 0xc8, sizeof(s_texture_cache_request), 0, g_468758);
	g_4e6464 = physical_memory_new("xbox texture cache", 0, 0xc, 0x200, texture_cache_block_delete, texture_cache_entry_busy, texture_cache_entry_state, g_468758);
	g_4e6464->state = 2;
}

// @retail 0x12c190
void texture_cache_dispose(void)
{
	if (g_4e6454)
	{
		data_dispose(g_4e6454);
		g_4e6454 = NULL;
	}
	if (g_4e6464)
	{
		g_4e6464->allocator->deallocate(g_4e6464);
		g_4e6464 = NULL;
	}
}

// @retail 0x12c1e0
void texture_cache_initialize_for_new_map(void)
{
	long available = physical_memory_available();
	long pages = available / 4096;

	g_4e6460 = (dword)physical_memory_malloc_fixed(pages * 4096, PAGE_READWRITE | PAGE_WRITECOMBINE);
	g_4e6464->method_13d8b0(pages);
	g_4e6454->valid = true;
	record_pool_release_all(g_4e6454);
	g_4e6458->valid = true;
	record_pool_release_all(g_4e6458);
}

/* raises the cache's scale while it is nearly full, lowers it while it is not */
// @retail 0x12c2e0
void texture_cache_update_scale(void)
{
	real usage = 0.0f;
	long page_count = g_4e6464->page_count;

	if (page_count > 0)
	{
		usage = (real)physical_memory_used_pages(g_4e6464, 5) / (real)page_count;
	}
	g_4e6464->state = 2;
	if (g_468841 && page_count > 0)
	{
		if (usage >= 0.95f || g_4e647a)
		{
			g_4e647c += 0.05f;
		}
		else if (usage >= 0.85f)
		{
			g_4e647c += 0.02f;
		}
		else if (usage <= 0.5f)
		{
			g_4e647c -= 0.05f;
		}
		else if (usage <= 0.6f)
		{
			g_4e647c -= 0.02f;
		}
		else if (usage <= 0.7f)
		{
			g_4e647c -= 0.01f;
		}
		if (g_4e647c < 0.0f)
		{
			g_4e647c = 0.0f;
		}
		else if (g_4e647c > 2.0f)
		{
			g_4e647c = 2.0f;
		}
	}
	else
	{
		g_4e647c = 0.0f;
	}
	g_4e647a = false;
}

static inline bool texture_cache_lock_exists(s_texture_cache_lock *lock)
{
	s_texture_cache_lock *other;

	for (other = g_4e645c; other; other = other->next)
	{
		if (other == lock)
		{
			return true;
		}
	}
	return false;
}

static inline bool texture_cache_lock_exists_12c400(s_texture_cache_lock *lock)
{
	s_texture_cache_lock *other = g_4e645c;

	if (g_4e645c)
	{
		do
		{
			if (other == lock)
			{
				return true;
			}
			other = other->next;
		} while (other);
	}
	return false;
}

// @retail 0x12c400
void texture_cache_update_locks(void)
{
	s_texture_cache_lock *lock = g_4e645c;

	if (g_4e645c)
	{
		do
		{
			if (lock->update)
			{
				lock->update(lock->address, lock->user_data);
			}
			if (!texture_cache_lock_exists_12c400(lock))
			{
				lock = g_4e645c;
			}
			else
			{
				lock = lock->next;
			}
		} while (lock);
	}
}

// @retail 0x12c530
void function_12c530(void)
{
	if (g_4e6454->valid)
	{
		s_record_pool_iterator iterator;
		s_texture_cache_entry *entry;

		iterator.data = g_4e6454;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while ((entry = (s_texture_cache_entry *)slot_walk_advance(&iterator)) != NULL)
		{
			if (entry->bitmap)
			{
				entry->bitmap->unknown54 = 0;
				entry->bitmap->texture = NULL;
				entry->bitmap->unknown70 = 0;
			}
		}
	}
	g_4e6488 = 4;
}

// @retail 0x12d160
byte __stdcall texture_cache_entry_state(long datum_index)
{
	s_texture_cache_entry *entry = texture_cache_entry_get(datum_index);
	byte result = 0;

	if (entry->flags & 1)
		return 0x10;
	if (entry->pending)
		result = 0x20;
	return result;
}

// @retail 0x12d1a0
bool __stdcall texture_cache_entry_busy(long datum_index)
{
	s_texture_cache_entry *entry = texture_cache_entry_get(datum_index);

	if (entry->flags & 1)
		return true;
	if ((entry->flags & 2) && !g_4e6479)
		return true;
	if (entry->hardware_format == NONE)
		return false;
	else if (entry->resident && !D3DResource_IsBusy(&entry->resource))
		return false;
	else
		return true;
}

/* the physical memory's callback when a block is freed: waits for the GPU to
   be done with the texture, then forgets it */
// @retail 0x12d200
void __stdcall texture_cache_block_delete(long datum_index)
{
	s_texture_cache_entry *entry = texture_cache_entry_get(datum_index);

	if (entry->bitmap)
	{
		while (texture_cache_entry_busy(datum_index))
		{
			async_globals.tasks_added = function_120bf0();
			if (entry->resident)
			{
				D3DResource_BlockUntilNotBusy(&entry->resource);
			}
		}
		entry->bitmap->block_indices[entry->pending] = NONE;
		entry->bitmap->unknown40[entry->pending] = 0;
		if (entry->pending == 0)
		{
			entry->bitmap->unknown54 = 0;
			entry->bitmap->texture = NULL;
			entry->bitmap->unknown70 = 0;
		}
	}
	record_pool_release(g_4e6454, datum_index);
}

/* whether a bitmap format is one the cache scales down (not the compressed
   formats 12-16) */
// @retail 0x12ccb0
bool texture_cache_format_scalable(long format)
{
	bool result = false;

	switch (format)
	{
	case 1:
	case 2:
	case 3:
	case 4:
	case 5:
	case 6:
	case 7:
	case 8:
	case 9:
	case 10:
	case 11:
	case 17:
	case 18:
		result = true;
		break;
	}
	return result;
}
/* asks for a bitmap: touches its block when it is in the cache, else queues
   a request for it */
// @retail 0x12cc10
bool texture_cache_bitmap_request(s_bitmap_data *bitmap)
{
	bool result = false;

	if (g_4e6458->valid)
	{
		if (bitmap->block_indices[0] != NONE)
		{
			s_texture_cache_entry *entry = texture_cache_entry_get(bitmap->block_indices[0]);

			((s_physical_block *)g_4e6464->blocks->data)[bitmap->block_indices[0] & 0xffff].time = g_4e6464->time;
			if (entry->resident)
			{
				result = true;
			}
		}
		else if (!(bitmap->flags & 0x400))
		{
			long request_index = record_pool_allocate(g_4e6458);

			if (request_index != NONE)
			{
				((s_texture_cache_request *)g_4e6458->data)[request_index & 0xffff].bitmap = bitmap;
				bitmap->flags |= 0x400;
			}
			else if (GetTickCount() > g_55e724)
			{
				g_55e724 = GetTickCount() + 30000;
			}
		}
	}
	return result;
}

/* forgets a bitmap: its request and its blocks */
// @retail 0x12c770
void texture_cache_bitmap_unload(s_bitmap_data *bitmap)
{
	if (bitmap->flags & 0x200)
	{
		long *block_index;
		long count;

		if (bitmap->flags & 0x400)
		{
			s_record_pool_iterator iterator;
			s_texture_cache_request *request;

			iterator.datum_index = NONE;
			iterator.index = NONE;
			iterator.data = g_4e6458;
			while ((request = (s_texture_cache_request *)data_iterator_next_calling(&iterator)) != NULL)
			{
				if (request->bitmap == bitmap)
				{
					record_pool_release(g_4e6458, iterator.datum_index);
					break;
				}
			}
		}
		block_index = bitmap->block_indices;
		count = 3;
		do
		{
			if (*block_index != NONE)
			{
				g_4e6464->block_delete(*block_index);
				*block_index = NONE;
			}
			block_index[6] = 0;
			block_index++;
		}
		while (--count);
		bitmap->flags &= ~0x600;
		bitmap->unknown54 = 0;
	}
}

/* lends out size bytes of the cache's memory, page aligned, or NULL */
// @retail 0x12d2f0
long __stdcall function_12d2f0(long size, long user_data, long update, long release)
{
	long result = 0;
	long block_index = function_13d370(g_4e6464, size + 0x2023, 1);

	if (block_index != NONE)
	{
		byte *address = (byte *)((((((s_physical_block *)g_4e6464->blocks->data)[block_index & 0xffff].offset << g_4e6464->page_shift) + g_4e6460 + 0x1023)) & 0xfffff000);
		s_texture_cache_lock *lock = (s_texture_cache_lock *)address - 1;
		s_texture_cache_entry *entry = texture_cache_entry_get(datum_new_at_index_with_salt(g_4e6454, block_index));

		lock->signature = (dword)address ^ 0x2281972;
		lock->block_index = block_index;
		lock->address = address;
		lock->size = size;
		lock->update = (texture_cache_lock_proc)update;
		lock->release = (texture_cache_lock_proc)release;
		lock->user_data = user_data;
		lock->previous = NULL;
		lock->next = g_4e645c;
		if (g_4e645c)
		{
			g_4e645c->previous = lock;
		}
		g_4e645c = lock;
		XPhysicalProtect(lock->address, lock->size, PAGE_READWRITE);
		memset(&entry->flags, 0, sizeof(s_texture_cache_entry) - 2);
		entry->flags |= 1;
		result = (long)address;
	}
	return result;
}

double timing_ticks_to_seconds(__int64 ticks);

/* 0x12c600 (xbox_texture_cache_update.cpp): the cache's per-frame update */
void function_12c600(void);

/* takes back every lent block, waits for the GPU, and forgets the predicted
   bitmaps */
// @retail 0x12d0a0
void function_12d0a0(void)
{
	while (g_4e645c)
	{
		g_4e645c->release(g_4e645c->address, g_4e645c->user_data);
	}
	D3DDevice_KickPushBuffer();
	D3DDevice_IsBusy();
	physical_memory_flush(g_4e6464);
	if (g_4e6458->valid)
	{
		s_record_pool *data = g_4e6458;
		long index = NONE;

		while ((index = slot_walk_find_used(data, index + 1)) != NONE)
		{
			s_texture_cache_request *request = (s_texture_cache_request *)(data->data + data->size * index);

			long local_0 = (request->salt << 16) | index;
			request->bitmap->flags &= ~0x400;
			record_pool_release(data, local_0);
		}
	}
}

// @retail 0x12c290
void texture_cache_dispose_from_old_map(void)
{
	g_4e6479 = true;
	function_12d0a0();
	g_4e6454->valid = false;
	g_4e6458->valid = false;
	if (g_4e646c)
	{
		g_4e646c = 0;
	}
	g_4e6464->method_13d8b0(0);
	g_4e6460 = 0;
}

/* an iteration over the tags of one group (unknown_122870.cpp) */
struct s_tag_iterator
{
	long unknown00;
	long unknown04;
	long datum_index;
	long next_index;
	long group_tag;
};

long function_122c70(s_tag_iterator *iterator);
long function_213760(dword location, long size, void *buffer, dword *bytes_read, bool *done, long category, long priority);

/* where the cache file keeps the bitmaps' shared pixel data, and its size */
#define g_547858 (cache_file_globals.header.map_fields.shared_pixel_data_offset)
#define g_54785c (cache_file_globals.header.map_fields.shared_pixel_data_size)
bool g_4e6468;

struct s_bitmap_group_view
{
	byte unknown00[0x44];
	long bitmap_count;
};

/* walks the bitmap tags, then reads the shared pixel data into the top of
   the physical memory */
// @retail 0x12c640
void texture_cache_load_shared_data(void)
{
	s_tag_iterator iterator;
	long tag_index;

	iterator.next_index = 0;
	iterator.group_tag = 'bitm';
	while ((tag_index = function_122c70(&iterator)) != NONE)
	{
		s_bitmap_group_view *bitmap = (s_bitmap_group_view *)g_4e3b44[tag_index & 0xffff].bytes;

		for (short i = 0; i < bitmap->bitmap_count; i++)
		{
		}
	}
	if (g_547858 && g_54785c)
	{
		long size = g_54785c;
		long aligned_size = (size + 0xfff) & 0xfffff000;
		long read_size = size;
		void *memory;
		bool volatile done;

		if (size & 0x1ff)
		{
			read_size = (size | 0x1ff) + 1;
		}
		memory = physical_memory_malloc_fixed(aligned_size, PAGE_READWRITE | PAGE_WRITECOMBINE);
		g_4e646c = (long)memory;
		g_4e6468 = true;
		function_213760(g_547858, read_size, memory, NULL, (bool *)&done, 3, 7);
		if (!done)
		{
			while (!done)
			{
				SwitchToThread();
			}
		}
	}
	else
	{
		g_4e6468 = false;
	}
}

extern long g_450768[2][24];
short bitmap_get_mipmap_count(short width, short height, short depth, short format, bool linear, short maximum_levels);
long log2_floor(dword value);

/* builds a bitmap's hardware texture header over its description, pointing
   into the shared pixel data; the logarithms come from log2_floor, which
   copies its argument into a local before the loop */
// @retail 0x12c820
void texture_cache_bitmap_build_texture(s_bitmap_data *bitmap)
{
	D3DTexture *texture = (D3DTexture *)&bitmap->hardware_common;
	dword data = bitmap->hardware_data + g_4e646c;
	short format = bitmap->format;
	long hardware_format = g_450768[0][format];
	long levels;

	if ((bitmap->flags & 0x20) && (format == 10 || format == 11))
	{
		hardware_format = 0x33;
	}
	short depth = bitmap->depth;
	short height = bitmap->height;
	short width = bitmap->width;
	levels = bitmap_get_mipmap_count(width, height, depth, format, (bitmap->flags >> 4) & 1, 0);
	/* the size fields are taken as 32-bit values from here on */
	dword texture_width = width;
	dword texture_height = height;
	dword texture_depth = depth;
	texture->Data = 0;
	texture->Lock = 0;
	texture->Common = 0x40001;
	texture->Format = 9;
	if (bitmap->type == 2)
	{
		texture->Format = 0xd;
	}
	texture->Format |= (((bitmap->type != 1 ? 2 : 3) | (hardware_format << 4)) << 4) | ((levels + 1) << 16);
	texture->Format |= (short)log2_floor(texture_width) << 20;
	texture->Format |= (short)log2_floor(texture_height) << 24;
	texture->Format |= (short)log2_floor(texture_depth) << 28;
	texture->Size = 0;
	texture->Data = data & 0xfffffff;
}

/* a bitmap's hardware texture in the shared pixel data, built the first time
   it is asked for */
// @retail 0x12c960
D3DTexture *texture_cache_bitmap_get_shared_texture(s_bitmap_data *bitmap)
{
	D3DTexture *result = NULL;

	if (g_4e6468)
	{
		D3DTexture *texture = (D3DTexture *)&bitmap->hardware_common;

		if (texture->Common || bitmap->hardware_lock > 0)
		{
			if ((long)texture->Common <= 0)
			{
				texture_cache_bitmap_build_texture(bitmap);
			}
			result = texture;
		}
	}
	return result;
}

bool g_4e647b;

/* the texture to draw a bitmap with at a scale: its own when it is not
   cached, the shared one for scalable formats, else the cached level the
   scale (raised by the cache's own bias) asks for when it is resident; a
   texture remembered for this frame or the next wins */
// score 40 (was 40): the loop counter is cleared in EDI where retail clears ECX, so the compare
// uses a different register.
// @retail 0x12ccf0
D3DTexture *texture_cache_bitmap_get_texture(s_bitmap_data *bitmap, dword flags, real bias)
{
	D3DTexture *result = NULL;
	real scale = bias;
	bool unscaled;
	long level;

	if (g_468841)
	{
		scale = (real)bitmap->level_bias * 0.01f;
		scale += bias;
		scale += g_4e647c;
	}
	unscaled = (bool)((flags >> 2) & 1);
	if (unscaled)
	{
		scale = 0.0f;
	}
	if (!(bitmap->flags & 0x200))
	{
		result = bitmap->texture;
	}
	else if (g_4e647b && texture_cache_format_scalable(bitmap->cache_format))
	{
		if (unscaled)
		{
			result = NULL;
		}
		else
		{
			result = texture_cache_bitmap_get_shared_texture(bitmap);
		}
	}
	else if (bitmap->minimum_scale > scale)
	{
		level = 0;

		if (scale >= 2.0f)
		{
			level = 2;
		}
		else if (scale >= 1.0f)
		{
			level = 1;
		}
		if (bitmap->block_indices[level] != NONE)
		{
			s_texture_cache_entry *entry = texture_cache_entry_get(bitmap->block_indices[level]);

			((s_physical_block *)g_4e6464->blocks->data)[bitmap->block_indices[level] & 0xffff].time = g_4e6464->time;
			if (entry->resident)
			{
				result = (D3DTexture *)&entry->resource;
				if (!level)
				{
					bitmap->unknown70 = g_4e6488 + 2;
					bitmap->texture = result;
				}
			}
		}
	}
	if (bitmap->unknown70 >= g_4e6488 && bitmap->texture)
	{
		return bitmap->texture;
	}
	return result;
}

/* the highest level (of three) worth loading at a scale: level 1 needs a
   scale of 1, level 2 of 2, and only levels over 1 KB count after the first */
// @retail 0x12cb10
long texture_cache_bitmap_level(s_bitmap_data const *bitmap, real scale)
{
	long result = 0;

	for (long i = 0; i < 3; i++)
	{
		if (bitmap->data_offsets[i] != NONE)
		{
			long size = bitmap->field_34[i];

			if (size && (!i || size > 0x400))
			{
				real thresholds[3] = { 0.0f, 1.0f, 2.0f };

				if (thresholds[i] > scale)
				{
					break;
				}
				result = i;
			}
		}
	}
	return result;
}

/* function_12d2f0, pumping the cache until a block is free: not at all
   (type 0), or for up to 30 pumps and 0.1 seconds (type 1) or 90 pumps and
   one second (type 2) */
// score 2 (was 2): the tick reader's volatile zero stores are scheduled before EDI is pushed;
// retail pushes EDI first and stores them afterwards. Tried: split start 2; direct start 2;
// immutable start 2; result declaration before start 2; counter declaration before start 2;
// timeout before start 15; pump bound before start 10; nested allocation result 2; the reader
// `inline` 2 or unsigned 2; the reader storing rdtsc's halves into its local 129; the
// existing header reader function_80e13 2 (kept); the counter declared in the loop block 2;
// the size and page tests nested as in function_80e14 2.
// Round 101 (lane 7), `--fast`: `_ReadWriteBarrier();` before the reader, as matched 0x8c790 does, 2 (the stores then
// follow `push edi` as retail, but `xor esi, esi` sinks below it too); that with result declared before the barrier
// 111 (306 bytes, four callers lost); start declared first with the zero-initialized locals ahead of the barrier 113;
// the barrier right after the reader 6; the barrier with the counter declared in the loop's block 2.
// Round 53 (lane 11, `--fast`): the switch then `return function_80e14(...)` (the existing inline
// allocator) 87 (288 bytes, four callers lost); the type tests as an if/else-if chain 90; attempts
// declared before timeout 5; result declared after the switch 94; a plain static reader in this file 2.
// Round 85: zero-initialized start 100; timeout declaration before the read 2; pump bound declaration before
// the read 2; both declarations before the read 2; result/timeout declarations swapped 2; timeout/pump bound
// declarations swapped 4; split attempt initialization 2; attempt/pump declarations swapped 2; guarded switch
// with a shared attempt store 97. Opening body restored.
// Round 41 (lane 2, fast): the shared reader's local non-volatile with a C address taken, as `(void)&local`, a dead pointer,
// a const reference, a volatile pointer, or LARGE_INTEGER 93 each (the zero stores vanish); a volatile store through a cast 2.
// Round 132 (lane 8, fast): a file-local reader with a volatile LARGE_INTEGER 2, a volatile long[2] 2, a volatile two-long
// struct 2; the local's address passed to an inner forceinline holding the store and the rdtsc 2, a two-long array passed that
// way through a volatile long pointer 2. Harness, prologue only: non-volatile through that inner forceinline by pointer or by
// reference 144 (the stores vanish).
// Round 131 (lane 7, fast unless noted): the reader as a plain local in its own file, inlined at link time 93 (plain check; the stores
// vanish); file-local readers with one volatile half of a struct, low or high, 76/76; two separate volatile longs, either order 12/12; a
// volatile __int64 declared then assigned 2; a union stored through a plain member with a volatile member beside it, three shapes 93;
// the same union stored through its volatile member 2; `type` as the second, third, fourth or last parameter at the definition, the
// declarations and the calls 2 each (last also 0x1dc40 2); a forwarding helper for the reader, inline or forced inline, or storing through a pointer
// 2 each. Retail keeps every reader's two stores against the rdtsc at all 18 sites.
// Round 219 (lane 3, fast over all 183 functions of the reader header's includers): the barrier intrinsic inside the shared reader after
// its zero store 2 (nothing anywhere moves), before it 2 (0x80e10 13, 0x862e0 19, but 0x6a8a0 3 and 0x199740 4); the pump loop as
// `while (result == 0)` 2; an explicit `default: break;` 2; the pump counter initialised at its declaration 28.
// Round 156 (lane 5, fast): the two cases in source order 2, 1 2; the size/page guard as an early return with
// the loop unnested 94 (300 bytes, four callers lose); each case storing the pump bound first 2, the attempts
// first 4; the attempts declaration ahead of the reader 12. BLOCKED-BY the shared reader's form
// (include/unknown_080e10.h): only the reader's zero stores move, and no body statement reaches them.
// Round 174 (m3 lane 4, fast; an LTCG harness of this file with xbox_texture_cache_update.cpp, not exact elsewhere, shows the
// same prologue): the attempts declared right after start 5; the pump counter declared right after start 2. Reader forms in
// a harness copy only (the header untouched): a plain local with `__noop(&local)` 144 (the stores vanish, as plain does),
// a volatile local declared then assigned 2-equivalent, a volatile long pair initialised `{ 0, 0 }` 2-equivalent.
// Round 162 (m3 lane 5, fast; reader forms in a file-local copy, not kept): the rdtsc as two inline opcode bytes 2; two separate
// volatile longs 12 (they share one slot, frame 0x10, both stores still above `push edi`); the volatile local initialised from
// a defaulted parameter 2, from a `long` zero local 2; a local object with a volatile member zeroed by its constructor 93 (stores
// vanish); the result stored from eax/edx inside the asm block 129 (322 bytes). At 0x199740, 0x6a8a0 and 0x80e10 ours lifts only
// the low store, by one or two instructions; retail keeps the source order at each.
// Round 152 (m3 lane 7, fast): a 600 s permuter run (43 tries) best 2; start held in a LARGE_INTEGER 2; elapsed declared at
// function scope 2; the first read named `now` and copied into start 2; every declaration direct-initialised 2. Diagnostic:
// attempts non-volatile 90 (270 bytes): then only the low zero store rises above `push edi`, so the volatile attempts store
// after the rdtsc is what lifts the high store as well.
// Round 117 (m3 lane 12, fast): the pump counter and attempts as one volatile local (5 or 2, then 0 before the loop and
// counted in it, as retail's one slot holds) 57 (290 bytes: the zero stores stay above `push edi`, the merged local takes
// the lower slot and the loop's accesses grow), the same local named `pumps` 57 (the same code: the name does not move it).
// @retail 0x12d400
long function_12d400(long type, long size, long user_data, long update, long release)
{
	__int64 start = function_80e13();
	long result = 0;
	real timeout = 0.0f;
	long maximum_pumps = 0;
	volatile long attempts = 5;
	long pumps;

	switch (type)
	{
	case 1:
		timeout = 0.1f;
		maximum_pumps = 30;
		attempts = 2;
		break;
	case 2:
		timeout = 1.0f;
		maximum_pumps = 90;
		attempts = 2;
		break;
	}

	if (size > 0 && g_4e6464->page_count > 0)
	{
		pumps = 0;
		do
		{
			result = function_12d2f0(size, user_data, update, release);
			if (result == 0)
			{
				if (pumps < maximum_pumps)
				{
					pumps++;
					function_12c600();
				}
				else
				{
					__int64 elapsed = function_80e13() - start;
					if (elapsed < 0)
					{
						elapsed = 0;
					}
					if (!((real)timing_ticks_to_seconds(elapsed) < timeout))
					{
						break;
					}
					D3DDevice_KickPushBuffer();
					D3DDevice_IsBusy();
					SwitchToThread();
				}
			}
		} while (result == 0);
	}
	return result;
}

/* takes back memory lent out by function_12d2f0 */
// @retail 0x12d520
void function_12d520(long address)
{
	s_texture_cache_lock *lock = (s_texture_cache_lock *)address - 1;
	s_texture_cache_entry *entry = texture_cache_entry_get(lock->block_index);
	s_texture_cache_lock *next;
	s_texture_cache_lock *previous;

	XPhysicalProtect(lock->address, lock->size, PAGE_READWRITE | PAGE_WRITECOMBINE);
	entry->flags &= ~1;
	next = lock->next;
	previous = lock->previous;
	lock->signature = 0;
	if (next)
	{
		next->previous = previous;
	}
	if (previous)
	{
		previous->next = next;
	}
	else
	{
		g_4e645c = next;
	}
	g_4e6464->block_delete(lock->block_index);
}

struct s_type_7ba8e9;
long function_1365a0(s_type_7ba8e9 const *bitmap, short mipmap_index);

/* dimensions and resident level addresses used to build a texture header */
struct s_bitmap_texture_view
{
	dword signature;
	short width;
	short height;
	char depth;
	byte unknown09;
	short type;
	short format;
	word flags;
	byte unknown10[4];
	short mipmap_count;
	byte unknown16[0x40 - 0x16];
	dword level_addresses[3];
};

// @retail 0x12d6d0
void __stdcall function_12d6d0(s_bitmap_texture_view const *bitmap, long level, D3DTexture *texture)
{
	texture->Data = 0;
	texture->Lock = 0;
	texture->Common = 0x40001;
	if (bitmap->flags & 0x10)
	{
		long format = g_450768[1][bitmap->format];
		if ((bitmap->flags & 0x20) && (bitmap->format == 10 || bitmap->format == 11))
			format = 0x36;
		texture->Format = (format << 8) | 0x10029;
		long pitch = function_1365a0((s_type_7ba8e9 const *)bitmap, 0);
		texture->Size = ((((pitch - 1) / 64) << 12 | (bitmap->height - 1)) << 12) | (bitmap->width - 1);
	}
	else
	{
		real reductions[3] = { 0.0f, 1.0f, 2.0f };
		short reduction = (short)reductions[level];
		long width = bitmap->width >> reduction;
		long height = bitmap->height >> reduction;
		long depth = bitmap->depth >> reduction;
		long levels = bitmap_get_mipmap_count((short)width, (short)height, (short)depth, bitmap->format, false, bitmap->mipmap_count - reduction);
		long format = g_450768[0][bitmap->format];
		if ((bitmap->flags & 0x20) && (bitmap->format == 10 || bitmap->format == 11))
			format = 0x33;
		short width_bits = (short)log2_floor(width);
		short height_bits = (short)log2_floor(height);
		short depth_bits = (short)log2_floor(depth);

		texture->Format = (((((((depth_bits << 4) | height_bits) << 4) | width_bits) << 12 | format) << 4 |
			(bitmap->type == 1 ? 3 : 2)) << 4) | (bitmap->type == 2 ? 4 : 0) | ((levels + 1) << 16) | 9;
		texture->Size = 0;
	}
	D3DTexture_Register(texture, (void *)bitmap->level_addresses[level]);
}

// @retail 0x12d5a0
bool function_12d5a0(s_bitmap_data *arg_0, long arg_1, bool arg_2, bool arg_3, long arg_4)
{
	bool local_5 = arg_2 || arg_3;
	long local_6 = arg_0->field_34[arg_1];
	long local_0 = function_13d370(g_4e6464, local_6, local_5 ? 2 : 5);
	if (arg_2 && !arg_3)
		arg_4 = 7;
	if (local_0 != NONE)
	{
		long local_1 = (((s_physical_block *)g_4e6464->blocks->data)[local_0 & 0xffff].offset << g_4e6464->page_shift) + g_4e6460;
		datum_new_at_index_with_salt(g_4e6454, local_0);
		s_texture_cache_entry *local_2 = texture_cache_entry_get(local_0);
		local_2->resident = false;
		*(word *)&local_2->flags &= ~1; /* retail clears the bit with a word-wide and */
		local_2->pending = arg_1;
		local_2->bitmap = arg_0;
		memset(&local_2->resource, 0, sizeof(D3DTexture));
		arg_0->block_indices[arg_1] = local_0;
		arg_0->unknown40[arg_1] = local_1;
		if (!arg_1)
			arg_0->unknown54 = local_1;
		function_12d6d0((s_bitmap_texture_view *)arg_0, arg_1, (D3DTexture *)&local_2->resource);
		long local_3 = arg_0->field_34[arg_1];
		if (local_3 & 0x1ff)
			local_3 = (local_3 | 0x1ff) + 1;
		long local_7 = arg_0->data_offsets[arg_1];
		volatile long local_4 = arg_0->unknown40[3];
		local_2->hardware_format = function_213760(local_7, local_3, (void *)local_1, NULL, &local_2->resident, 3, arg_4);
		*(long *)local_2->unknown08 = arg_4;
		g_4e6484++;
		return true;
	}
	return false;
}

bool function_120ce0(long arg_0, long arg_1);
void function_125d60(void);

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// @retail 0x12c990
D3DTexture *function_12c990(s_bitmap_data *arg_0, long arg_1, bool arg_2, bool arg_3, bool arg_4, long arg_5, bool *arg_6, bool *arg_7)
{
	D3DTexture *local_0 = NULL;
	bool local_1 = async_globals.tasks_added > 25 || g_4e6484 >= 10;
	if (arg_2 && (arg_3 || arg_5 > 2 || !local_1))
	{
		if (arg_0->data_offsets[arg_1] != NONE && arg_0->field_34[arg_1] && (!arg_1 || arg_0->field_34[arg_1] > 0x400))
		{
			if (arg_0->block_indices[arg_1] == NONE)
			{
				if (!function_12d5a0(arg_0, arg_1, arg_3, arg_4, arg_5))
					*arg_7 = true;
			}
			if (arg_0->block_indices[arg_1] != NONE)
			{
				_ReadWriteBarrier();
				long local_2 = arg_0->block_indices[arg_1];
				s_texture_cache_entry *local_3 = texture_cache_entry_get(local_2);
				((s_physical_block *)g_4e6464->blocks->data)[local_2 & 0xffff].time = g_4e6464->time;
				if (!*(volatile bool *)&local_3->resident)
				{
					if (arg_3)
					{
						*arg_6 = true;
						function_120ce0(local_3->hardware_format, 7);
						function_120d50(&local_3->resident, true);
					}
					else if (arg_5 > *(long *)local_3->unknown08)
					{
						*(long *)local_3->unknown08 = arg_5;
						function_120ce0(local_3->hardware_format, arg_5);
					}
				}
				if (*(volatile bool *)&local_3->resident)
					local_0 = (D3DTexture *)&local_3->resource;
			}
		}
	}
	else if (arg_0->block_indices[arg_1] != NONE)
	{
		long local_4 = arg_0->block_indices[arg_1];
		s_texture_cache_entry *local_5 = texture_cache_entry_get(local_4);
		((s_physical_block *)g_4e6464->blocks->data)[local_4 & 0xffff].time = g_4e6464->time;
		if (*(volatile bool *)&local_5->resident)
			local_0 = (D3DTexture *)&local_5->resource;
	}
	return local_0;
}
#pragma function(_ReadWriteBarrier)

// @retail 0x12cb80
bool function_12cb80(s_bitmap_data *arg_0)
{
	bool local_0 = true;
	for (long local_1 = 0; local_1 < 3; local_1++)
	{
		if (arg_0->data_offsets[local_1] != NONE && arg_0->field_34[local_1] && (!local_1 || arg_0->field_34[local_1] > 0x400))
		{
			bool local_2;
			bool local_3;
			function_12c990(arg_0, local_1, true, true, false, 7, &local_2, &local_3);
			long local_4 = arg_0->block_indices[local_1];
			if (local_4 != NONE)
			{
				byte *local_5 = &texture_cache_entry_get(local_4)->flags;
				*local_5 |= 2;
			}
			else
				local_0 = false;
		}
	}
	return local_0;
}

#include <xmmintrin.h>
D3DTexture *function_12ce00(s_bitmap_data *arg_0, dword arg_1, real arg_2);

// @retail 0x12c450
void function_12c450(void)
{
	if (g_4e6458->valid && async_globals.tasks_added <= 25)
	{
		long local_0 = 0;
		struct { s_texture_cache_request *request; s_record_pool_iterator iterator; } local_1;
		local_1.iterator.data = g_4e6458;
		local_1.iterator.index = NONE;
		local_1.iterator.datum_index = NONE;
		while ((local_1.request = (s_texture_cache_request *)data_iterator_next_calling(&local_1.iterator)) != NULL && local_0 < 5)
		{
			s_bitmap_data *local_3 = local_1.request->bitmap;
			if (local_3->unknown70 <= g_4e6488 || !local_3->texture)
			{
				_mm_prefetch((char const *)&local_3->flags, _MM_HINT_T0);
				_mm_prefetch((char const *)&local_3->block_indices[0], _MM_HINT_T0);
				_mm_prefetch((char const *)&local_3->block_indices[1], _MM_HINT_T0);
				_mm_prefetch((char const *)&local_3->block_indices[2], _MM_HINT_T0);
				_mm_prefetch((char const *)local_3->texture, _MM_HINT_T0);
				if (!texture_cache_bitmap_get_texture(local_3, 2, 0.0f))
					function_12ce00(local_3, 2, 0.0f);
			}
			local_1.request->bitmap->flags &= ~0x400;
			record_pool_release(g_4e6458, local_1.iterator.datum_index);
			local_0++;
		}
	}
}


bool g_46883c;
bool g_46883d;
extern long g_4e6470, g_4e6474;
extern D3DResource *g_485ae4, *g_485ae8, *g_485aec;

// score 153 (was 178): the bitmap is coloured into ESI and the result lives in memory, where retail keeps the
// bitmap in EBP (cut before the block loop; the switch re-reads the parameter slot) and the result in ESI with slot
// stores; retail also keeps a zero register (EBX) after the load call. Round 158 (m3 lane 14, fast): the priority as
// an else-if chain with a `restricted` arm and a final `else priority = 2` 214 (sbb on the last arm); as one
// conditional expression 214; the parameter used directly (no address-read copy, `view` renamed) 193 (identical
// code); the block loop as `for (long i = 0; i < 3; i++)` 299 (unrolled); the time store indexed by
// `(word)block_index` 194; the entry through `(word)block_index` 195; the switch reading the parameter while the body
// reads the copy 193. Lead: the shared-texture getter (0x12c960, still matched) assigning its result before the build
// call gives retail's inlined block (`xor edi, edi` ... `mov edi, eax` ahead of the call) but 220 here.
// M3 lane 6 r247 (fast): that getter form with the parameter used directly 220, with a plain `view = bitmap` copy
// 220, with the level as `level = 0; if (!unscaled) level = ...` 220 (that alone on main's getter 197). The getter
// form gives retail's inlined block but leaves the result in memory and the bitmap in ESI; retail colours the bitmap
// EBP from entry, the result ESI (with its slot) and a zero in EBX after the load call. A forced-ranking search moves
// no single decision near: the bitmap's second-pass priority raised to the top 185, the zero or block picks 215-227.
// GB r25 (34 fast trials, 7 peers MATCH): priority `if (restricted) priority = 2; else if ...` with no final `else`
// 190 (646 B, reproduces retail's `je next; jmp end`); empty `if (restricted) {}` 193; switch setting `failed = true;`
// to the single exit 191 (663 B, reproduces retail's dead result-home store in all three arms); both 191 (with
// candidate outside `if` 191, with no early return after shared texture 190, with getter order 220); `for (long i = 0;
// i < 3; i++)` calling existing `function_12c990(..., false, false, false, 0, ...)` (inlines without unrolling,
// explaining retail's `&entry->resource != NULL` check) 193 (identical 645 B code; + priority & `failed` 191; + getter
// order 220; with `NULL, NULL`, reused `level`, `view` kept, `restricted, priority`, `waited` at top, `failed` before
// `restricted`, or renamed `bitmap_texture`/`a_texture`/`m_restricted`/`z_wait` all 191/193/220); `level` `if` 214/191;
// `do-while` calling `12c990` 191; `(dword)block_index & 0xffff` 193; pointer-range loop 223/214; `restricted` before
// `result` 202/200; bit-shift flags with direct `bitmap` 193. Body unchanged.
// M3 lane 15 r151 (H2M_FAST with 0x12c960 and 0x12ccf0, MATCH throughout): the block index read at each use in the
// block loop (no local) 193 (same code: the reads merge); the block's time store through a file-local inline taking
// the index 193 (same code); the result declared first 194; the parameter copy declared after the result 193; the
// scale as one sum 195; the shared-texture getter setting its result ahead of the build call re-measured 220.
// Readings: retail masks the block index twice in the loop (`mov ecx, eax; and ecx, 0xffff` for the entry, `and
// eax, 0xffff` for the physical block), which every source spelling here merges into one mask; a forced-ranking
// search puts the result's second web in ESI for 183 (then the bitmap takes EBP as retail, but the zero register
// in EBX after the load call and the loop's homes still differ).
// M3 lane GA r25 (74 fast trials with all 7 file/callee peers MATCH; control 193, al 104, mk 55; body unchanged):
// E1 (0x12c960 result = texture before build call, 0x12c960/0x12ccf0 stay MATCH) + if (restricted) priority = 2 +
// switch assigning D3DResource *fallback then result = (D3DTexture *)fallback; failed = true; + block_index for entry
// and *block_indices for time store hits 91 (660/658 B, +0xc5, 223/223 insns, al 56, mk 24: matches +0x000..+0x0c5
// verbatim, reproduces 2xAND, bitmap EBP, result ESI, and all 30 switch/epilogue insns verbatim; without fallback 99,
// orig priority 107, level-if 106; NOT kept: mixed block_index/*block_indices read, match-only). Clean E1 + T01 +
// failed = true switch + for-loop calling 0x12c990(..., false, false, false, 0, &waited, &failed) + restricted = false
// before g_468841 hits 116 (656/658 B, +0x3c, 222/223 insns, al 50, mk 24: bitmap EBP, result ESI, block_indices EDI,
// g_4e6454 EBP; with failed early too 117/122; NOT kept: moves restricted = false ahead of retail's 0x12ce61 store and
// late restricted = false scores 220). Nested if (g_4e6470 > 0) reproduces retail's exact 29-insn priority/call-setup
// (priority ECX, mov ebx, ecx) at 220-230; outer-if single exit 190/216; shared local 193/220; all *block_indices clean
// 220; physical_memory_touch 211; shared non-forceinline resident helper 327 (breaks 0x12c990). Left on 91 lead:
// g_4e6470/g_4e6474 EAX/ECX swap, priority in ECX, zero register in EBX after 0x12c990, and clean 2xAND.
// M3 lane GA r27 (24 fast trials, all 7 peers MATCH unless noted; body unchanged): on clean `for`-loop calling
// 0x12c990, dropping `local_4` in 0x12c990's `else if` (reading `block_indices[arg_1]` at both uses, 0x12c990 stays
// MATCH) 211 late / 120 early; `physical_block_get` helper in 0x12c990 116 early (0x12c990 MATCH); `(word)local_4` for
// entry in 0x12c990 reaches 95 early (`660/658 B`, `223/223` insns, `al=53, mk=26`, breaks 0x12c990 24), for time 297
// (0x12c990 34, 0x12c450 12), no-`local_4` + `(word)` time 216 (0x12c990 30), `resident` before time 232 (0x12c990 11);
// `__forceinline` 2-caller resident helper 115 (`al=50, mk=22`, breaks 0x12c990 120); inline clean `(word)` time/entry
// 218/217; nested `if (g_4e6470 > 0)` without duplicated `else if` (`if (!restricted && ...)`), `long throttle`,
// `0x12de70`-shape `if (restricted) wait = ...`, `long *last_used`, `blocks`/`block` ptrs, and bit shifts all tie 91
// on the mixed-read lead (116 on early `for`, 212 on late `for`); `switch (g_4e6474)` 222 (`pri=ECX`); `!loaded` first
// 122; `((flags & 16) == 0) + 1` 217 (breaks 0x12c450 15); nested + uninit `else priority = 2` 223.
// GB r29 (52 fast trials across 4 batches, all 7 peers MATCH unless noted; body unchanged): on E1 + `if (restricted)
// priority = 2` + `failed = true` switch + `for`-loop calling 0x12c990(..., false, false, false, 0, &waited, &failed),
// renaming `result`, top-declared uninit `restricted`/`failed` assigned after `g_468841`, dropping `bitmap_reference`,
// `do`-loop, `restricted`/`failed` after `0x200`, `texture_cache_bitmap_scale` helper, shift flags, `if`-init `loaded`,
// and `result = NULL` first all 220 (669 B, `bmp=ESI`, `result=MEM`); dropping `local_4` in 0x12c990 219; duplicated
// nested `g_4e6470 > 0` 224 (`pri=ECX`); `D3DResource *fallback` 212 (663 B); `restricted`/`failed`/`result` all
// initialized after `g_468841` 224 (218 with `fallback`, `pri=ECX`, `mk=87`, moves `result = NULL` past `g_468841`);
// `scale = bias` before flags 212; 1-stmt scale ternary 224 (6/7 peers); outer-`if` single exit 215/216. On `HEAD`,
// top-declared/C89 `restricted`/`failed` assigned after `g_468841` and renaming `result` tie 193 (220 with E1), so the
// spilled `result`/`restricted` slots follow first-store/web order rather than declaration/name order; `else scale =
// bias` 224 (6/7 peers). Early `restricted = false` before `result = NULL` and `g_468841` hits 118 (656/658 B, +0x35,
// `bmp=EBP`, `result=ESI`; NOT kept: moves `restricted = false` ahead of retail's 0x12ce61 store); on that lead,
// `fallback` breaks `bmp=EBP` (211; + `phys` ptr 211, 6/7 peers), `pri_else2` 223, uninit `priority` 223, `drop_local4`
// 122, `!loaded` first 129, and `long mode` / non-dup nested / `if/else` wait / `touch_block` inline all tie 118.
// GB31 (34 fast trials across 3 batches, all 10 peers MATCH unless noted; body unchanged): on E1 + `if (restricted)
// priority = 2` + `failed = true` switch + `for`-loop calling `0x12c990` (220, al 126, mk 57): unsigned `dword` time/entry
// masks 220/220 (entry breaks 0x12ccf0), `if (index != NONE)` in entry/touch 220/220 (entry breaks 4 peers), byte-offset
// `* sizeof` in entry/time 220/220, 16-bit bitfield union 220, `s_physical_block *block` local 220, `dword` touch helper
// 220, reusing `loaded` in fallback loop 220, non-volatile `resident` 220, nested `g_4e6470 > 0` (`!restricted` guard) 220,
// `datum_get_raw` (`data->size`) 222 (breaks 0x12c990), outer `!` skipping early return 216, pre-guarded `block_indices[i] !=
// NONE` 257 (breaks 0x12c450, custom-calls `bitmap` in EAX); in `0x12c990`'s `else if`, local-vs-array mixed read (both
// orders, + `block` ptr) stays 1xAND inside the inlined `for`-loop at 211 (0x12c990 MATCH; with `fallback` 211, nested 216
// `pri=ECX`, no `fallback` 219). Without E1: `for`-loop calling `0x12c990` + `priority` + `failed` switch 191 (`block` ptr
// 191; with one-use `fallback` 185 at 658 B but mk 57 vs 55, not kept; nested `g_4e6470` 217 `pri=ECX`). On GA25's 91
// mixed-read lead: `block` ptr / `waited = false` / `do ... while (++i < 3)` tie 91, nested `g_4e6470` / uninit `priority`
// 223, `for (p = ...)` 214, `for (i = 0; i < 3; i++)` 317 (unrolled). Body restored.
// M3 lane 7 r238 (fast, with 0x12c960, 0x12ccf0 and 0x12c990 MATCH): the block's time store ahead of the entry lookup
// 193 (643 B); with the getter setting its result ahead of the build call 194; that store order with the priority's
// `if (restricted) priority = 2;` arm 197; with the fallback switch setting `failed` for the single exit 189 (661 B);
// getter order + switch 214 (663 B); getter order + store order + switch 185 (655 B); all four 179 (655 B: the getter
// block and the zero tests closer, the result still in EBP and the bitmap in ESI; a store reorder and a repeated
// priority arm, held as a patch as a lead, not kept); getter order + priority arm + switch re-measured 220 (669 B).
// M3 lane 14 r166 (h2m fast with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10 and 0x12ccb0, all MATCH;
// control 193). Reading: the bitmap is coloured last, after a cost recount, with only ESI free; retail clears EBX after
// the build call and tests every byte flag, the loaded and candidate pointers and the switch against it. Forms: the block
// loop counting an index up (`view->block_indices[index]`, `while (++index < 3)`) 193; `loaded != NULL` 193;
// `result == NULL` in the fallback test 193; the resident test and the candidate in one condition 193; braces on the
// failed tail 193 (all the same code). Restored.
// M3 lane GA r34 (16 fast trials with all 10 file/callee peers MATCH unless noted; control 193, 645/658 B; body
// unchanged): on `HEAD`, `s_physical_object *physical = g_4e6464` 194 (`644 B`), `s_record_pool *entries = g_4e6454`
// 193, both 193, `s_physical_block *block` 193, nested `else { if (!unscaled) ... }` 193, nested `if (result) return`
// 193, `(flags >> 3/4) & 1` priority 193, `long mode = g_4e6474` 194 (snaps `g_4e6470=ECX, g_4e6474=EAX`, `al=94` vs
// `104`). On clean E1 + `if (restricted) priority = 2` + `failed = true` switch + `for`-loop calling `0x12c990`:
// nested `if (result)` + nested `else { if (!unscaled) }` 220, `0x12c990` `s_physical_block *block` 220 (`0x12c990`
// MATCH), `0x12c990` `s_physical_object *phys` 220 (breaks `0x12c990`); clean `do-while` E1+P+S with `block`+`phys`
// 211. On GA25's `91` lead: `phys`+`entries`+`block` 220, `long mode = g_4e6474` 225 (snaps `pri=ECX` + `2xAND`,
// `al=89`), `time` before `entry` 182 (`bmp=EBP`, `652 B`), hoisted `current_time = g_4e6464->time` (diagnostic) 112
// (`658/658 B`, `mk=22`, `bmp=EBP, res=ESI, 2xAND`; takes `EDX` from `g_4e6464` so `zEBX` still does not trigger).
// M3 lane 11 r179 (H2M_FAST with the seven peers above, MATCH throughout; GA r25's 91 rebuilt at 660 B). A
// forced-ranking search on the 91 form finds no single decision that matches (best 81, a cut; five register moves
// left). On the 91 form: the time store through `(word)block_index` with no mixed read 218; the entry through
// `(word)block_index` 217; the block index tested through the pointer and then read into a local for both uses
// (0x12c990's own idiom) 212. Without the getter reorder: the priority arm, fallback switch and mixed read 191;
// those without the repeated arm (`if (!restricted) { ... }`) 191; 0x12c990's idiom on main 193.
// M3 lane 7 r242 (reduced-image screen with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10 and 0x12ccb0,
// all MATCH; control 193). Allocator reading: the bitmap (14 references over the whole body) is coloured last, after a
// cost recount, with only ESI free; of the result's webs only the getter block's is coloured (EBP), the rest live in
// memory, and no zero candidate exists after the load call. Forms: `waited` initialised false 193; the loaded test
// written `!= NULL` with a braced arm 193; the physical blocks named once per pass 193; the shared-texture wait test as
// `!= NULL` and `== 0` 193 (all the same code); the fallback switch setting `failed` for the single exit re-measured
// 191 (663 B).
// M3 lane 5 r260 (reduced-image screen with 0x12c960, 0x12ccf0 and 0x12c990, all MATCH; control 193). Reading: the matched
// 0x12c990 and 0x12ccf0 mask the block index once for the entry and the time store; retail here masks it twice from
// one load with a `mov ecx, eax` copy, the shape of a second read of the index that a late pass turns into a copy
// (what the mixed-read lead above reproduces). Forms: wait cleared ahead of the result in the candidate arm 193; the
// fallback test as `!result && wait` 193; the shared-texture wait test nested under `else if (result)` 193; the
// candidate declared in the if condition 193 (all the same code); the failed tail with its own return 194.
// M3 lane 13 r174 (reduced-image screen with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10 and 0x12ccb0, all
// MATCH; control 193). Kept at 193 (the same code): the fallback loop calls the existing 0x12c990 with nothing requested
// (it was that function's else arm written out by hand in a count-down loop; the call is inlined and not unrolled, and
// is where retail's NULL test of the entry's texture address comes from), and the parameter is used directly (no
// address-read copy). Allocator reading on GA r25's 91 lead (rebuilt, 660 B): its three residuals are one cause.
// Retail's zero register (EBX after the load call) is live in the call's block, so the priority cannot take EBX
// (retail ECX with `mov ebx, ecx`) and the byte tests ahead of the call fall to BL. In ours the zero constant weighs one
// store (the loop's `wait = false`) against the cost of loading it and is never coloured; a second zero store that
// survives inside the candidate arm (diagnostic) colours it EBX after the call with the byte tests against BL as retail
// (126), but the loop still takes EBX for the block time and re-zeroes it, and the priority keeps EBX; the same store at
// the top of the loop body 230; `waited = false` or `failed = false` ahead of or inside the loop 91 (removed). A
// forced-ranking search on the zero's rank alone 187. On the loop-call body with the getter order, the restricted arm
// and a fallback local (212) the bitmap outranks the result 9 to -1 in the pass that gives out ESI; the search's best
// (result ranked level with the bitmap) is 113 with the lead's allocation, so the margin to find in source is 10: the
// lead's mixed read adds one candidate to the loop's blocks. Forms on that 212 body: the mixed read inside 0x12c990's
// else arm (entry through the local, time through the array, or the reverse) 211 (one mask); that arm as `else { local;
// if (local != NONE) ... }` with the mixed read 298 (the loop's call is no longer inlined); a repeated `!= NONE` test
// between the entry and the time store 212 (folded early, one mask); the priority declared at the top 217; the shared
// texture named and tested in the else-if 212; the loop's call with no outputs 212; `waited` declared with the flags or
// initialised 212; the nested throttle test 212; the level as two statements 210; the switch setting the result in
// each arm with any of those 220-223. A random screen of 150 combinations of these natural forms (four priority
// spellings, three switch forms, loaded-test forms, the outer single exit, the loop variable reused, flag and
// statement orders, the scale as one sum) on the loop-call body: best 185 (the restricted arm with the fallback
// local; the fallback local alone 186, the arm alone 190, the switch setting `failed` alone 191), none with the
// lead's allocation.
// M3 lane 5 r264 (reduced-image screen with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10 and 0x12ccb0,
// all MATCH; control 193): the fallback texture chosen by an if / else-if chain on the type 212 (631 B); the request
// bits as `(flags & n) == n` 232 (677 B); the loaded arm braced 193; the restricted-mode test as `!g_4e6474` 193 (both
// the same code); the failure global set at the top of the fallback arm, ahead of the switch, 208 (631 B). Body
// unchanged.
// M3 lane 3 r329 (H2M_FAST with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10 and 0x12ccb0, all MATCH;
// control 193): the restricted flag assigned from its condition, then `if (restricted) wait = ...; else if ...` 193
// (same code); the result declared and cleared after the not-cached early return 222; the fallback loop's candidate
// declared once ahead of the loop 193 (same code); one `g_4e647a = true;` ahead of a switch that returns from each
// case 208 (631 B); the shared-texture return test through a named bool 193 (same code). Reading: retail's tests after
// the load call compare memory bytes with a zero register (EBX, also `sub eax, ebx` in the switch) where ours loads
// and tests. All restored.
// GB41 (18 fast trials with 10 peers MATCH unless noted; control 193, 645/658 B, al 104, mk 55): `0x12de70`-style
// 5-bool shift extraction 228 (breaks 0x12c450 15); uninit 5-arm priority on HEAD 214 (653 B); 2-use `shared` local
// 193, split `if (!loaded && !unscaled)` 193, loop-local `&loop_waited/&loop_failed` 193, reused `loaded` on HEAD 193,
// `result = bitmap->texture` early return 193, `while (i < 3)` calling 0x12c990 193, nested `if (wait)/if (!result)`
// 193, 2-use `throttle = g_4e6470` on HEAD 193 (all same code); `scale` before `result` 194; switch returning from
// each case with `g_4e647a = true` 208 (631 B); negated shared-return single exit (`if (restricted) priority = 2` +
// `failed = true` switch) 190 (663 B, al 121; + E1 + `shared` 216); `!loaded` first 198, + `priority`/`failed` 189
// (664 B, al 127; + E1 + `throttle` 222); E1 + `priority`/`failed` + split `!loaded` 220. Body unchanged.
// GA46 (58 fast trials across 4 batches with 7/8 peers MATCH unless noted; control 193, 645/658 B): diagnostic
// direct-return `0x12c960` (`return texture; else return NULL;`) with `if (restricted) priority = 2` and `failed = true`
// switch hits 85 (656/658 B, +0x38, al 83: snaps `bitmap=EBP`, `result=ESI`, `g_4e6470=ECX`, `g_4e6474=EAX`, `pri=ECX`
// with `mov ebx, ecx`, retail's late `restricted = false` and exact loop registers, without mixed reads; without inner
// `else return NULL;` 124; breaks `0x12c960` 30/26, omits retail's `xor edi, edi` getter block, and still lacks `zero=EBX`
// after `0x12c990`, 2xAND and switch `mov esi, eax`). On clean E1 + priority + `failed = true` switch + `for`-loop calling
// `0x12c990` (220): `0x12ccf0`-style `if (unscaled) result = NULL; else` / `else result = NULL;` / uninit `result` in both
// arms 232/231/231 (`pri=ECX`, all peers MATCH; on HEAD+P+S 232/231/231, HEAD 214); nested `long mode = g_4e6474` 225
// (`g_4e6470=ECX, g_4e6474=EAX, pri=ECX`; + `result = bitmap->texture` early return 225, ternary fallback 226, `!loaded`
// first 226; non-dup `!restricted` 221, HEAD+P+S 192; `0x12de70` split `restricted`/`wait` 220, + `mode` 221; `restricted =`
// assign 232 `pri=ECX`); `result = bitmap->texture` early return, loop `result = candidate ? candidate : result`, nested
// `if (wait)/if (!result)`, 3-bool shifts, nested `if (result) return`, `wait = false` first, `dword`/`short` `i`, `if`-init
// `candidate`, `default` first, 1-stmt `scale`, `result` first, `waited` early, and `s_physical_object::touch_block`
// (`local_4` / direct) all 219-221 (ternary fallback 221, `result` late 224 `pri=ECX`, `priority` before `level` 232,
// `while` post-inc `i++` 216, `unscaled` as `arg_2` 301 breaking `0x12c450` 12); `long *block_indices` in `0x12c990` `else`
// 208 (658 B, IV `0..0xc`, `0x12c990` MATCH; + `if (unscaled) result = NULL` 211; on HEAD 235, HEAD+P+S 208); `0x12c990`
// early return 220 (breaks `0x12c990` 16); `0x12c960` guard return 268 (`0x12c960` 32), `else result = NULL` 230
// (`0x12c960` 30), direct `hardware_common` 220. On HEAD / HEAD+P+S: `while` post-inc 206/193, `dword i` 193, `priority`
// before `level` 200, `default` first 191, nested `mode` 225. Body unchanged.
// M3 lane 16 r211 (reduced-image screen with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10 and 0x12ccb0, all MATCH;
// control 193). Frame reading: the frame is under 0x80 bytes, so slots keep creation order (size, then references, then
// whichever reaches its count first); with the result in memory it has 7-10 references and packs ahead of the
// restricted flag (4), and only when the result is coloured ESI (4 memory references, tied) can the flag sort first
// as in retail, so the homes follow the allocation. Which pieces of the 116-118 form matter: the getter assigning
// its result ahead of the build call, the fallback switch setting `failed` for the single exit, and the restricted
// flag cleared ahead of the g_468841 block; with the flag cleared right after the result 117, right before the
// g_468841 test 116, with `failed` also cleared there 118; `failed` cleared first and the flag in place 220; without
// the repeated priority arm 128 (656 B); without the switch form 211; the early flag alone on main 201. Retail clears
// the flag after the g_468841 block, so every one of these is a moved store. Body unchanged.
// M3 lane GB r49 (20 fast trials across 2 batches with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10 and
// 0x12ccb0, all MATCH unless noted; control 193 at 645/658 B, +0x16; body unchanged): on E1 (`0x12c960` `result =
// texture` before build call) + `if (restricted) priority = 2` + `failed = true` switch + `for`-loop calling
// `0x12c990` (220), testing signed/unsigned mask splits inside `0x12c990` (`dword` physical-block helper in `else if`
// or both arms, `dword` entry helper in `else if`, `dword local_4`, non-volatile `resident` + `dword` physical-block
// helper, and `dword` physical-block helper on `HEAD`+`P`+`S` 191) all stay 1xAND at 220/191 (all 7 peers MATCH);
// combined `if (g_4e6468 && (hardware_common || hardware_lock > 0))` in `0x12c960` 220 (`0x12c960` MATCH), early
// `if (!g_4e6468) return NULL` in `0x12c960` 167 (`659 B`, `+0x38`, `mk=49`, breaks `0x12c960`), `return result` early
// 268 (`610 B`, stops inlining `0x12c960`), `> 0` split in `0x12c960` 229 (breaks `0x12c960`); `restricted`/`failed`
// after `g_46883c` 224 or between `g_46883d`/`g_46883c` 220; pre-assigned default before switch 213 (`654 B`); switch
// inline helper 220; `if (unscaled) level = 0; else` 220; `level = 0; if (!unscaled)` 214 (`663 B`); `!loaded` first
// 222; `if/else` `wait` 220; initialized loop-local `&loop_waited`/`&loop_failed` 220 (and 167 on early-return
// `0x12c960`). `ZeroReg EBX` and clean `2xAND` remain absent.
// M3 lane GB r51 (24 valid fast trials across 2 batches with 8 peers 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820,
// 0x12cb10, 0x12ccb0 and 0x12cb80, all MATCH unless noted; control 193 at 645/658 B, +0x16; body unchanged): on E1 +
// `if (restricted) priority = 2` + `failed = true` switch + `for`-loop calling `0x12c990` (220), `0x12c960` without
// `texture` local (`bitmap->hardware_common` directly) or `!((long)texture->Common > 0)` 220 (all 8 peers MATCH);
// `texture` declared before `if (g_4e6468)` 224, inside `if` 221, or `<= 0` split 230 (all break `0x12c960`);
// `0x12c990` `else if` byte-offset entry lookup without `local_4` 219 (all 8 peers MATCH, stays `1xAND`), separate
// `texture_cache_touch_block` helper 219 (breaks `0x12c990`), explicit `else local_0 = NULL` 301 (on HEAD 311, with
// GA46 `0x12c960` 305: stops inlining `0x12c990`, breaks `0x12c990`/`0x12c450`), uninit top `local_0` with `else NULL`
// 220 (breaks `0x12c990`); `0x12c990` param orders `priority` last or `request` after `restricted` (updated in `0x12cb80`
// too) tie 220 (all 8 peers MATCH); `result` first in early-return test 234; shift-extracted bools 220; `else result =
// NULL` 231; uninit `priority` with `else priority = 2` 223 (on HEAD 214); `short`/`long` switch type 220; `D3DResource
// *result` 220; 5-bool `(flags & 8/16)` 249 (breaks `0x12c450`); `result = NULL` after `0x200` 224.
// M3 lane 6 r272 (reduced-image screen with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0 and 0x12cb80, all
// MATCH; control 193). Reading: retail's own 0x12c990 masks the block index once and tests the resident byte by a load
// and `test`; inlined into this loop it masks twice and compares against the zero register. Forms: the fallback loop's
// call passing the first call's wait, restricted and priority (unused when nothing is requested) 193 (same code), with
// the getter's result set before the build call 220, with the switch setting `failed` 191, with both 214, with both and
// the repeated priority arm 220, with the switch and the arm 191, with the arm alone 190 (646 B), with the getter order
// and the arm 209 (651 B); the loop's result kept in `loaded` with those arguments 193 (same code), with the switch and
// the arm 191; the call passing `wait, restricted, 0` 193 (same code), with the getter order 220. Body unchanged.
// M3 lane 4 r294 (reduced-image screen with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0 and
// 0x12cb80, all MATCH; control 193). Ledger reading: in the first cost pass the bitmap stands at -37 (14 references,
// but live and unreferenced through the fallback loop's weight-2 blocks, where its reads became the strength-reduced
// index pointer), so it is skipped and only coloured after the later recounts with ESI left; the getter block's result
// (8) takes EBP because ESI scores 1 and EDX crosses a call. Forms: the three request bits as `(bool)(flags & n)`, or
// assigned straight from `flags & n`, 193 each; the not-cached test as `== 0`; the minimum-scale test with the field
// first; the throttle test as `0 < g_4e6470`: 193 each (all the same code). Body unchanged.
// M3 lane 12 r221 (reduced-image screen with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10 and 0x12ccb0, all
// MATCH; control 193): forms that lower the bitmap's reference count (retail colours the result ESI and the bitmap EBP,
// ours the reverse): the flag word read once into a named local for both flag tests 202 (650 B); the cache format read
// once for its two tests 195 (649 B); both 194 (661 B); the switch's type in a named short 193 (same code); all three
// 194 (661 B). Body unchanged.
// M3 lane 2 r186 (reduced-image screen with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0 and
// 0x12cb80, all MATCH; control 193): the getter and the throttle test under two separate `if (!unscaled)` tests 193
// (same code: the tests merge); the fallback switch choosing a resource local returned directly, the result left
// alone, 193; that with the getter setting its result ahead of the build call 220, with that and the repeated
// priority arm 209 (651 B); with the priority arm alone 190 (646 B). Allocator reading unchanged: the result's
// loop-spanning webs weigh <= 0 and stay in memory, the bitmap is coloured last into ESI. Body unchanged.
// M3 lane 3 r347 (H2M_FAST with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450 and 0x12cb80, all MATCH; control 193). Ledger
// reading: the bitmap's first-pass priority is -37 because the fallback loop's weight-2 blocks (live, unreferenced)
// take 45 off it; retail colours it EBP ahead of the result and cuts it before the loop (the switch then reads the
// parameter slot), so its first-pass rank there must be positive. Forms: the loaded result bound by a const reference
// for its test and copy 193; the switch reading the type through a const reference to the bitmap 193; the loop's
// candidate bound by a const reference 193; the getter's result named and bound by a const reference for the copy and
// the else-if test 193; the loaded pointer declared uninitialised beside the result 193 (all the same code); the
// priority as an else-if chain with a final `else` re-measured 214. Body unchanged.
// Carrying wait in the request word scored 226. Resolving wait from the throttle and shared texture together
// scored 221, or 222 across separate request paths. Holding the last resident texture through the scan scored
// 185, or 184 when preferred at return. A common success assignment with the wait clear scored 190, a pending
// default 218, dropping the wait clear 199, an immediate primary return 204, and a distinct shared fallback 214.
// With the per-hit wait clear, returning the loaded value conditionally scored 190. A separate last resident
// scored 183, or 242 seeded with the shared texture. Selecting a primary success at return scored 185 for both
// return forms. A primary result with a nested fallback scored 217. NOT kept: the 183 form selects after the
// scan. Retail installs the result and clears wait on the hit and reloads the same result on a miss.
// Lane AO r9 (fast with 0x12c960, 0x12c990 and 0x12ccf0, all MATCH; control 193): the restricted and failed flags
// declared with the result 202; the level's ternary with its arms swapped 193 (same code); the not-cached return
// ahead of the scale 222; `waited` declared with the request flags 193; the priority as `short` 189 (647 B, NOT kept:
// a type by score, under 8), as `byte` 226; the fallback loop's counter as `short` or `dword` 193. Body unchanged.
// A type retained through the resident probes scored 208, an early default resource 234, a waiting-miss-only
// default 203, a provisional default replaced by each hit 217, and retained texture classes 212. Default dispatch
// at the primary/scan join scored 194, a combined primary-hit/unscaled exit 199, and a pending bitmap pointer 200.
// The join kept the bitmap in ESI. The early type, resource, class and pending-pointer forms cost the request caller.
// Resolving the primary level before shared acquisition scored 224. Admitting the shared texture before
// the throttle scored 227, classifying its eligibility before acquisition 208, finishing level selection in
// the scaled path 228. Late scale evaluation scored 232, ordered fixed-scale overrides 217, bypassing level
// selection for signed zero 206, and routing the fixed-zero policy directly to level zero 232. The zero
// bypass retains the bitmap in ESI and costs the request caller its match.
// M3 lane GC r2 (27 valid fast trials across 3 batches with all 8 peers 0x12c960/0x12ccf0/0x12c990/0x12c450/
// 0x12c820/0x12cb10/0x12ccb0/0x12cb80 MATCH unless noted; control 193 at 645/658 B, +0x16, al=81, mk=40; body
// unchanged): on E1 (`0x12c960` `result = texture` before build call) + `if (restricted) priority = 2` + `failed =
// true` switch + `for`-loop calling `0x12c990` (220, al=91, mk=39): single reused `texture` pointer across
// shared/loaded/candidate, separate `shared`, `scale`/`result` before flags, `case 2: default:`, bitfield flags view,
// `bitmap->hardware_common` directly in E1 `0x12c960`, and function-scope `long i` all tie 220 (all 8 peers MATCH);
// priority ternary 223; switch setting `g_4e647a = true` without return 241 (626 B); nested `mode` + `fallback` 227;
// negated shared-return + `mode` (with `for` or `do-while`) 221 (same on HEAD 221); `word bitmap_flags` / `+
// cache_format` 203/221 (`fr=0x14`, still `bmp=ESI`); named `bool no = false` loop args or `(unsigned short)` /
// `(dword)(word)` in `0x12c990`'s `else if` 301 (572 B, stops inlining `0x12c990`, breaks `0x12c450` and `0x12c990`).
// Untried `0x12c960` forms: direct-return inner `return texture` / hybrid `result = NULL` + `return texture` 124
// each (`656 B`, `al=46, mk=20`, snaps `bmp=EBP, res=ESI, g_4e6470=ECX, g_4e6474=EAX`, breaks `0x12c960` 26); top
// `texture` + direct return 132 (breaks `0x12c960` 25); `hardware_common > 0` fast-path 229 (breaks `0x12c960` 13);
// early `return result` 268 (breaks `0x12c960` 32). On `HEAD` + priority + `failed = true` switch: bitfield flags
// 191; one-use `fallback` + reused `texture` or `!loaded` first 185 (`658 B`, `al=81/90, mk=40/49`, match-only
// `fallback`).
// Lane AO r11 (fast with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0 and 0x12cb80, all MATCH;
// control 193): the loaded arm returning directly with its own failed test 191 (666 B); the switch's cases in the order
// 1, 0, default 193; the candidate arm clearing the wait ahead of the result 193; the failed test moved right after the
// first call (the loop calls never set it) 193 (all three the same code); the direct loaded return with the
// `if (restricted) priority = 2; else if ...` arm 191 (667 B), with the getter setting its result ahead of the build
// call 219 (670 B), with both 222 (672 B); the arm, the getter order and the early failed test 209 (651 B). Body
// unchanged.
// M3 lane GD r4 (19 untried fast trials + 1 diag across 2 batches with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450,
// 0x12c820, 0x12cb10, 0x12ccb0 and 0x12cb80, all MATCH unless noted; control 193 at 645/658 B, +0x16; body unchanged):
// clean non-redundant priority (`else { priority = 2; if (flags & 16) priority = 1; }`) 188 (651 B; + `failed = true`
// switch 198, + E1/non-volatile `resident`/switch 232); non-volatile `resident` + `failed = true` switch 191 (663 B);
// per-case `failed = true` switch 191; single exit after `0x200` with `if (failed)` inside 191; swap `wait`/`restricted`
// stores 193; `byte` request/restricted flags 223; reuse `level` as loop index on HEAD 193; `if (!loaded)` first on HEAD
// 198, on E1+NV+switch 223; split early-return `if / else if` 183 (661 B, NOT kept: adds duplicate epilogue absent in
// retail); E1 + drop `local_4` + NV `resident` + switch 213; `format_ok` bool 187 (649 B); `blocks` ptr + NV `resident`
// in `0x12c990` `else if` 193; 4-caller `texture_cache_entry_touch` inline 193 (`0x12ccf0`/`0x12c990` break) /
// `__forceinline` 193 (`0x12ccf0` 40); 3-caller `texture_cache_bitmap_touch_level` inline / `__forceinline` 194 each
// (both break `0x12ccf0`/`0x12c990`). Diagnostic `#pragma optimize("s", on)` 436 (445 B, confirms `/O2`).
// M3 lane 12 r230 (fast with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0 and 0x12cb80, all
// MATCH; control 193, aligned 109/104/55). Allocator reading: the bitmap (ESI 599, EBP and EDI -1) is coloured after a
// recount with only ESI free; the getter's result takes EBP (ESI 1), and a forced-ranking search's best single decision
// is the priority into ECX (189). Forms: the switch reading the type through the parameter's address 193 (same code);
// the early return inside the `!unscaled` block 227 (651 B, first +0x4); with the getter setting its result ahead of
// the build call 230 (647 B); with the fallback switch setting `failed` for the single exit 232 (669 B); with that and
// the repeated priority arm 234 (677 B); all four 234 (678 B). Body unchanged.
// M3 lane GC r8 (54 fast trials across 6 batches with all 8 peers 0x12c960/0x12ccf0/0x12c990/0x12c450/0x12c820/0x12cb10/
// 0x12ccb0/0x12cb80 MATCH unless noted; control 193 at 645/658 B, +0x16; body unchanged): holding `D3DTexture *shared =
// texture_cache_bitmap_get_shared_texture(bitmap)` across the throttle test with `result = shared` assigned at the end
// of `if (!unscaled)` snaps retail's `bitmap=EBP, result=ESI` allocation with late `restricted = false` intact (zero
// moved declarations): on HEAD getter/0x12c990 with `failed = true` switch 169 (orig priority), 167 (clean `else {
// priority = 2; if (flags & 16) priority = 1; }`, 177 with HEAD switch), 161 (repeated `priority = 2`), 148 (+ nested
// `if (g_4e6470 > 0)`, `pri=ECX`); with E1 (`0x12c960` setting `result = texture` ahead of build call) + `failed = true`
// switch: 130 (orig priority), 121 (clean priority, `+0xcd`, 659 B), 128 (clean priority + HEAD switch), 122 (repeated
// `priority = 2`, 658 B, `al=45, mk=20`; `dword priority` 122; `short priority` 104, `al=36, mk=20`), 78 (+ nested `if
// (g_4e6470 > 0)`, `658/658 B`, `+0xcd`, `pri=ECX`, `al=32, mk=19`, matches 115 of first 135 insns verbatim; non-dup
// `!restricted` 122), 76 (+ `D3DResource *fb` switch local, `al=25, mk=18`, matches all 30 switch/epilogue insns too),
// 94 (+ mixed-read `2xAND` loop, still no `xor ebx, ebx`). Assigning `result = shared` at the top of both arms of nested
// `if (g_4e6470 > 0)` (E1 + repeated `priority = 2` + `failed = true` switch) hits 65 (656/658 B, 223/223 insns, `al=32,
// mk=15`, `bmp=EBP, res=ESI, pri=ECX`, `lea edi, [ebp+0x28]; mov ebp, g_4e6454`, and hoists `mov esi, edi; mov [esp+...],
// esi` ahead of `jle` while keeping `test edi, edi` in `else`, matching all 135 insns through `call 0x12c990` up to the
// `result`/`restricted` slot swap; non-dup `!restricted` 105, HEAD getter + clean priority 149, flat `both_arms` 151,
// + `fb` 218). NOT kept: `after` delays `result = shared` past `jle` (statement reorder not shown by retail), and
// `both_nested` duplicates `result = shared` and the `else if` wait clear across both arms (plus repeated `priority = 2`
// and E1). Other untried forms: `result = shared` ahead of nested `g_4e6470` 224 (`bmp=ESI, pri=ECX`), `short`/`dword`
// priority before `if` 232/220 (HEAD 191), `if (shared) result = shared` after 216, `0x12c990` `s_physical_block *block`
// 122 / `(word)local_4` touch 123 (breaks `0x12c990`), non-volatile `resident` on clean forms 220/121.
// M3 lane 4 r310 (fast with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0 and 0x12cb80, all
// MATCH; control 193). GC r8's both-arm 65 form rebuilt: 65 (656 B, aligned 35, masked 18). Left on it: retail's zero
// register after the load call (`xor ebx, ebx`, then `cmp eax, ebx`, `cmp byte ..., bl`, `mov byte [wait], bl` in the
// candidate loop and `sub eax, ebx` in the switch), which also moves the inlined touch's loads in the loop, and the
// result/restricted slot swap. On it: `bool waited = false;` 65 (same code); `if (!result && wait)` 65 (aligned 38);
// `g_4e647a |= failed;` 142 (613 B); the loop's `wait = false` ahead of `result = candidate` 65. On main's body: `bool
// waited = false;` 193 (same code). A forced-ranking search on the 65 form (12 single decisions) found nothing below 65.
// Body unchanged.
// M3 lane GA r76 (10 untried clean fast trials + 2 diagnostics with all 8 peers 0x12c960/0x12ccf0/0x12c990/0x12c450/
// 0x12c820/0x12cb10/0x12ccb0/0x12cb80 MATCH throughout; control 193 at 645/658 B, +0x16, al=155, mk=55; body unchanged):
// `if (!loaded)` first + `failed = true` switch 186 (662 B, al=253, mk=79, NOT kept: under keep bar and worse aligned);
// clean nested `if (g_4e6470 > 0)` with `!restricted` wait clear 193 (same code), + `failed = true` switch 191 (663 B);
// split `use_shared` bool 193 (same code), `result && use_shared` 191 (662 B); `throttle` bool 193 (same code); `case 2:
// default:` + `failed = true` switch 191; inline level ternary arg (priority before level) 190 (645 B, al=163, mk=72);
// nested `g_4e6470` with duplicated `else if` + `failed = true` switch (no E1/shared) 214; nested `shared` without E1 +
// `failed = true` switch 138 (658/658 B, mk=24, NOT kept: duplicated arm). Diagnostics on GC r8's 65 lead: non-volatile
// `resident` in `0x12c990` (with `&waited, &failed` or `NULL, NULL`) stays 65 (656/658 B, mk=18, `0x12c990` still MATCH;
// emits `sub eax, esi` in switch but still allocates `g_4e6464->time` in EBX instead of zero register and stays 1xAND).
// M3 lane 13 r200 (H2M_FAST with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0 and 0x12cb80,
// all MATCH; control 193, aligned 81). Colouring trace on main: the result splits into eight webs and only the
// getter block's is coloured (EBP), the bitmap (14 references over B1..B52) is coloured after a recount into ESI
// with a 599 penalty there. Forms: the scalable-format test named for the shared-texture return 193; the three
// request bits as `flags & 1` and `(flags >> n) & 1` 193; the fallback test as `!result && wait` 193 (aligned 82);
// the loaded arm braced with `!= NULL` 193; the candidate arm clearing the wait first with `!= NULL` 193 (the 193s
// the same code). Body unchanged.
// M3 lane GC r14 (18 fast trials across 2 batches with 0x12c960/0x12ccf0/0x12c990/0x12c450/0x12c820/0x12cb10/0x12ccb0/
// 0x12cb80 all MATCH unless noted; control 193 at 645/658 B, +0x16; body unchanged): `long *block_ptr` in `0x12c990`
// `else if` stays 1xAND at 193 on HEAD (same code) and 232 with E1 + clean priority + `failed = true` switch (all 8
// peers MATCH); two-use `entries`/`physical` locals in `0x12c990` `else if` 232 (breaks `0x12c990`); `shared` local
// assigned ahead of flat throttle test, `0x12de70`-style nested throttle (with or without `shared`), and two-use
// `throttle`/`mode` locals with E1 + clean priority + `failed = true` switch all tie 232 (on HEAD 198); split
// `if`/`else if` early return on HEAD 221. On GC r8's `both_nested` 65 lead: bare `bool restricted` declared ahead of
// `result` (same store site), renaming `a_restricted`/`z_texture`, inline default-texture switch helper, and `block_ptr`
// in `0x12c990` all tie 65 (656/658 B, `al=32, mk=15`); early `restricted = false` before `g_468841` 115 (658/658 B,
// `restricted` still takes `[esp+0x18]` vs retail `[esp+0x14]`); `if (!loaded)` first 98; `D3DResource *fb = NULL` 218
// (drops `result=ESI`); combining `both_nested` with mixed-read `2xAND` hits 84 (662 B) and with `fb` 81 (659/658 B,
// `al=34, mk=15`, keeps `bmp=EBP, res=ESI, pri=ECX, 2xAND` and matches all 33 switch/epilogue insns, still lacking
// `xor ebx, ebx` after `0x12c990`).
// M3 lane 5 r298 (H2M_FAST with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0 and 0x12cb80,
// all MATCH throughout; control 193 at 645 B, aligned 85, masked 40). Forms: the fallback loop's candidate declared
// ahead of the loop 193 (same code); that with the restricted priority arm (`if (restricted) priority = 2; else if
// ...`) and the fallback switch setting `failed` for the single exit 191 (664 B); the loop as a `while` with its index
// stepped at the end, with the arm and the switch 191 (same code as the `for`), and with the getter's result set ahead
// of the build call too 220 (669 B); the fallback switch raising the failure flag first and returning from each case
// 208 (631 B, the dead result-home stores gone). Body unchanged.
// w4b r1322 (wave 4, fast with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0 and 0x12cb80, all
// MATCH; 15 callers re-checked, unchanged): adopted the priority as one if/else chain with no dead initialiser (`long
// priority;`, `if (restricted) priority = 2;`, then wait 7, flags & 8 5, else `priority = 2` and `flags & 16` 1) 188
// (651 B, was 193 at 645 B). Not adopted, the 65/130/121/78/76 forms need the `0x12c960` E1 change (another function)
// and the 65 form duplicates its arms; the plain-looking `shared` local forms (flat or `!restricted` arm + repeated
// priority + `failed = true` switch, 167 at 658/658 B) use a local that only moves registers; the nested duplicated-arm
// `shared` form re-measured 148 (663 B, NOT kept). Re-measured on the main body: `failed = true` switch alone with the
// original priority 191, with the chain 198, with the clean else 255; uninitialised-priority variants that leave
// `restricted` unset are invalid.
// M3 lane GC r30 (26 untried fast trials across 2 batches with all 9 peers 0x12ccb0/0x12c820/0x12c960/0x12ccf0/
// 0x12cb10/0x12d5a0/0x12c990/0x12cb80/0x12c450 MATCH unless noted; control 188 at 651/658 B, +0x16; body unchanged):
// on HEAD 188: single-exit `!(bitmap->flags & 0x200)` (`result = bitmap->texture; else`) 197 (661 B, +0xe; + `failed
// = true` switch 207, + E1 207), full single-exit (both `0x200` and shared-return nested) 198 (with `priority = 2; if
// (!restricted)` 191, + E1 214), shared-return single-exit alone or with named `use_shared` 198 each, `0x200` arm flip
// 197 (658 B), `priority = 2; if (!restricted)` alone 193 (+ `failed = true` switch 191), `switch (g_4e6474)` 213,
// nested `if (g_4e6470 > 0)` with `!restricted` wait clear 188 (same code), `volatile bool resident` on
// `s_texture_cache_entry` 188 (all 9 peers MATCH), `!loaded` first with `NULL, NULL` loop outputs 190, `0x12c990`
// nested `else` with non-volatile `resident` and direct `block_indices` 189 (650 B), `if (loaded) { result = loaded;
// wait = false; }` 188 (with `failed = true` switch 198, + E1 232; diagnostic on GC r8 65 lead still 65, dead store
// eliminated before zero-reg scoring), `request = false` passed into loop 309 (563 B, stops inlining `0x12c990`, breaks
// `0x12c450` 12), `unscaled ? NULL : shared` before `if (!unscaled)` 209, shared 2-caller `texture_cache_bitmap_scale`
// helper (`0x12ccf0` MATCH) 188, 4-bool `background` extraction 209, reused `level` loop counter or inline default
// texture helper with `failed = true` switch 198 each.
// M3 lane GA r98 (25 compiled untried fast trials across 2 batches with all 9 peers 0x12c960/0x12ccf0/0x12c990/
// 0x12c450/0x12c820/0x12cb10/0x12ccb0/0x12cb80/0x12d5a0 MATCH unless noted; control 188 at 651/658 B, +0x16; body
// unchanged): on HEAD 188: `0x12c990` physical-block touch helper 188 (same code, all 9 peers MATCH), direct
// `block_indices[arg_1]` in `0x12c990` (alone or with touch helper) 189 (`650 B`, 1xAND, all 9 peers MATCH);
// `(word)datum_index` in `texture_cache_entry_get` 190 (breaks 4 peers); `NULL, NULL` fallback outputs + `failed =
// true` switch 198 (`669 B`); uninit `result` with `if (unscaled) result = NULL` 209; `(flags & 16) ? 1 : 2`
// priority 214; `0x12de70`-style `!(flags & 16) + 1`, `scale` `if/else`, and 5-bool flags 217/214/238 (each breaks
// `0x12c450`); inline `try_get_level` in fallback loop 328 (`544 B`, outlines and breaks `0x12c450`, confirming
// `0x12ce00` calls `0x12c990` in the loop). On the held `65` lead (`656/658 B, 223/223, al=27, mk=18`, all 9 peers
// MATCH): `0x12c990` direct `block_indices[arg_1]`, touch helper, both, `NULL, NULL` loop outputs, `do-while` loop,
// and `case 1`/`case 0` order all tie 65 (still 1xAND and `mov ebx, [edx+0x38]` taking EBX over `CON(0)`); `(word)`
// entry lookup 80 (breaks 4 peers); `level` `if` + `wait = false` first 122 (`658 B`); `D3DResource *fb` switch with
// `NULL, NULL` / `!loaded`-first / early-return 218/218/213; inline `try_get_level` (vol/non-vol) 325 (`553 B`,
// outlines and breaks `0x12c450`). Body unchanged at 188.
// M3 lane GB r97 (23 compiled untried fast trials + 1 repro across 2 batches with all 9 peers 0x12c960, 0x12ccf0,
// 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH throughout; control 188 at 651/658 B,
// +0x16; body unchanged): clean single-function HEAD trials: `long level = 0; if (!unscaled) level = ...` 186 (`-2`,
// `649 B`, under keep bar and shorter than retail; + separate `if (!restricted)` wait clear 186, + `failed = true`
// switch 193 at `667 B`, + `priority = 2; if (!restricted)` 197); separate `if (!restricted)` wait clear and C++
// if-init `candidate` tie 188; swapped `failed`/`restricted` decl 189; empty-`if (restricted)` priority 193; positive
// `if (bitmap->flags & 0x200)` with early returns 197 (`658 B`); nested `else { if (!unscaled) }` + `failed = true`
// switch 198 (`669 B`); `if/else if` type fallback + `failed = true` 199 (`670 B`); nested ternary `priority` 214
// (+ `failed = true` switch 224); `!unscaled &&` on scalable early return 215. Diagnostics on held 65 lead (restored):
// non-volatile `resident` + double `block_indices[arg_1]` (still CSE'd to 1xAND), + `s_physical_block *`, + post-call
// `waited = false`, and + `local_4` after `entry` all tie 65 (no `xor ebx, ebx`); + `if/else if` type 72 (`658 B`),
// + inverted `if (!loaded)` 98, + ternary `priority` 113; barrier between `entry` and `physical` 62 (sinks `mov ebx,
// [edx+0x38]` after `blocks->data` while `EBX` still holds `time` over `CON(0)`). Body unchanged at 188.
// M3 lane 12 r243 (H2M_FAST with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0 and 0x12cb80,
// all MATCH; control 188 at 651/658 B, aligned 80, masked 40): the shared texture named and assigned to the result at
// the end of the unscaled block 177 (648 B; the assignment placed by score, NOT kept), with the fallback switch
// setting the failure flag 167 (658 B, aligned 54, masked 23, bitmap EBP and result ESI as retail; NOT kept, same
// reason); on that, the loop's wait clear first 167 and the level as `level = 0; if (!unscaled) level = ...` 165. On
// main's body: the result declared after the scale block 196; the three flag bools declared in reverse order 193.
// Body unchanged.
// M3 lane GC r40 (32 compiled untried fast trials + 2 diagnostics across 3 batches with all 9 peers 0x12c960/0x12ccf0/
// 0x12c990/0x12c450/0x12c820/0x12cb10/0x12ccb0/0x12cb80/0x12d5a0 MATCH unless noted; control 188 at 651/658 B, +0x16;
// body unchanged): on HEAD 188: `if (D3DTexture *loaded = ...)`, `shared` local assigned ahead of `if` and used in
// `else if`, nested `if (!restricted)` priority, nested `if (wait) { if (!result) ... }`, `0x12de70`-style shift flags,
// pre-inc `++i`, `if (unscaled) {} else`, `waited` at top, `waited_ptr`/`failed_ptr`, and `(byte *)blocks->data + ...`
// in `0x12c990` all tie 188; `result` declared first 189; `mode = g_4e6470` + `fmt_mode = g_4e6474` 187 (`653 B`,
// + `failed = true` switch 197, + `level = 0` 187); `!(minimum_scale > bias)` 186 (`661 B`, under keep bar); default-init
// `if/else if` fallback 207; uninit `D3DResource *fb` + `failed = true` 192; `short i` 174 (breaks `0x12cb10` 30);
// `else local_0 = NULL` in `0x12c990` 188 (breaks `0x12c990` 144). On rebuilt `65` lead (`656/658 B, 223/223`):
// `(byte *)blocks->data` (1x/2x), `physical_block_get`/`touch` helpers, `time_ptr`, `waited` at top, nested `else`,
// `candidate = NULL` init, and `else local_0 = NULL` (breaks `0x12c990`) all tie 65 (still 1xAND `[esi+eax*8+0x14], ebx`);
// uninit `D3DResource *fb` 218; `short i` 226 (breaks `0x12cb10`). Diagnostics (never kept) on `65` replacing `g_4e6464->time`
// with `0` (`85`, `mk=13`) or `1` (`76`, `al=21, mk=13`) prove freeing `EBX` from `g_4e6464->time` immediately triggers
// retail's exact `xor ebx, ebx` after `call 0x12c990` and matches every `cmp/mov/sub ..., ebx/bl` through the switch.
// Body unchanged at 188.
// M3 lane 7 r287 (fast screen with 0x12c960, 0x12ccf0, 0x12c990 and 0x12c820, all MATCH each run; control 188). Forms:
// the scale as one expression 190; the three flag bools as `== 1` and shifted masks 210 (661 B, first +0x7); the
// load call's result tested `!= NULL` with braces 188 (same code); the candidate arm clearing the wait flag only
// when it is set 193 (665 B); the fallback switch on a `short` local 188 (same code). Body unchanged.
// M3 lane GC r44 (19 untried + 1 repro compiled fast trials with all 9 matched peers 0x12c960, 0x12ccf0, 0x12c990,
// 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH unless noted; control 188 at 651/658 B, +0x16,
// al=101, mk=56; body unchanged): on HEAD 188: `if (g_4e6470 == 1) wait = true; else wait = false;` and `0x12de70`-style
// `bool done = resident` after `time` in `0x12c990` tie 188 (same code); `0x12de70`-style nested throttle 186 (`666 B,
// al=87, mk=60`, under keep bar and +8 B longer, snaps `g_4e6470=ECX/g_4e6474=EAX/pri=ECX`); one-use `bool cached` 182
// (`661 B, al=104`, under keep bar and one-use local); nested `if (wait) { if (!result) ... }` + `failed = true` switch
// and `long i;` outside `for` + `failed = true` switch both 198 (`669 B`); `if (result)` outer early return 213;
// `texture_cache_format_scalable` before `g_4e647b` 205 (`690 B`); `bool done = resident` before `time` 199 (breaks
// `0x12c990` 11). On rebuilt `65` lead (`656/658 B, 223/223, al=27, mk=18`): `bool done` after `time`, `long type`
// switch, loop-init `l_waited`/`l_failed`, `if/else` `wait`, `phys`+`blk` locals (breaks `0x12c990` 8), and diagnostic
// `*(volatile long *)&...time` all tie 65 (still folding `[esi+eax*8+0x14], ebx` and blocking `xor ebx, ebx`);
// `datum_get_inlined` blocks 323 (`557 B`, breaks 3 peers); diagnostic volatile `block_indices[arg_1]` 305 (outlines
// `0x12c990`, breaks 2 peers); `time` before `entry` 87 (breaks `0x12c990` 22); `done` before `time` 98 (breaks
// `0x12c990` 11). Body unchanged at 188.
// M3 lane 2 r211 (fast screen with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and
// 0x12d5a0, all MATCH on the control; control 188 at 651/658 B, 84 lines apart by a masked line alignment; body
// unchanged). Retail's own 0x12c990 masks the block index once, loads the time ahead of the block address and stores
// through the folded address; the copy inside this function's loop masks it twice (`mov ecx, eax; and ecx, 0xffff`,
// later `and eax, 0xffff`), forms the block's address in a register and loads the time last, into the register the
// result is cut out of. Tried as the cause: the loop written out in this function in place of the 0x12c990 call (the
// entry through texture_cache_entry_get, the touch, a candidate set when resident and tested): with the touch indexed
// by a `(word)` cast 324 (750 B, aligned 141), by the mask 306 (738 B, 142), through a block pointer local 324 (same
// code as the cast), with the result assigned straight from the resident test 308 (740 B, 135) or 285 with the mask
// (723 B, 128), with the index read from the field at each use 320 (749 B, 137). Every one of them makes the compiler
// expand the first 0x12c990 call here as well (the function grows by 65-92 bytes) and loses 0x12c450 (12), so the
// loop is the 0x12c990 call, as earlier rounds found, and the second mask comes from that expansion and not from a
// second spelling. Left as before: the bitmap and the result take each other's register (ESI/EBP), and the zero
// register after the load call.
// M3 lane GC r50 (27 compiled untried fast trials + 1 repro across 2 batches with all 9 peers 0x12c960, 0x12ccf0,
// 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH unless noted; control 188 at 651/658 B,
// +0x16; body unchanged): on HEAD 188: nested `if (g_4e6470 > 0)` with separate `if (restricted)` wait update,
// `else if ((local_4 = arg_0->block_indices[arg_1]) != NONE)` in `0x12c990`, `(flags >> 3/4) & 1` on the current
// priority chain, and named `scalable` bool all tie 188 (same code); `!loaded && !unscaled` first 190 (`654 B`);
// `scale`/`result` before flags 190; separate `restricted` + `!restricted` priority + `failed = true` switch 191
// (`663 B`); `restricted`/`failed` between `g_46883d`/`g_46883c` 193; `priority = (flags & 16) ? 1 : 2` default 205;
// `if/else if` type fallback without `failed = true` 207 (`637 B`); nested `g_4e6470 > 0` with duplicated `else if`
// 209; `bitmap->cache_format == 3 && g_4e6474 == 1` order 213; switch setting `g_4e647a = true` without return 219
// (`626 B`); `if (bitmap->flags & 0x200)` wrapping body with `else result = bitmap->texture` 222; `long *block_indices`
// in `0x12c990` `else` 226 (`642 B`); `else if ((local_4 = ...) != NONE)` with mixed array read in `0x12c990` 309
// (`563 B`, outlines `0x12c990`, breaks `0x12c990` 36 and `0x12c450` 12). On rebuilt `65` lead (`656/658 B, 223/223`):
// `else if ((local_4 = ...) != NONE)` in `0x12c990`, `bool &` out-params on `0x12c990`, `else local_0 = NULL` (breaks
// `0x12c990` 140), `candidate = NULL` pre-init, C++ if-init `candidate`, and nested `else`/`if (wait)` all tie 65;
// mixed read in `else if ((local_4 = ...) != NONE)` 305 (outlines `0x12c990`, breaks `0x12c990`/`0x12c450`); clean
// non-duplicated `shared` after separate-`restricted` throttle with E1 122 (`658/658 B`); diagnostic `else if (!result)
// result = NULL;` 88 (reuses `esi`, no `xor ebx, ebx`); diagnostic `failed = false;` inside candidate arm hits 38
// (`659 B, mk=7`) and + `D3DResource *fb` switch 35 (`656 B, al=9, mk=7`: emits `xor ebx, ebx` after `call 0x12c990`
// and matches all 33 switch/epilogue insns including `sub eax, ebx`, yet `g_4e6464->time` still clobbers `EBX` and
// re-zeroes it inside the loop, proving `CON(0)` in `EBX` alone does not prevent `[esi+eax*8+0x14], ebx` folding).
// Body unchanged at 188.
// M3 lane GA r120 (23 valid compiled untried fast trials across 2 batches with all 9 matched peers 0x12c960, 0x12ccf0,
// 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH throughout, 0 caveats; control 188 at
// 651/658 B, +0x16; body unchanged): on HEAD 188: reusing one `D3DTexture *` local for `loaded`/`candidate`, separate
// loop-local out-bools passed to fallback `0x12c990`, split `0x12de70`-style `g_4e6470 > 0` throttle, stack-slot
// renames (`a_restricted`/`z_result` and full 6-local order), `do-while` / `while` loops, and `case 1` before `case 0`
// all tie 188 (`651 B`, same code); swapped `if (!loaded)` first 190 (`654 B`); `level` `if/else` + `priority = 2` +
// `failed = true` switch 191 (`664 B`); shifted `(bitmap->flags >> 9/7) & 1` 196 (`662 B`); `failed = true` switch
// combined with reused `loaded`, separate loop out-bools, per-case `failed = true`, `default` mid-switch, bool-cast
// flags, or single-exit `goto done` all 198 (`669 B`); `priority = 2` before `level` + `failed = true` switch 200;
// per-case `g_4e647a = true; return result;` 203 (`637 B`); outer `D3DTexture *shared = NULL` 203 (`660 B`, + `failed =
// true` switch 230); `case 2` without `default` + `failed = true` 205; `priority = 2` at top with `restricted`/`failed`
// 210 (`fr=0x14`). Body unchanged at 188.
// M3 lane GB r118 (28 valid compiled untried fast trials + 2 repros across 2 batches with all 9 matched peers
// 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH unless noted,
// 0 caveats; control 188 at 651/658 B, +0x16, fr=0x10; body unchanged): on HEAD 188: `flags` bitfield view,
// `bitmap->flags` bitfield view, named `keep_shared` bool, `0x12de70`-style physical-object/block inline helpers,
// `blocks` local, unsigned `& 0xffffu` touch mask, shared 3-site touch helper, typed `entries`/`blocks` pointers in
// `0x12c990`, and `D3DResource *fb` switch with direct `g_4e647a = true; return result;` all tie 188 (`651 B`, same
// code; early `return` in `0x12c990` `else if` ties 188 and breaks `0x12c990` 16); `level = 0; if (!unscaled)` +
// `wait = false` first 186 (`649 B`, under keep bar); single-expression `scale` 190; `fb` + `priority = 2; if
// (!restricted)` 193 (`645 B`); `shared` + `throttle` bools 220 (`668 B`). On rebuilt `65` lead (`656/658 B,
// 223/223, al=27, mk=18`): `blocks` local, physical-block inline helpers, byte-stride `* sizeof(s_physical_block)`,
// unsigned `& 0xffffu` touch mask, shared 3-site touch helper, and typed `entries`/`blocks` pointers all tie 65;
// `fb` with direct return 213 (`652 B`); `fb` + `if (wait) wait = false` 231 (`678 B`). On rebuilt `35` diagnostic
// (`failed = false;` + `fb` switch, `al=9, mk=7`): `blocks` local, `volatile` time store, unsigned `& 0xffffu` touch
// mask, and unsigned block pointer all tie 35; `_ReadWriteBarrier()` before `blocks->data` 37 (`al=10, mk=10`,
// still hoisting `time` into `EBX`); `_ReadWriteBarrier()` between forming the block pointer and storing
// `g_4e6464->time` stops `time` from hoisting into `EBX` and snaps all four loop touch/resident instructions to
// retail's exact `lea eax, [esi+eax*8]; mov esi, [edx+0x38]; mov [eax+0x14], esi; cmp [ecx+3], bl` (`al=5, mk=3`,
// 218/223 insns byte-exact, 74 positional at `654 B`; breaks `0x12c990` 21), proving retail's unfolded `lea` and
// `time` in `ESI` follow directly from `g_4e6464->time` loading after the block pointer is materialized. Body
// unchanged at 188.
// M3 lane 13 r216 (H2M_FAST with all 9 matched peers 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10,
// 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH each run; control 188 at 651/658 B, +0x16): in the allocator's colouring order
// the bitmap colours second to last with only ESI free and the early result takes EBP. A forced-ranking search (30
// single decisions, then 12 on the bitmap and result alone) is best at 178 with the result put in ESI (the bitmap then
// takes EBP, first +0x35); raising the bitmap's rank, even to the top, leaves 188, so the swap is worth about 10 and
// the rest is elsewhere. Forms: the load's `waited` flag declared first 188 (same code); the result tested first in the
// early-return condition 213 (659 B); the result declared after the early return 213 (652 B); the failed flag declared
// at the load call 203; the restricted and failed flags declared after the early return 203. Body unchanged at 188.
// M3 lane 6 r306 (H2M_FAST with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and
// 0x12d5a0, all MATCH each run; control 188 at 651/658 B, +0x16, aligned 75/84). Forms: the unscaled bit read from
// the flags at its three uses (no local) 229 (650 B); the request bit passed to the load call straight from the flags
// 236 (644 B); the load call's waited and failed flags as two fields of one local record 194 (651 B), with the fields
// in the other order 194; the result typed as the resource and cast at the returns and stores 188 (same code).
// Reading: the unscaled bit lives in BL from entry in both builds; dropping either flag local moves the entry
// schedule off retail's (first difference +0x2/+0x3). Body unchanged.
// M3 lane 7 r291 (fast screen with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and
// 0x12d5a0, all MATCH each run; control 188 at 651/658 B). Allocator reading on this body: the early result (priority 8)
// chooses EBP over ESI by one point, because the still uncoloured bitmap has ESI as its last free register; the bitmap
// (priority 7, second pass) then gets ESI. Retail has the reverse. Forms: the shared-texture getter setting its result
// ahead of the build call, alone (0x12c960 still MATCH) 213 (661 B); the result declared first 189; the priority as
// one ternary chain 214 (653 B); the fallback test as `!result && wait` 188 (same code); the result left
// uninitialised and set NULL in an else arm of the unscaled test 208 (661 B). Body unchanged.
// M3 lane 16 r256 (H2M_FAST with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and
// 0x12d5a0, all MATCH each run; control 188 at 651/658 B). Forms: the priority typed `byte` 216 (645 B); the candidate
// arm clearing the wait flag before taking the candidate 188 (same code); the shared-texture getter setting its result
// ahead of the build call, alone on this body, 213 (661 B); the unscaled test as an empty `if (unscaled)` arm with the
// fallback in its else 188 (same code); the loaded pointer declared at the top beside the result 188, or on its own
// line ahead of the call 188 (both the same code). Body unchanged.
// M3 lane 8 r301 (H2M_FAST with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and
// 0x12d5a0, all MATCH unless noted; control 188 at 651/658 B). The scale as `if (g_468841) {...} else scale = bias;`
// with no initialiser 214 (661 B; 0x12c450 drops to 36); the restricted and failed flags declared ahead of the scale
// block 197; the unscaled flag declared first 188 (same code); the scale declared first 190; the result declared after
// the scale block 196 (653 B). Body unchanged.
// M3 lane 2 r217 (H2M_FAST with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and
// 0x12d5a0, all MATCH each run; control 188 at 651/658 B). GC r8's both-arm 65 lead rebuilt (656 B; its repeated
// priority is `long priority = 2;` ahead of `if (restricted) priority = 2; else if (wait) priority = 7; else if
// (flags & 8) priority = 5; else if (flags & 16) priority = 1;`) and traced. Readings on it: (1) the swapped homes
// of the result and the restricted flag are a count: the result's home has 5 packing references against the flag's
// 4, because the assignment from the shared texture is written twice; retail's two stores, loop store and reload
// make 4 and 4, and the flag reaches its count first. The assignment written once after the throttle (the recorded
// 78, 658 B) has retail's homes. (2) The zero after the load call is a candidate over the post-call blocks (9
// references, only the loop arm's wait clear costed). It is inserted at priority -9 with cost 1 while EBX is free,
// but its turn comes after the block pointer's (-1) and after a recount that puts the result (7) and the bitmap
// ahead and leaves the zero at cost -1, not coloured. The time load then takes EBX as a fourth scratch register,
// and that is the whole loop difference: with EBX held, retail has to fold the block address first, load the time
// into ESI and mask the index twice. With a constant stored in place of the time (diagnostic) the flags colour ahead
// of the recount and the zero takes EBX. A forced-ranking search on the lead (60 single decisions on the zero, the
// block pointer, the two hoisted globals, the flags and the result) is best at 58, the zero ranked over the block
// pointer, which then stays in memory; no single decision matches. (3) The assignment written once ahead of the
// nested throttle (224, 671 B) puts the store between the mode test and its branch as retail does; there the result
// ranks -3 against the bitmap's 8 in the fourth pass and the bitmap takes ESI. A forced compile of that form with
// the result ranked over the bitmap is 65 with retail's homes and the first difference at +0xc5. In that form the
// first mode's temporary ranks 10 against the second's 8; the both-arm lead has them at 4 and 12, which is retail's
// ECX and EAX.
// Forms: on the 65 lead, 0x12c990's last resident read without the volatile cast 65 (same code, 0x12c990 MATCH); the
// priority chain ending `else if (flags & 16) priority = 1; else priority = 2;` 113 (656 B); main's priority chain
// 101 (664 B); the both-arm assignment with the inner wait test kept under the throttle arm 65 (same code). On the
// single assignment ahead of the nested throttle (224): the wait tests on the result 224; no shared local (the
// result straight from the getter, the tests on the result) 224; the second mode read into a local ahead of the
// first test 225; the first mode read into a local ahead of the assignment 224. Body unchanged at 188.
// M3 lane AO r14 (fast with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0 and 0x12cb80, all MATCH
// each run; control 188 at 651/658 B). Retail's fallback cases copy the fallback into ESI (`mov esi, eax` ahead of `pop
// esi`) before each return: the result lives in ESI to the end, where ours keeps it in memory. Forms: the hit flag set
// ahead of the fallback switch with a return per case 203 (637 B); the fallback picked into a resource local and cast
// at the return 188 (same code); the request bits as `(bool)((flags >> n) & 1)` 188 (same code); the load result, the
// waited flag or the priority declared at the top 188 each (same code); the scale's first sum written bias first 188
// (same code); the mode-bit test nested under the result test 188 (same code). Body unchanged at 188.
// M3 lane 8 r303 (fast with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0, all
// MATCH each run; control 188 at 651/658 B, +0x16). Reading: retail's candidate loop masks the block index twice (the
// entry lookup and the time store) where retail's own 0x12c990 and 0x12ccf0 mask it once, so the loop's lookup is not
// the plain inline of 0x12c990's else branch as we build it; retail sets the priority's 2 between the restricted test
// and its branch. Forms: the loop passing priority 2 (dead on that path) 188 (same code); the restricted and failed flags
// declared ahead of the result 197; the result declared first 189; the failed flag declared ahead of the restricted
// flag 189; `long priority = 2;` with the chain under `if (!restricted)` 193 (645 B). Body unchanged.
// M3 lane 1 r234 (fast with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0,
// all MATCH each run; control 188 at 651/658 B, +0x16). Forms: the scale overrides as `if (g_46883c) scale = 1.0f; else
// if (g_46883d) scale = 0.0f;` 204 (653 B); the throttle arm's wait store written ahead of the restricted store 188
// (the two stores swap, retail has ours); the minimum-scale test as `bitmap->minimum_scale <= bias` 188 (same code);
// the throttle mode tests as `(mode == 1 && format == 3) || mode == 0` 191 (651 B); the shared texture in its own
// local with the load call's result taken as the result and the shared texture copied in on a miss 211 (655 B, first
// +0x2). Body unchanged.
// M3 lane 5 r318 (fast screen with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and
// 0x12d5a0, all MATCH each run; control 188 at 651/658 B, +0x16). Forms: the level as `long level = 0; if (!unscaled)
// level = ...;` 186 (649 B; under the bar), but on GC r8's both-arm lead (rebuilt from its note: 65 at 656 B) the same
// form gives 122 at 658 B: retail's level keeps the ternary's layout (`xor eax, eax; jmp` past the level call); the
// load-result test inverted with the miss arm first 190 (654 B); the fallback loop's calls given their own unused
// waited flag 188, on the both-arm lead 65 (same as the lead). Body unchanged.
// M3 lane 1 r238 (fast screen with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and
// 0x12d5a0, all MATCH each run; control 188 at 651/658 B, +0x16). Forms: the result declared after the early return
// 213 (652 B); restricted and failed declared after the early return 203; the loaded path as its own exit (the failure
// global stored there on failed, then `return loaded;`) 196 (672 B); the wait test as `!result && wait` 188 (same
// code); the fallback switch with case 1 written ahead of case 0 188 (same code). Allocator ranking on the control:
// unscaled 29 takes EBX in the entry block, priority 26 takes EBX again later, the early-range result 8 gets EBP.
// Body unchanged.
// M3 lane 3 r380 (H2M_FAST with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and
// 0x12d5a0, all MATCH each run; control 188 at 651/658 B, +0x16). Forms: the shared texture in a named local tested by
// the wait arm and copied to the result at the end of the `!unscaled` block 177 (648 B, first +0x97: the bitmap in EBP
// and the result in ESI as retail); copied right after the call 188 (same code as main); the wait arm's test as
// `result != NULL && (flags & 0x80) == 0` 188 (same code); the shared-texture getter (0x12c960, still MATCH) setting its
// result ahead of the build call 213 (661 B), with the named local copied at the end 128 (650 B, first +0xcd; retail's
// inlined getter sets its result before the build call's test, so that order has retail evidence), with it copied
// right after the call 213; on the 128 form the priority chain as `long priority = 2; if (!restricted) { ... }` 221
// (645 B), as one chain ending `else if (flags & 16) priority = 1; else priority = 2;` 124 (648 B; the last arm turns
// branchless), as a nested conditional expression 124 (same code). Not kept: the copy's place is picked by score
// (retail copies before the throttle test's branch, ours at the join), so the 124 form is match-only (kept as a
// patch). A forced-ranking search on it (12 single decisions): none below 124; six register pairs differ (the
// priority in ECX, retail's zero register in EBX after the load call, the loop's pointer and pool global). Body
// unchanged.
// M3 lane 8 r309 (H2M_FAST with 0x12c960, 0x12c990 and 0x12c820, all MATCH each run; control 188 at 651/658 B). On
// lane 3 r380's 124 lead (rebuilt 124, first +0xcd; left: retail copies the shared texture into the result inside
// the throttle test's block, computes the priority in ECX with `mov ecx, 2` ahead of the restricted test and tests
// the flags in BL; ours copies at the join, uses EDX and CL and makes the last arm branchless): `long priority = 2;`
// with the chain's restricted arm repeating it and no final else 210 (651 B, first +0x16); the same with an empty
// restricted arm 221 (645 B); `short priority` 136 (648 B). The lead without its getter change (main's getter, the
// shared local copied at the end, the flat chain) 164 (648 B, first +0x97). On main: the chain ending
// `else if (flags & 16) priority = 1; else priority = 2;` 214 (653 B). Body unchanged.
// M3 lane 2 r226 (reduced-image screen with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80
// and 0x12d5a0, all MATCH each run; control 188 at 651/658 B, +0x16). Reading on the body with the getter setting its
// result ahead of the build call, the repeated priority arm and the fallback switch setting `failed` (220, 669 B):
// the inlined getter's own result already has retail's EDI over the getter block and the else-if tests it there; what
// differs is that the function's result is never coloured after it. Its whole-function candidate ranks -22 in the
// first pass and the bitmap's -40, both under the loop's hoisted pool global (-1), which takes EBP first; retail has
// the result in ESI from the entry block and the bitmap in EBP until the loop's pool global takes EBP over. Forms on
// that body: the loop's calls passing priority 2 220 (same code); `bool waited = false;` declared with the other two
// flags 220 (same code); `failed = true;` ahead of the fallback switch 220 (same code); the fallback test as two
// nested ifs 220 (same code); the load's miss arm written first 222 (672 B); that body with main's priority chain
// 232 (679 B); without the getter order 191 (664 B). On main: the loop's calls passing priority 2 188 (same code);
// `waited` initialised with the flags 188 (same code). Body unchanged.
// M3 lane 16 r267 (H2M_FAST with 0x12c960, 0x12ccf0, 0x12c990 and 0x12c820, all MATCH each run; control 188 at
// 651/658 B, +0x16). Reading on main: the result's entry NULL sits in EBP and also serves as the zero for the inlined
// getter's three tests (`cmp eax, ebp`, `cmp [esi + 0x64], ebp`), so the getter's own NULL merges with it; the
// result's piece from the getter to the load call is never coloured (its cost is not above zero) and the bitmap,
// coloured late, takes ESI, the only register left (it is also the build call's argument register). Retail clobbers
// ESI inside the getter (the lock count load and that argument), keeps the getter's NULL in EDI and colours the result
// in ESI only after it; its zero register (EBX) starts after the load call, where ours tests the memory flags through
// AL and switches with `sub eax, 0`. Forms: the restricted arm's two stores swapped 188; the cached flag tested as
// `!((bitmap->flags >> 7) & 1)` 188; the early-return test as `!((bitmap->flags >> 9) & 1)` 188, both 188; the
// priority chain's flag tests as `(flags >> 3) & 1` and `(flags >> 4) & 1` 188; the level as
// `!unscaled ? texture_cache_bitmap_level(bitmap, scale) : 0` 188; the fallback loop's two stores swapped 188 (all the
// same code). Body unchanged.
// M3 lane 13 r230 (H2M_FAST with 0x12c960, 0x12ccf0, 0x12c990 and 0x12c820, all MATCH each run; control 188 at
// 651/658 B, +0x16). Reading on main: retail's frame keeps the result's NULL in the dword cell at +0xc and the
// restricted flag at +0x8, ours the other way round, and ours holds that NULL in EBP where retail holds it in ESI
// from the entry block. Forms: the scale as one sum (`level_bias * 0.01f + bias + g_4e647c`) 190; the fallback
// loop's two stores swapped (`wait` cleared first) 188; the load test as `loaded != NULL` and `unscaled == false`
// 188; the fallback test as `result == NULL` 188; the final flag store in braces 188 (all the same code). Body
// unchanged.
// M3 lane GD r62 (22 compiled untried fast trials + 1 repro across 2 batches with all 9 peers 0x12c960, 0x12ccf0,
// 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH unless noted, 0 caveats; control
// 188 at 651/658 B, +0x16; body unchanged): on HEAD 188: a file-local scale-override helper 188 (same code); a
// file-local default-texture switch helper with an uninitialised texture local and `failed = true` 192 (`663 B`);
// `result = bitmap->texture; return result;` + three-return default-texture helper + `failed = true` 198 (`669 B`).
// On single-assignment ahead of nested throttle (`224`, `671 B`): `result = bitmap->texture; return result;`,
// three-return default-texture helper, and all-`goto done` tie `224`; `goto done` on early exits `220`; a file-local
// throttle helper `220`; direct-return default-texture helper `211`; main's priority chain `229`. On rebuilt `65`
// lead (`656/658 B, 223/223, al=27, mk=18`): three-return default-texture helper, `case 2`/`__assume(0)` helper,
// direct `block_indices[arg_1]` double read in `0x12c990`, and `i != 3` loop all tie `65`; early `return` in
// `0x12c990` `else if` ties `65` (breaks `0x12c990` 16); ternary default-texture expression `72` (`658 B`); direct-
// return default-texture helper `213`; default-texture helper with a local (`= NULL` or uninitialised texture or
// resource local) `218` (`664 B`, drops `result=ESI`); `(word)` touch cast in `0x12c990` `305` (breaks `0x12c990` 34
// and `0x12c450` 12). Body unchanged at 188.
// M3 lane GD r64 (24 compiled untried fast trials across 2 batches with all 9 peers 0x12c960, 0x12ccf0, 0x12c990,
// 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH throughout, 0 caveats; control 188 at 651/658 B,
// +0x16; body unchanged): on HEAD 188: swapping `0x12c990`'s `(request, wait)` parameter order to `(wait, request)`
// (updated at definition and calls), `if (!candidate) continue;` in the fallback loop, `long flags`, `loaded = NULL`
// beside `result`, and `long const &` block index in `0x12c990`'s `else if` all tie `188` (`651 B`, same code); nested
// `if (result) return result;` + `failed = true` switch and two-use `throttle = g_4e6470` + `failed = true` switch both
// `198` (`669 B`); nested `if (g_4e6470 > 0)` with a named format-match bool `209` (`661 B`). On E1 + repeated
// `priority = 2` + `failed = true` switch: `(wait, request)` and `throttle` local both tie `220` (`669 B`); `throttle` +
// `format_mode` locals `224` (`671 B`). On single-assignment nested throttle (`224`): `(wait, request)`, full single-exit
// (both `0x200` and shared return), nested `if (result) return result;`, `if (!candidate) continue;` with loop priority 2,
// `if/else` `wait` store, and format-match bool all tie `224` (`671 B`); shared-return single-exit alone `220` (`667 B`);
// `0x200` single-exit alone `205` (`679 B`); `priority = 2` before `level` `232` (`679 B`). On the held `65` lead:
// `(wait, request)`, `if (!candidate) continue;` with loop priority 2, and `long const &` in `0x12c990`'s `else if` all
// tie `65` (`656 B`); `priority = 2` before `level` `111` (`665 B`). Body unchanged at 188.
// M3 lane 11 r239 (fast screen with the nine matched peers 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820,
// 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0, all MATCH every run; control 188 at 651 B): retail keeps the bitmap in
// EBP and the result in ESI from the entry block, with a zero in EBX after the load call; ours colours the bitmap
// into ESI. `request` and `unscaled` declared `bool const` 188 (same code); the result's declaration and NULL moved
// after the scale block, beside the restricted flag, 196 (653 B); `failed` declared beside `waited`, just ahead of
// the load call, 203; that with `waited` initialised false 203; `waited` and `failed` declared ahead of the priority
// chain 206. Body unchanged at 188.
// M3 lane 6 r319 (reduced-image screen with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and
// 0x12d5a0, all MATCH each run; control 188 at 651/658 B). Retail tests the getter's value in EDI in the cached-flag
// arm while the result sits in ESI. Forms: the getter's value in a named local, copied into the result at once and
// tested in the cached-flag arm, 188 (same code: the copy folds); the fallback switch choosing a resource local, cast
// into the result after it, 188 (same code); the candidate loop's counter declared at function scope 188 (same code);
// the level and priority declared bare beside the flags 188 (same code); the named getter value with the copy into
// the result after the throttle and cached-flag tests 177 (648 B, first +0x97; a statement moved past the throttle
// branch where retail copies ahead of it, so not kept, as GC r8's form). Body unchanged.
// M3 lane GD r72 (12 untried compiled fast trials with all 9 matched peers 0x12c960, 0x12ccf0, 0x12c990, 0x12c450,
// 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH unless noted, 0 caveats on 0x12ce00; control 188 at
// 651/658 B, +0x16; body unchanged): on HEAD 188: `priority = !((flags & 16) != 0) + 1` and `!((flags >> 4) & 1) + 1`
// both 217 (`635 B, +0x3`, break `0x12c450` 15); `0.01f * (real)bitmap->level_bias` and two-statement `scale` add both
// tie 188 (same code); `if (g_468841) ... else scale = bias;` 214 (`661 B`, breaks `0x12c450` 36); `result && (...)`
// early-return test 213 (`659 B, +0x4`); `g_4e647a = true;` ahead of the fallback switch keeping single return 203
// (`637 B`); `if (bitmap->flags & 0x200) { ... } else return bitmap->texture;` 197 (`658/658 B`); `E1` (`0x12c960`
// result before build) + `!((flags & 16) != 0) + 1` 226 (breaks `0x12c450` 15). On rebuilt `65` lead (`656/658 B,
// +0x38, 223/223`): renaming `result`/`restricted` in either alphabetical order ties 65 (same code, confirming the
// slot swap is not name-ordered); `!((flags & 16) != 0) + 1` 164 (breaks `0x12c450` 15). Body unchanged at 188.
// M3 lane GB r134 (20 compiled untried fast trials + 1 repro across 2 batches with all 9 matched peers 0x12c960,
// 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH unless noted, 0 caveats on
// 0x12ce00; control 188 at 651/658 B, +0x16; body unchanged): on HEAD 188: `bool throttle`, `case 2`/`default:
// __assume(0)` switch, and `unsigned long i` loop tie `188` (same code); `case 2`/`__assume(0)` + `failed = true`
// `198`; `if (shared) result = shared` `192`; 4th `high_priority` bool `209`; early-return `0x12c960` `188` (breaks
// `0x12c960` 26). On single-assignment `E1` + `priority = 2` + `failed = true` base: early-return `0x12c960` snaps
// `bitmap = EBP`, `result = ESI`, and `+0x38` without duplicating `result = shared` (`124`, `656/658 B`, NOT kept:
// breaks `0x12c960` 26); `bool throttle` and `case 2`/`__assume(0)` `220`; `if (shared) result = shared` `221`; nested
// `g_4e6470 > 0` `224`; uninit `result` with `if (unscaled) result = NULL` `232`; uninit `0x12c960` with `else result
// = NULL` (plain or with `shared` local) `230` (breaks `0x12c960` 30). On both-arm `result = shared` lead (`151` at
// `661 B` without nested `g_4e6470`): direct `bitmap->hardware_common` in `0x12c960`, `unsigned long i` + `case 2`/
// `__assume(0)`, `s_record_pool *blocks` local in `0x12c990`, and `long now = g_4e6464->time` in `0x12c990` all tie
// `151` (all 9 peers MATCH); early-return `0x12c960` `184` (breaks `0x12c960` 26). Body unchanged at 188.
// M3 lane GC r72 (24 compiled untried fast trials + 1 repro across 2 batches with all 9 matched peers 0x12c960,
// 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH unless noted, 0 caveats;
// control 188 at 651/658 B, +0x16; body unchanged): on HEAD 188: removing the second early return and naming
// `throttle_mode`/`throttle_type` both tie `188` (`651 B`, same code); `priority = 2` under `if (!restricted)` without
// the second early return `193` (`645 B`); full single-exit (both `0x200` and shared-return structured) `197` (`661 B`,
// with `failed = true` switch `198` at `669 B`, same `198` keeping early `0x200`); `if/else if` type fallback with
// `failed = true` `199` (`670 B`); positive `if (bitmap->flags & 0x200)` single-exit without the second early return
// `222` (`668 B`); splitting `0x12c960` on `(long)texture->Common > 0` `205` (with `E1`-style priority + `failed = true`
// `220`, both break `0x12c960` 14). On `E1` (`0x12c960` `result = texture` before build) + repeated `priority = 2` +
// `failed = true`: removing the second early return `216` (`665 B`), full single-exit `220` (`669 B`), `switch (g_4e6474)`
// single-assign `223` (`670 B`), `throttle_mode`/`throttle_type` `224` (`671 B`). On the held `65`/`78` leads (match-only:
// `E1` in `0x12c960`, repeated `priority = 2`, duplicated or delayed `result = shared`, `failed = true` switch): full
// single-exit on both-arm `result = shared` matches `65` byte-for-byte (`656/658 B, +0x38, 223/223`, keeping retail's
// early `ret 8` before `push edi`; `waited = false` at top ties `65`, `if/else if` type `72` at `658 B`, `!loaded` first
// `98`, positive `0x200` single-exit `183`, removing only the second early return `220`, `switch (g_4e6474)` `69` at
// `656/658 B, +0x97`, restoring retail's `restricted`/`result` slots); full single-exit on after-throttle `result = shared`
// `78` (`658 B, +0xcd`, with `D3DResource *` switch local `76` at `654 B`, positive `0x200` `182`). Body unchanged at 188.
// M3 lane GA r137 (30 untried compiled fast trials + 1 repro across 2 batches with all 9 matched peers 0x12c960,
// 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH unless noted, 0 caveats;
// control 188 at 651/658 B, +0x16; body unchanged): on HEAD 188: nested `if (result) return result;` inside the
// scalable/scale test (early return or `else` wrapping the load), a file-local three-return default-texture helper
// keeping `g_4e647a = true; return result;`, and `0x12de70`-style raw bit flags with nested throttle all tie `188`
// (`651 B`, same code); nested throttle + `level = 0; if (!unscaled)` `186` (`649 B`, under keep bar; + `!(minimum_scale
// > bias)` `186` at `653 B`; + single-expression `scale` `188` at `649 B`); two-branch `result = texture` in `0x12c960`
// (`0x12c960` still MATCH) and direct `bitmap->hardware_common` `E1` in `0x12c960` both `213` (`661 B`; + `s_physical_block *`
// in `0x12c990` and nested throttle `213`); `E1` + `switch (g_4e6474)` `209` (`661 B`, aligned `95`); `E1` + nested
// duplicated-`else if` throttle + `level = 0` `212` (`661 B`); `(long)texture->Common > 0`-first split in `0x12c960` `219`
// (breaks `0x12c960` 13). On single-assignment `E1` + repeated `priority = 2` + `failed = true` + loop priority `2`:
// direct `hardware_common` `E1`, nested throttle + full single-exit, and `bool is_throttled` + nested `if (result)` +
// three-return default-texture helper all `220` (`669 B`); `switch (g_4e6474)` `223` (`670 B`); two-branch `0x12c960` `224`
// (`671 B`); `> 0`-first `0x12c960` `221` (breaks `0x12c960` 13). On delayed non-duplicated `result = shared` + `E1` +
// repeated `priority = 2` + `failed = true` + loop priority `2` (held as a patch, match-only: `result = shared` after
// throttle and `switch (g_4e6474)`): `switch (g_4e6474)` with separate `!restricted` reaches `86` at exact `658/658 B`
// (`+0x97`, `bitmap` in `EBP`, `result` in `ESI`, retail priority registers and stack homes, aligned `45`, masked `27`,
// all 9 peers MATCH; identical `86` with the three-return default-texture helper, `default:`/`else` removing the
// `!restricted` re-test, full single-exit, direct `hardware_common` `E1`, or `0x12de70` raw flags + `s_physical_block *`
// in `0x12c990`); replacing `switch (g_4e6474)` with `if` (flat or nested, with or without single-exit / three-return
// helper) gives `122` (`658/658 B, +0xcd, 223/223`, aligned `54`, masked `29`); nested both-arm `result = shared` +
// three-return helper + loop priority `2` `152` (`661 B, +0x38`, two-branch `0x12c960` + `switch (g_4e6474)` `226`). Body
// unchanged at 188.
// M3 lane GA r139 (26 untried compiled fast trials across 2 batches with all 9 matched peers 0x12c960, 0x12ccf0,
// 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH unless noted, 0 caveats on 0x12ce00;
// control 188 at 651/658 B, +0x16; body unchanged): on HEAD 188: `inline` on `0x12c990` and `0x12cb10` tie `188`
// (same code); `inline` on `0x12c960` ties `188` (breaks `0x12c450` 33); `inline` on `0x12c820` `252` (`693 B`, breaks
// `0x12c450` 36); flat `g_4e6468 && (...)` `E1` in `0x12c960` `213` (`661 B`, all 9 peers MATCH); unified single-check
// `0x12c990` `314` (`567 B`, breaks `0x12c990` 156, `0x12c450` 12, `0x12cb80` 52); structured single-exit with
// `if (failed)` inside the load block + `use_shared` `197` (`661 B`). On single-assign `E1` + repeated `priority = 2`
// + `failed = true` switch + loop priority `2` (`220`, `669 B`): `inline` `0x12c990`, flat `&&` `0x12c960`, `if (failed)`
// inside the load block (with or without `use_shared`), `goto done` after `if (failed)`, a file-local out-pointer
// default-texture helper, a file-local throttle-test helper, `scalable` bool, nested `if (result) return result;`, and
// outer-declared `candidate` all tie `220`; `level = 0; if (!unscaled)` `214` (`663 B`); direct `g_4e647a = true;`
// without `return` `241` (`626 B`); unified `0x12c990` `305` (breaks 3 peers). On flat both-arm `result = shared`
// (`151`, `661 B`): flat `&&` `0x12c960`, `inline` `0x12c990`, outer `candidate`, and reusing `loaded` in the loop all
// tie `151`. On delayed `result = shared` + `switch (g_4e6474)` (`86`, `658/658 B`): flat `&&` `0x12c960` and
// `if (failed)` inside the load block both tie `86`. Body unchanged at 188.
// M3 lane 13 r233 (fast screen with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and
// 0x12d5a0, all MATCH each run; control 188 at 651/658 B, +0x16). Allocator reading on main: the bitmap is coloured
// last (priority 7, only ESI free) and the result's first piece (8) takes EBP ahead of it, its ESI score 1 against
// EBP's 0; retail has the bitmap in EBP and the result in ESI. Forms: the cached-result return testing the result
// first 213 (659 B); the closing store as `g_4e647a |= failed;` 187 (652 B, under the bar); the `unscaled` local
// dropped for `flags & 4` at each use 229 (650 B); the fallback level counter `short` 188 and `waited` initialised
// false 188 (both the same code). Body unchanged.
// M3 lane GC r80 (21 untried compiled fast trials + 1 inline-depth diagnostic + 2 repros with all 9 matched peers
// 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH unless noted,
// 0 caveats; control 188 at 651/658 B, +0x16, al=101, mk=56; body unchanged): on HEAD 188: `0x12c960` assigning
// `result = texture` in both arms of `(long)texture->Common <= 0` 213 (`661 B`, all 9 peers MATCH); extracting all 5
// flag bits into bools 238 (`677 B`, breaks `0x12c450` 15); `bool scalable` + `!(bias < bitmap->minimum_scale)` 186
// (`661 B`, -2 under keep bar, extra `movss`); `0x12de70`-style two-`if` throttle, nested `!(bitmap->flags & 0x80)`,
// `for (long i = 0; i <= 2; i++)`, and a file-local inline default-texture helper taking `bitmap->type` all tie 188
// (same code); uninitialised `result` with `if (unscaled) result = NULL; else` 209 (`661 B`); `s_physical_object *`
// local in `0x12c990`'s `else if` ties 188 (breaks `0x12c990` 8). On single-assignment `E1` + repeated `priority = 2`
// + `failed = true` switch + loop priority `2` (220, `669 B`): `0x12c960` split-assign 224 (`671 B`, all 9 peers
// MATCH); 5 flag bools 249 (`686 B`, breaks `0x12c450` 15); `bool scalable` + `!(bias < minimum_scale)` 232 (`679 B`);
// `0x12de70`-style throttle, `do { ... } while (++i < 3);` loop, and `#pragma inline_depth(1)` diag all tie 220 (same
// code); `s_physical_object *` local in `0x12c990` ties 220 (breaks `0x12c990` 8). On nested both-arm `result =
// shared` (repro 152 at `661 B, +0x38, al=41, mk=24`) and delayed `result = shared` + `switch (g_4e6474)` (repro 86
// at `658/658 B, +0x97, al=45, mk=27`): `NULL, NULL` loop out-pointers, `i <= 2`, and the `bitmap->type` default-
// texture helper all tie `152` / `86` (same code, `EBX = 0` after `0x12c990` still not coloured); `s_physical_object *`
// in `0x12c990` ties `152` (breaks `0x12c990` 8). Body unchanged at 188.
// M3 lane 3 r386 (fast screen with 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and
// 0x12d5a0, all MATCH unless noted; control 188 at 651/658 B). Retail's scan, the inlined `0x12c990` else arm, masks the
// block index twice and loads the block time last (into ESI, just before its store), where ours masks once and loads
// the time into EBX first, which keeps the zero constant out of EBX. Forms with the scan written out by hand instead
// of the call (each unrolls): the physical block named in its own statement ahead of the time store 306 (738 B,
// breaks `0x12c450` 12); that with the time read into a local just before the store 306 (same code); the candidate as
// a conditional expression on the resident flag inside the index test 306 (738 B, breaks `0x12c450` 12); a
// count-down walk over the three block indices through a `long const *` 320 (758 B, all peers MATCH); the block
// time stored ahead of the entry lookup 300 (734 B, breaks `0x12c450` 12). Body unchanged at 188.
// M3 lane GD r87 (26 untried compiled fast trials + 1 repro across 2 batches with all 9 matched peers 0x12c960,
// 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH unless noted, 0 caveats;
// control 188 at 651/658 B, +0x16; body unchanged): on HEAD 188: moving `0x12c990`, `0x12c960`, or both after
// `0x12ce00` in this file, moving `0x12ce00` ahead of `0x12c450`, a late-defined static default-texture helper taking
// `bitmap`, an `if/else if` `use_shared` flag, nested `if (g_4e6470 > 0)` with a separate `!restricted` check, and
// `switch (g_4e6474)` with `result` assigned before it all tie `188` (`651`/`652 B`); `g_4e6470 >= 1` `187` (`652 B`,
// -1 under bar); `0x12c990` ternary `resident ? resource : NULL` ties `188` (breaks `0x12c990` 144); named `common`
// local `E1` in `0x12c960` and a graphics-resource union member in `s_bitmap_data` both `213` (`661 B`, all 9 peers MATCH);
// early-return `!common && lock <= 0` in `0x12c960` `265` (breaks `0x12c960` 30). On single-assignment `E1` + repeated
// `priority = 2` + `failed = true` switch + loop priority `2` (`220`, `669 B`): moving `0x12c960`/`0x12c990` after
// `0x12ce00`, moving `0x12ce00` before `0x12c450`, named `common` local `E1`, late-defined static default-texture
// helper, nested `if (g_4e6470 > 0)` + `!restricted`, and `g_4e6470 >= 1` all tie `220`; clean `switch (g_4e6474)`
// `223` (`670 B`). On held delayed-`result` `switch (g_4e6474)` `86` (`658/658 B, +0x97`): moving `0x12c990` after
// `0x12ce00`, late-defined static default-texture helper, `g_4e6470 >= 1`, and `0x12c990` ternary (breaks `0x12c990`
// 144) all tie `86` (none colours `EBX = 0`); miss-first `if (!loaded)` `118` (`662 B`); `short i` `157` (`656 B`,
// breaks `0x12cb10` 30). Body unchanged at 188.
// M3 lane GA r148 (22 untried compiled fast trials + 1 repro with all 9 matched peers 0x12c960, 0x12ccf0, 0x12c990,
// 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH every run, 0 caveats; control 188 at 651/658 B,
// +0x16; body unchanged): on main: passing `priority`, `restricted`, or both into the fallback loop's `0x12c990` call,
// nested `else { long local_4 = ...; if (local_4 != NONE) ... }` in `0x12c990`, inverting `0x12c990`'s outer `if`/`else`,
// `(bool)` flag-bit casts, and nested `else { if (!unscaled) ... }` all tie `188` (`651 B`, same code); repeated
// `long priority = 2; if (restricted) priority = 2;` alone `190` (`646 B`), with `priority` before `level` `191` (`653 B`).
// On single-assignment nested-throttle `E1` + repeated `priority = 2` + `failed = true` switch (repro `224` at `671 B`):
// passing `priority` or `restricted, priority` in the fallback loop, nested `else` or inverted outer `if`/`else` in
// `0x12c990`, and `long flags` all tie `224` (`671 B`). On delayed-`result` `switch (g_4e6474)` (`86`, `658/658 B, +0x97`)
// and nested both-arm `result = shared` (`151`, `661 B, +0x38`): passing `priority`, passing `restricted, priority`,
// nested `else` in `0x12c990`, and inverted outer `if`/`else` in `0x12c990` all tie `86` / `151` (still 1xAND and no
// `xor ebx, ebx`). Body unchanged at 188.
// M3 lane GA r150 (16 untried compiled fast trials + 1 repro with all 9 matched peers 0x12c960, 0x12ccf0, 0x12c990,
// 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH every run; control 188 at 651/658 B, +0x16; body
// unchanged): on HEAD 188: negated throttle arm first, De Morgan negated shared-return guard wrapping the load/fallback,
// ternary `g_46883d`/`g_46883c` scale overrides, a file-local inline throttle helper (caveat), explicit `candidate = NULL;`
// before the loop call with priority `2`, and `bool const`/`long const` loop call args all tie `188` (`651 B`, same code);
// a file-local inline priority helper with repeated `priority = 2` `190` (`646 B`); ternary default texture `207` (`637 B`).
// On delayed-`result` `switch (g_4e6474)` (`86`, `658/658 B, +0x97`, held as a patch): the inline priority helper, `const`
// loop args, `s_physical_block *` followed by a local `time` read in `0x12c990`'s `else if`, ternary scale overrides with
// `waited = false`, De Morgan shared-return guard, and `candidate = NULL;` all tie `86` (still 1xAND and no `xor ebx, ebx`);
// ternary default texture with `failed = true` `96` (`659 B`); `level = 0; if (!unscaled)` `145` (`658 B`). Body unchanged at 188.
// M3 lane GC r89 (15 genuinely untried compiled fast trials + 1 repro with all 9 matched peers 0x12c960, 0x12ccf0,
// 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH every run, 0 caveats; control 188 at
// 651/658 B, +0x16; body unchanged): on HEAD 188 (8): in-place `scale +=` sum, reusing `level` as the fallback loop
// counter, `NULL, NULL` loop out-pointers, C++ `if (D3DTexture *candidate = ...)`, and in `0x12c990`'s `else if`
// non-volatile `resident` with either a pre-masked `long idx` or `s_physical_block *block` all tie `188` (`651 B`,
// same code); `if (loaded)` early return `196` (`672 B`); `else if (unscaled)` early return `209` (`682 B`). On held
// delayed-`result` `switch (g_4e6474)` (repro `86` at `658/658 B, +0x97`, 7): reusing `level` as the loop counter,
// `else if (unscaled)` early return, and in `0x12c990`'s `else if` non-volatile `resident` with either `s_physical_block
// *block` or pre-masked `long idx` all tie `86` (`658/658 B, +0x97`); `if (loaded)` early return (alone or with `level`
// loop) `149` (`682 B`); double `arg_0->block_indices[arg_1]` + `s_physical_block *block` + non-volatile `resident`
// `126` (`656 B, +0x16`). Body unchanged at 188.
// Masking the requested wait by shared-texture permission gives 188 -> 178 (661/658 B). Priority now uses
// ECX. Retail conditionally clears the wait byte. At +0x16 the third flag still precedes the EBP save, the
// bitmap takes ESI and the loop masks the index once. Format before countdown 177 (NOT kept: order, held as a patch),
// counting eligible frames after the positive test 191, keeping the countdown through priority 184, resolving
// the final wait there 205 or deriving both request bits there 182. On a shared hit, logical wait 187 or
// masking by bit 7 alone 181. Low base priority 205, restriction overriding priority 187, explicit priority bits 219.
// M3 lane GA r155 (43 untried compiled fast trials across 4 batches with 14 matched peers MATCH, 0 caveats; plain
// check confirmed all 28 matched peers in this file MATCH, 0 differ, 0 demoted; kept 178 -> 153 at 661/658 B, +0x16):
// initializing `long priority = 2;` with `if (restricted) priority = 2; else if (wait) priority = 7; else if (flags &
// 8) priority = 5; else if (flags & 16) priority = 1;` drops 178 -> 153 (-25, matching retail 0x12cf3b..0x12cf8a
// verbatim with priority in ECX). Also tested on 178: `switch (g_4e6474)`, flipped throttle `&&`, and a multi-caller
// touch helper tie 178; `0x12c990` double `block_indices[arg_1]` 177 (`660 B`, with kept priority 151 at `660 B`, -2
// extra and touches matched `0x12c990`, NOT kept); nested bit-7 else 181; `if (!restricted)` or empty `if (restricted)`
// 189 (`648 B`); `failed = true` default tail 189 (`679 B`, with single-exit outer `if (loaded)` 169 at `679 B`, longer
// than retail); `result` after `scale` 198; positive `0x200` with early shared return 203; `0x12c960` `E1` 207 (with
// kept priority + `failed` tail 198, + `switch` 192); `else priority = 2` 233 (`682 B`). On kept 153: loop priority 2,
// nested scalable, `countdown` / `countdown` + `mode` locals, nested `g_4e6470 > 0` with `!restricted`, and 1-expr
// `scale` sum all tie 153; `mode` local and direct `switch (g_4e6474)` without bool 154; `switch (g_4e6474)` with bool
// 155; direct-return default switch 159 (`647 B`); `D3DResource *fallback` + `failed = true` 165 (`673 B`); `failed =
// true` tail 169 (`679 B`); `0x12c960` `E1` 177 (+ direct `switch` 180, + `failed` tail 198); early return on `loaded`
// 181 (`682 B`); `if (!unscaled)` `level` 184; nested bit-7 192; `if (wait)` / logical `&&` wait assign 204 / 209;
// `result = NULL` after `0x200` return 208.
// F634. Shared availability for wait and early return 222, through the scan 220. Permission
// or suppression at priority and submission 232 each. Mask wait on each probe 193, separate
// default cause 179, common failure exit 233, notify on request failure first 165, default
// inside notification 174. Ordinary wait before the restriction by clear or mask 218/214,
// install and mask on a shared hit 226, suppress past shared return 219. Resolve ordinary wait
// with priority 174 (first +0x97, bitmap EBP and result ESI), both policies there 208, choose
// policy after shared return 211 or 176 with unscaled excluded from restriction. In the normal
// priority arm, mask 213, mask on hit 231, logical wait or permission first 169 each, clear
// with common failure flag 164 (658 bytes, +0x97), both policies with mask 204. The getter
// still clears ECX instead of EDI on the 164 form and the block time takes EBX.
// M3 lane GC r95 (28 untried compiled fast trials across 2 batches with all 9 matched peers 0x12c960, 0x12ccf0,
// 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH every run, 0 caveats; control 153
// at 661/658 B, +0x16; body unchanged): on the 153 base: early `0x200` return + structured shared-return wrapping the
// load block (`652 B`), miss-first `if (!loaded)` (`656 B`), `0x12c960` `E1` + delayed `result = shared` after the
// throttle (`655 B, +0x97`), reusing `loaded` in the fallback loop, a file-local 3-return default-texture helper with
// direct `g_4e647a = true; return result;`, `waited = false` beside `failed`, De Morgan `wait &= !(result && !(flags
// & 0x80))`, nested `if (result) return result;`, `!result && wait`, init-in-`if` `candidate`, and ternary scale
// overrides all tie 153; `g_4e647a |= failed` 154; per-case return switch (with or without `result` store) and
// `g_4e647a = true` ahead of the switch 159 (`647 B`); `if/else if` default type 161 (`647 B`); structured shared
// return + `failed = true` 162 (`670 B`); `0x12c960` `E1` + both-arm `result = shared` 163 (`663 B, +0x38`); full
// single-exit with `if (failed)` inside the load block and the 3-return helper + `failed = true` 169 each (`679 B`);
// nested throttle `wait &=` in both elses 178; shift-bool flags 179 (`664 B`); `else if (result) wait &= bit 7` 192
// (`653 B`); `wait && result && !bit 7` / `result && !bit 7 && wait` 196 / 199; `0x12c960` `E1` + full single-exit
// 198 (`679 B`, with retail `else if` wait 220 at `669 B`); full single-exit keeping early default return 205. Body
// unchanged at 153.
// M3 lane GC r98 (20 untried compiled fast trials across 2 batches on the 153 base with all 9 matched peers 0x12c960,
// 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH every run, 0 caveats;
// control 153 at 661/658 B, +0x16, mk=52; body unchanged): on the 153 base, `do-while` fallback loop, `use_shared`
// bool local, `case 2` + `default: __assume(0)` default switch, resource-pointer result type, `if/else` wait for
// `g_4e6470 == 1`, and `long flags` parameter all tie 153 (`661 B`); split `g_4e6474 == 0` / `else if (g_4e6474 == 1)`
// 194 (`677 B`); retail `else if (result && !(bitmap->flags & 0x80)) wait = false;` alone 190 (`646 B`), + `failed =
// true` tail 191 (`664 B, +0xe`), + `0x12c960` `E1` 209 (`651 B`), + `switch (g_4e6474)` 213 (`651 B`), + `E1` &
// `failed = true` 220 (`669 B, +0xe`); `E1` + `0x12c990` double `block_indices[arg_1]` 176 (`660 B`, all peers MATCH).
// On delayed `result = shared` + `153` priority (held as a patch, NOT kept: moved `result` store is match-only): `E1`
// + retail wait + `failed = true` reaches 122 (`658/658 B, +0xcd, mk=29`, matching all 68 opening/shared-getter insns
// verbatim; without `failed = true` 210, + `0x12c990` double index 141 at `656 B`); adding `switch (g_4e6474)` gives
// 137 (`660 B, +0x97`, + `0x12c990` double index or block pointer 160 each; without `E1` + double index 138 at `658 B,
// +0x97`). Still none colours zero into EBX or emits 2xAND cleanly. Body unchanged at 153.
// F645. Waiting and ordinary priority classes 183, permission per priority 182, wait
// overriding the flag priorities 188, final frame at priority 220, removing optional
// bits on restriction 192 or also deferring the wait 225. A waiting miss entering the
// scan 202, masking wait with the accumulated result 217, ending wait on primary or
// unscaled completion 153, tracking a shared miss 209, ending wait on shared use 195.
// Installing a shared hit after restriction and clearing a disallowed ordinary wait
// 145 (651 bytes, +0x38, held as a patch, NOT kept: delayed result store is match-only).
// Masking that hit by restriction or permission 182, only ordinary hits 180. With the
// immediate result those three policies score 185/188/186, one mask including misses
// 188. The 145 form puts the bitmap in EBP but gives EBP to the time and masks once.
// M3 lane 16 r274 (fast screens with 0x12c960, 0x12c990 and 0x12ccf0, MATCH each run; control 153 at 661/658 B,
// +0x16): `unscaled` declared ahead of `wait` and `request` 153; `request` declared after `unscaled` 153 (both the same
// code); `scale` ahead of `result` 154; `priority` ahead of `level` 187; `waited` beside `restricted` and `failed` 153
// (same code). A forced-ranking search of 30 single decisions gives 149-159 (the texture in EBP 149), none near: the
// bitmap still colours last with only ESI free, and the result's getter-region piece takes EBP ahead of it. Body
// unchanged at 153.
// M3 lane 16 r276 (reduced-image screens with 0x12c960, 0x12c990 and 0x12ccf0, MATCH each run; control 153 at 661/658
// B, +0x16). The three retail-shaped forms re-measured on today's base: the shared-texture getter setting its result
// ahead of the build call (retail's inlined block: `xor edi, edi` ... `mov edi, eax` ahead of the call) 177 (661 B);
// the throttle as `else if (result && !(bitmap->flags & 0x80)) wait = false;` (retail's byte store) 190 (646 B); both
// 209 (651 B); both with the default-texture switch ending in `failed = true;` to the single exit 220 (669 B, +0xe); the
// wait store with that switch 191 (664 B, +0xe). A traced compile of the getter form: the bitmap (14 references, B1 to
// B54) ranks 4 and takes ESI last for the build call's register argument; the result's main pieces have weighted cost
// <= 0 and are never coloured, where retail keeps the result in ESI with slot stores and the bitmap in EBP. Body
// unchanged at 153.
// M3 lane GB r167 (17 untried compiled fast trials across 2 batches with all 9 matched peers 0x12c960, 0x12ccf0,
// 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH every run, 0 caveats; control 153 at
// 661/658 B, +0x16; body unchanged): on the 153 base: separate fallback-loop output flags, shifted 0x200/0x80 flag
// tests, a file-local default-texture helper with the early return, swapping the wait and request parameters of
// 0x12c990 across its callers, and a named scalable-format bool all tie 153 (661 B, same code); the default-texture
// helper ending in `failed = true` or `if (result) { g_4e647a = true; return result; }` scores 165 each (673/643 B);
// dropping the early return after `g_4e647a = true` scores 186 (631 B), and with the helper guarding `g_4e647a = true`
// or `failed = true` scores 189/197 (625/618 B); nested `g_4e6470 > 0` with retail wait clear (no getter reorder) 211
// (653 B); full structured single-exit (`if (bitmap->flags & 0x200) ... else result = bitmap->texture;`) 213 (678 B;
// with retail wait clear 216, plus getter reorder 221, plus swapped wait/request parameters 221); single-exit 0x200
// keeping the shared early return 224 (673 B, hoisting `push edi`); split two-statement shared-use bool 230 (677 B).
// Body unchanged at 153.
// M3 lane 1 r255 (reduced-image screens, control 153 at 661/658 B, +0x16): the getter's value in its own local, the
// wait update reading it, and `result` set from it after the restriction test 156 (653 B, first difference +0x97: the
// whole entry through the format flags then matches, and the first difference is the inlined getter, where retail
// clears and sets the result in EDI ahead of the build call); the same with the wait cleared by
// `else if (shared && !(bitmap->flags & 0x80)) wait = false;` 191 (646 B); the wait update as
// `wait = wait && (...)` 209 (668 B); the priority without its initialiser and ending in `else priority = 2;` 233 (682
// B); the level as `long level = 0; if (!unscaled) level = ...;` 184. Body unchanged at 153.
// M3 lane GA r172 (12 compiled untried fast trials on the 153 base with all 9 matched peers 0x12c960, 0x12ccf0,
// 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH every run, 0 caveats on 0x12ce00;
// control 153 at 661/658 B, +0x16; body unchanged): named `bool throttle`, uninitialized `level` `if/else`, texture-pointer
// init inside `if` with `while (i < 3)`, and explicit `(bool)((flags >> k) & 1)` entry flag extraction all
// tie 153 (`661 B`, same code); `restricted`/`failed` declared ahead of `scale` 179 (`661 B`); miss-first `if (!loaded)`
// with `failed = true` switch 174 (`674 B, +0xe`); `else if (result && wait) wait = (bitmap->flags & 0x80) != 0;` 199
// (`661 B, +0x7`); `else if (result) wait = wait && (bitmap->flags & 0x80) != 0;` 204 (`666 B, +0x7`); split
// scalable/bias early return 210 (`678 B, +0xe`). Delayed `result = shared` + `failed = true` switch (without modifying
// `0x12c960` or `0x12c990`, match-only): with `wait &=` 162 (`662 B, +0x97`), with retail `else if (shared && !bit 7)
// wait = false;` 161 (`658/658 B, +0x97`, matching all 48 opening insns verbatim with `bitmap=EBP`, `result=ESI`), with
// nested `if (g_4e6470 > 0)` 162 (`658 B, +0x97`). Still blocked by `0x12c960` getter order and `0x12c990` loop
// `time`/`EBX` hoisting + single `and 0xffff`. Body unchanged at 153.
// M3 lane 1 r260 (fast screen with 0x12c960 and 0x12c990; control 153 at 661/658 B, +0x16). The bitmap is coloured in
// the allocator's third pass with only ESI free; the result's pieces stay uncoloured or take EBP, and the result and
// `restricted` homes are swapped against retail (+0x8 and +0xc). `restricted` renamed `throttled` 153 and `result`
// renamed `texture` 153 (same code: the names do not move the two homes); `bool waited;` declared with the entry flags
// or beside `restricted` 153 each (same code); the priority chain under `if (!restricted)` with no empty arm 189 (648
// B). Body unchanged at 153.
// M3 lane AO r19 (fast with 0x12c960 and 0x12c990 MATCH each run; control 153 at 661/658 B, +0x16). Retail's standalone
// 0x12c990 masks the block index once per branch, so the fallback loop's two masks are not that function's inlined
// branch as written. Forms: the bias scale as one expression (same grouping) 155; the minimum-scale test as a negated
// less-than 188; the level passed in the call (no local) 213 (651 B); the three request flags as implicit bool
// conversions 153; the default-texture switch with its default first 153; the pending count read once into a named
// local for both tests 153; the fallback candidate declared ahead of the loop 153; the restriction mode read once into
// a named local 154. Body unchanged at 153.
// M3 lane 1 r262 (reduced-image screens with the 28 other functions of this file, MATCH each run; control 153 at
// 661/658 B, +0x16). Macro forms, which leave out the inliner's argument and result copies: the cache entry accessor
// as an expression macro 153 (same code); the shared-texture getter's body as one statement macro expanded by both
// 0x12c960 and this function (0x12c960 MATCH each time): into a `shared` local copied to `result` 153 (same code),
// straight into `result` 157 (first difference +0xe); with the result set ahead of the build call, into the local 177
// and straight into `result` 173; that order with the local and the wait cleared by `else if (shared &&
// !(bitmap->flags & 0x80)) wait = false;` 209 (651 B), and with the default-texture switch also ending in `failed =
// true;` 220 (669 B); straight into `result` with that order, the byte wait clear and the switch 186 (656 B); the
// first macro form with the byte wait clear reading `shared` 190 (646 B). Each macro form scores what the inline call
// scores in the same pairing, so the inliner's copies are not what keeps the bitmap in ESI and the result in memory.
// Re-measured on today's base: the byte wait clear 190, with the switch 191, with the loop passing priority 2 and
// `waited` initialised 191, with the getter order 220, the switch alone 169. Body unchanged at 153.
// M3 lane 1 r263 (fast screens with 0x12c960 and 0x12c990 MATCH; control 153 at 661/658 B, +0x16). Allocator reading:
// the result's first piece is coloured in the first pass (8) and takes EBP; the bitmap is a candidate only in the
// fifth pass (6: 62 subtracted over 33 live blocks), when only ESI is left. Retail's EBP bitmap and ESI result fit the
// bitmap coloured ahead of that first result piece. Forms: the switch reading the bitmap through the parameter's
// address 153 and the fallback loop doing so 153 (both fold to the same code); restricted and failed in one
// declaration 153; the not-cached early return through the result 153; the failure flag or-ed into its global 154.
// Body unchanged at 153.
// M3 lane 16 r288 (fast screens with 0x12c960, 0x12c990 and 0x12ccf0 MATCH each run; control 153 at 661/658 B,
// +0x16). Frame reading: the 4-byte homes pack by references, the result (7 references, uncoloured in most of
// its pieces) ahead of `restricted` (4), so the swapped homes follow from the result staying in memory; retail
// keeps it in ESI and, after the load call, a zero in EBX for the byte tests, the wait clear and the switch's
// first case. A forced-ranking search over 16 decisions found nothing under 152. Forms: the fallback loop passing
// priority 2 153; `loaded != NULL` and `unscaled == false` 153; the switch on `(long)bitmap->type` 153; `waited`
// initialised false 153 (all the same code); the fallback guard testing `flags & 4` again 219 (651 B). Body
// unchanged at 153.
// M3 lane GA r174 (12 untried compiled fast trials with all 9 matched peers 0x12c960, 0x12ccf0, 0x12c990, 0x12c450,
// 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH unless noted, 0 caveats; control 153 at 661/658 B, +0x16;
// body unchanged): on the 153 base, a cross-file default-texture helper in the non-SSE texture file, an inline
// physical-block touch member on the allocator struct, separate `if (!loaded && !unscaled)`, and a flipped throttle
// condition with swapped fallback loop stores all tie 153 (661 B, same code); signed `short flags` on the bitmap
// record ties 153 while breaking 0x12c820 (1); a NONE-guarded touch member ties 153 while breaking 0x12c990 (77);
// single-exit `goto done` scores 169 (679 B); a named restricted-format bool with nested `if (wait) { if (!result) }`
// scores 187 (665 B). On the retail-shaped base (getter result ahead of build, byte wait clear, `failed = true`
// switch, loop priority 2), signed `short flags` (breaks 0x12c820), the cross-file default-texture helper, separate
// `if (!loaded && !unscaled)`, and single-exit `goto done` all score 220 (669 B, +0xe). Body unchanged at 153.
// M3 lane GA r176 (15 untried compiled fast trials across 2 batches with all 9 matched peers 0x12c960, 0x12ccf0,
// 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH unless noted, 0 caveats; control 153
// at 661/658 B, +0x16; body unchanged): on the 153 base, scale-override ternaries, nested `if (result) return result;`,
// `if`-condition `loaded` declaration, a bitfield union view of `flags`, a local pool pointer in 0x12c990's else arm,
// a 2-caller inline bias-scale helper shared with 0x12ccf0, and byte-offset indexing in `texture_cache_entry_get` all
// tie 153 (`661 B`, same code); wrapping the load and fallback to drop the second early return ties 153 (`652 B, +0x16`;
// with `failed = true` in the switch 162 at `670 B, +0xe`, and also with 0x12c960's result set ahead of its build call
// 192 at `679 B`); a two-use shared-texture local assigned ahead of the throttle test with retail's byte wait clear
// scores 190 (`646 B`; with `failed = true` in the switch 191 at `664 B`, and with the 2-caller bias-scale helper 191);
// cached-flag and default-texture member methods on `s_bitmap_data` score 202 (`664 B`); marking 0x12ccb0 `inline`
// scores 246 (`691 B`, breaking 0x12ccf0 to 126 and 0x12c450 to 21). Body unchanged at 153.
// M3 lane GA r181 (12 untried compiled fast trials with all 9 matched peers 0x12c960, 0x12ccf0, 0x12c990, 0x12c450,
// 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH unless noted, 0 caveats on 0x12ce00; control 153 at
// 661/658 B, +0x16; body unchanged): on the 153 base, miss-first `if (!loaded)` keeping the early-return switch ties
// 153 (`656 B, +0x16`); `short level` scores 161 (`661 B`); ternary wait clear `(bitmap->flags & 0x80) ? wait : false`
// and `wait && !restricted` priority chain each score 177 (`653/661 B`); early return on `loaded` with its own `failed`
// check scores 181 (`682 B`); testing `!(bitmap->flags & 0x80)` ahead of `result` scores 190 (`646 B`); `TEST_FIELD_BIT`
// on a bitfield view of `bitmap->flags` scores 194 (`667 B`); testing `wait` first in `else if (wait && result && ...)`
// scores 196 (`661 B, +0x7`; with `0x12c960`'s result set before the build call and `failed = true` switch 198 at
// `679 B, +0xe`); positive `if (bitmap->flags & 0x200)` with `else return bitmap->texture` scores 198 (`660 B`);
// nested ternary `priority` scores 233 (`682 B, +0x2`); a union index/salt split in `0x12c990`'s `else if` outlines
// the loop call at 309 (`567 B`, breaking `0x12c990` to 34 and `0x12c450` to 12). Body unchanged at 153.
// M3 lane GA r186 (29 untried compiled fast trials across 3 batches with all 10 matched peers 0x12c0d0, 0x12c960,
// 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH every run, 0 caveats on
// 0x12ce00; control 153 at 661/658 B, +0x16; body unchanged): on the 153 base, dropping `local_4` in `0x12c990`'s
// `else if` (reading `block_indices[arg_1]` directly as `0x12ccf0` does, alone, with a block pointer, or without
// `volatile` on `resident` there) drops `153 -> 151` (`660 B`, -2 under bar, all 10 peers MATCH); block pointer
// without `volatile` keeping `local_4` ties 153; setting `result = texture` ahead of the build call in `0x12c960`
// scores 177 (176 with `local_4` dropped); `else if (g_46883c)` scale override 199 (`661 B`); delaying `result = NULL`
// into `else` 232 (`683 B`). Match-pursuit combining delayed `result = shared`, byte wait clear, `failed = true`
// switch, `0x12c960` result ahead of build, and `0x12c990` without `local_4` (NOT kept: moved statements and
// duplicated nested branch) reaches 141 (`656 B`, same without `volatile`, with priority 2, with a file-local default
// lookup helper, or with non-duplicated `!restricted`; 163 without `0x12c960` reorder; 212 with early return), and
// adding nested `if (g_4e6470 > 0)` reaches 118 (`656/658 B`, matching the 29-insn priority and call-setup run
// verbatim; same with a block pointer or a file-local touch helper; 164 without `0x12c960` reorder) and 117 (`653 B`,
// matching the switch `mov eax; mov esi, eax` stores) with a fallback pointer local (213 with early return; 223/216
// when assigning `result = shared` ahead of the throttle test; 219/190 without `shared`). Left on the 117/118 lead:
// `edi`/`ebp` swap from delayed `result = shared`, `xor ebx, ebx` after `0x12c990`, and the loop's two `and 0xffff`
// masks. Body unchanged at 153.
// AC788. Still +0x16, bitmap in ESI, result at ESP+0x18. NONE for no scaled level 204,
// empty probe range on a locked miss 171, available levels throughout 253 (bitmap in EBP,
// frame 0x14). Range from the load outcome 182, search permission for scan and default 293,
// completed probe count 153 (658 bytes). Wait from priority and remaining frames 217,
// checking shared permission at priority 230, separate last frame 219. Default on unmet
// priority by restriction 208 or urgency 196. Completed probes on miss only 168, with a
// zero or three limit 186 (EBX zero after the load, time in EBP, one mask), on a limited
// miss 171, retaining the primary until return 160.
// M3 lane GA r189 (26 untried compiled fast trials across 2 batches on the 153 base with all 10 matched peers
// 0x12c0d0, 0x12c960, 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80 and 0x12d5a0 MATCH unless
// noted, 0 caveats; control 153 at 661/658 B, +0x16; body unchanged): dropping `local_2` in `0x12c990`'s first arm,
// dropping the texture local in `0x12c960` (keeping `result` after the build call), `dword priority`, `NULL, NULL`
// fallback out-pointers, passing `wait`/`restricted`/`priority` in the fallback loop, split `0x12de70`-style
// `restricted`/`wait`, `long level;` declared at top, `if/else` `g_4e6470 == 1` wait, and shifted `(flags >> 3/4) & 1`
// priority all tie `153` (`661 B`, same code); dropping both `local_2` and `local_4` in `0x12c990` (alone or with no
// texture local in `0x12c960`) `151` (`660 B`, -2 under bar, all 10 peers MATCH); `wait &=` outside `if (!unscaled)`
// `154` (+ `failed = true` switch `170` at `679 B`); `mode == 1` before `mode == 0` `154`; `bias + level_bias * 0.01f
// + g_4e647c` `155`; `short priority` `158`; `cache_format == 3` before `g_4e6474 == 1` `177`; `!(minimum_scale >
// bias)` `188`; `wait = false` clear outside `if (!unscaled)` `190` (`646 B`, + `failed = true` switch `191`, +
// `0x12c960` result ahead of build `220`); negative `!(bitmap->flags & 0x200)` single-exit keeping later returns `213`;
// ternary `scale` `220` (breaks `0x12c450`); `result`-first shared return `221`; shared return inside `if (!unscaled)`
// `225`; `shared` local with direct `result = function_12c990(...)` `227`. Body unchanged at 153.
// M3 lane GB r192 (20 untried compiled fast trials across 2 batches with all 11 matched peers 0x12c0d0, 0x12c960,
// 0x12ccf0, 0x12c990, 0x12c450, 0x12c820, 0x12cb10, 0x12ccb0, 0x12cb80, 0x12d5a0 and 0x12cc10 MATCH unless noted, 0
// caveats; control 153 at 661/658 B, +0x16; body unchanged): array/pointer entry+block access with non-volatile
// `resident` in `0x12c990`'s `else if` ties `153` (`661 B`); `for (long i = 0; i <= 2; i++)` ties `153` (breaks
// `0x12cb10` `2`); shared 4-site get-and-touch helper across `0x12cc10`/`0x12ccf0`/`0x12c990` ties `153` (breaks
// `0x12ccf0` `115` and `0x12c990` `114`; + no-local pre-build `0x12c960` and loop priority 2 `177`); no-local
// pre-build `0x12c960` alone `177` (+ `failed = true` switch `198`, + uninit `result` with `else result = NULL` and
// byte wait clear `231`, all 11 peers MATCH); `mode_match` bool inside nested `g_4e6470 > 0` `177`; nested `g_4e6470
// > 0` with `!restricted` byte wait clear and `if/else` `g_4e6470 == 1` with `else if` byte wait clear each `190`
// (`646 B`). Early-return / `else`-NULL forms in `0x12c960` (all break `0x12c960` `20..30`, NOT kept): `return
// texture;` / `return NULL;` on HEAD `188` (`196` with `!g_4e6468` early return, `192` with byte wait clear alone),
// paired with byte wait clear and `failed = true` switch hits `124` (`656/658 B, +0x38, al=58, mk=28`, snapping
// `bitmap=EBP`, `result=ESI`, `g_4e6470=ECX`, `g_4e6474=EAX` without delayed stores or duplicated arms; `167` with
// `!g_4e6468` guard, `224`/`230` with `else result = NULL` in `0x12c960`). Body unchanged at 153.
// Claude lane 1 r270 (48 untried trials on the fast screen, all 11 matched peers above checked every run; control 153
// at 661/658 B, +0x16). On main's body, the whole grid of s = the shared texture kept in its own local, t = the
// throttle test split in two, x = a single exit, f = the fallback picked into its own local, w = the fallback path
// setting the failed flag: s 191, t 211, x 205, f 153, w 169, st 192, sx 201, sf 191, sw 161 (658 B, retail's length),
// tx 192, tf 211, tw 224, xf 205, xw 169, fw 165, stx 177, stf 192, sxf 201, sxw 161, sfw 165, txf 192, txw 224, tfw
// 217, xfw 168, stxf 177, stxw 162 (658 B), stfw 166, sxfw 165, txfw 218, stxfw 166. With g = the getter storing its
// result ahead of its build call: g 177, gs 210, gst 212, gx 192, gstx 202, gstxf 202, gtxfw 218, gsxfw 126 (654 B,
// NOT kept: needs the result store moved after the throttle and the getter's store moved), gstxfw 76 (654 B, +0xcd,
// the closest listed form, NOT kept for the same two moves). On that 76 form: 0x12c990's second arm reading the block
// index at each use with a plain resident read 117 (653 B), its touch through a block pointer 76 (same code), through
// a word cast 301 (loses 0x12c990 and 0x12c450), the loop's wait flag as `wait && !candidate` 238 (686 B), one shared
// inline getter for a resident level in 0x12c990 and the loop or in the loop alone 323 (550 B, loses 0x12c450).
// Compiler trace of the 76 form: the zero left after the load call is a candidate with 9 references and weighted cost
// 1 that never gets a register, and none of 27 other colouring decisions tried for it brings the count down. Body
// unchanged at 153.
// F665. Still +0x16, bitmap in ESI, result at 0x18. At +0x18f retail clears EBX once for the pointer
// and byte tests, the wait clear and the type switch. The first output marks a wait, the second a failed
// allocation. A resident hit must keep that failure. Accepting a locked null 153, returning the primary
// after a scaled search 157 or with common failure 194, lock in the loop guard 165. Cancelling wait on
// a locked miss with that guard 146 (659 bytes, NOT kept, only seven better and repeats the lock test).
// It clears EBX after the load, uses it for block time and clears it again. Carrying a return requirement
// on a miss 289 or excluding a shared hit too 292. Primary and lock guarding all probes 279 (EBX stays
// zero, time in EBP, still one mask). Policy at the join 160, locked return separate 179. Distinct
// primary wait and default demand at priority 241 or shared lookup 207. Return requirement before
// loading 239 or only without a shared result 253. Exclusive lock cancellation or search on a miss
// 153, with common failure 169. Eleven peers matched throughout.
// M3 lane GA r196 (20 untried compiled fast trials across 2 batches checking all 28 matched peers in this file MATCH
// unless noted, 0 caveats; control 153 at 661/658 B, +0x16; body unchanged): on main, `bool &` out-parameters on
// `0x12c990` and typing the cache entry's resource member as the full texture header tie `153` (`661 B`); swapping the
// wait and request parameters of `0x12c990` with `0x12c960`'s result set ahead of its build call scores `177` (`661 B`,
// `212` with uninitialised `result` set in `if (unscaled)`); testing the resource header's common field `> 0` first or
// preassigning and clearing `result` in `0x12c960` scores `208`/`182` on main and `221`/`219` on the retail-shaped
// base (breaking `0x12c960` `13`/`20`). On the retail-shaped base (`0x12c960` result ahead of build, byte wait clear,
// `failed = true` switch, loop priority `2`, `220`): swapping `0x12c990`'s wait and request parameters, `bool &`
// out-parameters on `0x12c990`, `if/else` for `g_4e6470 == 1`, shifted flag bit tests, and a shared-path bool local
// all tie `220` (`669 B`); dropping `local_4`, dropping both `local_2` and `local_4` in `0x12c990`, or dropping
// `local_4` with a no-local `0x12c960` all score `219` (`668 B`, `211` at `650 B` with early-return switch); a
// throttle-frame local with `switch (g_4e6474)` scores `223` (`670 B`), `else if (g_46883c)` `227` (`671 B`), and
// testing `result` first in the shared early return `234` (`678 B`). Body unchanged at 153.
// M3 lane GB r204 (20 compiled fast trials across 2 batches with all 28 matched peers in this file checked
// every run, 0 caveats; control 153 at 661/658 B, +0x16, al=90, mk=51): from-scratch single-exit rewrite from
// retail's listing in 0x12ccf0's plain style (`if (!(bitmap->flags & 0x200)) result = bitmap->texture; else`,
// retail `else if (result && !(bitmap->flags & 0x80)) wait = false;`, `if (restricted) priority = 2`, fallback
// `for` loop calling `0x12c990(..., false, false, false, 2, &waited, &failed)`, and `failed = true` after the
// default switch) scores 220 with `0x12c960` setting its result ahead of its build call (669/658 B, +0xe,
// al=122, mk=63, all 28 peers MATCH), 191 with main's `0x12c960` (664/658 B, +0xe, al=126, mk=58, all 28 peers
// MATCH), and 216 keeping the early `0x200` return (665 B, +0xe). Cause of first differing row (+0xe on the
// rewrite, +0x16 on main): `result` stays uncoloured in memory (8 memory refs), so its home packs ahead of
// `wait` (moving `wait` from +0x4 to +0x8 on the rewrite) and `bitmap` takes ESI (for `0x12c820`'s argument)
// instead of EBP; after `0x12c990`, `g_4e6464->time` takes EBX instead of a zero register and the inlined loop
// masks the block index once. Untried forms on the rewrite (all 28 peers MATCH unless noted): dropping `local_4`
// with a plain resident read in `0x12c990`'s `else if` 219 (668 B), + swapping `0x12c990`'s wait and request
// parameters and dropping `local_2` 219, + a 2-caller inline bias-scale helper shared with `0x12ccf0` 219,
// direct entry array indexing in `0x12c990`'s `else if` 219, non-duplicated nested `g_4e6470 > 0` throttle 219,
// moving `if (failed)` outside `else` 219; marking both `0x12cb10` and `0x12c990` `inline`, `while` or
// `do-while` fallback loops, unsigned `level` in `0x12c990` and the loop, and a named `use_shared` bool all tie
// 220 (669 B); unsigned `dword block_indices[3]` ties 220 while breaking `0x12ccf0` (40); removing
// `_ReadWriteBarrier()` from `0x12c990` ties 220 while breaking `0x12c990` (18). On main's 153 base: marking
// both `0x12cb10` and `0x12c990` `inline` with `local_4` dropped in `0x12c990`'s `else if` 151 (660/658 B, -2
// under keep bar, all 28 peers MATCH); dropping `local_2`/`local_4` with direct entry indexing and loop
// priority 2 151 (all 28 peers MATCH); swapping the operands of `wait &=` with `local_4` dropped 151 (al=94,
// mk=55, all 28 peers MATCH); unsigned `dword block_indices[3]` 153 (breaks `0x12ccf0` 40). Note on `0x12c600`:
// `0x12ce00` does not call `0x12c600` (which is byte-matched at 59 bytes with no loops or inline helpers, so its
// cost is fixed); `0x12ce00`'s actual split call/expand callees (`0x12c960` and `0x12c990`) already match
// retail's call-vs-expand choices at every site. Main score 153 (kept), rewrite best 191 (with main's `0x12c960`,
// 216/220 with pre-build `0x12c960`; first diff +0xe from uncoloured `result` home packing ahead of `wait` and
// `bitmap` in ESI). Body unchanged at 153.
// M3 lane GB r205 (36 compiled fast trials across 4 batches with all 27 matched peers in this file checked every run,
// 0 caveats; control 153 at 661/658 B, +0x16; body unchanged): carried over the partial form (`0x12c960` result set
// ahead of its build call, `shared` local assigned to `result` in both arms of nested `if (g_4e6470 > 0)` with
// duplicated byte wait clear, and `failed = true` after the default switch) at 65 (656/658 B, +0x38, all 27 peers
// MATCH; NOT kept: duplicated `result = shared` and byte wait clear arms). Cause of its first differing row (+0x38):
// the duplicated `result = shared` adds one reference to `result` so its spill home packs at +0x8 ahead of `restricted`
// at +0xc (retail puts `restricted` at +0x8 and `result` at +0xc); after `0x12c990`, `g_4e6464->time` takes EBX inside
// the fallback loop (forming a 7-register clique that blocks a zero register in EBX), CSE folds the two `& 0xffff`
// masks into one, and the default switch loads straight into ESI instead of retail's `mov eax; mov esi, eax`. On that
// 65 base (all 27 peers MATCH unless noted): renaming `restricted`, `while`/`do-while` fallback loops, loop priority 2,
// dropping `local_4` with plain or `volatile` resident, a physical-block pointer or inline block getter in `0x12c990`,
// marking `0x12c990` `inline`, initialising `waited`, testing `result` in the byte wait clear, per-case returning
// default helper, mixed read in `0x12c990`, explicit null/false tests, wait cleared before `result` in loop, F665
// locked-wait guard, shifted bool flags, and `!result && wait` all tie 65 (656 B); declaring `restricted` ahead of
// `result` 115 (658 B, +0x35); `switch (g_4e6474)` 69 (656 B, +0x97, fixes the +0x8/+0xc slot order by adding a fifth
// `restricted` ref); flat `if/else` with `result = shared` in both arms 151 (661 B); split `g_4e6474 == 0` / `else if
// == 1` 164 (672 B, +0x97, fixes slot order); `!loaded` first 98 (661 B); uninitialised `priority` with `else 2` 113;
// `0x12c960` unchanged 106 (658 B); AC788 limit 110 (672 B); `(word)local_4` entry mask 80 (breaks `0x12c990`); manual
// mixed-read loop 336 (breaks `0x12c450`); local default variable, single-return default helper, cross-file default
// helper (defined in `unknown_0158f0.cpp`), no second early return, and per-case default returns 218/218/218/220/225
// (drop `result` from ESI). Moving `result = shared` once after the throttle block snaps +0x8/+0xc to retail's exact
// slots (+0x00..+0xcd verbatim, exact 658/658 B; NOT kept: moved store): nested `if (g_4e6470 > 0)` 78 (658 B, +0xcd;
// + cross-file default helper 76 at 654 B, +0xcd, reproducing retail's exact `mov eax; pop edi; mov esi, eax` switch
// tail on all three cases; without `0x12c960` pre-build 162), flat or non-duplicated `!restricted` 122 each (658 B,
// +0xcd; without `0x12c960` pre-build 161), split `g_4e6474` + cross-file default helper 169 (670 B, +0x97). Keeping
// `result = shared` once before `if (g_4e6470 > 0)` scores 224 (671 B, +0xe) and clean split `g_4e6474` 221 (686 B).
// Main score 153 (kept), partial-lead best 65 (78/76 single-store moved; first diff +0x38 on 65 from `result`/`restricted`
// slot swap, +0xcd on 78 from moved `result = shared`, +0x18f from missing post-call EBX zero). Body unchanged at 153.
// M3 lane 15 r251 (16 fast screens, the eleven peers above MATCH unless noted; control 153 at 661/658 B; body
// unchanged): on the retail-shaped base (220 at 669 B) a forced-ranking search finds one forced decision, a cut of
// the bitmap's live range ahead of the block loop, worth 65 (first difference +0xc5); costs and priorities alone
// give nothing under 219. The reading: in the pass that hands out ESI the bitmap ranks 9 against the result's 1, so
// the bitmap takes ESI, the result is split into memory, and the zero constant after the load call (nine uses) is
// never given a register; an equal rank would go to the result (the later candidate). Each further candidate
// referenced in the loop's found block adds 4 to the result, and a swing of 8 is needed. Diagnostic only, NOT kept
// (a store that changes behaviour, a found block would cancel a failed load's flag): `failed = false` in the found
// arm 83 (660 B, +0xc5; result in ESI, bitmap in EBP up to the loop, zero in EBX), leaving the EAX/ECX order of the
// two throttle globals, the priority built in EBX, the time value in EBX inside the loop and one index mask for
// retail's two. Same-behaviour forms on that base, all 220 with the same code: `waited = false` in the found arm,
// `failed = false` ahead of the loop, `wait = false` in the loaded arm, `else wait = wait`, the loop assigning
// `loaded` with no candidate local, `loaded != NULL` and `unscaled == false` tests, the 0x200 exit as a block
// setting `result` first, `if (!result && wait)`, and a true single exit (the 0x200 arm sets `result`, everything
// else in the else arm, one return). In `0x12c990`'s else arm a plain read of the resident count 220, with a block
// pointer local as well 220 (`0x12c990` still MATCH). `0x12c960` reading its own parameter through its address 220
// (breaks `0x12c960` to 10 and `0x12ccf0` to 13, NOT kept). Diagnostics that drop statements, NOT kept: no type
// switch 198 (653 B, `0x12c450` 12), no touch statement 277 (584 B, `0x12c990` 48).
// M3 lane 15 r252 (fast screens; 0x12c990, 0x12c960, 0x12c820, 0x12d400, 0x12ccf0, 0x12cc10, 0x12c450, 0x12cb10,
// 0x12ccb0 and 0x12d5a0 MATCH every run; control 153 at 661 / 658 B; body unchanged at 153). Retail's listing
// read first and the body written again from it: the wait clear as
// `else if (result && !(bitmap->flags & 0x80)) wait = false;`, the three-level scan asking 0x12c990 with
// priority 2 and false flags and assigning a found candidate to the result with `wait = false`, a still waiting
// and still empty result taking the default texture by type and setting `failed = true`, one `if (failed)` test
// at the end: 191 (664 B, first difference +0xe, the frame home of `wait`). Its rows are retail's apart from the
// registers: the bitmap in ESI where retail has EBP, the result in memory where retail has ESI, no zero
// register, one index mask. Main 153, the rewrite's best 191 (209 with a self-returning default arm). On the
// rewrite, all NOT kept (none below 153): the default texture chosen by a small inline function of the bitmap
// 191 (same code); the shared-texture lookup 0x12c960 setting its result ahead of the build call 220 (669 B,
// 0x12c960 still MATCH: the lookup's rows are then retail's instruction for instruction with ESI and EBP
// exchanged); on that, the scan counting with `level` 220, the found arm's two stores in the other order 220,
// the scan assigning `loaded` with no candidate local 220, `waited` started false 220, `if (!result && wait)`
// 220, the else arm testing `!(flags & 4)` again 217 (664 B), the default arm storing g_4e647a and returning
// itself 209 (651 B), the scan asking with priority 0 220; the same register choice in all eight. Register
// ranking read on the rewrite: the colourer handles the whole-function candidates in later passes than the short
// ones; in the pass that hands out ESI the bitmap has priority 9 and the whole-range result 1 (a tie would go to
// the result, the later candidate), so the bitmap is coloured first, only ESI is free over its whole range (EBP
// is taken inside the scan loop by the hoisted cache pointer) and the result is left in memory. In retail the
// result takes ESI first; the bitmap then finds no register over its whole range and is cut ahead of the loop
// (EBP up to it, its parameter home after it), and the zero left after the load call gets EBX. The result's 1 is
// +14 (start), +8 (lookup), +4, +8 (found-result return), +4 (loaded), +20 (found arm in the loop), +4, +2 +2 +2
// (default arms), +9 (return) less 76 for the blocks it only lives through; the bitmap's 9 includes +9 for its
// one read behind the loop. Every candidate is charged 1 on ESI while the build call's ESI argument still waits
// for its register, which is where the short result candidates lose ESI. Cause of main's first differing row
// (+0x16, the bitmap loaded into ESI): the order in which the colourer takes the bitmap and the result,
// priority 9 against 1, a difference of 8 that none of the eleven forms moved. The forms that are retail's
// statement for statement score above main because main's `wait &=` spelling and its self-returning default arm,
// neither of them retail's, line more rows up.
// M3 lane GB r206 (44 compiled untried fast trials across 3 batches with all 27 matched peers in this file checked
// every run, 0 caveats; control 153 at 661/658 B, +0x16, Al=161, Mk=87; body unchanged): targeted the post-0x12c990
// zero in EBX and the two 16-bit masks on both main (153) and the diagnostic loop-isolated base (78, 658/658 B, +0xcd,
// Al=97, Mk=37; NOT kept: moved result store and pre-build getter). Two-lookup / getter forms (all 27 peers MATCH
// unless noted): non-inline static texture_cache_entry_get alone, paired with a non-inline 4-site block-touch helper,
// or paired with a non-inline 4-site block-lookup helper all tie 153 / 78 (still 1xAND, time in EBX, no zero in EBX);
// cross-file allocator block-touch and block-lookup members tie 153 / 78 (breaking 0x12c770 and 0x12d520); a template
// pool-element getter is not inlined (188 / 221, breaking 11 peers); a shared bitmap-level touch-and-get helper across
// 0x12cc10 and 0x12c990 scores 147 (664 B) / 133 (660 B, still 1xAND, breaking 0x12cc10 and 0x12c990); a local 4-byte
// index view struct, a NONE-guarded touch helper, reading local_4 before the NONE test cleanly, blocks/block locals,
// dword local_4, and modulo 0x10000u all tie 153 / 78 (1xAND). Diagnostic proof: splitting 0x12c990's else branch into
// local_4 before the NONE test for texture_cache_entry_get with a direct or by-reference block_indices read for the
// touch produces two 0xffff masks inside standalone 0x12c990 too (breaking 0x12c990 36 at 383/375 B and pushing it past
// the inline cap in 0x12ce00 even when marked inline, 298 at 572 B, breaking 0x12c450), confirming retail's 0x12c990
// did not carry two Pass-A-distinct masks on its own. Post-call / loop / switch forms: outer null-initialised
// candidate, null-initialised loaded, nested wait and null-result ifs, case 1 ahead of case 0, function-scope loop
// counter, i != 3, and while (i < 3) all tie 153 / 78 (same code); cross-file default-texture helper on main ties 153
// (169 with failed = true); late priority flag bools 179 (664 B); if (wait) wait assignment 204 (666 B); clean
// from-scratch retail-style single-exit rewrite (untouched 0x12c960/0x12c990) 191 (664/658 B, +0xe). Main score 153
// (kept), clean rewrite best 191 (diagnostic loop base 78; first diff +0x16 on main / +0xe on rewrite from uncoloured
// result and bitmap in ESI, and +0x18f from missing post-call EBX zero and folded 0xffff mask). Body unchanged at 153.
// @retail 0x12ce00
D3DTexture *function_12ce00(s_bitmap_data *bitmap, dword flags, real bias)
{
    bool wait = (flags & 1) != 0;
    bool request = (flags & 2) != 0;
    bool unscaled = (flags & 4) != 0;
    D3DTexture *result = NULL;
    real scale = bias;
    if (g_468841)
    {
        scale = (real)bitmap->level_bias * 0.01f;
        scale += bias;
        scale += g_4e647c;
    }
    bool restricted = false;
    bool failed = false;
    if (g_46883d)
        scale = 0.0f;
    if (g_46883c)
        scale = 1.0f;
    if (!(bitmap->flags & 0x200))
        return bitmap->texture;

    if (!unscaled)
    {
        result = texture_cache_bitmap_get_shared_texture(bitmap);
        if (g_4e6470 > 0 && (g_4e6474 == 0 ||
            (g_4e6474 == 1 && bitmap->cache_format == 3)))
        {
            restricted = true;
            wait = g_4e6470 == 1;
        }
        else
            wait &= !result || (bitmap->flags & 0x80) != 0;
    }
    if (((g_4e647b && texture_cache_format_scalable(bitmap->cache_format)) ||
        bias >= bitmap->minimum_scale) && result)
        return result;

    long level = unscaled ? 0 : texture_cache_bitmap_level(bitmap, scale);
    long priority = 2;
    if (restricted)
        priority = 2;
    else if (wait)
        priority = 7;
    else if (flags & 8)
        priority = 5;
    else if (flags & 16)
        priority = 1;
    bool waited;
    D3DTexture *loaded = function_12c990(bitmap, level, request, wait,
        restricted, priority, &waited, &failed);
    if (loaded)
        result = loaded;
    else if (!unscaled)
    {
        for (long i = 0; i < 3; i++)
        {
            D3DTexture *candidate = function_12c990(bitmap, i, false, false, false, 0, &waited, &failed);
            if (candidate)
            {
                result = candidate;
                wait = false;
            }
        }
        if (wait && !result)
        {
            switch (bitmap->type)
            {
            case 0:
                result = (D3DTexture *)g_485ae4;
                break;
            case 1:
                result = (D3DTexture *)g_485ae8;
                break;
            default:
                result = (D3DTexture *)g_485aec;
                break;
            }
            g_4e647a = true;
            return result;
        }
    }
    if (failed)
        g_4e647a = true;
    return result;
}
