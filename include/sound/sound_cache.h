/* The sound cache reads chunks of a sound from the map as playback needs them.
   A chunk's cache index identifies both its entry and the block of pages holding its samples. */

#ifndef SOUND_CACHE_H
#define SOUND_CACHE_H

#include "base_definitions.h"
#include "data_array.h"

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
	_sound_cache_lock_flag = 1 << _sound_cache_lock_bit	/* take a lock even if the read is pending */
};

/* What sound_cache_chunk_acquire_page tells about a chunk. A lock can be held while the read is still
   in progress. */
enum e_sound_cache_result
{
	_sound_cache_loading_flag = 0x1,
	_sound_cache_read_finished_flag = 0x2,
	_sound_cache_locked_flag = 0x4
};

#define k_sound_chunk_size_mask 0x3fffffff

/* A piece of a sound's samples in the cache file. The sound globals keep a run of these for each
   permutation (a variation of a sound). */
struct s_sound_chunk
{
	dword file_offset;  /* Cache file location passed to the read queue. */
	union
	{
		dword size_flags;	/* Low 30 bits give the byte count. */
		struct
		{
			dword unknown04 : 31;	/* The low 30 bits hold the byte count. The use of bit 30 is unknown. */
			dword transition_boundary : 1;	/* a loop can go on to its next phase after this chunk */
		};
	};
	long cache_index;	/* the cache entry that holds the chunk, or NONE */
};

/* One chunk in the cache. A pending read or either nonzero count protects the entry from eviction until
   the map unload timeout. */
struct s_sound_cache_entry
{
	short salt;
	byte volatile read_finished;  /* The read queue sets this on completion. */
	byte used;             /* Set on the first acquisition after loading. */
	byte lock_count;
	byte reference_count;
	word unknown06;
	long owner;            /* Tag index of the sound that requested the read. */
	s_sound_chunk *chunk;
};

/* The sound cache's view of s_physical_block, a run of consecutive pages that holds one chunk. */
struct s_sound_cache_page
{
	byte unknown00[8];
	long offset;  /* First page relative to g_sound_cache_memory. */
	byte unknown0c[8];
	dword last_used;  /* Allocator clock at the last acquisition. */
};

/* The part of s_page_cache_allocator used to locate and age cached sounds. */
struct s_sound_cache_allocator
{
	byte unknown00[0x34];
	long page_shift;  /* A page holds 1 << page_shift bytes. */
	dword time;        /* Advances once per frame. */
	byte unknown3c[0x28];
	s_record_pool *pages;  /* One record per block of consecutive pages. */
};

extern s_record_pool *g_sound_cache_entries;
extern dword g_sound_cache_memory;
extern s_sound_cache_allocator *g_sound_cache_allocator;

#define SOUND_CHUNK_SIZE(chunk) ((chunk)->size_flags & k_sound_chunk_size_mask)

/* The entry of a cached chunk and the block of pages with its samples, by the chunk's cache index.
   The index must not be NONE. */
#define SOUND_CACHE_ENTRY(index) \
	(&((s_sound_cache_entry *)g_sound_cache_entries->data)[(index) & k_record_pool_index_mask])
#define SOUND_CACHE_PAGE(index) \
	(&((s_sound_cache_page *)g_sound_cache_allocator->pages->data)[(index) & k_record_pool_index_mask])

/* Returns the e_sound_cache_result flags of a chunk, or zero if it has no entry. flags
   (e_sound_chunk_access_flag) can also ask to load the chunk, lock it or wait for its read. Loading a
   missing chunk requires both the load flag and a sound tag other than NONE as owner. Each call counts
   as a use of the entry. The caller releases a lock by decrementing lock_count. */
dword __stdcall sound_cache_chunk_acquire_page(long owner, s_sound_chunk *chunk, dword flags);

/* Returns the chunk's buffer and counts a reference to it, up to 255. The chunk must have a cache index.
   The read can still be in progress. The caller decrements reference_count when done. */
byte *sound_cache_chunk_get_data(s_sound_chunk *chunk);

/* Allocates the entry pool, page allocator and three megabytes of sample storage. */
void __fastcall sound_cache_initialize(void);

/* Empties the cache when a map is unloaded. All busy chunks share a five-second wait.
   When time runs out the cache frees them too. */
void __fastcall sound_cache_unload_map(void);

/* Advances the page clock and clears this frame's failed allocation sizes. */
void __fastcall sound_cache_new_frame(void);

#endif
