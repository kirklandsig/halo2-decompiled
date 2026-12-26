// @flags /O2 /GL- /GX
// Havok (third-party physics library): collision queries between a shape collection and another shape. The
// pair's agent delegates to stored child agents. Queries without an agent filter children by key and
// dispatch by the two shape types. Each query records start and end marks when the timing buffer has room.

#include "havok_timer_marks.h"
#include "havok_collection_agent.h"
#include "havok_collection_queries.h"

#if GAME_BUILD // the PC version passes pairs and hits on through these collectors
#include "havok_flip_collectors.h"
#endif

enum
{
	k_havok_shape_type_count = 32,
	k_deleting_destructor_free_flag = 1
};

#define k_havok_maximum_hit_distance 3.40282347e+38f

class c_havok_collection_shape_view;

// One side of a query: a shape, its key in the collection it is a child of, the address of its placement, and
// the side it is a child of. A child has the placement of its collection.
struct s_havok_collection_query_side
{
	c_havok_collection_shape_view const *shape;
	long key;
	long placement;
	s_havok_collection_query_side const *parent;
};

// a shape as the queries use it; those from first_key on are for shape collections only
class c_havok_collection_shape_view
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	// the shape type, one of those that havok_shape_type_get_name lists
	virtual long kind() const { return 0; }
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	// the keys of the children, ending with NONE
	virtual long first_key() const { return NONE; }
	virtual long next_key(long key) const { return NONE; }
	// the child of that key, built in the buffer if the collection does not hold it as a shape
	virtual c_havok_collection_shape_view const *part(long key, char *buffer) const { return 0; }
};

// The answer of a filter. The constructor is there to match the original's code, which returns the answer
// through a hidden pointer.
class c_havok_collection_filter_answer
{
public:
	c_havok_collection_filter_answer() {}

	char value;
};

struct s_havok_collection_query_input;

// the filter of a query, which says whether one child of a collection may meet the other side
class c_havok_collection_part_filter
{
public:
	virtual c_havok_collection_filter_answer accepts(s_havok_collection_query_input const *input, s_havok_collection_query_side const *other, s_havok_collection_query_side const *container_body, c_havok_collection_shape_view const *container, long key) const = 0;
};

struct s_havok_early_out_collector;

typedef void (__cdecl *t_havok_collection_penetration_query)(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, s_havok_early_out_collector *collector);
typedef void (__cdecl *t_havok_collection_closest_query)(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, void *collector);
typedef void (__cdecl *t_havok_collection_cast_query)(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, void *collector, void *start_collector);

// The collision dispatcher (s_havok_collision_dispatcher) as the queries use it: a function for each kind of
// query and each pair of shape types.
struct s_havok_collection_query_tables
{
	char unknown0[0x118c];
	t_havok_collection_penetration_query penetration_queries[k_havok_shape_type_count][k_havok_shape_type_count];
	t_havok_collection_closest_query closest_point_queries[k_havok_shape_type_count][k_havok_shape_type_count];
	t_havok_collection_cast_query linear_cast_queries[k_havok_shape_type_count][k_havok_shape_type_count];
};

// the start of a query's input
struct s_havok_collection_query_input
{
	s_havok_collection_query_tables *dispatcher;
	c_havok_collection_part_filter *filter;
};

// the start of a collector of penetrations; the query stops once early_out is set
struct s_havok_early_out_collector
{
	long field_0;
	bool early_out;
};

// The agent of a child. slot1 looks for penetrations, slot2 for closest points, slot3 casts along a path,
// slot4 collects contacts and slot5 releases the agent.
class c_havok_collection_child_agent
{
public:
	virtual void slot0() = 0;
	virtual void slot1(s_havok_collection_query_side const *body, void const *other, void const *input, s_havok_early_out_collector *collector) = 0;
	virtual void slot2(s_havok_collection_query_side const *body, void const *other, void const *input, void *collector) = 0;
	virtual void slot3(s_havok_collection_query_side const *body, void const *other, void const *query, void *collector, void *start_collector) = 0;
	virtual void slot4(s_havok_collection_query_side const *body, void const *other, void const *input, void *contact_output) = 0;
	virtual void slot5() = 0;
};

struct s_havok_collection_agent_entry
{
	long child_key;
	c_havok_collection_child_agent *object;
};

// The agent of the collection as its cleanup uses it. The agent of a multisphere has the same layout.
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

// Releases every child agent and then destroys the agent itself through slot0, its deleting destructor.
// @retail 0x2ebc50
void c_havok_keyed_agent_owner::havok_collection_agent_cleanup()
{
	for (int i = 0; i < count; i++)
	{
		entries[i].object->slot5();
	}
	slot0(k_deleting_destructor_free_flag);
}

// Collects the contacts of a shape collection through its child agents.
// @retail 0x2ebc80
void c_havok_collection_agent::havok_collection_agent_collect_contacts(s_havok_collection_query_side const *body, s_havok_collection_query_side const *other, void const *input, s_havok_collection_contact_output *contact_output)
{
	havok_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[sizeof(s_havok_collection_child_buffer)];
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
		entry->object->slot4(&part, other, input, contact_output);
		entry++;
	}
	havok_timer_try_append("Et");
}

// Finds closest points to a shape collection through its child agents.
// @retail 0x2ebd60
void c_havok_collection_agent::havok_collection_agent_closest_points(s_havok_collection_query_side const *body, s_havok_collection_query_side const *other, void const *input, void *collector)
{
	havok_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[sizeof(s_havok_collection_child_buffer)];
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
		entry->object->slot2(&part, other, input, collector);
		entry++;
	}
	havok_timer_try_append("Et");
}

// For each accepted child of the collection, the two shape types select the closest point query.
// @retail 0x2ebe40
void __cdecl havok_collection_query_closest_points(s_havok_collection_query_side const *collection_body, s_havok_collection_query_side const *other_body, s_havok_collection_query_input const *input, void *collector)
{
	havok_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[sizeof(s_havok_collection_child_buffer)];
	s_havok_collection_query_side part;
	part.placement = collection_body->placement;
	c_havok_collection_shape_view const *container = collection_body->shape;
	part.parent = collection_body;
	long const other_shape_kind = other_body->shape->kind();
	for (long key = container->first_key(); key != NONE; key = container->next_key(key))
	{
		if (input->filter->accepts(input, other_body, collection_body, container, key).value)
		{
			part.shape = container->part(key, buffer);
			part.key = key;
			input->dispatcher->closest_point_queries[part.shape->kind()][other_shape_kind](&part, other_body, input, collector);
		}
	}
	havok_timer_try_append("Et");
}

// As in the original, the entry pointer never advances. The first stored agent casts its child once
// per stored entry. The optional start_collector receives closest points at the start of the path.
// @retail 0x2ebf50
void c_havok_collection_agent::havok_collection_agent_linear_cast(s_havok_collection_query_side const *body, s_havok_collection_query_side const *other, s_havok_collection_cast_query const *query, void *collector, void *start_collector)
{
	havok_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[sizeof(s_havok_collection_child_buffer)];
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
		entry->object->slot3(&part, other, query, collector, start_collector);
	}
	havok_timer_try_append("Et");
}

// Without a stored agent, the dispatcher casts each accepted child of the collection against the other body.
// @retail 0x2ec020
void __cdecl havok_collection_query_linear_cast(s_havok_collection_query_side const *collection_body, s_havok_collection_query_side const *other_body, s_havok_collection_query_input const *input, void *collector, void *start_collector)
{
	havok_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[sizeof(s_havok_collection_child_buffer)];
	s_havok_collection_query_side part;
	part.placement = collection_body->placement;
	c_havok_collection_shape_view const *container = collection_body->shape;
	part.parent = collection_body;
	long const other_shape_kind = other_body->shape->kind();
	for (long key = container->first_key(); key != NONE; key = container->next_key(key))
	{
		if (input->filter->accepts(input, other_body, collection_body, container, key).value)
		{
			part.shape = container->part(key, buffer);
			part.key = key;
			input->dispatcher->linear_cast_queries[part.shape->kind()][other_shape_kind](
				&part, other_body, input, collector, start_collector);
		}
	}
	havok_timer_try_append("Et");
}

// Looks for penetrations through the child agents until the collector has enough.
// @retail 0x2ec130
void c_havok_collection_agent::havok_collection_agent_penetrations(s_havok_collection_query_side const *body, s_havok_collection_query_side const *other, void const *input, s_havok_early_out_collector *collector)
{
	havok_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[sizeof(s_havok_collection_child_buffer)];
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
		entry->object->slot1(&part, other, input, collector);
		if (collector->early_out)
		{
			break;
		}
		entry++;
	}
	havok_timer_try_append("Et");
}

// Tests accepted children of the collection against the other body until the collector asks to stop or the keys run out.
// @retail 0x2ec200
void __cdecl havok_collection_query_penetrations(s_havok_collection_query_side const *collection_body, s_havok_collection_query_side const *other_body, s_havok_collection_query_input const *input, s_havok_early_out_collector *collector)
{
	havok_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[sizeof(s_havok_collection_child_buffer)];
	s_havok_collection_query_side part;
	part.placement = collection_body->placement;
	c_havok_collection_shape_view const *container = collection_body->shape;
	part.parent = collection_body;
	long const other_shape_kind = other_body->shape->kind();
	for (long key = container->first_key(); key != NONE; key = container->next_key(key))
	{
		if (input->filter->accepts(input, other_body, collection_body, container, key).value)
		{
			part.shape = container->part(key, buffer);
			part.key = key;
			input->dispatcher->penetration_queries[part.shape->kind()][other_shape_kind](&part, other_body, input, collector);
			if (collector->early_out)
			{
				break;
			}
		}
	}
	havok_timer_try_append("Et");
}

// A penetration query checks early_out after each child it tests.
class c_havok_stoppable_collector
{
public:
	c_havok_stoppable_collector() : early_out(false) {}
	virtual ~c_havok_stoppable_collector() {}

	bool early_out;
};

// Passes each pair on to another collector with the two sides swapped back. Nothing copies the other
// collector's early_out, so a query with this collector does not stop early.
class c_havok_pair_swap_collector : public c_havok_stoppable_collector
{
public:
	c_havok_pair_swap_collector(s_havok_early_out_collector *target) : target(target) {}
	virtual ~c_havok_pair_swap_collector() {}
#if GAME_BUILD
	/* In the original's table this slot is c_havok_flip_body_pair_collector::add. With the empty function
	   below, the PC version would lose the pairs found. */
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

// The hit limit starts at the largest finite float and follows the target collector's limit after each hit.
class c_havok_nearest_hit_collector
{
public:
	c_havok_nearest_hit_collector() : distance(k_havok_maximum_hit_distance) {}
	virtual ~c_havok_nearest_hit_collector() {}

	float distance;
};

// The collector swaps the bodies, moves the point along the normal and reverses the normal.
class c_havok_hit_flip_collector : public c_havok_nearest_hit_collector
{
public:
	c_havok_hit_flip_collector(void *target) : target(target) {}
	virtual ~c_havok_hit_flip_collector() {}
#if GAME_BUILD
	/* In the original's table this slot is c_havok_flip_point_collector::add. With the empty function below,
	   the PC version would lose the hits found. */
	virtual void add_hit(void const *hit)
	{
		((c_havok_flip_point_collector *)(void *)this)->c_havok_flip_point_collector::add((s_havok_collision_point const *)hit);
	}
#else
	virtual void add_hit(void const *hit) {}
#endif

	void *target;
};

// The caller supplies the collection second. Test it first and swap each reported pair back.
// @retail 0x2ec310
void __cdecl havok_collection_query_penetrations_swapped(s_havok_collection_query_side const *other_body, s_havok_collection_query_side const *collection_body, s_havok_collection_query_input const *input, s_havok_early_out_collector *collector)
{
	c_havok_pair_swap_collector swapped(collector);
	havok_collection_query_penetrations(collection_body, other_body, input, (s_havok_early_out_collector *)&swapped);
}

// The caller supplies the collection second. Test it first and flip each hit back to the caller's order.
// @retail 0x2ec370
void __cdecl havok_collection_query_closest_points_swapped(s_havok_collection_query_side const *other_body, s_havok_collection_query_side const *collection_body, s_havok_collection_query_input const *input, void *collector)
{
	c_havok_hit_flip_collector flipped(collector);
	havok_collection_query_closest_points(collection_body, other_body, input, &flipped);
}
