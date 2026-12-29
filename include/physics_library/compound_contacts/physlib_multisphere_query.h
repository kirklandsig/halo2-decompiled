/* A multisphere is a shape made of up to eight spheres. c_physlib_multisphere_agent tests each sphere
   at its own world position against the other shape. It saves a sphere index and child agent
   for each sphere the dispatcher can pair with that shape.
   Each query reuses one temporary s_physlib_sphere_body to test one sphere at a time. */

#ifndef PHYSLIB_MULTISPHERE_QUERY_H
#define PHYSLIB_MULTISPHERE_QUERY_H

#include "physlib_object_base.h"
#include "physlib_shape_type_names.h"
#include "physlib_wrapped_shape_queries.h"
#include "physlib_transform_agent.h"
#include "physlib_sized_reference.h"
#include "physics_allocator.h"
#include "physlib_matrix_compare.h"

/* Each query reuses a temporary sphere, setting its radius before testing each child. This view of
   c_physlib_sphere_shape in physlib_sphere_shape.cpp has only its kind, its fields and the constructor to match the
   original's code. */
#define c_physlib_child_sphere_view c_physlib_sphere_shape
class c_physlib_child_sphere_view : public c_physlib_object_base
{
public:
	c_physlib_child_sphere_view(real sphere_radius);
	virtual long type();
	long user_value;
	real radius;
};
#undef c_physlib_child_sphere_view

enum
{
	k_physlib_transform_translation_column = 3,
	k_physlib_sphere_radius_lane = 3
};

/* The parent shape stores each local center in xyz and its radius in w. */
struct s_physlib_multisphere : c_physlib_object_base
{
	long user_value;
	long sphere_count;
	__m128 spheres[k_physlib_multisphere_capacity];
};

/* The dispatcher returns one of these agents per accepted sphere. The first entry marks
   the destructor. The parent calls cleanup to release the child agent.
   is_swapped reports whether the agent reverses the two bodies. */
class c_physlib_child_agent
{
public:
	virtual void destroy() {}
	virtual void get_penetrations(void const *, void const *, void const *, void *) {}
	virtual void get_closest_points(void const *, void const *, void const *, void *) {}
	virtual void linear_cast(void const *, void const *, void const *, void *, void *) {}
	virtual void process_collision(void const *, void const *, void const *, void *) {}
	virtual void cleanup() {}
	virtual void is_swapped(bool *) {}
	virtual void update_filter(void const *, void const *, void const *) {}
};

/* The agent keeps the original index even when the dispatcher skips earlier spheres. */
struct s_physlib_sphere_entry
{
	long sphere_index;
	c_physlib_child_agent *agent;
};

struct s_physlib_dispatch;

/* The high bit of the capacity protects the four embedded entries from being freed. */
struct s_physlib_entry_storage
{
	s_physlib_sphere_entry *entries;
	long entry_count;
	long capacity_and_flags;
	s_physlib_sphere_entry embedded[k_physlib_child_agent_capacity];

	s_physlib_entry_storage() : entries(embedded), entry_count(0),
		capacity_and_flags(k_physlib_child_agent_inline_storage) {}
	~s_physlib_entry_storage()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
			physlib_allocator()->release(entries,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_sphere_entry),
				k_physlib_array_block_tag);
	}
};

/* Agent construction preserves the allocation header and leaves the reference count untouched. */
class c_physlib_agent_base : public c_sized_reference_base
{
public:
	static void *operator new(unsigned int size)
	{
		c_physlib_agent_base *object = (c_physlib_agent_base *)g_physlib_block_allocator->allocate_block(size,
			k_physlib_pair_agent_memory_class);
		object->size_and_flags = (unsigned short)size;
		return object;
	}
	static void __cdecl operator delete(void *object)
	{
		g_physlib_block_allocator->release_block(object, ((c_physlib_agent_base *)object)->size_and_flags,
			k_physlib_pair_agent_memory_class);
	}
	void *contact_manager;
	c_physlib_agent_base(void *manager) :
		c_sized_reference_base(c_physlib_referenced_object::preserve_reference()), contact_manager(manager) {}
};

/* Overlap, distance and contact queries visit entries in order. Each entry's sphere_index selects the
   center and radius. The child key counts down independently from entry_count - 1 to zero. */
class c_physlib_multisphere_agent : public c_physlib_agent_base
{
public:
	c_physlib_multisphere_agent(s_physlib_transform_agent_side const *multisphere_body,
		s_physlib_child_query_body const *other_body, s_physlib_dispatch *const *input, void *manager);

	/* Tests the stored spheres for overlap with the other body.
	   The first child whose collector requests a stop ends the query. */
	virtual void physlib_multisphere_agent_penetrations(s_physlib_transform_agent_side const *multisphere_body,
		s_physlib_transform_agent_side const *other_body, void const *input, void *collector);
	virtual void physlib_multisphere_agent_closest_points(s_physlib_transform_agent_side const *multisphere_body,
		s_physlib_transform_agent_side const *other_body, void const *input, void *collector);

	/* Sweeps one sphere per entry against the other body.
	   Every cast uses the first agent. The descending key also selects the sphere, even if
	   setup skipped a sphere. The optional start collector receives contacts before motion. */
	virtual void physlib_multisphere_agent_linear_cast(s_physlib_transform_agent_side const *multisphere_body,
		s_physlib_transform_agent_side const *other_body, void const *input, void *collector, void *start_collector);
	virtual void physlib_multisphere_agent_collect_contacts(s_physlib_transform_agent_side const *multisphere_body,
		s_physlib_transform_agent_side const *other_body, void const *input, void *collision_output);

	/* Release the child agents and then this agent. */
	virtual void cleanup();
	virtual void is_swapped(bool *result) { *result = false; }

	/* A filter change leaves the saved entries alone. */
	virtual void update_filter(s_physlib_child_query_body const *, void const *, void const *) {}

	s_physlib_entry_storage agents;
};

/* The query supplies a parent and placement, then fills in the shape and key for each test. */
struct s_physlib_sphere_body : s_physlib_child_query_body
{
	s_physlib_sphere_body(s_physlib_transform_agent_side const *multisphere_body,
		s_physlib_transform_agent_placement const *sphere_placement)
	{
		parent = (s_physlib_child_query_body const *)multisphere_body;
		placement = sphere_placement;
	}
};

/* The overlap collector can stop the query after any child. */
struct s_physlib_stop_collector
{
	void const *vtable;
	bool early_out;
	bool get_early_out() const { return early_out; }
};

/* Rotate the local center into world axes. The caller reads the radius separately from point's fourth lane. */
inline void physlib_rotate(__m128 &out, s_extent_transform const &rotation, __m128 const &point)
{
	__m128 x = _mm_mul_ps(rotation.columns[0], _mm_shuffle_ps(point, point, k_physlib_splat_x));
	__m128 y = _mm_mul_ps(rotation.columns[1], _mm_shuffle_ps(point, point, k_physlib_splat_y));
	__m128 z = _mm_mul_ps(rotation.columns[2], _mm_shuffle_ps(point, point, k_physlib_splat_z));
	out = _mm_add_ps(_mm_add_ps(x, y), z);
}

inline void physlib_set_add(__m128 &out, __m128 const &translation, __m128 const &offset)
{
	out = _mm_add_ps(translation, offset);
}

#endif
