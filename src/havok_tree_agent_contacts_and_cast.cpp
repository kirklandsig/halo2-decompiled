// @flags /O2 /GL-
// Contact queries and linear casts first update the agents for children that might touch
// the other shape. Timing marks separate this tree search from the narrow phase, where
// each agent tests its child.
#include "havok_agent_queries.h"
#include "havok_timer_marks.h"

class c_havok_part_container
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	virtual void slot_12() {}

	// The collection can build the requested child in the caller's buffer.
	virtual c_havok_part_container const *part(long key, char *buffer) const { return 0; }
};

class c_havok_part_tree_shape : public c_havok_part_container
{
public:
	long field_4;
	long field_8;
	c_havok_part_container const *container;
};

struct s_havok_part_container_side
{
	c_havok_part_container const *shape;
	long key;
	void const *placement;
	s_havok_part_container_side const *parent;
};

// Slot 2 finds closest points, slot 3 casts along a path and slot 4 processes contacts.
class c_havok_part_agent
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2(void const *a, void const *b, void const *input, void *collector) {}
	virtual void slot_3(void const *a, void const *b, void const *input, void *collector, void *second_collector) {}
	virtual void slot_4(void const *a, void const *b, void const *input, void *collector) {}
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

struct s_havok_part_agent_array
{
	s_havok_part_agent_entry *data;
	long size;
};

inline s_havok_part_agent_entry *havok_part_agents_end(s_havok_part_agent_array &array)
{
	return array.data + array.size;
}

// The child's key and parent identify which part of the tree produced each contact.
// @retail 0x2ea410
void c_havok_tree_contact_view::havok_tree_agent_collect_contacts(
	void const *other_body, void const *tree_body, void const *input, void *collector)
{
	havok_timer_try_append("LtBvTree");
	((c_havok_tree_overlap_updater *)this)->havok_tree_agent_update_overlaps(other_body, tree_body, input,
		havok_create_pair_agent);
	s_havok_part_agent_entry const *entry = entries;
	s_havok_part_agent_entry const *const end = havok_part_agents_end(*(s_havok_part_agent_array *)&entries);
	s_havok_part_container_side const *container_body = (s_havok_part_container_side const *)tree_body;
	s_havok_part_query_side part;
	part.placement = container_body->placement;
	part.parent = container_body;
	havok_timer_try_append("StNarrowPhase");
	c_havok_part_container const *container = ((c_havok_part_tree_shape const *)container_body->shape)->container;
	__declspec(align(16)) char buffer[0x100];
	for (; entry != end; entry++)
	{
		c_havok_part_container const *shape = container->part(entry->key, buffer);
		s_havok_part_shape_and_key const geometry = { shape, entry->key };
		static_cast<s_havok_part_shape_and_key &>(part) = geometry;
		entry->agent->slot_4(other_body, &part, input, collector);
	}
	havok_timer_try_append("lt");
}

// The swept bounds cover the whole path. The optional second collector receives contacts
// whose distance at the starting position is less than the query tolerance.
// @retail 0x2ea530
void c_havok_tree_linear_cast::havok_tree_agent_linear_cast(
	void const *other_body, void const *tree_body, void const *input, void *collector, void *start_collector)
{
	havok_timer_try_append("LtBvTree");
	((c_havok_tree_swept_updater *)this)->havok_tree_agent_update_swept_overlaps(other_body, tree_body, input,
		havok_create_pair_agent);
	havok_timer_try_append("StNarrowPhase");
	s_havok_part_agent_entry const *entry = entries;
	s_havok_part_agent_entry const *const end = havok_part_agents_end(*(s_havok_part_agent_array *)&entries);
	s_havok_part_container_side const *container_body = (s_havok_part_container_side const *)tree_body;
	s_havok_part_query_side part;
	part.parent = container_body;
	part.placement = container_body->placement;
	c_havok_part_container const *container = ((c_havok_part_tree_shape const *)container_body->shape)->container;
	__declspec(align(16)) char buffer[0x100];
	for (; entry != end; entry++)
	{
		c_havok_part_container const *shape = container->part(entry->key, buffer);
		s_havok_part_shape_and_key const geometry = { shape, entry->key };
		static_cast<s_havok_part_shape_and_key &>(part) = geometry;
		entry->agent->slot_3(other_body, &part, input, collector, start_collector);
	}
	havok_timer_try_append("lt");
}
