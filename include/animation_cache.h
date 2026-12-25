/* The animation cache, which streams the resources of the animation graphs from the cache files into a memory
   of its own (animation_cache.cpp). That memory is managed by g_animation_cache_physical_memory;
   g_animation_cache_loads has one load for each of its blocks, and g_animation_cache_requests holds the
   resources that wait to be loaded. */

#ifndef ANIMATION_CACHE_H
#define ANIMATION_CACHE_H

#include "base_definitions.h"
#include <stddef.h>

/* The resource gives its byte size and location in the cache files. Its block index is NONE until
   allocation and can refer to a block whose read is still in progress. */
struct s_cache_resource
{
	long unknown00; /* animation_cache_load_begin copies it but does not use it */
	long size;
	dword location;
	long block_index;
	bool streamed;
	byte unknown11[3];
};
typedef char assert_cache_resource_size[(sizeof(s_cache_resource) == 0x14) ? 1 : -1];
typedef char assert_cache_resource_block_index[(offsetof(s_cache_resource, block_index) == 0xc) ? 1 : -1];

/* Each block has a load at the same index in g_animation_cache_loads. The done flag records completion.
   The handle is NONE before the read starts and after animation_cache_load_wait clears it. */
struct s_animation_cache_load
{
	short salt;
	short unknown02;
	bool done;
	byte unknown05[3];
	long handle;
	s_cache_resource *resource;
};
typedef char assert_animation_cache_load_size[(sizeof(s_animation_cache_load) == 0x10) ? 1 : -1];

/* A queued request holds its priority until it leaves g_animation_cache_requests. */
struct s_animation_cache_request
{
	short salt;
	short unknown02;
	long priority;
	s_cache_resource *resource;
};
typedef char assert_animation_cache_request_size[(sizeof(s_animation_cache_request) == 0xc) ? 1 : -1];

/* Priorities 0, 1 and 2 cover immediate, urgent and predicted reads. The cache dates the new block's
   last use back by age ticks. The physical_memory_allocator_reserve function protects existing blocks
   whose age is at most allocation_limit ticks. */
struct s_animation_cache_priority
{
	long read_priority;
	long age;
	long allocation_limit;
};
typedef char assert_animation_cache_priority_size[(sizeof(s_animation_cache_priority) == 0xc) ? 1 : -1];

/* Initialization creates the arrays. The cache accepts advance requests between animation_cache_activate
   and animation_cache_deactivate. */
extern bool g_animation_cache_initialized;
extern bool g_animation_cache_active;

long animation_cache_find_request(s_cache_resource *resource);
void animation_cache_request_resource(s_cache_resource *resource, bool urgent);
void *animation_cache_get_resource(s_cache_resource *resource, long name);

struct s_physical_object;
struct s_record_pool;

/* Allocates the cache's memory, 4 MB up to stage 1 and 3 MB from stage 2 on, and gives the allocator its
   pages of 2 KB. */
void __stdcall animation_cache_memory_initialize(long stage);

/* Takes the pages back from the allocator, which frees every block. The memory itself is not freed here. */
void __fastcall animation_cache_memory_dispose(void);

/* Creates the arrays of loads and requests and the allocator, which has no pages until
   animation_cache_memory_initialize. */
void __fastcall animation_cache_initialize(void);

void __fastcall animation_cache_dispose(void);

/* Starts streaming, with no loads and no requests. */
void __fastcall animation_cache_activate(void);

/* Stops streaming: frees every block and marks the arrays as not valid. */
void __fastcall animation_cache_deactivate(void);

void __fastcall animation_cache_update(void);

extern s_physical_object *g_animation_cache_physical_memory;
extern s_record_pool *g_animation_cache_loads;
extern s_record_pool *g_animation_cache_requests;

#endif
