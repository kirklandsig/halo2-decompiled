// @flags /O2 /GL-
// Two tests of another shape against a tree shape, which finds its many child shapes with a search tree.
// havok_tree_agent_collect_contacts collects the contacts. havok_tree_agent_linear_cast tests a movement along a
// straight path for hits. The agent of the pair keeps one more agent, an object that tests two shapes, for each
// child near the other shape. Both functions first update this list and then let each child's agent test its child.
// Timing marks separate the search of the tree ("LtBvTree") from these tests ("StNarrowPhase") and end the
// list ("lt"). havok_timer_marks.h explains the labels.
#include "havok_agent_queries.h"
#include "havok_timer_marks.h"
#include "havok_tree_commands.h"

// The virtual functions of a shape. This view serves the tree shape, its collection and the child shapes alike.
// Only part, the child lookup of the collection, is called through it.
class c_havok_part_container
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
	virtual c_havok_part_container const *part(long key, char *buffer) const { return 0; }
};

class c_havok_part_tree_shape : public c_havok_part_container
{
public:
	long reference_data; // Block size, flags and reference count.
	long user_value;
	c_havok_part_container const *container;
};

// One side of a tested pair: a shape, its key in the parent, where it lies, and the parent.
struct s_havok_part_container_side
{
	c_havok_part_container const *shape;
	long key;
	void const *placement;
	s_havok_part_container_side const *parent;
};

struct s_havok_part_shape_and_key
{
	c_havok_part_container const *shape;
	long key;
};

// Only the shape and key change between tests. Each child uses the tree body's placement.
struct s_havok_part_query_side : s_havok_part_shape_and_key
{
	void const *placement;
	s_havok_part_container_side const *parent;
};

// Collects contacts between the other shape and each candidate child.
// The child's key and parent identify which part of the tree produced each contact.
// @retail 0x2ea410
void c_havok_tree_contact_view::havok_tree_agent_collect_contacts(
	void const *other_body, void const *tree_body, void const *input, void *collision_output)
{
	havok_timer_try_append("LtBvTree");
	((c_havok_tree_overlap_updater *)this)->havok_tree_agent_update_overlaps(other_body, tree_body, input,
		havok_create_pair_agent);
	s_havok_part_agent_entry const *entry = children.data;
	s_havok_part_agent_entry const *const end = havok_part_agents_end(children);
	s_havok_part_container_side const *container_body = (s_havok_part_container_side const *)tree_body;
	s_havok_part_query_side part;
	part.placement = container_body->placement;
	part.parent = container_body;
	havok_timer_try_append("StNarrowPhase");
	c_havok_part_container const *container = ((c_havok_part_tree_shape const *)container_body->shape)->container;
	__declspec(align(16)) char buffer[k_havok_leaf_shape_buffer_size];
	for (; entry != end; entry++)
	{
		c_havok_part_container const *shape = container->part(entry->key, buffer);
		s_havok_part_shape_and_key const geometry = { shape, entry->key };
		static_cast<s_havok_part_shape_and_key &>(part) = geometry;
		entry->agent->process_contacts(other_body, &part, input, collision_output);
	}
	havok_timer_try_append("lt");
}

// Casts the moving shape against each candidate child and reports the hits along the path to collector.
// The candidates come from bounds that cover the whole path. The optional start_collector receives contacts
// whose distance at the starting position is less than the query tolerance.
// @retail 0x2ea530
void c_havok_tree_linear_cast::havok_tree_agent_linear_cast(
	void const *other_body, void const *tree_body, void const *input, void *collector, void *start_collector)
{
	havok_timer_try_append("LtBvTree");
	((c_havok_tree_swept_updater *)this)->havok_tree_agent_update_swept_overlaps(other_body, tree_body, input,
		havok_create_pair_agent);
	havok_timer_try_append("StNarrowPhase");
	s_havok_part_agent_entry const *entry = children.data;
	s_havok_part_agent_entry const *const end = havok_part_agents_end(children);
	s_havok_part_container_side const *container_body = (s_havok_part_container_side const *)tree_body;
	s_havok_part_query_side part;
	part.parent = container_body;
	part.placement = container_body->placement;
	c_havok_part_container const *container = ((c_havok_part_tree_shape const *)container_body->shape)->container;
	__declspec(align(16)) char buffer[k_havok_leaf_shape_buffer_size];
	for (; entry != end; entry++)
	{
		c_havok_part_container const *shape = container->part(entry->key, buffer);
		s_havok_part_shape_and_key const geometry = { shape, entry->key };
		static_cast<s_havok_part_shape_and_key &>(part) = geometry;
		entry->agent->linear_cast(other_body, &part, input, collector, start_collector);
	}
	havok_timer_try_append("lt");
}
