#ifndef HAVOK_MULTISPHERE_QUERY_H
#define HAVOK_MULTISPHERE_QUERY_H
#include "havok_bsp_surface_keys.h"
#include "havok_wrapped_shape_queries.h"
#include "havok_transform_agent.h"
#include "havok_sized_reference.h"
#include "physics_allocator.h"

// Same external constructor and prefix used by havok_component_closest_point.cpp.
class c_havok_sphere_shape : public c_a
{
public:
	c_havok_sphere_shape(real radius_);
	virtual long type();
	long user_value;
	real radius;
};

// The six-vector motion state already modelled in c_havok_transform_agent.h.
// A multisphere shape has its count at +0xc and sphere vectors at +0x10.
struct s_havok_multisphere : c_a
{
	long user_value;
	long sphere_count;
	__m128 spheres[8];
};

// The same child-agent interface used by havok_tree_agent_contacts_and_cast.cpp. These view
// methods are only used through an existing object's virtual dispatch.
class c_havok_child_agent
{
public:
	virtual void slot_0() {}
	virtual void slot_1(void const *, void const *, void const *, void *) {}
	virtual void slot_2(void const *, void const *, void const *, void *) {}
	virtual void slot_3(void const *, void const *, void const *, void *, void *) {}
	virtual void slot_4(void const *, void const *, void const *, void *) {}
	virtual void slot_5() {}
	virtual void slot_6(bool *) {}
	virtual void slot_7(void const *, void const *, void const *) {}
};

struct s_havok_sphere_entry
{
	long sphere_index;
	c_havok_child_agent *agent;
};

struct s_havok_dispatch;
struct s_havok_entry_storage
{
	s_havok_sphere_entry *entries;
	long entry_count;
	long capacity_and_flags;
	s_havok_sphere_entry embedded[4];

	s_havok_entry_storage() : entries(embedded), entry_count(0), capacity_and_flags(0x80000004) {}
	~s_havok_entry_storage()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
			havok_allocator()->release(entries, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_sphere_entry), 0x12);
	}
};
// Agent construction preserves the allocation header; unlike the normal
// reference constructor it does not initialize the count (retail 2e8a40).
class c_havok_agent_base : public c_sized_reference_base
{
public:
	static void *operator new(unsigned int size)
	{
		c_havok_agent_base *object = (c_havok_agent_base *)g_havok_block_allocator->allocate_block(size, 0x1a);
		object->memory_size = (unsigned short)size;
		return object;
	}
	static void __cdecl operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object, ((c_havok_agent_base *)object)->memory_size, 0x1a);
	}
	void *contact_manager;
	c_havok_agent_base(void *manager) : c_sized_reference_base(c_havok_referenced_object::preserve_reference()), contact_manager(manager) {}
};
class c_havok_multisphere_agent : public c_havok_agent_base
{
public:
	c_havok_multisphere_agent(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager);
	virtual void havok_multisphere_agent_penetrations(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void havok_multisphere_agent_closest_points(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void havok_multisphere_agent_linear_cast(s_havok_child_query_body const *a, void const *b, void const *input, void *collector, void *start_collector);
	virtual void havok_multisphere_agent_collect_contacts(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void cleanup();
	virtual void is_symmetric(bool *result) { *result = false; }
	virtual void update_filter(s_havok_child_query_body const *, void const *, void const *) {}

	s_havok_entry_storage agents;
};

// A query side for a sphere belonging to its parent shape.
struct s_havok_sphere_body : s_havok_child_query_body
{
	s_havok_sphere_body(s_havok_child_query_body const *parent_, void const *placement_)
	{
		parent = parent_;
		placement = placement_;
	}
};

// Two vector operations: rotate a direction, then out = a + b.
inline void havok_rotate(__m128 &out, s_extent_transform const &rotation, __m128 const &point)
{
	__m128 x = _mm_mul_ps(rotation.rows[0], _mm_shuffle_ps(point, point, 0));
	__m128 y = _mm_mul_ps(rotation.rows[1], _mm_shuffle_ps(point, point, 0x55));
	__m128 z = _mm_mul_ps(rotation.rows[2], _mm_shuffle_ps(point, point, 0xaa));
	out = _mm_add_ps(_mm_add_ps(x, y), z);
}

inline void havok_set_add(__m128 &out, __m128 const &a, __m128 const &b)
{
	out = _mm_add_ps(a, b);
}

struct s_havok_stop_collector
{
	void const *vtable;
	bool early_out;
	bool get_early_out() const { return early_out; }
};
#endif
