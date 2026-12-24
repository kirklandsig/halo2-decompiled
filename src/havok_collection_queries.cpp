// @flags /O2 /GL- /GX
// Havok (third-party physics library): an object holding one listed object
// per part of a container: telling every listed object, then destroying
// itself through the first virtual slot; passing a query on to the listed
// object of every part; and passing a query on to a function chosen by the
// two kinds involved, for every part of a container that a filter accepts.
// Each query is bracketed by two marks in a timing stream.

#include "havok_timer_marks.h"
#include "havok_collection_agent.h"
#if GAME_BUILD // for the two slots below
#include "havok_flip_collectors.h"
#endif

class c_havok_collection_shape_view;

// one side of a query: a shape, the key of the part concerned, a value
// passed on to parts, and the side it is a part of
struct s_havok_collection_query_side
{
	c_havok_collection_shape_view const *shape;
	long key;
	long placement;
	s_havok_collection_query_side const *parent;
};

class c_havok_collection_shape_view
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	// the shape's kind
	virtual long kind() const { return 0; }
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	// a container's part keys, ending with -1
	virtual long first_key() const { return -1; }
	virtual long next_key(long key) const { return -1; }
	// a container's part, built in the buffer given when it must be
	virtual c_havok_collection_shape_view const *part(long key, char *buffer) const { return 0; }
};

// the two-byte answer of a filter, returned through a hidden pointer
class c_havok_collection_filter_answer
{
public:
	c_havok_collection_filter_answer() {}

	char value;
};

struct s_havok_collection_query_input;

// the filter a query's input holds: whether one part of a container may meet
// the other side
class c_havok_collection_part_filter
{
public:
	virtual c_havok_collection_filter_answer accepts(s_havok_collection_query_input const *input, s_havok_collection_query_side const *other, s_havok_collection_query_side const *container_body, c_havok_collection_shape_view const *container, long key) const = 0;
};

struct s_havok_early_out_collector;

typedef void (__cdecl *t_havok_collection_penetration_query)(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, s_havok_early_out_collector *collector);
typedef void (__cdecl *t_havok_collection_closest_query)(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, void *collector);
typedef void (__cdecl *t_havok_collection_cast_query)(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, void *arg_3, void *arg_4);

// per-kind flags, then three tables of query functions indexed by the kinds
// of the two sides
struct s_havok_collection_query_tables
{
	char unknown0[0x118c];
	t_havok_collection_penetration_query penetration_queries[32][32];
	t_havok_collection_closest_query closest_point_queries[32][32];
	t_havok_collection_cast_query linear_cast_queries[32][32];
};

// a query's input: the dispatcher and the filter
struct s_havok_collection_query_input
{
	s_havok_collection_query_tables *dispatcher;
	c_havok_collection_part_filter *filter;
};

// what a query fills in; a nonzero byte at +4 ends it early
struct s_havok_early_out_collector
{
	long field_0;
	bool early_out;
};

class c_havok_collection_child_agent
{
public:
	virtual void slot0() = 0;
	virtual void slot1(s_havok_collection_query_side const *body, void const *arg_1, void const *arg_2, s_havok_early_out_collector *collector) = 0;
	virtual void slot2(s_havok_collection_query_side const *body, void const *arg_1, void const *arg_2, void *arg_3) = 0;
	virtual void slot3(s_havok_collection_query_side const *body, void const *arg_1, void const *arg_2, void *arg_3, void *arg_4) = 0;
	virtual void slot4(s_havok_collection_query_side const *body, void const *arg_1, void const *arg_2, void *arg_3) = 0;
	virtual void slot5() = 0;
};

struct s_havok_collection_agent_entry
{
	long child_key;
	c_havok_collection_child_agent *object;
};

class c_havok_keyed_agent_owner
{
public:
	virtual void slot0(int flags) = 0;

	long field_4;
	long field_8;
	s_havok_collection_agent_entry *entries;
	int count;

	void havok_collection_agent_cleanup();
};

// Releases every child agent of a shape collection and then destroys the agent itself.
// @retail 0x2ebc50
void c_havok_keyed_agent_owner::havok_collection_agent_cleanup()
{
	for (int i = 0; i < count; i++)
	{
		entries[i].object->slot5();
	}
	slot0(1);
}

// Collects the contacts of a shape collection through its child agents.
// @retail 0x2ebc80
void c_havok_collection_agent::havok_collection_agent_collect_contacts(s_havok_collection_query_side const *body, s_havok_collection_query_side const *arg_1, void const *arg_2, s_havok_collection_contact_output *arg_3)
{
	havok_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[0x100];
	c_havok_collection_shape_view const *container = body->shape;
	s_havok_collection_agent_entry const *entry = (s_havok_collection_agent_entry const *)children.data;
	s_havok_collection_query_side part;
	part.parent = body;
	part.placement = body->placement;
	for (int i = children.size - 1; i >= 0; i--)
	{
		long const key = entry->child_key;
		part.shape = container->part(key, buffer);
		part.key = key;
		entry->object->slot4(&part, arg_1, arg_2, arg_3);
		entry++;
	}
	havok_timer_try_append("Et");
}

// Finds closest points to a shape collection through its child agents.
// @retail 0x2ebd60
void c_havok_collection_agent::havok_collection_agent_closest_points(s_havok_collection_query_side const *body, s_havok_collection_query_side const *arg_1, void const *arg_2, void *arg_3)
{
	havok_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[0x100];
	c_havok_collection_shape_view const *container = body->shape;
	s_havok_collection_agent_entry const *entry = (s_havok_collection_agent_entry const *)children.data;
	s_havok_collection_query_side part;
	part.parent = body;
	part.placement = body->placement;
	for (int i = children.size - 1; i >= 0; i--)
	{
		long const key = entry->child_key;
		part.shape = container->part(key, buffer);
		part.key = key;
		entry->object->slot2(&part, arg_1, arg_2, arg_3);
		entry++;
	}
	havok_timer_try_append("Et");
}

// every part of a container the filter accepts, passed with the other side
// to the query function for the two kinds
// @retail 0x2ebe40
void __cdecl havok_collection_query_closest_points(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, void *collector)
{
	havok_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[0x100];
	s_havok_collection_query_side part;
	part.placement = a->placement;
	c_havok_collection_shape_view const *container = a->shape;
	part.parent = a;
	long const kind_b = b->shape->kind();
	for (long key = container->first_key(); key != -1; key = container->next_key(key))
	{
		if (input->filter->accepts(input, b, a, container, key).value)
		{
			part.shape = container->part(key, buffer);
			part.key = key;
			input->dispatcher->closest_point_queries[part.shape->kind()][kind_b](&part, b, input, collector);
		}
	}
	havok_timer_try_append("Et");
}

// as havok_collection_agent_collect_contacts, but retail never steps past the first entry, so the first
// part is queried count times
// @retail 0x2ebf50
void c_havok_collection_agent::havok_collection_agent_linear_cast(s_havok_collection_query_side const *body, s_havok_collection_query_side const *arg_1, s_havok_collection_cast_query const *arg_2, void *arg_3, void *arg_4)
{
	havok_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[0x100];
	c_havok_collection_shape_view const *container = body->shape;
	s_havok_collection_agent_entry const *entry = (s_havok_collection_agent_entry const *)children.data;
	s_havok_collection_query_side part;
	part.parent = body;
	part.placement = body->placement;
	for (int i = children.size - 1; i >= 0; i--)
	{
		long const key = entry->child_key;
		part.shape = container->part(key, buffer);
		part.key = key;
		entry->object->slot3(&part, arg_1, arg_2, arg_3, arg_4);
	}
	havok_timer_try_append("Et");
}

// Casts along a path between a shape collection and another shape without a kept agent.
// @retail 0x2ec020
void __cdecl havok_collection_query_linear_cast(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, void *arg_3, void *arg_4)
{
	havok_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[0x100];
	s_havok_collection_query_side part;
	part.placement = a->placement;
	c_havok_collection_shape_view const *container = a->shape;
	part.parent = a;
	long const kind_b = b->shape->kind();
	for (long key = container->first_key(); key != -1; key = container->next_key(key))
	{
		if (input->filter->accepts(input, b, a, container, key).value)
		{
			part.shape = container->part(key, buffer);
			part.key = key;
			input->dispatcher->linear_cast_queries[part.shape->kind()][kind_b](&part, b, input, arg_3, arg_4);
		}
	}
	havok_timer_try_append("Et");
}

// as havok_collection_agent_collect_contacts, stopping once the collector says so
// @retail 0x2ec130
void c_havok_collection_agent::havok_collection_agent_penetrations(s_havok_collection_query_side const *body, s_havok_collection_query_side const *arg_1, void const *arg_2, s_havok_early_out_collector *collector)
{
	havok_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[0x100];
	c_havok_collection_shape_view const *container = body->shape;
	s_havok_collection_agent_entry const *entry = (s_havok_collection_agent_entry const *)children.data;
	s_havok_collection_query_side part;
	part.parent = body;
	part.placement = body->placement;
	for (int i = children.size - 1; i >= 0; i--)
	{
		long const key = entry->child_key;
		part.shape = container->part(key, buffer);
		part.key = key;
		entry->object->slot1(&part, arg_1, arg_2, collector);
		if (collector->early_out)
		{
			break;
		}
		entry++;
	}
	havok_timer_try_append("Et");
}

// as havok_collection_query_closest_points, stopping once the collector says so
// @retail 0x2ec200
void __cdecl havok_collection_query_penetrations(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, s_havok_early_out_collector *collector)
{
	havok_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[0x100];
	s_havok_collection_query_side part;
	part.placement = a->placement;
	c_havok_collection_shape_view const *container = a->shape;
	part.parent = a;
	long const kind_b = b->shape->kind();
	for (long key = container->first_key(); key != -1; key = container->next_key(key))
	{
		if (input->filter->accepts(input, b, a, container, key).value)
		{
			part.shape = container->part(key, buffer);
			part.key = key;
			input->dispatcher->penetration_queries[part.shape->kind()][kind_b](&part, b, input, collector);
			if (collector->early_out)
			{
				break;
			}
		}
	}
	havok_timer_try_append("Et");
}

// a collector that stops a query early once its flag is set
class c_havok_stoppable_collector
{
public:
	c_havok_stoppable_collector() : early_out(false) {}
	virtual ~c_havok_stoppable_collector() {}

	bool early_out;
};

// passes each pair it is given on to another collector with the two sides
// swapped back
class c_havok_pair_swap_collector : public c_havok_stoppable_collector
{
public:
	c_havok_pair_swap_collector(s_havok_early_out_collector *target) : target(target) {}
	virtual ~c_havok_pair_swap_collector() {}
#if GAME_BUILD
	/* the slot's real function, 0x3018d0: with the checker's empty one the pairs found would be lost.
	   verified at 0x412984 */
	virtual void add_pair(long first, long second)
	{
		((c_havok_flip_body_pair_collector *)(void *)this)->c_havok_flip_body_pair_collector::add(
			(s_havok_child_query_body const *)first, (s_havok_child_query_body const *)second);
	}
#else
	virtual void add_pair(long first, long second) {}
#endif

	s_havok_early_out_collector *target;
};

// a collector that keeps the nearest result, starting from the largest float
class c_havok_nearest_hit_collector
{
public:
	c_havok_nearest_hit_collector() : distance(3.40282347e+38f) {}
	virtual ~c_havok_nearest_hit_collector() {}

	float distance;
};

// passes each hit it is given on to another collector as seen from the
// other side
class c_havok_hit_flip_collector : public c_havok_nearest_hit_collector
{
public:
	c_havok_hit_flip_collector(void *target) : target(target) {}
	virtual ~c_havok_hit_flip_collector() {}
#if GAME_BUILD
	/* the slot's real function, 0x3018f0: with the checker's empty one the hits found would be lost.
	   verified at 0x412974 */
	virtual void add_hit(void const *hit)
	{
		((c_havok_flip_point_collector *)(void *)this)->c_havok_flip_point_collector::add((s_havok_collision_point const *)hit);
	}
#else
	virtual void add_hit(void const *hit) {}
#endif

	void *target;
};

// havok_collection_query_penetrations with the two sides given the other way round
// @retail 0x2ec310
void __cdecl havok_collection_query_penetrations_swapped(s_havok_collection_query_side const *b, s_havok_collection_query_side const *a, s_havok_collection_query_input const *input, s_havok_early_out_collector *collector)
{
	c_havok_pair_swap_collector swapped(collector);
	havok_collection_query_penetrations(a, b, input, (s_havok_early_out_collector *)&swapped);
}

// havok_collection_query_closest_points with the two sides given the other way round
// @retail 0x2ec370
void __cdecl havok_collection_query_closest_points_swapped(s_havok_collection_query_side const *b, s_havok_collection_query_side const *a, s_havok_collection_query_input const *input, void *collector)
{
	c_havok_hit_flip_collector flipped(collector);
	havok_collection_query_closest_points(a, b, input, &flipped);
}
