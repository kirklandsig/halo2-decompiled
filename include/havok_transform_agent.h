/* A Havok transform agent handles collisions by placing the wrapped child shape in world space. It keeps
   the child agent selected for the child and the other shape. havok_transform_agent_create builds the
   pair with the wrapper first. c_havok_transform_agent_swapped handles the opposite order. */

#ifndef HAVOK_TRANSFORM_AGENT_H
#define HAVOK_TRANSFORM_AGENT_H

#include "pair_agent_base.h"
#include "havok_dispatcher_views.h"
#include "havok_shape_extents.h"
#include "layout_checks.h"

/* The dispatcher asks each shape for its type to select a pair handler.
   The methods before type only mark positions in the virtual table. */
class c_havok_transform_type_view
{
public:
	virtual void destroy() {}
	virtual void copy_name() {}
	virtual void set_name() {}
	virtual void get_type_descriptor() {}
	virtual void add_referenced_object() {}
	virtual long type() { return 0; }
};

/* The factory asks the child for its type. The query view in havok_transform_child_queries.cpp
   holds the same address as a word and copies the two positions separately. */
struct s_havok_transform_wrapper_view
{
	char shape_base[0xc]; // Reference header and user value.
	c_havok_transform_type_view *child;
	s_extent_transform transform;
};

/* The agent copies both center positions and composes only the transform for the child. */
struct s_havok_transform_agent_placement
{
	__m128 previous_position;
	__m128 current_position;
	s_extent_transform transform;

	s_havok_transform_agent_placement(s_havok_transform_agent_placement const &other)
	{
		previous_position = other.previous_position;
		current_position = other.current_position;
		transform.columns[0] = other.transform.columns[0];
		transform.columns[1] = other.transform.columns[1];
		transform.columns[2] = other.transform.columns[2];
		transform.columns[3] = other.transform.columns[3];
	}
};

/* The child side points back to the body that supplied its placement and key.
   Only the parent needs a wrapper. The child shape can be any type. */
struct s_havok_transform_agent_side
{
	s_havok_transform_wrapper_view const *shape;
	long shape_key; // Inherited from the wrapper. NONE for a standalone shape.
	s_havok_transform_agent_placement const *placement;
	s_havok_transform_agent_side const *parent;

	s_havok_transform_agent_side(s_havok_transform_agent_side const *parent_,
		s_havok_transform_agent_placement const *placement_, s_havok_transform_wrapper_view const *shape_)
	{
		placement = placement_;
		parent = parent_;
		shape_key = parent->shape_key;
		shape = shape_;
	}
};

/* The dispatcher selects a factory by shape type. The factory receives the whole collision input. */
typedef long (__cdecl *s_havok_transform_child_factory)(s_havok_transform_agent_side const *description,
	c_havok_transform_type_view **other, void *collision_input, long pair_manager);

/* The child type selects the row and the opposing type selects the column.
   These are the creation handlers in s_havok_collision_dispatcher::handler_tables[0]. */
struct s_havok_transform_factory_table
{
	char dispatcher_header[k_dispatch_handler_offset];
	s_havok_transform_child_factory handlers[k_dispatch_shape_count][k_dispatch_shape_count];
};

/* Both body orders keep the contact manager of the original pair. */
class c_havok_transform_agent_base : public c_havok_pair_agent_with_contact_manager
{
public:
	c_havok_transform_agent_base(long pair_manager) : c_havok_pair_agent_with_contact_manager(pair_manager) {}
};

/* With the wrapper first, the child agent receives the original pair order. */
class c_havok_transform_agent : public c_havok_transform_agent_base
{
public:
	long child_agent; // Owned by this agent until cleanup.

	virtual void get_penetrations(void const *wrapped_body, void const *other_body, void const *input,
		void *collector);
	virtual void get_closest_points(void const *wrapped_body, void const *other_body, void const *input,
		void *collector);

	/* Sweeps the transformed child against the other body and reports hits to the collector.
	   The optional start collector receives contacts at the beginning of the cast. */
	virtual void cast_pair(void const *wrapped_body, void const *other_body, void const *input,
		void *collector, void *start_collector);
	virtual void process_contacts(void const *wrapped_body, void const *other_body, void const *input, void *hits);

	/* Releases the child agent before destroying this agent. */
	virtual void cleanup();

	/* Writes false for the original pair order. */
	virtual void is_swapped(bool *result);
	virtual void update_filter(void const *wrapped_body, void const *other_body, void *input);

	/* Creates and stores the collision agent for the child and the opposing shape.
	   The child inherits the wrapper's shape key and positions. Only its transform changes.
	   The two shape types select the factory that creates the agent stored in child_agent. */
	__forceinline c_havok_transform_agent(s_havok_transform_agent_side const *description,
		c_havok_transform_type_view **other, s_havok_transform_factory_table **collision_input, long pair_manager) :
		c_havok_transform_agent_base(pair_manager)
	{
		s_havok_transform_wrapper_view const *shape = description->shape;
		c_havok_transform_type_view *inner_shape = shape->child;
		s_havok_transform_agent_placement placement(*description->placement);
		placement.transform.compose(&description->placement->transform, &shape->transform);
		// The child side carries the shape address even when the child is not a wrapper.
		s_havok_transform_agent_side child(description, &placement,
			(s_havok_transform_wrapper_view const *)inner_shape);
		s_havok_transform_factory_table *table = *collision_input;
		long first = inner_shape->type();
		long second = (*other)->type();
		s_havok_transform_child_factory handler = table->handlers[first][second];
		child_agent = handler(&child, other, collision_input, pair_manager);
	}
};

/* This agent accepts pairs with the wrapped shape second. */
class c_havok_transform_agent_swapped : public c_havok_transform_agent
{
public:
	__forceinline c_havok_transform_agent_swapped(c_havok_transform_type_view **other,
		s_havok_transform_agent_side const *description, s_havok_transform_factory_table **collision_input,
		long pair_manager) :
		c_havok_transform_agent(description, other, collision_input, pair_manager)
	{
	}

	virtual void get_penetrations(void const *other_body, void const *wrapped_body, void const *input,
		void *collector);
	virtual void get_closest_points(void const *other_body, void const *wrapped_body, void const *input,
		void *collector);

	/* Reverses the cast and restores hit positions and normals for both collectors. */
	virtual void cast_pair(void const *other_body, void const *wrapped_body, void const *input,
		void *collector, void *start_collector);

	/* Reverses the normals of the contacts appended by this call. */
	virtual void process_contacts(void const *other_body, void const *wrapped_body, void const *input, void *hits);
	virtual void cleanup();

	/* Writes true for reversed pairs. */
	virtual void is_swapped(bool *result);
	virtual void update_filter(void const *other_body, void const *wrapped_body, void *input);
};

/* Returns an agent for a wrapper in the first position and creates its child agent.
   other points to the opposing body, whose first word is its shape pointer.
   The first word of collision_input points to the dispatcher. */
c_havok_transform_agent *__cdecl havok_transform_agent_create(
	s_havok_transform_agent_side const *description, c_havok_transform_type_view **other,
	s_havok_transform_factory_table **collision_input, long pair_manager);

class c_havok_releasable_child;

// Both body orders release the stored child before destroying the transform agent.
class c_havok_single_child_owner
{
public:
	virtual void destroy(int flags) = 0;

	long reference_data; // Block size, flags and reference count.
	long contact_manager;
	c_havok_releasable_child *child_agent;

	void havok_transform_agent_cleanup();
};

CHECK_LAYOUT(offsetof(c_havok_transform_agent_swapped, child_agent) ==
	offsetof(c_havok_single_child_owner, child_agent));

#endif
