// @flags /O2 /Gr
/* Caches characters for text layout and drawing. Start at font_cache_get_character_header for lookup by font
   table slot and character code. Background reads fetch the header offset, the header and the pixels in turn.
   The pixels stay compressed in a buffer where old ones make room for new ones.
   Text layout calls font_cache_predict_character to request characters ahead of time.
   Each frame font_cache_update retries predictions that are still waiting for data. */

#include "font_loading_storage.h"
#include "glyph_cache.h"
#include "font_cache_characters.h"
#include "layout_checks.h"
#include "base_definitions.h"
#include "font_prediction_argument.h"
#include "data_array.h"
#include "data_iterator.h"
#include "physical_memory.h"
#include "job_queue.h"
#include "font_loading.h"
#include "async.h"
#include "saved_preferences.h"
#include <xtl.h>
#include <string.h>
#include "font_character_loading.h"
#include "fixed_hash_table.h"
#include "fixed_hash_table_layout.h"
#include "port_differences.h"

CHECK_OFFSET(hash_table, allocator, 0x34);

// Allocates an empty hash table for up to maximum_count entries and returns NULL if allocation fails.
// Keep the allocation call out of line as in fixed_hash_table.cpp.
__declspec(noinline) hash_table *fixed_hash_table_allocate(const char *name, long data_size, long bucket_count,
	dword (__stdcall *hash_proc)(const void *key), bool (__stdcall *compare_proc)(const void *key_a, const void *key_b),
	long maximum_count, c_data_allocator *allocator);

extern c_data_allocator *g_memory_virtual_allocator;

/* A datum index identifies a record in a pool. Its low 16 bits hold the slot number and
   its high 16 bits hold a salt. A new salt distinguishes successive occupants of a slot.
   When the character cache is full, font_cache_new_character reuses both the slot and
   its salt. A zero salt marks a free slot. */

/* The room in the cache. The pixels are kept in pages of 16 bytes. */
enum
{
	k_maximum_cached_characters = 0x200,
	k_maximum_predicted_characters = 0x100,
	k_character_hash_bucket_count = 0x400,
	k_character_hash_file_multiplier = 3,
	k_byte_alignment_bits = 0,
	k_font_cache_protected_age = 1, /* a character or its pixels stay if last used this many frames ago or fewer */
	k_font_pixels_page_shift = 4,
	k_font_pixels_page_count = 0x780,
	k_font_pixels_allocator_size = sizeof(s_page_cache_allocator) + sizeof(s_record_pool) +
		k_maximum_cached_characters * sizeof(s_physical_block) + ((k_maximum_cached_characters +
			k_page_cache_bitmap_word_mask) >> k_page_cache_bitmap_word_shift) * sizeof(dword),
	k_font_pixels_size = k_font_pixels_page_count << k_font_pixels_page_shift,

	/* the greatest width and height of a character in pixels, and the greatest size of its compressed pixels */
	k_maximum_character_dimension = 0x80,
	k_maximum_compressed_character_bytes = 0x1000,

	// Waiting on a pixel read already in progress raises it above a new blocking read.
	k_font_waited_pixels_priority = 7
};

// Predictions use a font table slot. Several slots may lead to the same file and cached character.
struct s_font_prediction
{
	short salt;
	word padding_after_salt;
	long font_slot;
	long character;
};
CHECK_SIZE(s_font_prediction, 0xc);

/* The pixels of a character in the buffer. A record has the same datum index as its block in
   g_font_cache_pixel_allocator. ready signals completion of the read task, even on a short read. */
struct s_font_pixels
{
	short salt;
	bool volatile ready;
	byte padding_after_ready;
	long character_index;
	long task;
};
CHECK_SIZE(s_font_pixels, 0xc);

// Each node stores a character index. Its key points into the character record.
hash_table *g_font_glyph_lookup_table;
s_record_pool *g_font_glyph_records;
s_record_pool *g_font_cache_predictions;
s_record_pool *g_font_cache_pixel_records;
s_page_cache_allocator *g_font_cache_pixel_allocator;
byte *g_font_cache_pixel_buffer;
long g_font_cache_frame_count;

#define FONT_PIXELS(datum_index) \
	(&((s_font_pixels *)g_font_cache_pixel_records->data)[(datum_index) & k_record_pool_index_mask])
#define PHYSICAL_BLOCK(datum_index) \
	(&((s_physical_block *)g_font_cache_pixel_allocator->blocks->data)[(datum_index) & k_record_pool_index_mask])

// Yields to other threads until the background read finishes.
static __forceinline void async_wait(bool volatile *done)
{
	if (!*done)
	{
		while (!*done)
		{
			SwitchToThread();
		}
	}
}

/* Marks the pool valid and releases all its records.
   This inline form of record_pool_activate matches the original's code. */
static inline void data_make_valid_inlined(s_record_pool *pool)
{
	pool->valid = true;
	record_pool_release_all(pool);
}

/* Returns true if it copies the data stored under key to destination.
   Returns false if the key is missing or destination is NULL. */
static inline bool hash_table_find_data(hash_table *table, void *key, void *destination)
{
	hash_node *node = hash_table_lookup_node(table, key);

	if (node && NULL != destination)
	{
		memcpy(destination, node->data, table->data_size);
		return true;
	}
	return false;
}

PRIVATE long font_cache_new_character(long file_index, long character);
PRIVATE void font_cache_delete_character(long datum_index);
PRIVATE bool font_cache_character_in_use(long datum_index);
PRIVATE void font_cache_character_read_header_offset(s_font_character *character, bool wait);
PRIVATE void font_character_header_verify(s_font_character_header *header);
PRIVATE void font_cache_character_wait_header_offset(s_font_character *character, bool wait);
PRIVATE void font_cache_character_read_header(s_font_character *character, bool wait);
PRIVATE void font_cache_character_wait_header(s_font_character *character, bool wait);
PRIVATE bool font_cache_character_update(long datum_index, bool wait);
PRIVATE void *font_cache_pixels_get(long pixels_index, bool wait);
PRIVATE bool font_cache_character_allocate_pixels(long datum_index, bool wait);
PRIVATE byte *font_cache_pixels_get_buffer(long pixels_index);
PRIVATE long font_cache_read(long file_index, void *buffer, long size, dword offset, long priority, dword *bytes_read,
	bool volatile *done);

// Advances the pixel cache clock and lets failed allocations retry this frame.
// The loop differs from the unrolled reset in physical_memory_new_frame to match the original code.
static inline void font_pixels_memory_new_frame(s_page_cache_allocator *physical)
{
	if (physical->time == k_page_cache_maximum_time)
	{
		physical_memory_reset_time(physical);
	}
	else
	{
		physical->time++;
	}

	for (short i = 0; i < (long)NUMBEROF(physical->limits); i++)
	{
		physical->limits[i] = k_page_cache_unbounded_limit;
	}
}

// Advances the loading of predicted characters and drops each prediction once its header and pixels are ready.
// It does not wait for character reads, but font_get can wait for the font file's header.
// This runs once a frame. The frame count tells which characters are in use.
// @retail 0x1406b0
void font_cache_update(void)
{
	font_pixels_memory_new_frame(g_font_cache_pixel_allocator);

	g_font_cache_frame_count++;

	s_data_datum_iterator iterator;
	iterator.data = g_font_cache_predictions;
	iterator.index = NONE;

	while (data_datum_iterator_next_inlined(&iterator))
	{
		s_font_prediction *prediction = (s_font_prediction *)iterator.datum;
		long datum_index = iterator.datum_index;
		long character = prediction->character;
		s_font_cache_flags flags = { false /* wait */, true /* create */ };
		long character_index = font_cache_get_character(prediction->font_slot, character, flags);

		if (character_index != NONE && font_cache_character_load_pixels(character_index, flags))
		{
			if (font_cache_character_get_header(character_index))
			{
				record_pool_release(g_font_cache_predictions, datum_index);
			}
		}
	}
}

// Returns the cache index for a font slot and character code, or NONE if unavailable.
// The create flag allows a new entry.
// With wait set, loading continues until the header is ready. Otherwise an unfinished read returns NONE.
// @retail 0x1407d0
long font_cache_get_character(long font_slot, long character, s_font_cache_flags flags)
{
	long file_index = g_font_index_table[font_slot];
	long datum_index = font_cache_find_character(file_index, character);
	bool wait = TEST_FIELD_BIT(flags.wait);

	if (datum_index == NONE)
	{
		if (!TEST_FIELD_BIT(flags.create))
		{
			return NONE;
		}

		datum_index = font_cache_new_character(file_index, character);
		if (datum_index == NONE)
		{
			return NONE;
		}
	}

	s_font_character *cached_glyph = font_character_at_index(datum_index);
	bool ready = cached_glyph->state == _font_character_state_ready;

	if (!ready)
	{
		do
		{
			ready = font_cache_character_update(datum_index, wait);
		}
		while (wait && !ready);
	}

	font_character_at_index(datum_index)->last_used_frame = g_font_cache_frame_count;

	if (!ready)
	{
		return NONE;
	}
	return datum_index;
}

// Requests the character's pixels and returns true if the read is complete, even if it was short.
// Starts a read if the pixels are absent and marks their block as used.
// @retail 0x140870
bool font_cache_character_load_pixels(long datum_index, s_font_cache_flags flags)
{
	bool wait = TEST_FIELD_BIT(flags.wait);
	bool result = false;

	if (datum_index != NONE)
	{
		s_font_character *character = font_character_at_index(datum_index);

		if (character->pixels_index == NONE)
		{
			font_cache_character_allocate_pixels(datum_index, wait);
		}

		if (character->pixels_index != NONE)
		{
			void *pixels = font_cache_pixels_get(character->pixels_index, wait);

			PHYSICAL_BLOCK(character->pixels_index)->time = g_font_cache_pixel_allocator->time;
			result = pixels != NULL;
		}
	}

	return result;
}

// Looks up a character and loads what is missing of its header and pixels. Returns the checked header
// once the pixel read finishes, or NULL until then. A short pixel read also counts as finished.
// With wait set, the call waits for the reads. NULL then means that the character is missing and create
// is not set, or that the cache has no room.
// @retail 0x140900
s_font_character_header *font_cache_get_character_header(long font_slot, long character, s_font_cache_flags flags)
{
	s_font_character_header *result = NULL;
	long datum_index = font_cache_get_character(font_slot, character, flags);

	if (datum_index != NONE && font_cache_character_load_pixels(datum_index, flags))
	{
		result = font_cache_character_get_header(datum_index);
	}

	return result;
}

// Waits for the character's compressed pixels and returns true after decoding them to 16-bit pixels
// at the destination. Returns false if the pixels are unavailable. The console does not check how
// many pixels it writes. The PC version returns false if the header's width and height or the
// decoded data give more than the caller has room for.
// @retail 0x140960
bool font_cache_character_copy_pixels(long datum_index, void *destination)
{
	s_font_cache_flags flags = { true /* wait */, true /* create */ };
	bool result = font_cache_character_load_pixels(datum_index, flags);

	if (result)
	{
		s_font_character *character = font_character_at_index(datum_index);

		// The console writes them all, and the caller reads as many as the header's size asks for.
		PORT_RETURN_WITH_NOTE_IF(character->header.width * character->header.height > k_font_character_pixel_limit ||
			font_character_decode_pixels(character->header.pixels_size,
				font_cache_pixels_get_buffer(character->pixels_index), NULL) > k_font_character_pixel_limit,
			false, "a font has a letter of more than 4,096 dots: it is not drawn");
		font_character_decode_pixels(character->header.pixels_size,
			font_cache_pixels_get_buffer(character->pixels_index), destination);
	}

	return result;
}

PRIVATE dword __stdcall font_cache_hash(const void *key);
PRIVATE bool __stdcall font_cache_compare(const void *key_a, const void *key_b);

// Creates the character records, the predictions and the lookup table. The pixels have a lifetime of their own:
// font_cache_pixels_initialize allocates their buffer afterwards.
// @retail 0x1409d0
void font_cache_initialize(void)
{
	g_font_glyph_records = data_new_inlined("character data", k_maximum_cached_characters, sizeof(s_font_character),
		k_byte_alignment_bits, g_memory_virtual_allocator);
	g_font_cache_predictions = data_new_inlined("predicted data", k_maximum_predicted_characters,
		sizeof(s_font_prediction), k_byte_alignment_bits, g_memory_virtual_allocator);
	g_font_glyph_lookup_table = fixed_hash_table_allocate("font character hash table", sizeof(long),
		k_character_hash_bucket_count, font_cache_hash, font_cache_compare, k_maximum_cached_characters,
		g_memory_virtual_allocator);

	data_make_valid_inlined(g_font_glyph_records);
	data_make_valid_inlined(g_font_cache_predictions);
}

// Frees the lookup table, the predictions and the character records.
// @retail 0x140aa0
void font_cache_dispose(void)
{
	if (g_font_glyph_lookup_table)
	{
		g_font_glyph_lookup_table->allocator->deallocate(g_font_glyph_lookup_table);
		g_font_glyph_lookup_table = NULL;
	}

	if (g_font_cache_predictions)
	{
		// The two pools are read this way to match the original's code.
		data_dispose(*(s_record_pool *const *)&g_font_cache_predictions);
		g_font_cache_predictions = NULL;
	}

	if (g_font_glyph_records)
	{
		data_dispose(*(s_record_pool *const *)&g_font_glyph_records);
		g_font_glyph_records = NULL;
	}
}

// Returns the cached character index or NONE. Font table slots with the same file index share one entry per character.
// @retail 0x140b20
PRIVATE long font_cache_find_character(long file_index, long character)
{
	long datum_index = NONE;
	s_font_character_key key;

	key.file_index = file_index;
	key.character = character;
	hash_table_find_data(g_font_glyph_lookup_table, &key, &datum_index);

	return datum_index;
}

// Returns the character's cache index, adding the character if it is missing.
// When the cache is full, it reuses the datum index of the least recently used character
// that can give up its slot. Returns NONE if every slot is in use.
// @retail 0x140b80
PRIVATE long font_cache_new_character(long file_index, long character)
{
	long datum_index = font_cache_find_character(file_index, character);

	if (datum_index == NONE)
	{
		datum_index = record_pool_allocate(g_font_glyph_records);
		if (datum_index == NONE)
		{
			// Find the least recently used character that can give up its slot.
			long oldest_age = 0;
			s_data_datum_iterator iterator;

			iterator.data = g_font_glyph_records;
			iterator.index = NONE;
			while (data_datum_iterator_next_called(&iterator))
			{
				s_font_character *candidate = (s_font_character *)iterator.datum;

				if (!font_cache_character_in_use(iterator.datum_index))
				{
					long age = g_font_cache_frame_count - candidate->last_used_frame;

					if (age > oldest_age)
					{
						oldest_age = age;
						datum_index = iterator.datum_index;
					}
				}
			}

			if (datum_index != NONE)
			{
				font_cache_delete_character(datum_index);
				datum_index = datum_new_at_index_with_salt(g_font_glyph_records, datum_index);
			}
		}

		if (datum_index != NONE)
		{
			s_font_character *cached_glyph = font_character_at_index(datum_index);

			// Clearing starts after the salt because a zero salt marks a free slot.
			memset(&cached_glyph->unused_after_salt, 0, sizeof(s_font_character) - offsetof(s_font_character, unused_after_salt));
			cached_glyph->key.character = character;
			cached_glyph->header_offset_ready = false;
			cached_glyph->header_ready = false;
			cached_glyph->state = _font_character_state_none;
			cached_glyph->task = NONE;
			cached_glyph->header_offset = NONE;
			cached_glyph->pixels_index = NONE;
			cached_glyph->key.file_index = file_index;
			// The frame count, and the table below, are read this way to match the original's code.
			cached_glyph->last_used_frame = *(long const *)&g_font_cache_frame_count;
			cached_glyph->render_index = NONE;

			hash_table_insert_copy(*(hash_table *const *)&g_font_glyph_lookup_table, &cached_glyph->key, &datum_index);
		}
	}

	return datum_index;
}

// Releases the character and its pixels and unlinks its slot in the font bitmap.
// @retail 0x140cd0
PRIVATE void font_cache_delete_character(long datum_index)
{
	s_font_character *character = font_character_at_index(datum_index);

	font_render_entry_clear(character->render_index);

	if (character->pixels_index != NONE)
	{
		g_font_cache_pixel_allocator->block_delete(character->pixels_index);
	}

	hash_table_remove(g_font_glyph_lookup_table, &character->key);
	record_pool_release(g_font_glyph_records, datum_index);
}

// Tells whether a character has to stay: it was used in this frame or the last one, a header read has
// yet to be processed, or its pixels are still being read.
// @retail 0x140d50
PRIVATE bool font_cache_character_in_use(long datum_index)
{
	s_font_character *character = font_character_at_index(datum_index);
	bool in_use = g_font_cache_frame_count - character->last_used_frame <= k_font_cache_protected_age ||
		character->state == _font_character_state_reading_header_offset ||
		character->state == _font_character_state_reading_header;

	if (character->pixels_index != NONE)
	{
		s_font_pixels *pixels = FONT_PIXELS(character->pixels_index);

		if (!in_use && pixels->ready)
		{
			return false;
		}
		return true;
	}

	return in_use;
}

// Starts reading the offset of the character's header from the table in the font file. The table has one long
// for each character.
// @retail 0x140dc0
PRIVATE void font_cache_character_read_header_offset(s_font_character *character, bool wait)
{
	character->task = font_cache_read(character->key.file_index, &character->header_offset, sizeof(long),
		character->key.character * sizeof(long) + k_font_file_characters_offset, wait ? k_font_waited_read_priority :
			k_font_read_priority, 0, &character->header_offset_ready);
	character->state = _font_character_state_reading_header_offset;
}

// Brings the values of a damaged header into their limits. It also clears the language of the copied fonts, so that
// the next start copies them from the disc again.
// @retail 0x140e40
PRIVATE void font_character_header_verify(s_font_character_header *header)
{
	if (header->width < 0 || header->width > k_maximum_character_dimension ||
		header->height < 0 || header->height > k_maximum_character_dimension ||
		header->pixels_size <= 0 || header->pixels_size > k_maximum_compressed_character_bytes)
	{
		header->width = header->width < 0 ? 0 : header->width > k_maximum_character_dimension ?
			k_maximum_character_dimension : header->width;
		header->height = header->height < 0 ? 0 : header->height > k_maximum_character_dimension ?
			k_maximum_character_dimension : header->height;
		header->pixels_size = header->pixels_size < 1 ? 1 : header->pixels_size > k_maximum_compressed_character_bytes ?
			k_maximum_compressed_character_bytes : header->pixels_size;

		if (global_preferences_globals.current.font_cache_language != NONE)
		{
			global_preferences_globals.current.font_cache_language = NONE;
			global_preferences_globals.dirty = true;
			global_preferences_flush();
		}
	}
}

// Goes on to the header once its offset is there. wait raises the priority of the read and waits for it.
// @retail 0x140f00
PRIVATE void font_cache_character_wait_header_offset(s_font_character *character, bool wait)
{
	if (!character->header_offset_ready && wait)
	{
		async_task_set_priority(character->task, k_font_waited_read_priority);
		async_wait(&character->header_offset_ready);
	}

	if (character->header_offset_ready)
	{
		character->state = _font_character_state_header_offset_ready;
		font_cache_character_read_header(character, wait);
	}
}

// Starts reading the character's header. The offset table counts 16-byte units from the first
// character. The header's pixels_offset counts bytes from the start of the file.
// @retail 0x140f50
PRIVATE void font_cache_character_read_header(s_font_character *character, bool wait)
{
	character->task = font_cache_read(character->key.file_index, &character->header, sizeof(s_font_character_header),
		(character->header_offset + k_font_file_first_character_unit) << k_font_file_unit_shift, wait ?
			k_font_waited_read_priority : k_font_read_priority, 0, &character->header_ready);
	character->state = _font_character_state_reading_header;
}

// Makes the character ready once its header is there. wait raises the priority of the read and waits for it.
// @retail 0x140fc0
PRIVATE void font_cache_character_wait_header(s_font_character *character, bool wait)
{
	if (!character->header_ready && wait)
	{
		async_task_set_priority(character->task, k_font_waited_read_priority);
		async_wait(&character->header_ready);
	}

	if (character->header_ready)
	{
		font_character_header_verify(&character->header);
		character->state = _font_character_state_ready;
	}
}

// Moves the loading of a character's header one step on and returns whether the header is ready.
// @retail 0x141020
PRIVATE bool font_cache_character_update(long datum_index, bool wait)
{
	s_font_character *character = font_character_at_index(datum_index);
	bool result = false;

	switch (character->state)
	{
	case _font_character_state_none:
		font_cache_character_read_header_offset(character, wait);
		break;
	case _font_character_state_reading_header_offset:
		font_cache_character_wait_header_offset(character, wait);
		break;
	case _font_character_state_header_offset_ready:
		font_cache_character_read_header(character, wait);
		break;
	case _font_character_state_reading_header:
		font_cache_character_wait_header(character, wait);
		break;
	}

	if (character->state == _font_character_state_ready)
	{
		result = true;
	}
	return result;
}

// Returns the lookup table's hash of the font file index and character code in an s_font_character_key.
// @retail 0x141090
PRIVATE dword __stdcall font_cache_hash(const void *key)
{
	s_font_character_key const *character_key = (s_font_character_key const *)key;

	return character_key->file_index * k_character_hash_file_multiplier + character_key->character;
}

// Tells the lookup table whether two keys name the same character of the same font file.
// @retail 0x1410b0
PRIVATE bool __stdcall font_cache_compare(const void *key_a, const void *key_b)
{
	s_font_character_key const *first = (s_font_character_key const *)key_a;
	s_font_character_key const *second = (s_font_character_key const *)key_b;

	if (first->file_index == second->file_index && first->character == second->character)
	{
		return true;
	}
	return false;
}

PRIVATE void __stdcall font_cache_pixels_delete(long pixels_index);
PRIVATE bool __stdcall font_cache_pixels_locked(long pixels_index);

// Creates the page allocator for compressed character pixels.
// The fixed-size allocation of the page manager and its block pool is inlined here.
static __forceinline s_page_cache_allocator *font_pixels_memory_create(c_data_allocator *allocator)
{
	s_page_cache_allocator *physical = (s_page_cache_allocator *)allocator->allocate(k_font_pixels_allocator_size);
	physical_memory_allocator_setup(physical, "font pixel data", k_font_pixels_page_count, k_font_pixels_page_shift,
		k_maximum_cached_characters,
		font_cache_pixels_delete, font_cache_pixels_locked, 0, allocator);
	return physical;
}

// Allocates the buffer for compressed pixels, the allocator that hands out its pages and the pixel records.
// Each block of the buffer has a matching record that tracks its read task.
// @retail 0x1410d0
void font_cache_pixels_initialize(void)
{
	byte *buffer = (byte *)VirtualAlloc(NULL, k_font_pixels_size, MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);

	if (!buffer)
	{
		GetLastError();
	}
	g_font_cache_pixel_buffer = buffer;

	g_font_cache_pixel_records = data_new_inlined("font pixel data", k_maximum_cached_characters, sizeof(s_font_pixels),
		k_byte_alignment_bits, g_memory_virtual_allocator);

	s_page_cache_allocator *physical = font_pixels_memory_create(g_memory_virtual_allocator);
	g_font_cache_pixel_allocator = physical;
	// Prefer the span with the greatest age per page. Written this way to match the original's code.
	(*(s_page_cache_allocator *const *)&g_font_cache_pixel_allocator)->choice = _page_cache_frees_greatest_age_per_page;

	data_make_valid_inlined(g_font_cache_pixel_records);
}

// Frees the allocator and the records. The buffer itself stays allocated.
// @retail 0x141190
void font_cache_pixels_dispose(void)
{
	if (g_font_cache_pixel_allocator)
	{
		// This reads g_font_cache_pixel_allocator->allocator by offset to match the original's code.
		(*(c_data_allocator **)((byte *)g_font_cache_pixel_allocator + offsetof(s_page_cache_allocator,
			allocator)))->deallocate(g_font_cache_pixel_allocator);
		g_font_cache_pixel_allocator = NULL;
	}

	if (g_font_cache_pixel_records)
	{
		// Written this way to match the original's code.
		data_dispose(*(s_record_pool *const *)&g_font_cache_pixel_records);
		g_font_cache_pixel_records = NULL;
	}
}

// Unlinks the compressed pixels from their character and releases the pixel record.
// The allocator calls this before it frees the block. The function waits for a read still in progress before
// it does either. Each pass of the wait stores a new count of the pending tasks in async_globals.tasks_added.
// @retail 0x1411e0
PRIVATE void __stdcall font_cache_pixels_delete(long pixels_index)
{
	s_font_character *character = font_character_at_index(FONT_PIXELS(pixels_index)->character_index);

	while (font_cache_pixels_locked(pixels_index))
	{
		async_globals.tasks_added = async_count_pending_tasks();
	}

	character->pixels_index = NONE;
	record_pool_release(g_font_cache_pixel_records, pixels_index);
}

// Returns true while the pixel read is unfinished. The allocator must keep the block until then.
// @retail 0x141290
PRIVATE bool __stdcall font_cache_pixels_locked(long pixels_index)
{
	bool locked = false;
	s_font_pixels *pixels = FONT_PIXELS(pixels_index);

	if (!pixels->ready)
	{
		locked = true;
	}
	return locked;
}

// Gets the compressed pixels of a record, or NULL if they are not there yet. wait raises the priority of the
// read and waits for it.
// @retail 0x1412c0
PRIVATE void *font_cache_pixels_get(long pixels_index, bool wait)
{
	void *result = NULL;

	if (pixels_index != NONE)
	{
		s_font_pixels *pixels = FONT_PIXELS(pixels_index);

		if (!pixels->ready && wait)
		{
			async_task_set_priority(pixels->task, k_font_waited_pixels_priority);
			async_wait(&pixels->ready);
		}

		if (pixels->ready)
		{
			result = font_cache_pixels_get_buffer(pixels_index);
		}
	}

	return result;
}

// Returns true if the character already has a pixel block or gets a new one.
// Starts a read for a new block and waits for it only if wait is set.
// Returns false if the header is not ready or there is no room.
// @retail 0x141350
PRIVATE bool font_cache_character_allocate_pixels(long datum_index, bool wait)
{
	bool result = false;
	s_font_character *character = font_character_at_index(datum_index);

	if (character->pixels_index != NONE)
	{
		result = true;
	}
	else if (character->state == _font_character_state_ready)
	{
		long size = character->header.pixels_size;
		long block_index = physical_memory_allocator_reserve(g_font_cache_pixel_allocator, size,
			k_font_cache_protected_age);

		if (block_index != NONE)
		{
			long pixels_index = datum_new_at_index_with_salt(g_font_cache_pixel_records, block_index);

			if (pixels_index != NONE)
			{
				s_font_pixels *pixels = FONT_PIXELS(pixels_index);
				byte *buffer = font_cache_pixels_get_buffer(pixels_index);

				character->pixels_index = pixels_index;
				pixels->character_index = datum_index;
				pixels->task = font_cache_read(character->key.file_index, buffer, size, character->header.pixels_offset,
					wait ? k_font_waited_read_priority : k_font_read_priority, 0, &pixels->ready);

				if (wait)
				{
					async_wait(&pixels->ready);
				}

				result = true;
			}
		}
	}

	return result;
}

// Returns where a character's compressed pixels start in the buffer.
// @retail 0x141450
PRIVATE byte *font_cache_pixels_get_buffer(long pixels_index)
{
	// The block offset counts pages from the start of the compressed pixel buffer. Written this way to match the original's code.
	return *(byte *const *)&g_font_cache_pixel_buffer +
		(PHYSICAL_BLOCK(pixels_index)->offset << g_font_cache_pixel_allocator->page_shift);
}

// Queues a read from a font file and returns its task. Queues it even when the file could not be opened.
// @retail 0x141480
PRIVATE long font_cache_read(long file_index, void *buffer, long size, dword offset, long priority, dword *bytes_read,
	bool volatile *done)
{
	s_file_handle file;
	/* The copy is there to match the original's code. */
	long read_priority = priority;

	file.handle = INVALID_HANDLE_VALUE;
	if (font_get(file_index))
	{
		file = g_font_loading_storage.entries[file_index].file;
	}

	return async_read_queue_task(file, buffer, size, offset, _async_category_fonts, read_priority, bytes_read, done);
}

// Requests a character ahead of time and returns true if its header and pixels are ready.
// Otherwise lists it for a retry by font_cache_update, unless it is already listed or the
// prediction pool is full.
// @retail 0x1414d0
bool font_cache_predict_character(s_font_prediction_argument font_slot, s_font_prediction_argument character)
{
	bool result = false;
	s_font_cache_flags flags = { false /* wait */, true /* create */ };

	if (!font_cache_get_character_header(font_slot, character, flags))
	{
		s_record_pool_iterator iterator;
		s_font_prediction *prediction;

		iterator.data = g_font_cache_predictions;
		iterator.index = NONE;
		while ((prediction = (s_font_prediction *)data_iterator_next_inlined(&iterator)) != NULL)
		{
			if (prediction->font_slot == font_slot && prediction->character == character)
			{
				break;
			}
		}

		if (!prediction)
		{
			long datum_index = record_pool_allocate(g_font_cache_predictions);
			if (datum_index != NONE)
			{
				prediction = &((s_font_prediction *)g_font_cache_predictions->data)[datum_index & k_record_pool_index_mask];
				prediction->font_slot = font_slot;
				prediction->character = character;
			}
		}
	}
	else
	{
		result = true;
	}

	return result;
}
