/* The sound cache (sound_cache.cpp), which keeps the chunks of sound data that are in use or were used lately
   in memory. Each chunk takes a block of the cache's allocator and the entry of g_sound_cache_entries with
   the same index. */

#ifndef SOUND_CACHE_H
#define SOUND_CACHE_H

#include "base_definitions.h"
#include "data_array.h"

/* This 12-byte record locates a variable-sized chunk of sound data in the map's cache file. */
struct s_sound_chunk
{
	dword file_offset;
	union
	{
		dword size_flags;	/* SOUND_CHUNK_SIZE */
		struct
		{
			dword unknown04 : 31;
			dword transition_boundary : 1;	/* a loop can go on to its next phase after this chunk */
		};
	};
	long cache_index;	/* the cache entry that holds the chunk, or NONE */
};

/* the size of a chunk in bytes, the low 30 bits of size_flags */
#define SOUND_CHUNK_SIZE(chunk) ((chunk)->size_flags & 0x3fffffff)

/* An entry of g_sound_cache_entries (16 bytes). loaded is set by the file read when it is done, used when the
   loaded chunk is first asked for. An entry with a lock_count or a reference_count stays in the cache.
   owner is the tag index of the sound for which the chunk was loaded. */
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

/* a block of the cache's allocator (s_physical_block in physical_memory.h, 24 bytes); offset is its first
   page */
struct s_sound_cache_page
{
	byte unknown00[8];
	long offset;
	byte unknown0c[8];
	dword last_used;
};

/* The allocator of the cache's memory, as the cache reads it (s_page_cache_allocator in physical_memory.h). A page
   has 1 << page_shift bytes, and time is a clock that advances once a frame. */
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

// the cache entry for a chunk's cache_index
#define SOUND_CACHE_ENTRY(index) (&((s_sound_cache_entry *)g_sound_cache_entries->data)[(index) & 0xffff])
// the allocator's block for a chunk's cache_index
#define SOUND_CACHE_PAGE(index) (&((s_sound_cache_page *)g_sound_cache_allocator->pages->data)[(index) & 0xffff])

/* What sound_cache_chunk_acquire_page is asked to do with a chunk. */
enum
{
	_sound_cache_load_bit = 1,
	_sound_cache_lock_bit = 2
};

enum e_sound_chunk_access_flag
{
	_sound_cache_wait_flag = 0x1,	/* for the read of the chunk */
	_sound_cache_load_flag = 1 << _sound_cache_load_bit,	/* load a missing chunk for its owner */
	_sound_cache_lock_flag = 1 << _sound_cache_lock_bit	/* lower lock_count of the entry to release it */
};

/* What sound_cache_chunk_acquire_page returns: 0 for a chunk that has no entry. */
enum e_sound_cache_result
{
	_sound_cache_loading_flag = 0x1,
	_sound_cache_in_memory_flag = 0x2,
	_sound_cache_locked_flag = 0x4
};

dword __stdcall sound_cache_chunk_acquire_page(long owner, s_sound_chunk *chunk, dword flags);
byte *sound_cache_chunk_get_data(s_sound_chunk *chunk);

void __fastcall sound_cache_initialize(void);

/* Empties the cache when a map is unloaded. It waits for busy chunks, but no more than five seconds for
   all of them together; after that they are freed as well. */
void __fastcall sound_cache_unload_map(void);

void __fastcall sound_cache_new_frame(void);

#endif
