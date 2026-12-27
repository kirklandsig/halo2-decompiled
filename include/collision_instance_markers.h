/* Two shapes through which the physics engine reaches the instances of the level's geometry in a cluster: the
   collection of all of them, and the marker that stands for a single one. */

#ifndef COLLISION_INSTANCE_MARKERS_H
#define COLLISION_INSTANCE_MARKERS_H

#include "havok_object_base.h"

enum { k_marker_collection_kind = 2 };
#define k_havok_collision_allocation_tag 0x22

/* The base of the shapes in this file. The queries that they do not support stop the program at a breakpoint
   instruction. */
struct c_havok_shape_collection_base : c_havok_object_base
{
	virtual void *get_type_descriptor();

	static __forceinline __declspec(noreturn) void unsupported_query() { __asm { int 3 } __assume(0); }
};

/* Each marker starts with one reference and keeps the address of the level section. */
struct c_marker_base : c_havok_shape_collection_base
{
	dword user_value;
	dword level_section;

	c_marker_base(dword section_address)
	{
		level_section = section_address;
		reference_count = 1;
		user_value = 0;
	}

	void operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block,
			((c_havok_object_base *)block)->size_and_flags, k_havok_collision_allocation_tag);
	}
};

class c_collision_marker_callback;

/* The cluster trace puts one collection in the instance tree for the duration of the query. */
struct c_marker_collection : c_marker_base
{
	dword cluster; /* address of the level cluster */

	c_marker_collection(dword cluster_address, dword section_address) : c_marker_base(section_address)
	{
		cluster = cluster_address;
	}

	virtual long shape_kind() { return k_marker_collection_kind; }
	virtual void get_bounds() { unsupported_query(); }
	virtual void reach() { __asm { int 3 } __assume(0); }
	virtual void cast_ray() { __asm { int 3 } __assume(0); }
	virtual void collect_hits() { __asm { int 3 } __assume(0); }
	virtual void child_count() { __asm { int 3 } __assume(0); }
	virtual void first_key() { __asm { int 3 } __assume(0); }
	virtual void next_key() { __asm { int 3 } __assume(0); }

	struct c_marker_object;

	/* Builds one instance marker in the caller's memory. */
	virtual c_marker_object *create(dword instance_index, void *memory);
	virtual long child_collision_filter_key(long unused) { return 0; }
};

/* A placeholder child shape that forwards each candidate node from the instance tree to the callback. */
struct c_marker_collection::c_marker_object : c_marker_base
{
	dword instance_index;

	c_marker_object(dword instance, dword section_address) : c_marker_base(section_address)
	{
		instance_index = instance;
	}

	virtual void *get_type_descriptor();
	virtual void shape_kind() { unsupported_query(); }
	virtual void get_bounds() { unsupported_query(); }
	virtual void reach() { unsupported_query(); }
	virtual void cast_ray() { unsupported_query(); }

	/* Passes the query node (context) to the callback with a hit fraction of 1. The callback reads the
	   instance index from that node and tests the actual geometry. query goes unused. */
	virtual void collision_marker_report_hit(
		void const *query, void const *context, c_collision_marker_callback *callback);
};

#endif
