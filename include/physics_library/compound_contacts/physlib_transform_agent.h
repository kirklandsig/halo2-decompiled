/* An agent handles the collisions of one pair of shapes. The transform agent serves pairs with a transform
   shape, called the wrapper here, which places one child shape by a rotation and a translation. The agent
   places the child in world space and keeps the child agent selected for the child and the other shape.
   physlib_transform_agent_create builds the pair with the wrapper first. c_physlib_transform_agent_swapped
   handles the opposite order. */

#ifndef PHYSLIB_TRANSFORM_AGENT_H
#define PHYSLIB_TRANSFORM_AGENT_H

#include "pair_agent_base.h"
#include "physlib_dispatcher_views.h"
#include "physlib_shape_extents.h"
#include "layout_checks.h"

/* The dispatcher asks each shape for its type to select a pair handler.
   The methods before type only mark positions in the virtual table. */
class c_physlib_shape_type_view
{
public:
	virtual void destroy() {}
	virtual void copy_name() {}
	virtual void set_name() {}
	virtual void get_type_descriptor() {}
	virtual void add_referenced_object() {}
	virtual long type() { return 0; }
};

/* This view of the transform shape has a typed child pointer. The factory asks the child for its type.
   s_physlib_transform_shape in physlib_transform_child_queries.cpp holds the same address as a word. The
   queries there copy the first two placement vectors separately. These hold the centers of mass for a moving
   body. In a placed query volume they occupy the bounds field. The volume computes fresh bounds separately. */
struct s_physlib_transform_wrapper_view
{
	char shape_base[0xc]; // Reference header and user value.
	c_physlib_shape_type_view *child;
	s_extent_transform transform;
};

/* The agent copies both center positions and composes only the transform for the child. */
struct s_physlib_transform_agent_placement
{
	__m128 previous_center;
	__m128 current_center;
	s_extent_transform transform;

	s_physlib_transform_agent_placement(s_physlib_transform_agent_placement const &other)
	{
		previous_center = other.previous_center;
		current_center = other.current_center;
		transform.columns[0] = other.transform.columns[0];
		transform.columns[1] = other.transform.columns[1];
		transform.columns[2] = other.transform.columns[2];
		transform.columns[3] = other.transform.columns[3];
	}
};

/* One body of a pair: a shape with its key and its place in the world. The agent makes one for the child too,
   with a link back to the body that supplied its key and placement.
   Only the parent needs a wrapper. The child shape can be any type. */
struct s_physlib_transform_agent_side
{
	s_physlib_transform_wrapper_view const *shape;
	long shape_key; // Inherited from the wrapper. NONE for a standalone shape.
	s_physlib_transform_agent_placement const *placement;
	s_physlib_transform_agent_side const *parent;

	s_physlib_transform_agent_side(s_physlib_transform_agent_side const *parent_,
		s_physlib_transform_agent_placement const *placement_, s_physlib_transform_wrapper_view const *shape_)
	{
		placement = placement_;
		parent = parent_;
		shape_key = parent->shape_key;
		shape = shape_;
	}
};

/* The dispatcher selects a factory by the two shape types. The factory receives the whole collision input
   and returns the child agent's address. contact_manager holds the address of the pair's contact manager. */
typedef long (__cdecl *s_physlib_transform_child_factory)(s_physlib_transform_agent_side const *child_body,
	c_physlib_shape_type_view **other_body, void *collision_input, long contact_manager);

/* The child type selects the row and the opposing type selects the column.
   These are the creation handlers in s_physlib_collision_dispatcher::handler_tables[0]. */
struct s_physlib_transform_factory_table
{
	char dispatcher_header[k_dispatch_handler_offset];
	s_physlib_transform_child_factory handlers[k_dispatch_shape_count][k_dispatch_shape_count];
};

/* Both body orders keep the contact manager of the original pair. */
class c_physlib_transform_agent_base : public c_physlib_pair_agent_with_contact_manager
{
public:
	c_physlib_transform_agent_base(long contact_manager) : c_physlib_pair_agent_with_contact_manager(contact_manager) {}
};

/* The agent for a pair with the wrapper first. The child agent receives the bodies in the same order. In all
   methods transform_body is the body whose shape is the wrapper. */
class c_physlib_transform_agent : public c_physlib_transform_agent_base
{
public:
	long child_agent; // Owned by this agent until cleanup.

	/* These two report overlaps and closest points between the transformed child and the other body to the
	   collector. */
	virtual void get_penetrations(void const *transform_body, void const *other_body, void const *input,
		void *collector);
	virtual void get_closest_points(void const *transform_body, void const *other_body, void const *input,
		void *collector);

	/* Sweeps the transformed child against the other body and reports hits to the collector.
	   The optional start collector receives contacts at the beginning of the cast. */
	virtual void cast_pair(void const *transform_body, void const *other_body, void const *input,
		void *collector, void *start_collector);

	/* Updates the contacts between the transformed child and the other body and appends them to hits. */
	virtual void process_contacts(void const *transform_body, void const *other_body, void const *input, void *hits);

	/* Releases the child agent before destroying this agent. */
	virtual void cleanup();

	/* Writes false for the original pair order. */
	virtual void is_swapped(bool *result);

	/* Passes a changed collision filter on to the child agent. */
	virtual void update_filter(void const *transform_body, void const *other_body, void *input);

	/* Creates and stores the collision agent for the child and the opposing shape.
	   The child inherits the wrapper's shape key and positions. Only its transform changes.
	   The two shape types select the factory that creates the agent stored in child_agent. */
	__forceinline c_physlib_transform_agent(s_physlib_transform_agent_side const *transform_body,
		c_physlib_shape_type_view **other_body, s_physlib_transform_factory_table **collision_input,
		long contact_manager) :
		c_physlib_transform_agent_base(contact_manager)
	{
		s_physlib_transform_wrapper_view const *shape = transform_body->shape;
		c_physlib_shape_type_view *inner_shape = shape->child;
		s_physlib_transform_agent_placement placement(*transform_body->placement);
		placement.transform.compose(&transform_body->placement->transform, &shape->transform);
		// The child side carries the shape address even when the child is not a wrapper.
		s_physlib_transform_agent_side child(transform_body, &placement,
			(s_physlib_transform_wrapper_view const *)inner_shape);
		s_physlib_transform_factory_table *table = *collision_input;
		long first = inner_shape->type();
		long second = (*other_body)->type();
		s_physlib_transform_child_factory handler = table->handlers[first][second];
		child_agent = handler(&child, other_body, collision_input, contact_manager);
	}
};

/* The agent for a pair with the wrapper second. */
class c_physlib_transform_agent_swapped : public c_physlib_transform_agent
{
public:
	__forceinline c_physlib_transform_agent_swapped(c_physlib_shape_type_view **other_body,
		s_physlib_transform_agent_side const *transform_body, s_physlib_transform_factory_table **collision_input,
		long contact_manager) :
		c_physlib_transform_agent(transform_body, other_body, collision_input, contact_manager)
	{
	}

	virtual void get_penetrations(void const *other_body, void const *transform_body, void const *input,
		void *collector);
	virtual void get_closest_points(void const *other_body, void const *transform_body, void const *input,
		void *collector);

	/* Reverses the cast and restores hit positions and normals for both collectors. */
	virtual void cast_pair(void const *other_body, void const *transform_body, void const *input,
		void *collector, void *start_collector);

	/* Reverses the normals of the contacts appended by this call. */
	virtual void process_contacts(void const *other_body, void const *transform_body, void const *input, void *hits);
	virtual void cleanup();

	/* Writes true for reversed pairs. */
	virtual void is_swapped(bool *result);
	virtual void update_filter(void const *other_body, void const *transform_body, void *input);
};

/* Returns an agent for a wrapper in the first position and creates its child agent.
   other_body points to the opposing body, whose first word is its shape pointer.
   The first word of collision_input points to the dispatcher. */
c_physlib_transform_agent *__cdecl physlib_transform_agent_create(
	s_physlib_transform_agent_side const *transform_body, c_physlib_shape_type_view **other_body,
	s_physlib_transform_factory_table **collision_input, long contact_manager);

class c_physlib_releasable_child;

// This view of the transform agent has a typed child agent for cleanup.
// Both body orders release the stored child before destroying the transform agent.
class c_physlib_single_child_owner
{
public:
	virtual void destroy(int flags) = 0;

	long reference_data; // Block size, flags and reference count.
	long contact_manager;
	c_physlib_releasable_child *child_agent;

	void physlib_transform_agent_cleanup();
};

CHECK_LAYOUT(offsetof(c_physlib_transform_agent_swapped, child_agent) ==
	offsetof(c_physlib_single_child_owner, child_agent));

#endif
