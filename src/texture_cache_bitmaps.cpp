// @flags /O2 /arch:SSE /Gr
/* TEXTURE_CACHE_BITMAPS.CPP: the texture cache: a data array of entries (one per
   bitmap level in memory) whose memory is a block of the physical memory
   allocator g_texture_cache_physical_memory, a data array of predicted bitmaps waiting to be loaded,
   and the cache's scale, raised and lowered with how full it is. Its memory
   is set up in geometry_cache_memory.cpp's neighbour 0x12c1e0. */

#include "base_definitions.h"
#include "data_array.h"
#include "data_slot_walk.h"
#include "globals.h"
#include "physical_memory.h"
#include "physical_memory_stages.h"
#include "map_tags_and_load_progress.h"
#include "async.h"
#include <xtl.h>
#include <string.h>
#include "texture_cache_allocation_retry.h"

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
	long level_sizes[3];
	long level_addresses[4];
	D3DTexture *texture;
	long base_address;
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
	long last_valid_frame;
};

/* an entry of the texture cache (0x28 bytes) */
struct s_texture_cache_entry
{
	byte unknown00[2];
	byte flags;
	bool resident;
	long pending;
	byte read_priority[4];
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

s_record_pool *g_texture_cache_entries;
s_record_pool *g_texture_cache_requests;
s_texture_cache_lock *g_texture_cache_first_lock;
long g_texture_cache_shared_data;
dword g_bitmap_pages_address;
s_physical_object *g_texture_cache_physical_memory;
bool g_texture_cache_map_is_closing;
bool g_texture_cache_load_failed;
real g_texture_cache_level_bias;
dword g_texture_cache_next_bias_time;
long g_texture_cache_frame_load_count;
long g_texture_cache_frame_index;
dword g_texture_cache_requests_full_time;
bool g_texture_cache_dynamic_scale_enabled = true;

long async_count_pending_tasks(void);
void __stdcall texture_cache_block_delete(long datum_index);
byte __stdcall texture_cache_entry_state(long datum_index);
bool __stdcall texture_cache_entry_busy(long datum_index);

static inline s_texture_cache_entry *texture_cache_entry_get(long datum_index)
{
	return (s_texture_cache_entry *)g_texture_cache_entries->data + (datum_index & 0xffff);
}

// @retail 0x12c0d0
void texture_cache_initialize(void)
{
	g_texture_cache_entries = data_new_inlined("xbox texture", 0x200, sizeof(s_texture_cache_entry), 0, g_memory_virtual_allocator);
	g_texture_cache_requests = data_new_inlined("xbox predicted texture", 0xc8, sizeof(s_texture_cache_request), 0, g_memory_virtual_allocator);
	g_texture_cache_physical_memory = physical_memory_new("xbox texture cache", 0, 0xc, 0x200, texture_cache_block_delete, texture_cache_entry_busy, texture_cache_entry_state, g_memory_virtual_allocator);
	g_texture_cache_physical_memory->state = 2;
}

// @retail 0x12c190
void texture_cache_dispose(void)
{
	if (g_texture_cache_entries)
	{
		data_dispose(g_texture_cache_entries);
		g_texture_cache_entries = NULL;
	}
	if (g_texture_cache_physical_memory)
	{
		g_texture_cache_physical_memory->allocator->deallocate(g_texture_cache_physical_memory);
		g_texture_cache_physical_memory = NULL;
	}
}

// @retail 0x12c1e0
void texture_cache_initialize_for_new_map(void)
{
	long available = physical_memory_available();
	long pages = available / 4096;

	g_bitmap_pages_address = (dword)physical_memory_malloc_fixed(pages * 4096, PAGE_READWRITE | PAGE_WRITECOMBINE);
	g_texture_cache_physical_memory->set_page_count(pages);
	g_texture_cache_entries->valid = true;
	record_pool_release_all(g_texture_cache_entries);
	g_texture_cache_requests->valid = true;
	record_pool_release_all(g_texture_cache_requests);
}

/* raises the cache's scale while it is nearly full, lowers it while it is not */
// @retail 0x12c2e0
void texture_cache_update_scale(void)
{
	real usage = 0.0f;
	long page_count = g_texture_cache_physical_memory->page_count;

	if (page_count > 0)
	{
		usage = (real)physical_memory_used_pages(g_texture_cache_physical_memory, 5) / (real)page_count;
	}
	g_texture_cache_physical_memory->state = 2;
	if (g_texture_cache_dynamic_scale_enabled && page_count > 0)
	{
		if (usage >= 0.95f || g_texture_cache_load_failed)
		{
			g_texture_cache_level_bias += 0.05f;
		}
		else if (usage >= 0.85f)
		{
			g_texture_cache_level_bias += 0.02f;
		}
		else if (usage <= 0.5f)
		{
			g_texture_cache_level_bias -= 0.05f;
		}
		else if (usage <= 0.6f)
		{
			g_texture_cache_level_bias -= 0.02f;
		}
		else if (usage <= 0.7f)
		{
			g_texture_cache_level_bias -= 0.01f;
		}
		if (g_texture_cache_level_bias < 0.0f)
		{
			g_texture_cache_level_bias = 0.0f;
		}
		else if (g_texture_cache_level_bias > 2.0f)
		{
			g_texture_cache_level_bias = 2.0f;
		}
	}
	else
	{
		g_texture_cache_level_bias = 0.0f;
	}
	g_texture_cache_load_failed = false;
}

static inline bool texture_cache_lock_exists(s_texture_cache_lock *lock)
{
	s_texture_cache_lock *other;

	for (other = g_texture_cache_first_lock; other; other = other->next)
	{
		if (other == lock)
		{
			return true;
		}
	}
	return false;
}

static inline bool texture_cache_lock_is_listed(s_texture_cache_lock *lock)
{
	s_texture_cache_lock *other = g_texture_cache_first_lock;

	if (g_texture_cache_first_lock)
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
	s_texture_cache_lock *lock = g_texture_cache_first_lock;

	if (g_texture_cache_first_lock)
	{
		do
		{
			if (lock->update)
			{
				lock->update(lock->address, lock->user_data);
			}
			if (!texture_cache_lock_is_listed(lock))
			{
				lock = g_texture_cache_first_lock;
			}
			else
			{
				lock = lock->next;
			}
		} while (lock);
	}
}

// Clears the texture each cached bitmap remembers for the frame and restarts the frame count.
// @retail 0x12c530
void texture_cache_forget_recent_textures(void)
{
	if (g_texture_cache_entries->valid)
	{
		s_record_pool_iterator iterator;
		s_texture_cache_entry *entry;

		iterator.data = g_texture_cache_entries;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while ((entry = (s_texture_cache_entry *)slot_walk_advance(&iterator)) != NULL)
		{
			if (entry->bitmap)
			{
				entry->bitmap->base_address = 0;
				entry->bitmap->texture = NULL;
				entry->bitmap->last_valid_frame = 0;
			}
		}
	}
	g_texture_cache_frame_index = 4;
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
	if ((entry->flags & 2) && !g_texture_cache_map_is_closing)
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
			async_globals.tasks_added = async_count_pending_tasks();
			if (entry->resident)
			{
				D3DResource_BlockUntilNotBusy(&entry->resource);
			}
		}
		entry->bitmap->block_indices[entry->pending] = NONE;
		entry->bitmap->level_addresses[entry->pending] = 0;
		if (entry->pending == 0)
		{
			entry->bitmap->base_address = 0;
			entry->bitmap->texture = NULL;
			entry->bitmap->last_valid_frame = 0;
		}
	}
	record_pool_release(g_texture_cache_entries, datum_index);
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

	if (g_texture_cache_requests->valid)
	{
		if (bitmap->block_indices[0] != NONE)
		{
			s_texture_cache_entry *entry = texture_cache_entry_get(bitmap->block_indices[0]);

			((s_physical_block *)g_texture_cache_physical_memory->blocks->data)[bitmap->block_indices[0] & 0xffff].time = g_texture_cache_physical_memory->time;
			if (entry->resident)
			{
				result = true;
			}
		}
		else if (!(bitmap->flags & 0x400))
		{
			long request_index = record_pool_allocate(g_texture_cache_requests);

			if (request_index != NONE)
			{
				((s_texture_cache_request *)g_texture_cache_requests->data)[request_index & 0xffff].bitmap = bitmap;
				bitmap->flags |= 0x400;
			}
			else if (GetTickCount() > g_texture_cache_requests_full_time)
			{
				g_texture_cache_requests_full_time = GetTickCount() + 30000;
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
			iterator.data = g_texture_cache_requests;
			while ((request = (s_texture_cache_request *)data_iterator_next_calling(&iterator)) != NULL)
			{
				if (request->bitmap == bitmap)
				{
					record_pool_release(g_texture_cache_requests, iterator.datum_index);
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
				g_texture_cache_physical_memory->block_delete(*block_index);
				*block_index = NONE;
			}
			block_index[6] = 0;
			block_index++;
		}
		while (--count);
		bitmap->flags &= ~0x600;
		bitmap->base_address = 0;
	}
}

/* lends out size bytes of the cache's memory, page aligned, or NULL */
// @retail 0x12d2f0
long __stdcall texture_cache_borrow_memory(long size, long user_data, long update, long release)
{
	long result = 0;
	long block_index = physical_memory_allocator_reserve(g_texture_cache_physical_memory, size + 0x2023, 1);

	if (block_index != NONE)
	{
		byte *address = (byte *)((((((s_physical_block *)g_texture_cache_physical_memory->blocks->data)[block_index & 0xffff].offset << g_texture_cache_physical_memory->page_shift) + g_bitmap_pages_address + 0x1023)) & 0xfffff000);
		s_texture_cache_lock *lock = (s_texture_cache_lock *)address - 1;
		s_texture_cache_entry *entry = texture_cache_entry_get(datum_new_at_index_with_salt(g_texture_cache_entries, block_index));

		lock->signature = (dword)address ^ 0x2281972;
		lock->block_index = block_index;
		lock->address = address;
		lock->size = size;
		lock->update = (texture_cache_lock_proc)update;
		lock->release = (texture_cache_lock_proc)release;
		lock->user_data = user_data;
		lock->previous = NULL;
		lock->next = g_texture_cache_first_lock;
		if (g_texture_cache_first_lock)
		{
			g_texture_cache_first_lock->previous = lock;
		}
		g_texture_cache_first_lock = lock;
		XPhysicalProtect(lock->address, lock->size, PAGE_READWRITE);
		memset(&entry->flags, 0, sizeof(s_texture_cache_entry) - 2);
		entry->flags |= 1;
		result = (long)address;
	}
	return result;
}

double timing_ticks_to_seconds(__int64 ticks);

/* texture_cache_update_frame (xbox_texture_cache_update.cpp): the cache's per-frame update */
void texture_cache_update_frame(void);

/* takes back every lent block, waits for the GPU, and forgets the predicted
   bitmaps */
// @retail 0x12d0a0
void texture_cache_empty_everything(void)
{
	while (g_texture_cache_first_lock)
	{
		g_texture_cache_first_lock->release(g_texture_cache_first_lock->address, g_texture_cache_first_lock->user_data);
	}
	D3DDevice_KickPushBuffer();
	D3DDevice_IsBusy();
	physical_memory_flush(g_texture_cache_physical_memory);
	if (g_texture_cache_requests->valid)
	{
		s_record_pool *data = g_texture_cache_requests;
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
	g_texture_cache_map_is_closing = true;
	texture_cache_empty_everything();
	g_texture_cache_entries->valid = false;
	g_texture_cache_requests->valid = false;
	if (g_texture_cache_shared_data)
	{
		g_texture_cache_shared_data = 0;
	}
	g_texture_cache_physical_memory->set_page_count(0);
	g_bitmap_pages_address = 0;
}

/* an iteration over the tags of one group (map_tags_and_load_progress.cpp) */
struct s_tag_iterator
{
	long unknown00;
	long unknown04;
	long datum_index;
	long next_index;
	long group_tag;
};

long cache_list_find_next(s_tag_iterator *iterator);
long cache_file_queue_location_read(dword location, long size, void *buffer, dword *bytes_read, bool *done, long category, long priority);

/* where the cache file keeps the bitmaps' shared pixel data, and its size */
bool g_texture_cache_shared_data_loaded;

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
	while ((tag_index = cache_list_find_next(&iterator)) != NONE)
	{
		s_bitmap_group_view *bitmap = (s_bitmap_group_view *)g_tag_instances[tag_index & 0xffff].bytes;

		for (short i = 0; i < bitmap->bitmap_count; i++)
		{
		}
	}
	if (cache_file_globals.header.map_fields.shared_pixel_data_offset && cache_file_globals.header.map_fields.shared_pixel_data_size)
	{
		long size = cache_file_globals.header.map_fields.shared_pixel_data_size;
		long aligned_size = (size + 0xfff) & 0xfffff000;
		long read_size = size;
		void *memory;
		bool volatile done;

		if (size & 0x1ff)
		{
			read_size = (size | 0x1ff) + 1;
		}
		memory = physical_memory_malloc_fixed(aligned_size, PAGE_READWRITE | PAGE_WRITECOMBINE);
		g_texture_cache_shared_data = (long)memory;
		g_texture_cache_shared_data_loaded = true;
		cache_file_queue_location_read(cache_file_globals.header.map_fields.shared_pixel_data_offset, read_size, memory, NULL, (bool *)&done, 3, 7);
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
		g_texture_cache_shared_data_loaded = false;
	}
}

extern long g_texture_hardware_format_table[2][24];
short bitmap_get_mipmap_count(short width, short height, short depth, short format, bool linear, short maximum_levels);
long log2_floor(dword value);

/* builds a bitmap's hardware texture header over its description, pointing
   into the shared pixel data; the logarithms come from log2_floor, which
   copies its argument into a local before the loop */
// @retail 0x12c820
void texture_cache_bitmap_build_texture(s_bitmap_data *bitmap)
{
	D3DTexture *texture = (D3DTexture *)&bitmap->hardware_common;
	dword data = bitmap->hardware_data + g_texture_cache_shared_data;
	short format = bitmap->format;
	long hardware_format = g_texture_hardware_format_table[0][format];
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

	if (g_texture_cache_shared_data_loaded)
	{
		D3DTexture *texture = (D3DTexture *)&bitmap->hardware_common;

		if (texture->Common || bitmap->hardware_lock > 0)
		{
			result = texture;
			if ((long)texture->Common <= 0)
			{
				texture_cache_bitmap_build_texture(bitmap);
			}
		}
	}
	return result;
}

bool g_texture_cache_shared_data_preferred;

/* the texture to draw a bitmap with at a scale: its own when it is not
   cached, the shared one for scalable formats, else the cached level the
   scale (raised by the cache's own bias) asks for when it is resident; a
   texture remembered for this frame or the next wins */
// @retail 0x12ccf0
D3DTexture *texture_cache_bitmap_get_texture(s_bitmap_data *bitmap, dword flags, real bias)
{
	D3DTexture *result = NULL;
	real scale = bias;
	bool unscaled;
	long level;

	if (g_texture_cache_dynamic_scale_enabled)
	{
		scale = (real)bitmap->level_bias * 0.01f;
		scale += bias;
		scale += g_texture_cache_level_bias;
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
	else if (g_texture_cache_shared_data_preferred && texture_cache_format_scalable(bitmap->cache_format))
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

			((s_physical_block *)g_texture_cache_physical_memory->blocks->data)[bitmap->block_indices[level] & 0xffff].time = g_texture_cache_physical_memory->time;
			if (entry->resident)
			{
				result = (D3DTexture *)&entry->resource;
				if (!level)
				{
					bitmap->last_valid_frame = g_texture_cache_frame_index + 2;
					bitmap->texture = result;
				}
			}
		}
	}
	if (bitmap->last_valid_frame >= g_texture_cache_frame_index && bitmap->texture)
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
			long size = bitmap->level_sizes[i];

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

/* texture_cache_borrow_memory, pumping the cache until a block is free: not at all
   (type 0), or for up to 30 pumps and 0.1 seconds (type 1) or 90 pumps and
   one second (type 2) */
// @retail 0x12d400
long texture_cache_borrow_memory_with_timeout(long type, long size, long user_data, long update, long release)
{
	__int64 start = timing_read_timestamp_counter();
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

	if (size > 0 && g_texture_cache_physical_memory->page_count > 0)
	{
		pumps = 0;
		do
		{
			result = texture_cache_borrow_memory(size, user_data, update, release);
			if (result == 0)
			{
				if (pumps < maximum_pumps)
				{
					pumps++;
					texture_cache_update_frame();
				}
				else
				{
					__int64 elapsed = timing_read_timestamp_counter() - start;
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

/* takes back memory lent out by texture_cache_borrow_memory */
// @retail 0x12d520
void texture_cache_take_back_block(long address)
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
		g_texture_cache_first_lock = next;
	}
	g_texture_cache_physical_memory->block_delete(lock->block_index);
}

struct s_bitmap_element;
long bitmap_get_row_size(s_bitmap_element const *bitmap, short mipmap_index);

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

// Builds the hardware texture of a bitmap level from its format and size and the address of its pixels.
// @retail 0x12d6d0
void __stdcall texture_cache_level_build_texture(s_bitmap_texture_view const *bitmap, long level, D3DTexture *texture)
{
	texture->Data = 0;
	texture->Lock = 0;
	texture->Common = 0x40001;
	if (bitmap->flags & 0x10)
	{
		long format = g_texture_hardware_format_table[1][bitmap->format];
		if ((bitmap->flags & 0x20) && (bitmap->format == 10 || bitmap->format == 11))
			format = 0x36;
		texture->Format = (format << 8) | 0x10029;
		long pitch = bitmap_get_row_size((s_bitmap_element const *)bitmap, 0);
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
		long format = g_texture_hardware_format_table[0][bitmap->format];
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

// Makes room for a level of a bitmap and starts reading it; false when there is no room.
// @retail 0x12d5a0
bool texture_cache_level_begin_load(s_bitmap_data *arg_0, long arg_1, bool arg_2, bool arg_3, long arg_4)
{
	bool local_5 = arg_2 || arg_3;
	long local_6 = arg_0->level_sizes[arg_1];
	long local_0 = physical_memory_allocator_reserve(g_texture_cache_physical_memory, local_6, local_5 ? 2 : 5);
	if (arg_2 && !arg_3)
		arg_4 = 7;
	if (local_0 != NONE)
	{
		long local_1 = (((s_physical_block *)g_texture_cache_physical_memory->blocks->data)[local_0 & 0xffff].offset << g_texture_cache_physical_memory->page_shift) + g_bitmap_pages_address;
		datum_new_at_index_with_salt(g_texture_cache_entries, local_0);
		s_texture_cache_entry *local_2 = texture_cache_entry_get(local_0);
		local_2->resident = false;
		*(word *)&local_2->flags &= ~1; /* retail clears the bit with a word-wide and */
		local_2->pending = arg_1;
		local_2->bitmap = arg_0;
		memset(&local_2->resource, 0, sizeof(D3DTexture));
		arg_0->block_indices[arg_1] = local_0;
		arg_0->level_addresses[arg_1] = local_1;
		if (!arg_1)
			arg_0->base_address = local_1;
		texture_cache_level_build_texture((s_bitmap_texture_view *)arg_0, arg_1, (D3DTexture *)&local_2->resource);
		long local_3 = arg_0->level_sizes[arg_1];
		if (local_3 & 0x1ff)
			local_3 = (local_3 | 0x1ff) + 1;
		long local_7 = arg_0->data_offsets[arg_1];
		volatile long local_4 = arg_0->level_addresses[3];
		local_2->hardware_format = cache_file_queue_location_read(local_7, local_3, (void *)local_1, NULL, &local_2->resident, 3, arg_4);
		*(long *)local_2->read_priority = arg_4;
		g_texture_cache_frame_load_count++;
		return true;
	}
	return false;
}

bool async_task_set_priority(long arg_0, long arg_1);
void sound_system_update_while_waiting(void);

// Returns the texture of a bitmap level if it is loaded, starting or awaiting its read as asked.
// @retail 0x12c990
D3DTexture *texture_cache_level_fetch_texture(s_bitmap_data *arg_0, long arg_1, bool arg_2, bool arg_3, bool arg_4, long arg_5, bool *arg_6, bool *arg_7)
{
	D3DTexture *local_0 = NULL;
	bool local_1 = async_globals.tasks_added > 25 || g_texture_cache_frame_load_count >= 10;
	if (arg_2 && (arg_3 || arg_5 > 2 || !local_1))
	{
		if (arg_0->data_offsets[arg_1] != NONE && arg_0->level_sizes[arg_1] && (!arg_1 || arg_0->level_sizes[arg_1] > 0x400))
		{
			if (arg_0->block_indices[arg_1] == NONE)
			{
				if (!texture_cache_level_begin_load(arg_0, arg_1, arg_3, arg_4, arg_5))
					*arg_7 = true;
			}
			if (arg_0->block_indices[arg_1] != NONE)
			{
				s_texture_cache_entry *local_3 = texture_cache_entry_get(arg_0->block_indices[arg_1]);
				((s_physical_block *)g_texture_cache_physical_memory->blocks->data)[arg_0->block_indices[arg_1] & 0xffff].time = g_texture_cache_physical_memory->time;
				if (!local_3->resident)
				{
					if (arg_3)
					{
						*arg_6 = true;
						async_task_set_priority(local_3->hardware_format, 7);
						async_wait_until_done(&local_3->resident, true);
					}
					else if (arg_5 > *(long *)local_3->read_priority)
					{
						*(long *)local_3->read_priority = arg_5;
						async_task_set_priority(local_3->hardware_format, arg_5);
					}
				}
				if (local_3->resident)
					local_0 = (D3DTexture *)&local_3->resource;
			}
		}
	}
	else if (arg_0->block_indices[arg_1] != NONE)
	{
		long local_4 = arg_0->block_indices[arg_1];
		s_texture_cache_entry *local_5 = texture_cache_entry_get(local_4);
		((s_physical_block *)g_texture_cache_physical_memory->blocks->data)[local_4 & 0xffff].time = g_texture_cache_physical_memory->time;
		if (local_5->resident)
			local_0 = (D3DTexture *)&local_5->resource;
	}
	return local_0;
}

// Loads every level of a bitmap at once and keeps them in the cache; false if one found no room.
// @retail 0x12cb80
bool texture_cache_bitmap_load_and_pin(s_bitmap_data *arg_0)
{
	bool local_0 = true;
	for (long local_1 = 0; local_1 < 3; local_1++)
	{
		if (arg_0->data_offsets[local_1] != NONE && arg_0->level_sizes[local_1] && (!local_1 || arg_0->level_sizes[local_1] > 0x400))
		{
			bool local_2;
			bool local_3;
			texture_cache_level_fetch_texture(arg_0, local_1, true, true, false, 7, &local_2, &local_3);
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
D3DTexture *texture_cache_bitmap_fetch_texture(s_bitmap_data *arg_0, dword arg_1, real arg_2);

// Starts loading up to five predicted bitmaps while few reads are waiting.
// @retail 0x12c450
void texture_cache_load_predicted_bitmaps(void)
{
	if (g_texture_cache_requests->valid && async_globals.tasks_added <= 25)
	{
		long local_0 = 0;
		struct { s_texture_cache_request *request; s_record_pool_iterator iterator; } local_1;
		local_1.iterator.data = g_texture_cache_requests;
		local_1.iterator.index = NONE;
		local_1.iterator.datum_index = NONE;
		while ((local_1.request = (s_texture_cache_request *)data_iterator_next_calling(&local_1.iterator)) != NULL && local_0 < 5)
		{
			s_bitmap_data *local_3 = local_1.request->bitmap;
			if (local_3->last_valid_frame <= g_texture_cache_frame_index || !local_3->texture)
			{
				_mm_prefetch((char const *)&local_3->flags, _MM_HINT_T0);
				_mm_prefetch((char const *)&local_3->block_indices[0], _MM_HINT_T0);
				_mm_prefetch((char const *)&local_3->block_indices[1], _MM_HINT_T0);
				_mm_prefetch((char const *)&local_3->block_indices[2], _MM_HINT_T0);
				_mm_prefetch((char const *)local_3->texture, _MM_HINT_T0);
				if (!texture_cache_bitmap_get_texture(local_3, 2, 0.0f))
					texture_cache_bitmap_fetch_texture(local_3, 2, 0.0f);
			}
			local_1.request->bitmap->flags &= ~0x400;
			record_pool_release(g_texture_cache_requests, local_1.iterator.datum_index);
			local_0++;
		}
	}
}


bool g_texture_cache_half_detail_forced;
bool g_texture_cache_full_detail_forced;
extern long g_texture_cache_wait_frame_count, g_texture_cache_wait_mode;
extern D3DResource *g_placeholder_flat_texture, *g_placeholder_volume_texture, *g_placeholder_cube_texture;

/* the entry of a datum index that may be NONE; the scan in texture_cache_bitmap_fetch_texture has tested the
   index, so the test leaves no code there and is there for the match (retail masks
   the index twice, once for the entry and once for the block) */
static inline s_texture_cache_entry *texture_cache_entry_try_get(long datum_index)
{
	return datum_index == NONE ? NULL : texture_cache_entry_get(datum_index);
}

/* likewise the block of the cache's memory; retail keeps the block's address in a
   register (0x12cff6) ahead of the time it stores there. The test leaves no code */
static inline s_physical_block *texture_cache_block_try_get(s_physical_object *memory, long datum_index)
{
	s_physical_block *block = NULL;

	if (datum_index != NONE)
	{
		block = (s_physical_block *)memory->blocks->data + (datum_index & 0xffff);
	}
	return block;
}

// Returns the best texture at hand for a bitmap at a scale and loads the level wanted, or a default.
// @retail 0x12ce00
D3DTexture *texture_cache_bitmap_fetch_texture(s_bitmap_data *bitmap, dword flags, real bias)
{
    bool wait = (flags & 1) != 0;
    bool request = (flags & 2) != 0;
    bool unscaled = (flags & 4) != 0;
    D3DTexture *result = NULL;
    real scale = bias;
    if (g_texture_cache_dynamic_scale_enabled)
    {
        scale = (real)bitmap->level_bias * 0.01f;
        scale += bias;
        scale += g_texture_cache_level_bias;
    }
    bool restricted = false;
    bool failed = false;
    if (g_texture_cache_full_detail_forced)
        scale = 0.0f;
    if (g_texture_cache_half_detail_forced)
        scale = 1.0f;
    if (!(bitmap->flags & 0x200))
        return bitmap->texture;

    if (!unscaled)
    {
        result = texture_cache_bitmap_get_shared_texture(bitmap);
        if (g_texture_cache_wait_frame_count > 0)
        {
            long mode = g_texture_cache_wait_mode;
            if (mode == 0 || (mode == 1 && bitmap->cache_format == 3))
            {
                restricted = true;
                wait = g_texture_cache_wait_frame_count == 1;
            }
            else if (result && !(bitmap->flags & 0x80))
                wait = false;
        }
        else if (result && !(bitmap->flags & 0x80))
            wait = false;
    }
    if (((g_texture_cache_shared_data_preferred && texture_cache_format_scalable(bitmap->cache_format)) ||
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
    D3DTexture *loaded = texture_cache_level_fetch_texture(bitmap, level, request, wait,
        restricted, priority, &waited, &failed);
    if (loaded)
        result = loaded;
    else if (!unscaled)
    {
        long const *indices = bitmap->block_indices;
        long count = 3;
        do
        {
            long index = *indices;
            if (index != NONE)
            {
                s_texture_cache_entry *entry = texture_cache_entry_try_get(*indices);
                texture_cache_block_try_get(g_texture_cache_physical_memory, index)->time = g_texture_cache_physical_memory->time;
                D3DTexture *candidate = NULL;
                if (entry->resident)
                    candidate = (D3DTexture *)&entry->resource;
                if (candidate)
                {
                    result = candidate;
                    wait = false;
                }
            }
            indices++;
        } while (--count);
        if (wait && !result)
        {
            D3DResource *texture;
            switch (bitmap->type)
            {
            case 0:
                texture = g_placeholder_flat_texture;
                break;
            case 1:
                texture = g_placeholder_volume_texture;
                break;
            default:
                texture = g_placeholder_cube_texture;
                break;
            }
            result = (D3DTexture *)texture;
            failed = true;
        }
    }
    if (failed)
        g_texture_cache_load_failed = true;
    return result;
}
