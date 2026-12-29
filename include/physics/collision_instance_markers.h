/* Two shapes through which the physics engine reaches the instances of the level's geometry in a cluster: the
   collection of all of them, and the marker that stands for a single one. */

#ifndef COLLISION_INSTANCE_MARKERS_H
#define COLLISION_INSTANCE_MARKERS_H

#include "physlib_object_base.h"
#include "physlib_shape_type_names.h"

/* The memory tag of these shapes and of the collision filter in contact_rule_filter.h. */
#define k_physlib_collision_allocation_tag 0x22

/* The base of the shapes in this file. c_physlib_shape_collection in physlib_shape_collection.h and the group filter
   in pair_filter_class.h also derive from it. The queries that the shapes in this file do not support stop the
   program at a breakpoint instruction, through unsupported_query or written out. */
struct c_physlib_shape_collection_base : c_physlib_object_base
{
	virtual void *get_type_descriptor();

	static __forceinline __declspec(noreturn) void unsupported_query() { __asm { int 3 } __assume(0); }
};

/* The common base of the collection and the marker. Each starts with one reference and keeps the address of
   the level section. */
struct c_marker_base : c_physlib_shape_collection_base
{
	dword user_value; /* always 0 here */
	dword level_section; /* address of the loaded s_structure_bsp_tag */

	c_marker_base(dword section_address)
	{
		level_section = section_address;
		reference_count = 1;
		user_value = 0;
	}

	void operator delete(void *block)
	{
		g_physlib_memory_allocator->release_block((long)block,
			((c_physlib_object_base *)block)->size_and_flags, k_physlib_collision_allocation_tag);
	}
};

struct s_node;
class c_collision_marker_callback;

/* The instances of the level's geometry in one cluster, as the children of one shape. The cluster trace
   (collision_cluster_trace.cpp) puts one in the instance tree for as long as its query lasts. */
struct c_marker_collection : c_marker_base
{
	dword cluster; /* address of the s_level_cluster */

	c_marker_collection(dword cluster_address, dword section_address) : c_marker_base(section_address)
	{
		cluster = cluster_address;
	}

	virtual long shape_kind() { return _physlib_shape_type_collection; }
	virtual void get_bounds() { unsupported_query(); }
	virtual void reach() { __asm { int 3 } __assume(0); }
	virtual void cast_ray() { __asm { int 3 } __assume(0); }
	virtual void collect_hits() { __asm { int 3 } __assume(0); }
	virtual void child_count() { __asm { int 3 } __assume(0); }
	virtual void first_key() { __asm { int 3 } __assume(0); }
	virtual void next_key() { __asm { int 3 } __assume(0); }

	struct c_marker_object;

	/* Builds the marker of one instance in the caller's memory and returns it. */
	virtual c_marker_object *create(dword instance_index, void *memory);
	virtual long child_collision_filter_key(long unused) { return 0; }
};

/* The marker of one instance, a child shape without geometry. It passes the instance that the ray may hit on to the
   callback, which does the real test. */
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

	/* Passes the node to the callback with a hit fraction of 1, the end of the ray. The callback reads the
	   instance index from the node and tests the actual geometry. The ray goes unused. */
	virtual void collision_marker_report_hit(
		void const *ray, s_node const *node, c_collision_marker_callback *callback);
};

#endif
