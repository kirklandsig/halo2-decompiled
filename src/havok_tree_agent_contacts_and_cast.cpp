// @flags /O2 /GL-
// Havok (third-party physics library): queries of one shape against a shape
// holding a tree of parts that keep an agent for each part the first shape
// overlaps: the agents are brought up to date, then each runs its query
// against its part. Each phase is marked in the timing stream.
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
	// a container's part, built in the buffer given when it must be
	virtual c_havok_part_container const *part(long key, char *buffer) const { return 0; }
};

// a shape holding a tree over the parts of a container
class c_havok_part_tree_shape : public c_havok_part_container
{
public:
	long field_4;
	long field_8;
	c_havok_part_container const *container;
};

// one side of a query: a shape, the key of the part concerned, where it sits,
// and the side it is a part of
struct s_havok_part_container_side
{
	c_havok_part_container const *shape;
	long key;
	void const *placement;
	s_havok_part_container_side const *parent;
};

// runs the queries of one part of a pair
class c_havok_part_agent
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2(void const *a, void const *b, void const *input, void *collector) {}
	virtual void slot_3(void const *a, void const *b, void const *input, void *collector, void *second_collector) {}
	virtual void slot_4(void const *a, void const *b, void const *input, void *collector) {}
};

// a part's shape and key, set together
struct s_havok_part_shape_and_key
{
	c_havok_part_container const *shape;
	long key;
};

// one side of a query whose shape and key are set together
struct s_havok_part_query_side : s_havok_part_shape_and_key
{
	void const *placement;
	s_havok_part_container_side const *parent;
};

// the agent entries and their count, as an array
struct s_havok_part_agent_array
{
	s_havok_part_agent_entry *data;
	long size;
};

// one past the last entry
inline s_havok_part_agent_entry *havok_part_agents_end(s_havok_part_agent_array &array)
{
	return array.data + array.size;
}

// Collects the contacts of a tree shape through its child agents.
// @retail 0x2ea410
void c_havok_tree_contact_view::havok_tree_agent_collect_contacts(void const *a, void const *b, void const *input, void *collector)
{
	havok_timer_try_append("LtBvTree");
	((c_havok_tree_overlap_updater *)this)->havok_tree_agent_update_overlaps(a, b, input, havok_create_pair_agent);
	s_havok_part_agent_entry const *entry = entries;
	s_havok_part_agent_entry const *const end = havok_part_agents_end(*(s_havok_part_agent_array *)&entries);
	s_havok_part_container_side const *container_body = (s_havok_part_container_side const *)b;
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
		entry->agent->slot_4(a, &part, input, collector);
	}
	havok_timer_try_append("lt");
}

// Casts along a path against a tree shape through its child agents.
// @retail 0x2ea530
void c_havok_tree_linear_cast::havok_tree_agent_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector)
{
	havok_timer_try_append("LtBvTree");
	((c_havok_tree_swept_updater *)this)->havok_tree_agent_update_swept_overlaps(a, b, input, havok_create_pair_agent);
	havok_timer_try_append("StNarrowPhase");
	s_havok_part_agent_entry const *entry = entries;
	s_havok_part_agent_entry const *const end = havok_part_agents_end(*(s_havok_part_agent_array *)&entries);
	s_havok_part_container_side const *container_body = (s_havok_part_container_side const *)b;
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
		entry->agent->slot_3(a, &part, input, collector, second_collector);
	}
	havok_timer_try_append("lt");
}
