/* SOUND_CACHE.H: the sound cache (src/sound_cache.cpp): sound data
   chunks are paged into cache pages, and g_sound_cache_entries tracks one 16-byte entry per
   page */

#ifndef SOUND_CACHE_H
#define SOUND_CACHE_H

#include "base_definitions.h"
#include "data_array.h"

/* a chunk of sound data in the cache file (12 bytes) */
struct s_sound_chunk
{
	dword file_offset;
	dword size_flags;	/* the low 30 bits are the size */
	long cache_index;	/* the cache entry (g_sound_cache_entries) holding the chunk, or NONE */
};

/* an entry of g_sound_cache_entries (16 bytes) */
struct s_sound_cache_entry
{
	short salt;
	byte volatile loaded;
	byte used;
	byte lock_count;
	byte reference_count;
	word unknown06;
	long owner;
	s_sound_chunk *chunk;
};

/* an entry of the cache page array (24 bytes) */
struct s_sound_cache_page
{
	byte unknown00[8];
	long offset;
	byte unknown0c[8];
	dword last_used;
};

/* the cache page allocator */
struct s_sound_cache_allocator
{
	byte unknown00[0x34];
	long page_shift;
	dword time;
	byte unknown3c[0x28];
	s_record_pool *pages;
};

extern s_record_pool *g_sound_cache_entries;
extern dword g_sound_cache_memory;
extern s_sound_cache_allocator *g_sound_cache_allocator;

// Select the cache entry by the low half of the chunk handle.
#define SOUND_CACHE_ENTRY(index) (&((s_sound_cache_entry *)g_sound_cache_entries->data)[(index) & 0xffff])
// Select a page from the page pool owned by this cache.
#define SOUND_CACHE_PAGE(index) (&((s_sound_cache_page *)g_sound_cache_allocator->pages->data)[(index) & 0xffff])

dword __stdcall sound_cache_chunk_acquire_page(long owner, s_sound_chunk *chunk, dword flags);
byte *sound_cache_chunk_get_data(s_sound_chunk *chunk);

#endif
