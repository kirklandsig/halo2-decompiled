// @flags /O2 /GL-
// Havok (third-party physics library): queries of one shape against a shape
// holding a tree of parts that keep an agent for each part the first shape
// overlaps: the agents are brought up to date, then each runs its query
// against its part. Each phase is marked in the timing stream.
#include "pair_agents_2eab70.h"
#include "timer_mark_2ebc80.h"

class shape_2ea410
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
	virtual shape_2ea410 const *part(long key, char *buffer) const { return 0; }
};

// a shape holding a tree over the parts of a container
class tree_shape_2ea410 : public shape_2ea410
{
public:
	long field_4;
	long field_8;
	shape_2ea410 const *container;
};

// one side of a query: a shape, the key of the part concerned, where it sits,
// and the side it is a part of
struct body_2ea410
{
	shape_2ea410 const *shape;
	long key;
	void const *placement;
	body_2ea410 const *parent;
};

// runs the queries of one part of a pair
class pair_agent_2ea410
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2(void const *a, void const *b, void const *input, void *collector) {}
	virtual void slot_3(void const *a, void const *b, void const *input, void *collector, void *second_collector) {}
	virtual void slot_4(void const *a, void const *b, void const *input, void *collector) {}
};

// a part's shape and key, set together
struct geometry_2ea410
{
	shape_2ea410 const *shape;
	long key;
};

// one side of a query whose shape and key are set together
struct part_2ea410 : geometry_2ea410
{
	void const *placement;
	body_2ea410 const *parent;
};

// the agent entries and their count, as an array
struct entries_2ea410
{
	agent_entry_2ea410 *data;
	long size;
};

// one past the last entry
inline agent_entry_2ea410 *end_of_2ea410(entries_2ea410 &array)
{
	return array.data + array.size;
}

// @retail 0x2ea410
void class_2ea410::function_2ea410(void const *a, void const *b, void const *input, void *collector)
{
	timer_add_2ebc80("LtBvTree");
	((class_2e96a0 *)this)->function_2e96a0(a, b, input, function_2e90f0);
	agent_entry_2ea410 const *entry = entries;
	agent_entry_2ea410 const *const end = end_of_2ea410(*(entries_2ea410 *)&entries);
	body_2ea410 const *container_body = (body_2ea410 const *)b;
	part_2ea410 part;
	part.placement = container_body->placement;
	part.parent = container_body;
	timer_add_2ebc80("StNarrowPhase");
	shape_2ea410 const *container = ((tree_shape_2ea410 const *)container_body->shape)->container;
	__declspec(align(16)) char buffer[0x100];
	for (; entry != end; entry++)
	{
		shape_2ea410 const *shape = container->part(entry->key, buffer);
		geometry_2ea410 const geometry = { shape, entry->key };
		static_cast<geometry_2ea410 &>(part) = geometry;
		entry->agent->slot_4(a, &part, input, collector);
	}
	timer_add_2ebc80("lt");
}

// @retail 0x2ea530
void class_2ea530::function_2ea530(void const *a, void const *b, void const *input, void *collector, void *second_collector)
{
	timer_add_2ebc80("LtBvTree");
	((class_2e9d90 *)this)->function_2e9d90(a, b, input, function_2e90f0);
	timer_add_2ebc80("StNarrowPhase");
	agent_entry_2ea410 const *entry = entries;
	agent_entry_2ea410 const *const end = end_of_2ea410(*(entries_2ea410 *)&entries);
	body_2ea410 const *container_body = (body_2ea410 const *)b;
	part_2ea410 part;
	part.parent = container_body;
	part.placement = container_body->placement;
	shape_2ea410 const *container = ((tree_shape_2ea410 const *)container_body->shape)->container;
	__declspec(align(16)) char buffer[0x100];
	for (; entry != end; entry++)
	{
		shape_2ea410 const *shape = container->part(entry->key, buffer);
		geometry_2ea410 const geometry = { shape, entry->key };
		static_cast<geometry_2ea410 &>(part) = geometry;
		entry->agent->slot_3(a, &part, input, collector, second_collector);
	}
	timer_add_2ebc80("lt");
}
