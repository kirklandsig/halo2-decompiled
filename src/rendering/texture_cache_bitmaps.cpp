// @flags /O2 /arch:SSE /Gr
/* The texture cache reads full, half and quarter-size bitmap levels separately from map files.
   Each level has the same index in g_texture_cache_physical_memory and g_texture_cache_entries.
   The cache also loads bitmaps ahead and lends memory. Shared pixels, small versions of the map's
   bitmaps, stay in memory and can replace even loaded levels when reduced sizes are allowed.
   Pinned levels stay until map close. A salt distinguishes successive uses of a pool slot.
   Start at texture_cache_bitmap_fetch_texture, at the end. It loads a level through
   texture_cache_level_begin_load. texture_cache_borrow_memory lends a block, and
   texture_cache_update_scale adjusts the bias toward smaller or larger levels as the memory fills or empties. */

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
#include <xmmintrin.h>
#include "layout_checks.h"
#include "texture_cache_allocation_retry.h"
#include "texture_cache_bitmaps.h"
#include "record_pool.h"
#include "timing_counters.h"
#include "xbox_texture_cache_update.h"
#include "cache_file_reads.h"
#include "texture_creation.h"
#include "bitmap_layout.h"
#include "bitset.h"
#include "bitmap_pixels.h"
#include "bitmap_sequences.h"
#include "tag_groups.h"
#include "bitmap_texture_fetch.h"
#include "render_targets.h"
#include "geometry_cache_blocks.h"

enum
{
	k_texture_cache_entry_limit = 0x200,
	k_texture_cache_request_limit = 200,
	k_texture_cache_page_bits = 12,
	k_texture_cache_page_size = 1 << k_texture_cache_page_bits,

	_bitmap_level_full = 0,
	_bitmap_level_half = 1,
	_bitmap_level_quarter = 2,
	k_reduced_level_size_cutoff = 0x400,  /* half and quarter sizes must exceed this many bytes */

	/* Awaited and raised-priority loads bypass the first two limits. The third counts requests handled. */
	// tasks_added counts pending tasks at the last recount plus all submissions since, even finished ones.
	k_texture_cache_tasks_added_limit = 25,
	k_loads_per_frame_limit = 10,
	k_predicted_requests_per_frame = 5,

	k_requests_full_interval = 30000,  /* in milliseconds */
	k_full_size_retention_frames = 2,
	k_texture_loan_protected_frames = 1,
	k_immediate_load_protected_frames = 2,
	k_texture_cache_recent_frames = 5,  /* also protected from ordinary loads */
	k_last_texture_wait_frame = 1,
	k_shared_texture_mipmap_count = 0
};

#define k_texture_cache_page_mask 0xfffff000
#define k_texture_loan_no_wait_seconds 0.0f

// Scales of 1 and 2 allow half and quarter size. Linear textures keep their dimensions.
#define k_full_size_scale 0.0f
#define k_half_size_scale 1.0f
#define k_quarter_size_scale 2.0f
#define k_bitmap_bias_unit 0.01f

// Cache usage and failed loads determine the bias step.
#define k_cache_nearly_full 0.95f
#define k_cache_high_usage 0.85f
#define k_cache_low_usage 0.7f
#define k_cache_light_usage 0.6f
#define k_cache_half_used 0.5f
#define k_large_bias_step 0.05f
#define k_medium_bias_step 0.02f
#define k_small_bias_step 0.01f

/* Read priorities within _async_category_textures. Higher numbers go first in the asynchronous queue. */
enum
{
	k_texture_read_priority_lowered = 1,
	k_texture_read_priority_usual = 2,
	k_texture_read_priority_raised = 5,
	k_texture_read_priority_awaited = 7,
};

// One image as the cache sees it: an s_bitmap_element with a texture pointer and a numeric base address.
// Movie frames (s_bink_bitmap) end before minimum_scale.
// Each cache level can have its own mipmaps, smaller copies for distant surfaces. The three block indices refer
// to independent reads, one for each possible starting size.
struct s_bitmap_data
{
	dword signature;
	short width;
	short height;
	char depth;
	byte more_flags;
	short type;
	short format;
	word flags;
	short registration_point[s_bitmap_element::k_registration_axis_count];
	short mipmap_count;
	byte level_bias; /* in hundredths of a level */
	byte cache_format; /* not the pixel format, see texture_cache_format_can_use_shared_pixels */
	byte unknown18[4];
	// Each location packs the map into the top two bits and the byte offset into the rest. NONE skips a level.
	long data_locations[s_bitmap_element::k_bitmap_level_count];
	long block_indices[s_bitmap_element::k_bitmap_level_count]; /* the entries of the levels in the cache, or NONE */
	long level_sizes[s_bitmap_element::k_bitmap_level_count];
	long level_addresses[s_bitmap_element::k_bitmap_level_count + 1]; /* the read of the extra slot is discarded */
	D3DTexture *texture; /* A cached full-size hit lasts through last_valid_frame unless cleared. */
	long base_address; /* of the full-size pixels, set before their read has finished */
	real minimum_scale; /* At or above this input bias, fetch prefers shared pixels if reduced sizes are allowed. */
	// The device header replaces the shared image description on first use.
	long hardware_common;
	dword hardware_data;
	long hardware_lock;
	union
	{
		dword hardware_format;
		struct
		{
			short shared_format;
			short shared_width;
		};
	};
	union
	{
		dword hardware_size;
		struct
		{
			short shared_height;
			short shared_depth;
		};
	};
	long last_valid_frame;
};
CHECK_SIZE(s_bitmap_data, sizeof(s_bitmap_element));
CHECK_OFFSET(s_bitmap_data, block_indices, 0x28);
CHECK_OFFSET(s_bitmap_data, level_addresses, 0x40);
CHECK_OFFSET(s_bitmap_data, hardware_common, 0x5c);
CHECK_OFFSET(s_bitmap_data, last_valid_frame, 0x70);

// Unloading walks the block indices and clears the corresponding addresses
// through the same pointer, to match the original's code. The level sizes lie between the two arrays.
enum
{
	k_level_address_delta = (long)(offsetof(s_bitmap_data, level_addresses) -
		offsetof(s_bitmap_data, block_indices)) / (long)sizeof(long)
};

enum
{
	k_texture_entry_is_lent_flag = 1,  /* the block holds no cached bitmap level */
	k_texture_entry_is_pinned_flag = 2,  /* the level stays until the map closes */
};

/* The asynchronous worker sets resident when the read ends, even on a short read. The entry keeps
   read_task_index after the worker removes the task from the queue. */
struct s_texture_cache_entry
{
	short salt;
	byte flags; /* k_texture_entry_is_lent_flag and k_texture_entry_is_pinned_flag */
	bool resident;
	long level; /* _bitmap_level_full, _half or _quarter */
	/* The priority of the queued read. A wait raises only the task's own priority, since the read is over
	   before anything looks here again. */
	long read_priority;
	long read_task_index;
	s_bitmap_data *bitmap; /* NULL for a loan */
	D3DTexture resource;
};
CHECK_OFFSET(s_texture_cache_entry, resident, 0x03);
CHECK_OFFSET(s_texture_cache_entry, read_priority, 0x08);
CHECK_OFFSET(s_texture_cache_entry, resource, 0x14);
CHECK_SIZE(s_texture_cache_entry, 0x28);

// A prediction stays in this pool until the cache processes it, unloads the bitmap or empties.
struct s_texture_cache_request
{
	short salt;
	short unknown02;
	s_bitmap_data *bitmap;
};
CHECK_SIZE(s_texture_cache_request, 8);

typedef void (__stdcall *texture_cache_loan_proc)(void *address, long user_data);

/* A lent block's signature is its address combined with this number, and zero once it is back. Nothing checks it. */
#define k_texture_cache_loan_signature 0x2281972

/* A block of the cache's memory that is lent out. This header lies just below the memory it describes.
   Each cache update calls update if present. Retrying a loan can update the cache again in the same
   game frame. The cache calls release when it needs all its memory back. */
struct s_texture_cache_loan
{
	long block_index;
	dword signature;
	void *address;
	long size;
	long user_data;
	texture_cache_loan_proc update;
	texture_cache_loan_proc release;
	s_texture_cache_loan *previous;
	s_texture_cache_loan *next;
};
CHECK_SIZE(s_texture_cache_loan, 0x24);

s_record_pool *g_texture_cache_entries;
s_record_pool *g_texture_cache_requests;
// The list of the blocks that are lent out. The console checker looks it up by its linker name in config/globals.csv.
#define g_texture_cache_first_loan g_texture_cache_first_lock
s_texture_cache_loan *g_texture_cache_first_loan;
long g_texture_cache_shared_data; /* address of the map's shared pixels, or zero */
dword g_bitmap_pages_address; /* the first byte of the cache's pages */
s_page_cache_allocator *g_texture_cache_physical_memory;
bool g_texture_cache_map_is_closing;
bool g_texture_cache_load_failed;
real g_texture_cache_level_bias; /* added to the requested bias when dynamic scaling is on, 0 to 2 levels */
dword g_texture_cache_next_bias_time;
long g_texture_cache_frame_load_count;
long g_texture_cache_frame_index;
dword g_texture_cache_requests_full_time;
bool g_texture_cache_dynamic_scale_enabled = true;

void __stdcall texture_cache_block_delete(long datum_index);
byte __stdcall texture_cache_entry_state(long datum_index);
bool __stdcall texture_cache_entry_busy(long datum_index);

// A cache entry and its physical block share a datum index, a slot number with the slot's salt above it.
#define TEXTURE_BLOCK_AT(datum_index) \
	(((s_physical_block *)g_texture_cache_physical_memory->blocks->data)[(datum_index) & k_record_pool_index_mask])

// Touching a block protects it from eviction this frame.
#define TEXTURE_CACHE_TOUCH_BLOCK(datum_index) \
	(TEXTURE_BLOCK_AT(datum_index).time = g_texture_cache_physical_memory->time)

/* Returns the entry of a cached level or loan. Pass a live index, never NONE.
   The lookup ignores the salt. */
static inline s_texture_cache_entry *texture_cache_entry_get(long datum_index)
{
	return (s_texture_cache_entry *)g_texture_cache_entries->data + (datum_index & k_record_pool_index_mask);
}

// Creates the cache with room for 512 entries and 200 requests but no memory for pixels.
// @retail 0x12c0d0
void texture_cache_initialize(void)
{
	g_texture_cache_entries = data_new_inlined("xbox texture", k_texture_cache_entry_limit,
		sizeof(s_texture_cache_entry), 0, g_memory_virtual_allocator);
	g_texture_cache_requests = data_new_inlined("xbox predicted texture", k_texture_cache_request_limit,
		sizeof(s_texture_cache_request), 0, g_memory_virtual_allocator);
	g_texture_cache_physical_memory = physical_memory_new("xbox texture cache", 0,
		k_texture_cache_page_bits,
		k_texture_cache_entry_limit, texture_cache_block_delete, texture_cache_entry_busy, texture_cache_entry_state,
		g_memory_virtual_allocator);
	g_texture_cache_physical_memory->choice = _page_cache_frees_greatest_age_per_page;
}

// Frees the pool of levels and the page allocator. The request pool remains allocated.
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

// Gives the cache all whole pages that are left in the current stage of physical memory (a part of it that
// is given back all at once). Opens the pools of entries and requests for the new map, both empty.
// @retail 0x12c1e0
void texture_cache_initialize_for_new_map(void)
{
	long available = physical_memory_available();
	long pages = available / k_texture_cache_page_size;

	g_bitmap_pages_address = (dword)physical_memory_malloc_fixed(pages * k_texture_cache_page_size,
		PAGE_READWRITE | PAGE_WRITECOMBINE);
	g_texture_cache_physical_memory->set_page_count(pages);
	g_texture_cache_entries->valid = true;
	record_pool_release_all(g_texture_cache_entries);
	g_texture_cache_requests->valid = true;
	record_pool_release_all(g_texture_cache_requests);
}

// Moves the level bias one step up or down between 0 and 2. A higher bias favors smaller levels when allowed.
// It rises after a failed load or at 85% usage and above, and falls at 70% or below if no load failed.
// Busy and recently used pages count toward usage. With dynamic scaling off or no pages, it returns to zero.
// @retail 0x12c2e0
void texture_cache_update_scale(void)
{
	real usage = 0.0f;
	long page_count = g_texture_cache_physical_memory->page_count;

	if (page_count > 0)
	{
		usage = (real)physical_memory_used_pages(g_texture_cache_physical_memory, k_texture_cache_recent_frames) /
			(real)page_count;
	}
	g_texture_cache_physical_memory->choice = _page_cache_frees_greatest_age_per_page;
	if (g_texture_cache_dynamic_scale_enabled && page_count > 0)
	{
		// A fetch that fails to reserve space or returns a placeholder counts like a nearly full cache.
		// Loading and pinning levels does not set this flag.
		if (usage >= k_cache_nearly_full || g_texture_cache_load_failed)
		{
			g_texture_cache_level_bias += k_large_bias_step;
		}
		else if (usage >= k_cache_high_usage)
		{
			g_texture_cache_level_bias += k_medium_bias_step;
		}
		else if (usage <= k_cache_half_used)
		{
			g_texture_cache_level_bias -= k_large_bias_step;
		}
		else if (usage <= k_cache_light_usage)
		{
			g_texture_cache_level_bias -= k_medium_bias_step;
		}
		else if (usage <= k_cache_low_usage)
		{
			g_texture_cache_level_bias -= k_small_bias_step;
		}
		if (g_texture_cache_level_bias < k_full_size_scale)
		{
			g_texture_cache_level_bias = k_full_size_scale;
		}
		else if (g_texture_cache_level_bias > k_quarter_size_scale)
		{
			g_texture_cache_level_bias = k_quarter_size_scale;
		}
	}
	else
	{
		g_texture_cache_level_bias = k_full_size_scale;
	}
	g_texture_cache_load_failed = false;
}

/* Tells whether a block is still in the list of those lent out. */
static inline bool texture_cache_loan_is_listed(s_texture_cache_loan *loan)
{
	s_texture_cache_loan *other = g_texture_cache_first_loan;

	if (g_texture_cache_first_loan)
	{
		do
		{
			if (other == loan)
			{
				return true;
			}
			other = other->next;
		} while (other);
	}
	return false;
}

// Calls the update callback of each block that is lent out. The callback may give blocks back, and if its own
// block is gone, the walk starts again at the first one.
// @retail 0x12c400
void texture_cache_update_loans(void)
{
	s_texture_cache_loan *loan = g_texture_cache_first_loan;

	if (g_texture_cache_first_loan)
	{
		do
		{
			if (loan->update)
			{
				loan->update(loan->address, loan->user_data);
			}
			if (!texture_cache_loan_is_listed(loan))
			{
				loan = g_texture_cache_first_loan;
			}
			else
			{
				loan = loan->next;
			}
		} while (loan);
	}
}

// Restarts the frame count. While the pool of entries is open, also clears the texture that each cached
// bitmap remembers.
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
	g_texture_cache_frame_index = k_texture_cache_initial_frame_index;
}

enum e_texture_block_state
{
	_texture_block_full_size = 0,
	_texture_block_lent = 0x10,
	_texture_block_reduced_size = 0x20,
};

// Tells whether an entry holds a full-size level, a reduced level or a loan, as an e_texture_block_state.
// The page allocator stores this callback but never calls it.
// @retail 0x12d160
byte __stdcall texture_cache_entry_state(long datum_index)
{
	s_texture_cache_entry *entry = texture_cache_entry_get(datum_index);
	byte result = _texture_block_full_size;

	if (entry->flags & k_texture_entry_is_lent_flag)
		return _texture_block_lent;
	if (entry->level != _bitmap_level_full)
		result = _texture_block_reduced_size;
	return result;
}

// Returns true if the allocator must keep the block. A loan always stays. A pinned level stays until
// the map closes. A level with a read task also stays while the read runs or the graphics device uses it.
// @retail 0x12d1a0
bool __stdcall texture_cache_entry_busy(long datum_index)
{
	s_texture_cache_entry *entry = texture_cache_entry_get(datum_index);

	if (entry->flags & k_texture_entry_is_lent_flag)
		return true;
	if ((entry->flags & k_texture_entry_is_pinned_flag) && !g_texture_cache_map_is_closing)
		return true;
	if (entry->read_task_index == NONE)
		return false;
	else if (entry->resident && !D3DResource_IsBusy(&entry->resource))
		return false;
	else
		return true;
}

// Releases the cache entry before the allocator frees its block. For a bitmap level, waits for the
// read and the graphics device to finish, then detaches the level from its bitmap.
// A returned loan has no bitmap to detach.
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
		entry->bitmap->block_indices[entry->level] = NONE;
		entry->bitmap->level_addresses[entry->level] = 0;
		if (entry->level == _bitmap_level_full)
		{
			entry->bitmap->base_address = 0;
			entry->bitmap->texture = NULL;
			entry->bitmap->last_valid_frame = 0;
		}
	}
	record_pool_release(g_texture_cache_entries, datum_index);
}

// The cache format is a number in the bitmap record, separate from the pixel format. It decides whether the
// cache can prefer shared pixels (the switch below) and whether a wait for the level geometry also covers
// the bitmap (number 3).
// All the numbers named here allow the cache to prefer shared pixels. What else they stand for is unknown.
enum
{
	_cache_format_with_shared_pixels_1 = 1,
	_cache_format_with_shared_pixels_2 = 2,
	k_cache_format_awaited_with_structure = 3,
	_cache_format_with_shared_pixels_4 = 4,
	_cache_format_with_shared_pixels_5 = 5,
	_cache_format_with_shared_pixels_6 = 6,
	_cache_format_with_shared_pixels_7 = 7,
	_cache_format_with_shared_pixels_8 = 8,
	_cache_format_with_shared_pixels_9 = 9,
	_cache_format_with_shared_pixels_10 = 10,
	_cache_format_with_shared_pixels_11 = 11,
	_cache_format_with_shared_pixels_17 = 17,
	_cache_format_with_shared_pixels_18 = 18
};

// Returns true if this format allows the cache to prefer shared pixels.
// The caller checks g_texture_cache_shared_data_preferred separately.
// @retail 0x12ccb0
bool texture_cache_format_can_use_shared_pixels(long cache_format)
{
	bool result = false;

	switch (cache_format)
	{
	case _cache_format_with_shared_pixels_1:
	case _cache_format_with_shared_pixels_2:
	case k_cache_format_awaited_with_structure:
	case _cache_format_with_shared_pixels_4:
	case _cache_format_with_shared_pixels_5:
	case _cache_format_with_shared_pixels_6:
	case _cache_format_with_shared_pixels_7:
	case _cache_format_with_shared_pixels_8:
	case _cache_format_with_shared_pixels_9:
	case _cache_format_with_shared_pixels_10:
	case _cache_format_with_shared_pixels_11:
	case _cache_format_with_shared_pixels_17:
	case _cache_format_with_shared_pixels_18:
		result = true;
		break;
	}
	return result;
}

/* Requests a bitmap ahead of use. Marks an existing full-size block as used, or queues the bitmap if there
   is room and no request is pending. Returns true once the full-size read has finished, even if short.
   While the pool of requests is closed, does nothing and returns false. */
// @retail 0x12cc10
bool texture_cache_bitmap_request(s_bitmap_data *bitmap)
{
	bool result = false;

	if (g_texture_cache_requests->valid)
	{
		if (bitmap->block_indices[_bitmap_level_full] != NONE)
		{
			s_texture_cache_entry *entry = texture_cache_entry_get(bitmap->block_indices[_bitmap_level_full]);

			TEXTURE_CACHE_TOUCH_BLOCK(bitmap->block_indices[_bitmap_level_full]);
			if (entry->resident)
			{
				result = true;
			}
		}
		else if (!(bitmap->flags & k_bitmap_is_requested_flag))
		{
			long request_index = record_pool_allocate(g_texture_cache_requests);

			if (request_index != NONE)
			{
				((s_texture_cache_request *)g_texture_cache_requests->data)[request_index & k_record_pool_index_mask].bitmap =
					bitmap;
				bitmap->flags |= k_bitmap_is_requested_flag;
			}
			else if (GetTickCount() > g_texture_cache_requests_full_time)
			{
				// This deadline only throttles updates to itself while the queue stays full.
				g_texture_cache_requests_full_time = GetTickCount() + k_requests_full_interval;
			}
		}
	}
	return result;
}

/* Removes a cached bitmap's request and levels and takes the bitmap out of the cache. Later fetches return
   its texture field and load nothing. Ignores uncached bitmaps.
   Pinned levels block unloading until the map closes. */
// @retail 0x12c770
void texture_cache_bitmap_unload(s_bitmap_data *bitmap)
{
	if (bitmap->flags & k_bitmap_is_cached_flag)
	{
		long *block_index;
		long count;

		if (bitmap->flags & k_bitmap_is_requested_flag)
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
		// The pointer advances from full to quarter size as count runs down from three.
		block_index = bitmap->block_indices;
		count = s_bitmap_element::k_bitmap_level_count;
		do
		{
			if (*block_index != NONE)
			{
				g_texture_cache_physical_memory->block_delete(*block_index);
				*block_index = NONE;
			}
			block_index[k_level_address_delta] = 0;
			block_index++;
		}
		while (--count);
		bitmap->flags &= ~(k_bitmap_is_cached_flag | k_bitmap_is_requested_flag);
		bitmap->base_address = 0;
	}
}

/* Lends size bytes of the cache's memory and returns a 4 KB aligned address or zero.
   Write combining (the way the memory is cached for textures) is off until the block comes back.
   Blocks used this cache frame or the last are safe from eviction. Retries can advance
   several cache frames per game frame. Without a release callback, return the block
   before texture_cache_empty_everything. */
// @retail 0x12d2f0
long __stdcall texture_cache_borrow_memory(long size, long user_data, long update, long release)
{
	long result = 0;
	// Reserve space for the loan's header, alignment padding and an extra page.
	long block_index = physical_memory_allocator_reserve(g_texture_cache_physical_memory,
		size + (long)(k_texture_cache_page_size + sizeof(s_texture_cache_loan) + k_texture_cache_page_size - 1),
		k_texture_loan_protected_frames);

	if (block_index != NONE)
	{
		/* Round the borrower's address up to a page boundary, leaving room for the header just below it. */
		byte *address = (byte *)(((TEXTURE_BLOCK_AT(block_index).offset << g_texture_cache_physical_memory->page_shift)
			+
			g_bitmap_pages_address + (sizeof(s_texture_cache_loan) + k_texture_cache_page_size - 1))
			&
			k_texture_cache_page_mask);
		s_texture_cache_loan *loan = (s_texture_cache_loan *)address - 1;
		s_texture_cache_entry *entry = texture_cache_entry_get(
			datum_new_at_index_with_salt(g_texture_cache_entries, block_index));

		loan->signature = (dword)address ^ k_texture_cache_loan_signature;
		loan->block_index = block_index;
		loan->address = address;
		loan->size = size;
		loan->update = (texture_cache_loan_proc)update;
		loan->release = (texture_cache_loan_proc)release;
		loan->user_data = user_data;
		loan->previous = NULL;
		loan->next = g_texture_cache_first_loan;
		if (g_texture_cache_first_loan)
		{
			g_texture_cache_first_loan->previous = loan;
		}
		g_texture_cache_first_loan = loan;
		XPhysicalProtect(loan->address, loan->size, PAGE_READWRITE);

		// Clearing starts at flags because a zero salt would mark the loan's slot as free.
		memset(&entry->flags, 0, sizeof(s_texture_cache_entry) - offsetof(s_texture_cache_entry, flags));
		entry->flags |= k_texture_entry_is_lent_flag;
		result = (long)address;
	}
	return result;
}

/* Takes back all lent blocks, frees every bitmap level and drops the pending requests. The loop calls each
   borrower's release callback without a test, so a borrower without one must have returned its block before.
   The callback must remove its block from the list, or the loop never ends. The caller sets
   g_texture_cache_map_is_closing so that pinned levels can be freed too. */
// @retail 0x12d0a0
void texture_cache_empty_everything(void)
{
	while (g_texture_cache_first_loan)
	{
		g_texture_cache_first_loan->release(g_texture_cache_first_loan->address, g_texture_cache_first_loan->user_data);
	}
	D3DDevice_KickPushBuffer();
	D3DDevice_IsBusy();
	physical_memory_flush(g_texture_cache_physical_memory);
	if (g_texture_cache_requests->valid)
	{
		s_record_pool *requests = g_texture_cache_requests;
		long index = NONE;

		while ((index = slot_walk_find_used(requests, index + 1)) != NONE)
		{
			s_texture_cache_request *request = (s_texture_cache_request *)(requests->data + requests->size * index);
			long datum_index = (request->salt << (long)k_record_pool_salt_shift) | index;
			request->bitmap->flags &= ~k_bitmap_is_requested_flag;
			record_pool_release(requests, datum_index);
		}
	}
}

// Empties the cache, including pinned levels, and closes both pools.
// The caller releases the physical memory with the map's memory stage.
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

/* whether the map has shared pixel data: textures that stay in memory and stand in for bitmaps whose levels
   are not loaded */
bool g_texture_cache_map_has_shared_data;

/* Reads the map's shared pixels into physical memory and waits for completion.
   The allocation rounds up to 4096-byte units and the read to 512-byte units.
   The empty bitmap walk matches the original's code. */
// @retail 0x12c640
void texture_cache_load_shared_data(void)
{
	s_tag_iterator iterator;
	long tag_index;

	iterator.next_index = 0;
	iterator.group_tag = _tag_code_bitmap;
	while ((tag_index = cache_list_find_next(&iterator)) != NONE)
	{
		s_bitmap_tag *bitmap = g_tag_instances[tag_index & k_tag_index_mask].bitmap;

		for (short i = 0; i < bitmap->bitmap_count; i++)
		{
		}
	}
	if (cache_file_globals.header.map_fields.shared_pixel_data_offset &&
		cache_file_globals.header.map_fields.shared_pixel_data_size)
	{
		long size = cache_file_globals.header.map_fields.shared_pixel_data_size;
		long aligned_size = (size + (k_texture_cache_page_size - 1)) & k_texture_cache_page_mask;
		long read_size = size;
		void *memory;
		// The asynchronous reader sets this flag on completion.
		bool volatile done;

		if (size & (k_cache_file_sector_size - 1))
		{
			read_size = (size | (k_cache_file_sector_size - 1)) + 1;
		}
		memory = physical_memory_malloc_fixed(aligned_size, PAGE_READWRITE | PAGE_WRITECOMBINE);
		g_texture_cache_shared_data = (long)memory;
		g_texture_cache_map_has_shared_data = true;
		cache_file_queue_location_read(cache_file_globals.header.map_fields.shared_pixel_data_offset,
			read_size, memory, NULL, (bool *)&done, _async_category_textures, k_texture_read_priority_awaited);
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
		g_texture_cache_map_has_shared_data = false;
	}
}

// Format packs the dimension count, device format, level count and three base-2 logarithms.
// Only linear cache levels use width, height and pitch in Size instead of the logarithms.
enum
{
	_bitmap_is_linear_bit = 4,
	_bitmap_fetch_full_size_bit = 2,
	k_texture_surface_dimensions = 2,
	k_texture_volume_dimensions = 3,
	k_texture_dimension_bits = 4,
	k_texture_format_shift = 8,
	k_texture_level_shift = 16,
	k_texture_width_shift = 20,
	k_texture_height_shift = 24,
	k_texture_depth_shift = 28,
	k_texture_format_and_level_bits = 12,
	k_texture_linear_dimension_bits = 12,
	k_texture_pitch_unit = 64,
	k_texture_address_mask = 0xfffffff
};
CHECK_LAYOUT((1 << _bitmap_is_linear_bit) == k_bitmap_linear_flag);
CHECK_LAYOUT((1 << _bitmap_fetch_full_size_bit) == k_bitmap_fetch_full_size_flag);

/* Replaces the description in the bitmap tag with a texture header pointing into the shared pixels.
   The header reuses the description's storage, writing the dimensions as base-2 logarithms in Format
   and clearing Size to zero. */
// @retail 0x12c820
void texture_cache_bitmap_build_texture(s_bitmap_data *bitmap)
{
	D3DTexture *texture = (D3DTexture *)&bitmap->hardware_common;
	dword pixel_data_address = bitmap->hardware_data + g_texture_cache_shared_data;
	short format = bitmap->shared_format;
	long hardware_format = g_texture_hardware_format_table[_texture_layout_swizzled][format];
	long levels;

	if ((bitmap->flags & k_bitmap_has_own_color_format_flag) &&
		(format == _bitmap_format_color_8 || format == _bitmap_format_alpha_8_color_8))
	{
		hardware_format = k_device_format_own_color;
	}
	short depth = bitmap->shared_depth;
	short height = bitmap->shared_height;
	short width = bitmap->shared_width;
	levels = bitmap_get_mipmap_count(width, height, depth, format,
		(bitmap->flags >> (long)_bitmap_is_linear_bit) & 1, k_shared_texture_mipmap_count);
	/* The wider copies match the original's code. */
	dword texture_width = width;
	dword texture_height = height;
	dword texture_depth = depth;
	texture->Data = 0;
	texture->Lock = 0;
	texture->Common = k_texture_header_common;
	texture->Format = k_texture_format_base;
	if (bitmap->type == _bitmap_type_cube_map)
	{
		texture->Format = k_texture_format_base | k_texture_format_cube;
	}
	texture->Format |= (((bitmap->type != _bitmap_type_volume ? k_texture_surface_dimensions :
		k_texture_volume_dimensions) | (hardware_format << k_texture_dimension_bits)) << k_texture_dimension_bits) |
		((levels + 1) << k_texture_level_shift);
	texture->Format |= (short)log2_floor(texture_width) << (long)k_texture_width_shift;
	texture->Format |= (short)log2_floor(texture_height) << (long)k_texture_height_shift;
	texture->Format |= (short)log2_floor(texture_depth) << (long)k_texture_depth_shift;
	texture->Size = 0;
	texture->Data = pixel_data_address & k_texture_address_mask;
}

/* Returns the bitmap's shared texture or NULL if it has none. A bitmap that has one comes from the map with a
   nonzero Common or a positive Lock. Builds the header on first use, when Common as a signed value is
   zero or negative. */
// @retail 0x12c960
D3DTexture *texture_cache_bitmap_get_shared_texture(s_bitmap_data *bitmap)
{
	D3DTexture *result = NULL;

	if (g_texture_cache_map_has_shared_data)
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

/* set while a list of friends or clan members exists during a game (online_y_menu_lists.cpp) */
bool g_texture_cache_shared_data_preferred;

// Returns the bitmap's texture if one is in memory, or NULL, without starting a read. A recent full-size
// hit takes priority. The full-size flag sets the scale to zero and rules out shared pixels. When the
// cache prefers shared pixels, only those are tried. Otherwise the level that the scale selects is tried,
// but only below minimum_scale.
// @retail 0x12ccf0
D3DTexture *texture_cache_bitmap_get_texture(s_bitmap_data *bitmap, dword flags, real bias)
{
	D3DTexture *result = NULL;
	real scale = bias;
	bool unscaled;
	long level;

	if (g_texture_cache_dynamic_scale_enabled)
	{
		scale = (real)bitmap->level_bias * k_bitmap_bias_unit;
		scale += bias;
		scale += g_texture_cache_level_bias;
	}
	unscaled = (bool)((flags >> _bitmap_fetch_full_size_bit) & 1);
	if (unscaled)
	{
		scale = k_full_size_scale;
	}
	if (!(bitmap->flags & k_bitmap_is_cached_flag))
	{
		result = bitmap->texture;
	}
	else if (g_texture_cache_shared_data_preferred && texture_cache_format_can_use_shared_pixels(bitmap->cache_format))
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
	// This lookup tests the adjusted scale. The loading path tests the caller's bias.
	else if (bitmap->minimum_scale > scale)
	{
		level = _bitmap_level_full;

		if (scale >= k_quarter_size_scale)
		{
			level = _bitmap_level_quarter;
		}
		else if (scale >= k_half_size_scale)
		{
			level = _bitmap_level_half;
		}
		if (bitmap->block_indices[level] != NONE)
		{
			s_texture_cache_entry *entry = texture_cache_entry_get(bitmap->block_indices[level]);

			TEXTURE_CACHE_TOUCH_BLOCK(bitmap->block_indices[level]);
			if (entry->resident)
			{
				result = &entry->resource;
				if (level == _bitmap_level_full)
				{
					bitmap->last_valid_frame = g_texture_cache_frame_index + k_full_size_retention_frames;
					bitmap->texture = result;
				}
			}
		}
	}

	// Keep a recent full-size hit even if this lookup picked a smaller image.
	if (bitmap->last_valid_frame >= g_texture_cache_frame_index && bitmap->texture)
	{
		return bitmap->texture;
	}
	return result;
}

// Returns the smallest available level that the scale allows: half size from a scale of 1, quarter size from 2.
// Skips reduced images of 1 KB or less.
// Full size is the fallback even if the bitmap has no such level.
// @retail 0x12cb10
long texture_cache_bitmap_level(s_bitmap_data const *bitmap, real scale)
{
	long result = _bitmap_level_full;

	for (long i = 0; i < s_bitmap_element::k_bitmap_level_count; i++)
	{
		if (bitmap->data_locations[i] != NONE)
		{
			long size = bitmap->level_sizes[i];

			if (size && (i == _bitmap_level_full || size > k_reduced_level_size_cutoff))
			{
				real thresholds[s_bitmap_element::k_bitmap_level_count] = { k_full_size_scale, k_half_size_scale, k_quarter_size_scale };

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

/* Tries to borrow memory from the texture cache and returns its address or zero. The short and long waits
   retry after cache updates before checking the time elapsed since the first attempt.
   Nothing reads attempts here; it matches the original's code. */
// @retail 0x12d400
long texture_cache_borrow_memory_with_timeout(long patience, long size, long user_data, long update, long release)
{
	__int64 start = timing_read_timestamp_counter();
	long result = 0;
	real timeout = k_texture_loan_no_wait_seconds;
	long maximum_cache_updates = 0;
	volatile long attempts = 5;
	long cache_updates;

	switch (patience)
	{
	case _texture_loan_wait_shortly:
		timeout = k_texture_loan_short_seconds;
		maximum_cache_updates = k_texture_loan_short_updates;
		attempts = 2;
		break;
	case _texture_loan_wait_long:
		timeout = k_texture_cache_borrow_timeout_seconds;
		maximum_cache_updates = k_texture_cache_borrow_maximum_updates;
		attempts = 2;
		break;
	}

	if (size > 0 && g_texture_cache_physical_memory->page_count > 0)
	{
		cache_updates = 0;
		do
		{
			result = texture_cache_borrow_memory(size, user_data, update, release);
			if (result == 0)
			{
				if (cache_updates < maximum_cache_updates)
				{
					cache_updates++;
					texture_cache_update_frame();
				}
				else
				{
					__int64 elapsed = timing_read_timestamp_counter() - start;
					if (elapsed < 0)
					{
						elapsed = 0;
					}
					// Compare against the original start time, including the cache updates.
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

/* Takes back a lent block. Restores write combining (the way the memory is cached for textures) and removes
   the loan from the list before freeing its cache block. */
// @retail 0x12d520
void texture_cache_take_back_block(long address)
{
	s_texture_cache_loan *loan = (s_texture_cache_loan *)address - 1;
	s_texture_cache_entry *entry = texture_cache_entry_get(loan->block_index);
	s_texture_cache_loan *next;
	s_texture_cache_loan *previous;

	XPhysicalProtect(loan->address, loan->size, PAGE_READWRITE | PAGE_WRITECOMBINE);
	entry->flags &= ~k_texture_entry_is_lent_flag;
	next = loan->next;
	previous = loan->previous;
	loan->signature = 0;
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
		g_texture_cache_first_loan = next;
	}
	g_texture_cache_physical_memory->block_delete(loan->block_index);
}

// Builds a level's texture header over the cached pixels. Each step halves the dimensions except for linear bitmaps,
// which keep their original dimensions and row length.
// @retail 0x12d6d0
void __stdcall texture_cache_level_build_texture(s_bitmap_data const *bitmap, long level, D3DTexture *texture)
{
	texture->Data = 0;
	texture->Lock = 0;
	texture->Common = k_texture_header_common;
	if (bitmap->flags & k_bitmap_linear_flag)
	{
		long format = g_texture_hardware_format_table[_texture_layout_linear][bitmap->format];
		if ((bitmap->flags & k_bitmap_has_own_color_format_flag) &&
			(bitmap->format == _bitmap_format_color_8 || bitmap->format == _bitmap_format_alpha_8_color_8))
			format = k_device_format_own_color_linear;
		texture->Format = (format << k_texture_format_shift) | k_texture_format_linear_base;
		long pitch = bitmap_get_row_size((s_bitmap_element const *)bitmap, 0);
		// Pack pitch in whole 64-byte units, height and width, each minus one.
		texture->Size = ((((pitch - 1) / k_texture_pitch_unit) << k_texture_linear_dimension_bits |
			(bitmap->height - 1)) << k_texture_linear_dimension_bits) | (bitmap->width - 1);
	}
	else
	{
		// Keep the real table and the conversion to short for the original shift calculation.
		real reductions[s_bitmap_element::k_bitmap_level_count] = { k_full_size_scale, k_half_size_scale, k_quarter_size_scale };
		short reduction = (short)reductions[level];
		long width = bitmap->width >> reduction;
		long height = bitmap->height >> reduction;
		long depth = bitmap->depth >> reduction;
		long levels = bitmap_get_mipmap_count((short)width, (short)height, (short)depth,
			bitmap->format,
			false, bitmap->mipmap_count - reduction);
		long format = g_texture_hardware_format_table[_texture_layout_swizzled][bitmap->format];
		if ((bitmap->flags & k_bitmap_has_own_color_format_flag) &&
			(bitmap->format == _bitmap_format_color_8 || bitmap->format == _bitmap_format_alpha_8_color_8))
			format = k_device_format_own_color;
		short width_bits = (short)log2_floor(width);
		short height_bits = (short)log2_floor(height);
		short depth_bits = (short)log2_floor(depth);

		// Build the word from the depth down to the dimension count.
		texture->Format = (((((((depth_bits << (long)k_texture_dimension_bits) | height_bits)
			<< (long)k_texture_dimension_bits) | width_bits) << k_texture_format_and_level_bits | format)
			<< k_texture_dimension_bits | (bitmap->type == _bitmap_type_volume ?
				k_texture_volume_dimensions : k_texture_surface_dimensions)) << k_texture_dimension_bits) |
			(bitmap->type == _bitmap_type_cube_map ? k_texture_format_cube : 0) |
			((levels + 1) << k_texture_level_shift) | k_texture_format_base;
		texture->Size = 0;
	}
	D3DTexture_Register(texture, (void *)bitmap->level_addresses[level]);
}

// Reserves space for a level and queues its read. Returns false if the allocator finds no space. After an
// earlier failure this frame the allocator can refuse without a search.
// The read size rounds up to a multiple of 512 bytes. Awaited or urgent loads protect blocks up to two
// frames old. Other loads protect blocks up to five frames old. Busy blocks stay protected in either case.
// Does not wait itself. wait says that the caller will wait for the read. urgent says that the countdown in
// g_texture_cache_wait_frame_count covers the load.
// wait without urgent sets the initial read priority to k_texture_read_priority_awaited.
// All other loads use the supplied priority.
// @retail 0x12d5a0
bool texture_cache_level_begin_load(s_bitmap_data *loading_bitmap, long level, bool wait, bool urgent, long priority)
{
	bool immediate = wait || urgent;
	long level_size = loading_bitmap->level_sizes[level];
	long block_index = physical_memory_allocator_reserve(g_texture_cache_physical_memory, level_size,
		immediate ? k_immediate_load_protected_frames : k_texture_cache_recent_frames);
	if (wait && !urgent)
		priority = k_texture_read_priority_awaited;
	if (block_index != NONE)
	{
		long address = (TEXTURE_BLOCK_AT(block_index).offset << g_texture_cache_physical_memory->page_shift) +
			g_bitmap_pages_address;
		datum_new_at_index_with_salt(g_texture_cache_entries, block_index);
		s_texture_cache_entry *entry = texture_cache_entry_get(block_index);
		entry->resident = false;
		*(word *)&entry->flags &= ~k_texture_entry_is_lent_flag; /* a whole word is changed to match the original's code */
		entry->level = level;
		entry->bitmap = loading_bitmap;
		memset(&entry->resource, 0, sizeof(D3DTexture));
		loading_bitmap->block_indices[level] = block_index;
		loading_bitmap->level_addresses[level] = address;
		if (level == _bitmap_level_full)
			loading_bitmap->base_address = address;
		texture_cache_level_build_texture(loading_bitmap, level, &entry->resource);

		// The map read covers whole sectors even when the level ends partway through one.
		long read_size = loading_bitmap->level_sizes[level];
		if (read_size & (k_cache_file_sector_size - 1))
			read_size = (read_size | (k_cache_file_sector_size - 1)) + 1;
		long data_location = loading_bitmap->data_locations[level];
		/* This value is not used. It is read to match the original's code. */
		volatile long unused_level_address = loading_bitmap->level_addresses[s_bitmap_element::k_bitmap_level_count];

		entry->read_task_index = cache_file_queue_location_read(data_location, read_size, (void *)address,
			NULL, &entry->resident, _async_category_textures, priority);
		entry->read_priority = priority;
		g_texture_cache_frame_load_count++;
		return true;
	}
	return false;
}

// Returns the level's texture or NULL. With may_load set, it can start a read or wait for one. Without it, it
// only checks the cache. Even a short read counts.
// Over the load limits, a call with the usual priority or a lower one only checks the cache unless it is to wait.
// Sets *waited when it waits and *failed if allocation fails. Initialize either to false before testing it.
// Neither caller reads *waited.
// @retail 0x12c990
D3DTexture *texture_cache_level_fetch_texture(s_bitmap_data *bitmap, long level, bool may_load, bool wait,
	bool urgent, long priority, bool *waited, bool *failed)
{
	D3DTexture *result = NULL;
	bool too_many_loads = async_globals.tasks_added > k_texture_cache_tasks_added_limit ||
		g_texture_cache_frame_load_count >= k_loads_per_frame_limit;

	if (may_load && (wait || priority > k_texture_read_priority_usual || !too_many_loads))
	{
		if (bitmap->data_locations[level] != NONE && bitmap->level_sizes[level] &&
			(level == _bitmap_level_full || bitmap->level_sizes[level] > k_reduced_level_size_cutoff))
		{
			if (bitmap->block_indices[level] == NONE)
			{
				if (!texture_cache_level_begin_load(bitmap, level, wait, urgent, priority))
					*failed = true;
			}

			// A pending read can be promoted or awaited without queuing it again.
			if (bitmap->block_indices[level] != NONE)
			{
				s_texture_cache_entry *entry = texture_cache_entry_get(bitmap->block_indices[level]);
				TEXTURE_CACHE_TOUCH_BLOCK(bitmap->block_indices[level]);
				if (!entry->resident)
				{
					if (wait)
					{
						*waited = true;
						async_task_set_priority(entry->read_task_index, k_texture_read_priority_awaited);
						async_wait_until_done(&entry->resident, true);
					}
					else if (priority > entry->read_priority)
					{
						entry->read_priority = priority;
						async_task_set_priority(entry->read_task_index, priority);
					}
				}
				if (entry->resident)
					result = &entry->resource;
			}
		}
	}
	else if (bitmap->block_indices[level] != NONE)
	{
		long block_index = bitmap->block_indices[level];
		s_texture_cache_entry *cached_entry = texture_cache_entry_get(block_index);
		TEXTURE_CACHE_TOUCH_BLOCK(block_index);
		if (cached_entry->resident)
			result = &cached_entry->resource;
	}
	return result;
}

// Loads and pins the bitmap's eligible levels and returns true if every one has a cache block.
// A level needs a file location and a nonzero size. Reduced levels must exceed 1 KB.
// Waits for the reads and keeps the levels pinned until the map closes.
// If any allocation fails, returns false and leaves successful allocations pinned.
// @retail 0x12cb80
bool texture_cache_bitmap_load_and_pin(s_bitmap_data *bitmap)
{
	bool result = true;
	for (long level = 0; level < s_bitmap_element::k_bitmap_level_count; level++)
	{
		if (bitmap->data_locations[level] != NONE && bitmap->level_sizes[level] &&
			(level == _bitmap_level_full || bitmap->level_sizes[level] > k_reduced_level_size_cutoff))
		{
			bool waited;
			bool failed;
			texture_cache_level_fetch_texture(bitmap, level, true, true, false, k_texture_read_priority_awaited, &waited, &failed);
			long block_index = bitmap->block_indices[level];
			if (block_index != NONE)
			{
				byte *entry_flags = &texture_cache_entry_get(block_index)->flags;
				*entry_flags |= k_texture_entry_is_pinned_flag;
			}
			else
				result = false;
		}
	}
	return result;
}

// Processes up to five advance requests if the pool is open and async_globals.tasks_added
// is at most 25. Drops each processed request even if the load cannot start.
// @retail 0x12c450
void texture_cache_load_predicted_bitmaps(void)
{
	if (g_texture_cache_requests->valid && async_globals.tasks_added <= k_texture_cache_tasks_added_limit)
	{
		long handled_count = 0;
		struct
		{
			s_texture_cache_request *request;
			s_record_pool_iterator iterator;
		} walk;

		walk.iterator.data = g_texture_cache_requests;
		walk.iterator.index = NONE;
		walk.iterator.datum_index = NONE;
		while ((walk.request = (s_texture_cache_request *)data_iterator_next_calling(&walk.iterator)) != NULL &&
			handled_count < k_predicted_requests_per_frame)
		{
			s_bitmap_data *predicted_bitmap = walk.request->bitmap;
			// Keep this prediction inline for the original load order.
			if (predicted_bitmap->last_valid_frame <= g_texture_cache_frame_index || !predicted_bitmap->texture)
			{
				_mm_prefetch((char const *)&predicted_bitmap->flags, _MM_HINT_T0);
				_mm_prefetch((char const *)&predicted_bitmap->block_indices[_bitmap_level_full], _MM_HINT_T0);
				_mm_prefetch((char const *)&predicted_bitmap->block_indices[_bitmap_level_half], _MM_HINT_T0);
				_mm_prefetch((char const *)&predicted_bitmap->block_indices[_bitmap_level_quarter], _MM_HINT_T0);
				_mm_prefetch((char const *)predicted_bitmap->texture, _MM_HINT_T0);
				if (!texture_cache_bitmap_get_texture(predicted_bitmap, k_bitmap_fetch_load_flag, k_full_size_scale))
					texture_cache_bitmap_fetch_texture(predicted_bitmap, k_bitmap_fetch_load_flag, k_full_size_scale);
			}
			walk.request->bitmap->flags &= ~k_bitmap_is_requested_flag;
			record_pool_release(g_texture_cache_requests, walk.iterator.datum_index);
			handled_count++;
		}
	}
}

// Each forces the scale of every fetch, to 1 (half size) or 0 (full size). The game sets neither.
bool g_texture_cache_half_detail_forced;
bool g_texture_cache_full_detail_forced;
extern long g_texture_cache_wait_frame_count;
extern long g_texture_cache_wait_mode;

extern D3DResource *g_placeholder_flat_texture;
extern D3DResource *g_placeholder_volume_texture;
extern D3DResource *g_placeholder_cube_texture;

/* Returns an entry, or NULL for the index NONE. The only caller has already tested the index. The second test
   here and in the next function is kept to match the original's code. */
static inline s_texture_cache_entry *texture_cache_entry_try_get(long datum_index)
{
	return datum_index == NONE ? NULL : texture_cache_entry_get(datum_index);
}

/* Returns the allocator's record for a cache block, or NULL for the index NONE. */
static inline s_physical_block *texture_cache_block_try_get(s_page_cache_allocator *memory, long datum_index)
{
	s_physical_block *block = NULL;

	if (datum_index != NONE)
	{
		block = (s_physical_block *)memory->blocks->data + (datum_index & k_record_pool_index_mask);
	}
	return block;
}

// Returns the bitmap's texture, loading and waiting as the fetch flags allow. bias counts halvings of the size.
// A full-size-only miss returns NULL. Otherwise shared pixels can take priority. If the chosen level is
// unavailable, the cache tries the smallest resident level, then shared pixels. If neither exists, a fetch
// that was to wait gets a placeholder, even if it could start no read, and any other fetch gets NULL.
// @retail 0x12ce00
D3DTexture *texture_cache_bitmap_fetch_texture(s_bitmap_data *bitmap, dword flags, real bias)
{
	bool wait = (flags & k_bitmap_fetch_wait_flag) != 0;
	bool may_load = (flags & k_bitmap_fetch_load_flag) != 0;
	bool unscaled = (flags & k_bitmap_fetch_full_size_flag) != 0;
	D3DTexture *result = NULL;

	// Combine the requested bias with the bitmap and cache adjustments.
	real scale = bias;
	if (g_texture_cache_dynamic_scale_enabled)
	{
		scale = (real)bitmap->level_bias * k_bitmap_bias_unit;
		scale += bias;
		scale += g_texture_cache_level_bias;
	}
	bool urgent = false;
	bool failed = false;
	if (g_texture_cache_full_detail_forced)
		scale = k_full_size_scale;
	if (g_texture_cache_half_detail_forced)
		scale = k_half_size_scale;
	if (!(bitmap->flags & k_bitmap_is_cached_flag))
		return bitmap->texture;

	// For fetches that allow reduced sizes, a shared texture cancels the wait unless
	// k_bitmap_waits_despite_shared_texture_flag is set. An active resource wait countdown
	// overrides the wait for matching loads. Full-size-only fetches keep the caller's wait.
	if (!unscaled)
	{
		result = texture_cache_bitmap_get_shared_texture(bitmap);
		/* resource_loading_start_requested_waits makes matching loads urgent for three frames. They wait only on the
		   last. */
		if (g_texture_cache_wait_frame_count > 0)
		{
			long mode = g_texture_cache_wait_mode;
			if (mode == _cache_wait_for_everything ||
				(mode == _cache_wait_for_structure && bitmap->cache_format == k_cache_format_awaited_with_structure))
			{
				urgent = true;
				wait = g_texture_cache_wait_frame_count == k_last_texture_wait_frame;
			}
			else if (result && !(bitmap->flags & k_bitmap_waits_despite_shared_texture_flag))
				wait = false;
		}
		else if (result && !(bitmap->flags & k_bitmap_waits_despite_shared_texture_flag))
			wait = false;
	}

	// The shared texture cutoff uses the caller's bias before either adjustment.
	if (((g_texture_cache_shared_data_preferred && texture_cache_format_can_use_shared_pixels(bitmap->cache_format)) ||
		bias >= bitmap->minimum_scale) && result)
		return result;

	// Urgent loads can evict newer blocks but start at the usual queue priority.
	long level = unscaled ? _bitmap_level_full : texture_cache_bitmap_level(bitmap, scale);
	long priority = k_texture_read_priority_usual;
	if (urgent)
		priority = k_texture_read_priority_usual;
	else if (wait)
		priority = k_texture_read_priority_awaited;
	else if (flags & k_bitmap_fetch_raised_priority_flag)
		priority = k_texture_read_priority_raised;
	else if (flags & k_bitmap_fetch_lowered_priority_flag)
		priority = k_texture_read_priority_lowered;

	// Try the chosen level before falling back to any resident size.
	bool waited;
	D3DTexture *loaded = texture_cache_level_fetch_texture(bitmap, level, may_load, wait,
		urgent, priority, &waited, &failed);
	if (loaded)
		result = loaded;
	else if (!unscaled)
	{
		// Touch every cached level. The last resident one replaces the shared texture.
		long const *indices = bitmap->block_indices;
		long count = s_bitmap_element::k_bitmap_level_count;
		do
		{
			long index = *indices;
			if (index != NONE)
			{
				s_texture_cache_entry *entry = texture_cache_entry_try_get(*indices);
				texture_cache_block_try_get(g_texture_cache_physical_memory, index)->time =
					g_texture_cache_physical_memory->time;
				D3DTexture *candidate = NULL;
				if (entry->resident)
					candidate = &entry->resource;
				if (candidate)
				{
					result = candidate;
					wait = false;
				}
			}
			indices++;
		} while (--count);

		// The countdown can trigger a placeholder even without a load request.
		if (wait && !result)
		{
			D3DResource *texture;
			switch (bitmap->type)
			{
			case _bitmap_type_flat:
				texture = g_placeholder_flat_texture;
				break;
			case _bitmap_type_volume:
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

	// Ask the next scale update to favor smaller levels after a failure.
	if (failed)
		g_texture_cache_load_failed = true;
	return result;
}
