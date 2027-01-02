/* Animation graphs can request a clip in advance or wait for it on demand. Each cache block holds
   one resource in consecutive 2 KB pages. The cache tracks one read per block and queues advance
   requests for later attempts. Activation clears any requests left in the queue. */

#ifndef ANIMATION_CACHE_H
#define ANIMATION_CACHE_H

#include "base_definitions.h"
#include "layout_checks.h"

/* Urgency selects a row of g_animation_cache_priorities. */
enum e_animation_cache_priority
{
	_animation_priority_now = 0,  /* the game waits for it */
	_animation_priority_urgent = 1,
	_animation_priority_predicted = 2,
	k_animation_priority_count = 3,
};

struct s_page_cache_allocator;
struct s_record_pool;

/* A piece of an animation graph's data that the cache reads as a whole. A clip stores the index of its
   resource and its offset there.
   The resource gives its byte size and location in the cache files. Its block index is NONE until
   allocation and can refer to a block whose read is still in progress. */
struct s_cache_resource
{
	long read_tag; /* animation_cache_load_begin copies it over the clip name. The file queue receives neither. */
	long size; /* bytes before rounding up to whole sectors */
	dword location; /* top two bits select the cache file, low 30 bits give the byte offset */
	long block_index;
	bool streamed; /* the graph queues advance reads only for streamed resources */
	byte unknown11[3];
};
CHECK_SIZE(s_cache_resource, 0x14);
CHECK_OFFSET(s_cache_resource, block_index, 0xc);

/* Each block has a load at the same index in g_animation_cache_loads. The done flag records completion.
   The handle is NONE before the read starts and after animation_cache_load_wait clears it.
   In both load and request records, the salt forms the high 16 bits of the pool handle.
   A changed salt lets the pool recognize an old handle after it reuses a slot. */
struct s_animation_cache_load
{
	short salt;
	short unknown02;
	bool done;
	byte unknown05[3];
	long handle; /* asynchronous file read task, separate from the block handle */
	s_cache_resource *resource;
};
CHECK_SIZE(s_animation_cache_load, 0x10);

/* A queued request holds its priority until it leaves g_animation_cache_requests. */
struct s_animation_cache_request
{
	short salt;
	short unknown02;
	long priority; /* e_animation_cache_priority */
	s_cache_resource *resource;
};
CHECK_SIZE(s_animation_cache_request, 0xc);

/* How the cache treats a read of one urgency. It backdates the new block by age cache ticks
   so the block normally counts as older when space runs low.
   If the backdated time plus the age limit is negative, the unsigned comparison treats the block
   as recent. While it makes room for the read, it protects existing blocks up to minimum_age ticks old. */
struct s_animation_cache_priority
{
	long read_priority; /* priority passed to the file queue, distinct from e_animation_cache_priority */
	long age;
	long minimum_age; /* A block must be older than this to make room for the read. */
};
CHECK_SIZE(s_animation_cache_priority, 0xc);

/* Initialization creates the arrays. The cache accepts advance requests between animation_cache_activate
   and animation_cache_deactivate. */
extern bool g_animation_cache_initialized;
extern bool g_animation_cache_active;

/* The allocator that divides the cache's memory into pages and blocks. It holds none of the animation data. */
extern s_page_cache_allocator *g_animation_cache_physical_memory;
extern s_record_pool *g_animation_cache_loads;
extern s_record_pool *g_animation_cache_requests;

/* Return the queued request handle, or NONE if absent or already assigned a block. */
long animation_cache_find_request(s_cache_resource *resource);

/* Queue an urgent or predicted read if space permits. Do nothing while the cache is inactive.
   Duplicates keep their priority. For a block already allocated, limit its age even if the read
   is still pending. */
void animation_cache_request_resource(s_cache_resource *resource, bool urgent);

/* Wait for the read to finish and return the start of the cache block, even after a short read.
   If the resource has no block yet, remove any queued request before starting the read.
   The caller supplies the clip name, but the file queue never receives it. */
void *animation_cache_get_resource(s_cache_resource *resource, long name);

/* Allocate the cache's memory for a stage of e_game_memory_stage and give the allocator its 2 KB pages.
   The cache has 4 MB up to and including _game_memory_stage_shared and 3 MB in the campaign stages.
   Does nothing before the allocator is created. */
void __stdcall animation_cache_memory_initialize(long stage);

/* Takes the pages back from the allocator, which frees every block. The memory itself is not freed here. */
void __fastcall animation_cache_memory_dispose(void);

/* Creates the arrays of loads and requests and the allocator, which has no pages until
   animation_cache_memory_initialize. */
void __fastcall animation_cache_initialize(void);

/* Release the load and request pools and their page allocator if initialized. */
void __fastcall animation_cache_dispose(void);

/* If initialized and inactive, starts streaming with empty pools. */
void __fastcall animation_cache_activate(void);

/* If active and initialized, stops streaming, frees all blocks and invalidates both pools. */
void __fastcall animation_cache_deactivate(void);

/* Advance the cache clock and retry queued reads, urgent ones first.
   Do nothing while the cache is inactive. */
void __fastcall animation_cache_update(void);

#endif
