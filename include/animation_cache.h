/* The animation cache, which streams the resources of the animation graphs from the cache files into a memory
   of its own (animation_cache.cpp). That memory is managed by g_animation_cache_physical_memory;
   g_animation_cache_loads has one load for each of its blocks, and g_animation_cache_requests holds the
   resources that wait to be loaded. */

#ifndef ANIMATION_CACHE_H
#define ANIMATION_CACHE_H

#include "base_definitions.h"
#include <stddef.h>

/* a resource that the cache streams: its size, where its data lies in the cache files, and the block of the
   cache that holds it, or NONE while it is not loaded */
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

/* a load of a resource into its block (g_animation_cache_loads, at the block's own index): the handle of the
   read, or NONE once it has been waited for, and whether the read is done */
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

/* a request to load a resource (g_animation_cache_requests) */
struct s_animation_cache_request
{
	short salt;
	short unknown02;
	long priority;
	s_cache_resource *resource;
};
typedef char assert_animation_cache_request_size[(sizeof(s_animation_cache_request) == 0xc) ? 1 : -1];

/* The settings of a request's priority (0 is needed now, 1 urgent, 2 predicted): the priority of its read,
   how many ticks ago its block then counts as last used, and how many ticks another block must have been
   unused before it may be freed to make room (physical_memory_allocator_reserve). */
struct s_animation_cache_priority
{
	long read_priority;
	long age;
	long allocation_limit;
};
typedef char assert_animation_cache_priority_size[(sizeof(s_animation_cache_priority) == 0xc) ? 1 : -1];

/* whether the arrays of the cache exist, and whether it streams resources, which it does only between
   animation_cache_activate and animation_cache_deactivate */
extern bool g_animation_cache_initialized;
extern bool g_animation_cache_active;

long animation_cache_find_request(s_cache_resource *resource);
void animation_cache_request_resource(s_cache_resource *resource, bool urgent);
void *animation_cache_get_resource(s_cache_resource *resource, long name);

#endif
