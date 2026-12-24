// Collision agents for a multiray shape and a convex shape track one contact per ray in either body order.
#ifndef HAVOK_MULTIRAY_AGENTS_H
#define HAVOK_MULTIRAY_AGENTS_H
#include "pair_agent_allocation.h"
#include "havok_sized_reference.h"
#include "havok_transform_agent.h"
#include "havok_growable_array.h"
#include "havok_agent_queries.h"
#include "pair_symmetry.h"
#include <stddef.h>

struct s_havok_multiray_shape
{
	char field_0[0x14];
	long part_count;
};

struct s_havok_multiray_body
{
	s_havok_multiray_shape const *shape;
};

struct s_havok_ray_contact_entry
{
	char flag;
	char field_1[3];
};

// The first four entries fit inside the array. The high bit of the capacity marks storage
// that the destructor must leave alone.
struct s_havok_ray_contact_array
{
	ELEMENTS_2D91D0_MEMBERS(s_havok_ray_contact_entry)
	s_havok_ray_contact_entry embedded[4];

	s_havok_ray_contact_array()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = 0x80000004;
	}
	~s_havok_ray_contact_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_ray_contact_entry), 0x12);
		}
	}
};

#include "ray_part_queries.h"

class c_ray_pair_storage : public c_sized_reference_base
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x1a, s_havok_pair_agent_block, havok_pair_agent_free_block)
	explicit c_ray_pair_storage(long value) : c_sized_reference_base(c_havok_referenced_object::preserve_reference()), contact_manager(value) {}
	long contact_manager;
};

class c_havok_multiray_convex_agent : public c_ray_pair_storage
{
public:
	s_havok_ray_contact_array parts;

	c_havok_multiray_convex_agent(s_havok_multiray_body const *description, c_havok_transform_type_view **other, s_havok_transform_factory_table **dispatcher, long manager);
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(s_havok_multiray_agent_body const *a, s_havok_multiray_agent_body const *b, void const *input, c_havok_multiray_agent_collector *collector)
	{
		((c_havok_multiray_closest_view *)this)->havok_multiray_convex_agent_closest(a, b, input, collector);
	}
	virtual void cast_pair(void const *a, void const *b, void const *input, void *collector, void *start)
	{
		((c_havok_pair_cast_agent *)this)->havok_pair_agent_linear_cast(a, b, input, collector, start);
	}
	virtual void process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
	{
		((c_havok_multiray_update_view *)this)->havok_multiray_convex_agent_update(a, b, input, collector);
	}
	virtual void cleanup() { ((c_havok_multiray_cleanup_view *)this)->havok_multiray_convex_agent_cleanup(); }
	virtual void is_symmetric(bool *result) { *result = false; }
	virtual void update_filter(void const *a, void const *b, void const *input)
	{
		((c_havok_pair_cast_agent *)this)->callback_ignore_three_arguments(a, b, input);
	}

protected:
	void havok_multiray_convex_agent_closest(s_havok_multiray_agent_body const *a, s_havok_multiray_agent_body const *b, void const *input, c_havok_multiray_agent_collector *collector)
	{
		c_havok_multiray_convex_agent::get_closest_points(a, b, input, collector);
	}
};

// The convex-first agent swaps the bodies before it calls the multiray agent.
class c_havok_convex_multiray_agent : public c_havok_multiray_convex_agent
{
public:
	c_havok_convex_multiray_agent(c_havok_transform_type_view **other, s_havok_multiray_body const *description, s_havok_transform_factory_table **dispatcher, long manager) :
		c_havok_multiray_convex_agent(description, other, dispatcher, manager)
	{
	}

	virtual void get_closest_points(s_havok_multiray_agent_body const *a, s_havok_multiray_agent_body const *b, void const *input, c_havok_multiray_agent_collector *collector);
	virtual void cast_pair(void const *a, void const *b, void const *input, void *collector, void *start)
	{
		((c_havok_pair_cast_agent *)this)->havok_convex_multiray_agent_cast(a, b, input, collector, start);
	}
	virtual void process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
	{
		((c_havok_multiray_update_view *)this)->havok_convex_multiray_agent_update(a, b, input, collector);
	}
	virtual void is_symmetric(bool *result) { c_havok_pair_symmetry_query::havok_pair_agent_is_symmetric(result); }
};

typedef char assert_parts_agent_length[(sizeof(c_havok_multiray_convex_agent) == 0x28) ? 1 : -1];
typedef char assert_parts_agent_entries[(offsetof(c_havok_multiray_convex_agent, parts) == offsetof(c_havok_multiray_update_view, entries)) ? 1 : -1];
typedef char assert_parts_agent_entry[(sizeof(s_havok_ray_contact_entry) == sizeof(s_havok_multiray_contact_entry)) ? 1 : -1];
#endif
