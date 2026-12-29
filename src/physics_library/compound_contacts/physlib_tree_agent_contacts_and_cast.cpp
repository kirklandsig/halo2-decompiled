// @flags /O2 /GL-
// Two tests of another shape against a tree shape, which finds its many child shapes with a search tree.
// physlib_tree_agent_collect_contacts collects the contacts. physlib_tree_agent_linear_cast tests a movement along a
// straight path for hits. The agent of the pair keeps an agent for each nearby child that passes the filter.
// Rejected children share an empty agent that does nothing. Both functions first update the list and then
// call the agent in each entry.
// Timing marks separate the search of the tree ("LtBvTree") from these tests ("StNarrowPhase") and end the
// list ("lt"). physlib_timer_marks.h explains the labels.
#include "physlib_agent_queries.h"
#include "physlib_timer_marks.h"
#include "physlib_tree_commands.h"

// The virtual functions of a shape. This view serves the tree shape, its collection and the child shapes alike.
// Only part, the child lookup of the collection, is called through it.
class c_physlib_part_container
{
public:
	virtual void unused_destructor_slot() {}
	virtual void unused_copy_name_slot() {}
	virtual void unused_set_name_slot() {}
	virtual void unused_get_type_descriptor_slot() {}
	virtual void unused_add_referenced_object_slot() {}
	virtual void unused_shape_kind_slot() {}
	virtual void unused_get_bounds_slot() {}
	virtual void unused_reach_slot() {}
	virtual void unused_cast_ray_slot() {}
	virtual void unused_collect_ray_hits_slot() {}
	virtual void unused_child_count_slot() {}
	virtual void unused_first_key_slot() {}
	virtual void unused_next_key_slot() {}

	// Returns the child shape for the given key. The collection can build it in the caller's buffer.
	virtual c_physlib_part_container const *part(long key, char *buffer) const { return 0; }
};

class c_physlib_part_tree_shape : public c_physlib_part_container
{
public:
	long reference_data; // Block size, flags and reference count.
	long user_value;
	c_physlib_part_container const *container;
};

// One side of a tested pair: a shape, its key in the parent, where it lies, and the parent.
struct s_physlib_part_container_side
{
	c_physlib_part_container const *shape;
	long key;
	void const *placement;
	s_physlib_part_container_side const *parent;
};

struct s_physlib_part_shape_and_key
{
	c_physlib_part_container const *shape;
	long key;
};

// Only the shape and key change between tests. Each child uses the tree body's placement.
struct s_physlib_part_query_side : s_physlib_part_shape_and_key
{
	void const *placement;
	s_physlib_part_container_side const *parent;
};

// Collects contacts between the other shape and each candidate child.
// The child's key and parent identify which part of the tree produced each contact.
// @retail 0x2ea410
void c_physlib_tree_contact_view::physlib_tree_agent_collect_contacts(
	void const *other_body, void const *tree_body, void const *input, void *collision_output)
{
	physlib_timer_try_append("LtBvTree");
	((c_physlib_tree_overlap_updater *)this)->physlib_tree_agent_update_overlaps(other_body, tree_body, input,
		physlib_create_pair_agent);
	s_physlib_part_agent_entry const *entry = children.data;
	s_physlib_part_agent_entry const *const end = physlib_part_agents_end(children);
	s_physlib_part_container_side const *container_body = (s_physlib_part_container_side const *)tree_body;
	s_physlib_part_query_side part;
	part.placement = container_body->placement;
	part.parent = container_body;
	physlib_timer_try_append("StNarrowPhase");
	c_physlib_part_container const *container = ((c_physlib_part_tree_shape const *)container_body->shape)->container;
	__declspec(align(16)) char buffer[k_physlib_leaf_shape_buffer_size];
	for (; entry != end; entry++)
	{
		c_physlib_part_container const *shape = container->part(entry->key, buffer);
		s_physlib_part_shape_and_key const geometry = { shape, entry->key };
		static_cast<s_physlib_part_shape_and_key &>(part) = geometry;
		entry->agent->process_contacts(other_body, &part, input, collision_output);
	}
	physlib_timer_try_append("lt");
}

// Casts the moving shape against each candidate child and reports the hits along the path to collector.
// The candidates come from bounds that cover the whole path. The optional start_collector receives contacts
// whose distance at the starting position is less than the query tolerance.
// @retail 0x2ea530
void c_physlib_tree_linear_cast::physlib_tree_agent_linear_cast(
	void const *other_body, void const *tree_body, void const *input, void *collector, void *start_collector)
{
	physlib_timer_try_append("LtBvTree");
	((c_physlib_tree_swept_updater *)this)->physlib_tree_agent_update_swept_overlaps(other_body, tree_body, input,
		physlib_create_pair_agent);
	physlib_timer_try_append("StNarrowPhase");
	s_physlib_part_agent_entry const *entry = children.data;
	s_physlib_part_agent_entry const *const end = physlib_part_agents_end(children);
	s_physlib_part_container_side const *container_body = (s_physlib_part_container_side const *)tree_body;
	s_physlib_part_query_side part;
	part.parent = container_body;
	part.placement = container_body->placement;
	c_physlib_part_container const *container = ((c_physlib_part_tree_shape const *)container_body->shape)->container;
	__declspec(align(16)) char buffer[k_physlib_leaf_shape_buffer_size];
	for (; entry != end; entry++)
	{
		c_physlib_part_container const *shape = container->part(entry->key, buffer);
		s_physlib_part_shape_and_key const geometry = { shape, entry->key };
		static_cast<s_physlib_part_shape_and_key &>(part) = geometry;
		entry->agent->linear_cast(other_body, &part, input, collector, start_collector);
	}
	physlib_timer_try_append("lt");
}
