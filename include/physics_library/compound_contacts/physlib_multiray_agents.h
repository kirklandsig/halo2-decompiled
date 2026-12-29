/* A multiray shape is a set of line segments. Its collision agent tracks one contact per ray
   against a convex shape, in either body order. Queries report hits through a collector.
   The simulation instead appends contacts to the collision output. */

#ifndef PHYSLIB_MULTIRAY_AGENTS_H
#define PHYSLIB_MULTIRAY_AGENTS_H
#include "pair_agent_allocation.h"
#include "physlib_sized_reference.h"
#include "physlib_transform_agent.h"
#include "physlib_growable_array.h"
#include "physlib_agent_queries.h"
#include "physlib_pair_order.h"
#include "layout_checks.h"
#include "physlib_multiray_agent_views.h"
#include "physlib_flip_collectors.h"
#include "physlib_multiray_shape.h"

/* The first field of the body supplied by the dispatcher points to the multiray shape. */
struct s_physlib_multiray_body
{
	s_physlib_multiray_shape const *shape;
};

/* The first four entries fit inside the array. The high bit of the capacity marks storage
   that the destructor must leave alone. */
struct s_physlib_ray_contact_array
{
	PHYSLIB_GROWABLE_ARRAY_MEMBERS(s_physlib_multiray_contact_entry)
	s_physlib_multiray_contact_entry embedded[k_physlib_inline_ray_contacts];

	s_physlib_ray_contact_array()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = k_physlib_array_unowned_flag | k_physlib_inline_ray_contacts;
	}
	~s_physlib_ray_contact_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) *
					sizeof(s_physlib_multiray_contact_entry),
				k_physlib_array_block_tag);
		}
	}
};

/* In both body orders, contact_manager holds the address of the manager that assigns IDs to ray hits. */
class c_ray_pair_storage : public c_sized_reference_base
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_pair_agent_memory_class)
	explicit c_ray_pair_storage(long manager)
		: c_sized_reference_base(c_physlib_referenced_object::preserve_reference()), contact_manager(manager) {}
	long contact_manager;
};

/* The multiray agent keeps a contact slot for each ray, including rays that missed.
   Both constructors receive the collision input through its first field, the dispatcher pointer.
   The closest point query leaves the stored contacts alone. The update view changes them.
   The cleanup view releases active contact IDs and deletes the agent.
   physlib_multiray_agent_views.h declares the query and cleanup views. physlib_agent_queries.h declares the update
   view. */
class c_physlib_multiray_convex_agent : public c_ray_pair_storage
{
public:
	s_physlib_ray_contact_array parts;

	c_physlib_multiray_convex_agent(
		s_physlib_multiray_body const *multiray_body, c_physlib_shape_type_view **convex_body,
		s_physlib_transform_factory_table **collision_input, long manager);

	/* Neither order reports penetrations. */
	virtual void get_penetrations(
		void const *first_body, void const *second_body, void const *input, void *collector);

	/* Report each ray hit in world coordinates without changing the saved contacts. Ignore input. */
	virtual void get_closest_points(
		s_physlib_multiray_agent_body const *multiray_body, s_physlib_multiray_agent_body const *convex_body,
		void const *input, c_physlib_multiray_agent_collector *collector)
	{
		((c_physlib_multiray_closest_view *)this)->physlib_multiray_convex_agent_closest(
			multiray_body, convex_body, input, collector);
	}

	/* Sweep the multiray body. The optional start collector receives the nearest initial contact
	   if its signed distance is below the requested tolerance. */
	virtual void cast_pair(
		void const *multiray_body, void const *convex_body, void const *input, void *collector,
		void *start_collector)
	{
		((c_physlib_pair_cast_agent *)this)->physlib_pair_agent_linear_cast(
			multiray_body, convex_body, input, collector, start_collector);
	}

	/* Append a contact to the output for each ray that hits. Reuse each ray's contact ID until a miss
		   releases it. Drop a new hit if the manager refuses an ID. */
	virtual void process_contacts(
		void const *multiray_body, void const *convex_body, void const *input,
		s_physlib_collision_output *collision_output)
	{
		((c_physlib_multiray_update_view *)this)->physlib_multiray_convex_agent_update(
			multiray_body, convex_body, input, collision_output);
	}

	/* Return active contact IDs to the manager and delete the agent. */
	virtual void cleanup() { ((c_physlib_multiray_cleanup_view *)this)->physlib_multiray_convex_agent_cleanup(); }
	virtual void is_swapped(bool *result) { *result = false; }

	/* Changes to the collision filter leave the ray contacts alone. */
	virtual void update_filter(void const *multiray_body, void const *convex_body, void const *input)
	{
		((c_physlib_pair_cast_agent *)this)->ignore_filter_change(multiray_body, convex_body, input);
	}

protected:
	/* Report the ray hits with the rays first. The convex-first agent overrides get_closest_points
	   and calls this to reach the version of this class. */
	void physlib_multiray_convex_agent_closest(
		s_physlib_multiray_agent_body const *multiray_body, s_physlib_multiray_agent_body const *convex_body,
		void const *input, c_physlib_multiray_agent_collector *collector)
	{
		c_physlib_multiray_convex_agent::get_closest_points(multiray_body, convex_body, input, collector);
	}
};

/* The convex-first agent swaps the bodies before it calls the multiray agent. */
class c_physlib_convex_multiray_agent : public c_physlib_multiray_convex_agent
{
public:
	c_physlib_convex_multiray_agent(
		c_physlib_shape_type_view **convex_body, s_physlib_multiray_body const *multiray_body,
		s_physlib_transform_factory_table **collision_input, long manager) :
		c_physlib_multiray_convex_agent(multiray_body, convex_body, collision_input, manager)
	{
	}

	virtual void get_closest_points(
		s_physlib_multiray_agent_body const *convex_body, s_physlib_multiray_agent_body const *multiray_body,
		void const *input, c_physlib_multiray_agent_collector *collector);
	virtual void cast_pair(
		void const *convex_body, void const *multiray_body, void const *input, void *collector,
		void *start_collector)
	{
		((c_physlib_pair_cast_agent *)this)->physlib_convex_multiray_agent_cast(
			convex_body, multiray_body, input, collector, start_collector);
	}

	/* Process contacts for the convex body followed by the multiray body.
	   Pass the rays first to the multiray agent. Reverse the normals of just the contacts
	   appended by this call. */
	virtual void process_contacts(
		void const *convex_body, void const *multiray_body, void const *input,
		s_physlib_collision_output *collision_output)
	{
		((c_physlib_multiray_update_view *)this)->physlib_convex_multiray_agent_update(
			convex_body, multiray_body, input, collision_output);
	}
	virtual void is_swapped(bool *result) { c_physlib_pair_order_query::physlib_pair_agent_is_swapped(result); }
};

CHECK_OFFSET(s_physlib_multiray_contact_entry, id, 2);
CHECK_SIZE(c_physlib_multiray_convex_agent, 0x28);
CHECK_LAYOUT(offsetof(c_physlib_multiray_convex_agent, parts) == offsetof(c_physlib_multiray_update_view, entries));

#endif
