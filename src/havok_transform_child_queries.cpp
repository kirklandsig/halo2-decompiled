// @flags /O2 /GL-
// Havok (third-party physics library): passing queries on to a collector
// with the child's transform composed into the description's transform.
#include "havok_shape_extents.h"
#include "havok_agent_queries.h"
#include <stddef.h>

typedef char assert_2ecc80_widths[(sizeof(void *) == 4 && sizeof(long) == 4) ? 1 : -1];

struct s_havok_transform_shape
{
	char field_0[0xc];
	long child;
	s_extent_transform transform;
};

struct s_havok_placement_vector
{
	__m128 value;

	void operator=(s_havok_placement_vector const &other) { value = other.value; }
};

struct s_havok_transform_side_placement
{
	s_havok_placement_vector previous_center;
	s_havok_placement_vector current_center;
	s_extent_transform transform;
};

struct s_havok_transform_query_side
{
	s_havok_transform_shape const *shape;
	long shape_key;
	s_havok_transform_side_placement const *placement;
	s_havok_transform_query_side const *parent;

	s_havok_transform_query_side() {}
	s_havok_transform_query_side(s_havok_transform_query_side const *parent_, s_havok_transform_side_placement const *placement_, s_havok_transform_shape const *outer)
	{
		parent = parent_;
		placement = placement_;
		s_havok_transform_shape const *inner = (s_havok_transform_shape const *)outer->child;
		shape_key = parent->shape_key;
		shape = inner;
	}
};

class c_havok_transform_child_agent
{
public:
	virtual void slot0() = 0;
	virtual void slot1(s_havok_transform_query_side const *description, long a, long b, long c) = 0;
	virtual void slot2(s_havok_transform_query_side const *description, long a, long b, long c) = 0;
	virtual void slot3(s_havok_transform_query_side const *description, long arg_1, long arg_2, long arg_3, long arg_4) = 0;
	virtual void slot4(s_havok_transform_query_side const *description, long arg_1, long arg_2, long arg_3) = 0;
	virtual void slot5() = 0;
	virtual void slot6() = 0;
	virtual void slot7(s_havok_transform_query_side const *description, long a, long b) = 0;
};

class c_havok_transform_agent_view
{
public:
	char field_0[0xc];
	c_havok_transform_child_agent *collector;

	void havok_transform_agent_collect_contacts(s_havok_transform_query_side const *description, long arg_1, long arg_2, long arg_3);
	void havok_transform_agent_linear_cast(s_havok_transform_query_side const *description, long arg_1, long arg_2, long arg_3, long arg_4);
};

typedef char assert_description_2ecc80_size[(sizeof(s_havok_transform_query_side) == 0x10) ? 1 : -1];
typedef char assert_class_2ecc80_collector[(offsetof(c_havok_transform_agent_view, collector) == 0xc) ? 1 : -1];
typedef char assert_class_2ece10_collector[(offsetof(c_havok_transform_distance_view, collector) == 0xc) ? 1 : -1];
typedef char assert_class_2ecf20_collector[(offsetof(c_havok_transform_overlap_view, collector) == 0xc) ? 1 : -1];
typedef char assert_class_2ed030_collector[(offsetof(c_havok_transform_filter_view, collector) == 0xc) ? 1 : -1];

// Collects contacts through the agent of the transformed child.
// @retail 0x2ecc80
void c_havok_transform_agent_view::havok_transform_agent_collect_contacts(s_havok_transform_query_side const *description, long arg_1, long arg_2, long arg_3)
{
	s_havok_transform_shape const *shape = description->shape;
	s_havok_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	// Retail reloads the placement pointer for composition after the bounds copy.
	placement.transform.compose(&(*(s_havok_transform_side_placement const *const volatile *)&description->placement)->transform, &shape->transform);
	c_havok_transform_child_agent *target = collector;
	s_havok_transform_query_side child(description, &placement, shape);
	target->slot4(&child, arg_1, arg_2, arg_3);
}

// Casts along a path through the agent of the transformed child.
// @retail 0x2ecd00
void c_havok_transform_agent_view::havok_transform_agent_linear_cast(s_havok_transform_query_side const *description, long arg_1, long arg_2, long arg_3, long arg_4)
{
	s_havok_transform_shape const *shape = description->shape;
	s_havok_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	// Retail reloads the placement pointer for composition after the bounds copy.
	placement.transform.compose(&(*(s_havok_transform_side_placement const *const volatile *)&description->placement)->transform, &shape->transform);
	c_havok_transform_child_agent *target = collector;
	s_havok_transform_query_side child(description, &placement, shape);
	target->slot3(&child, arg_1, arg_2, arg_3, arg_4);
}

class c_havok_typed_shape_view
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long type() { return 0; }
};

typedef void (__cdecl *t_havok_transform_cast_query)(s_havok_transform_query_side const *description, c_havok_typed_shape_view **other, void *dispatcher, long arg_3, long arg_4);

struct s_havok_transform_cast_table
{
	char field_0[0x318c];
	// Retail 0x2e5990 initializes 32 rows of 32 four-byte entries.
	t_havok_transform_cast_query handlers[32][32];
};

typedef char assert_dispatcher_2ecd80_offset[(offsetof(s_havok_transform_cast_table, handlers) == 0x318c) ? 1 : -1];
typedef char assert_dispatcher_2ecd80_row[(sizeof(((s_havok_transform_cast_table *)0)->handlers[0]) == 0x80) ? 1 : -1];
typedef char assert_dispatcher_2ecd80_table[(sizeof(((s_havok_transform_cast_table *)0)->handlers) == 0x1000) ? 1 : -1];

// passing a pair on to the handler a table picks by the two shapes' types
// @retail 0x2ecd80
void __cdecl havok_transform_query_linear_cast(s_havok_transform_query_side const *description, c_havok_typed_shape_view **other, s_havok_transform_cast_table **dispatcher, long arg_3, long arg_4)
{
	s_havok_transform_shape const *shape = description->shape;
	s_havok_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	// Retail reads the placement pointer again for composition after copying
	// the two vectors; keep this read separate from those bounds reads.
	placement.transform.compose(&(*(s_havok_transform_side_placement const *const volatile *)&description->placement)->transform, &shape->transform);
	s_havok_transform_query_side child(description, &placement, shape);
	long first = ((c_havok_typed_shape_view *)child.shape)->type();
	long second = (*other)->type();
	(*dispatcher)->handlers[first][second](&child, other, dispatcher, arg_3, arg_4);
}

// Finds closest points through the agent of the transformed child.
// @retail 0x2ece10
void c_havok_transform_distance_view::havok_transform_agent_closest_points(void const *a, void const *b, void const *input, void *out)
{
	s_havok_transform_query_side const *description = (s_havok_transform_query_side const *)a;
	s_havok_transform_shape const *shape = description->shape;
	s_havok_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	// Retail reloads the placement pointer for composition after the bounds copy.
	placement.transform.compose(&(*(s_havok_transform_side_placement const *const volatile *)&description->placement)->transform, &shape->transform);
	c_havok_transform_child_agent *target = collector;
	s_havok_transform_query_side child(description, &placement, shape);
	target->slot2(&child, (long)b, (long)input, (long)out);
}

// selects the pair handler after composing the wrapper's child placement
struct s_havok_transform_closest_table
{
	char field_0[0x218c];
	typedef void (__cdecl *handler)(s_havok_transform_query_side const *description, c_havok_typed_shape_view **other, void const *input, void *out);
	// Retail 0x2e5990 initializes 32 rows of 32 four-byte entries.
	handler handlers[32][32];
};

typedef char assert_dispatcher_2ece90_offset[(offsetof(s_havok_transform_closest_table, handlers) == 0x218c) ? 1 : -1];
typedef char assert_dispatcher_2ece90_row[(sizeof(((s_havok_transform_closest_table *)0)->handlers[0]) == 0x80) ? 1 : -1];
typedef char assert_dispatcher_2ece90_table[(sizeof(((s_havok_transform_closest_table *)0)->handlers) == 0x1000) ? 1 : -1];

// Finds closest points to the child of a transform shape at its composed placement.
// @retail 0x2ece90
void __cdecl havok_transform_query_closest_points(void const *a, void const *b, void const *input, void *out)
{
	s_havok_transform_query_side const *description = (s_havok_transform_query_side const *)a;
	c_havok_typed_shape_view **other = (c_havok_typed_shape_view **)b;
	s_havok_transform_closest_table **dispatcher = (s_havok_transform_closest_table **)input;
	s_havok_transform_shape const *shape = description->shape;
	s_havok_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	// Retail reloads the placement pointer for composition after the bounds copy.
	placement.transform.compose(&(*(s_havok_transform_side_placement const *const volatile *)&description->placement)->transform, &shape->transform);
	s_havok_transform_query_side child(description, &placement, shape);
	long first = ((c_havok_typed_shape_view *)child.shape)->type();
	long second = (*other)->type();
	(*dispatcher)->handlers[first][second](&child, other, input, out);
}

// Tests for overlap through the agent of the transformed child.
// @retail 0x2ecf20
void c_havok_transform_overlap_view::havok_transform_agent_penetrations(void const *a, void const *b, void const *input, void *out)
{
	s_havok_transform_query_side const *description = (s_havok_transform_query_side const *)a;
	s_havok_transform_shape const *shape = description->shape;
	s_havok_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	// Retail reloads the placement pointer for composition after the bounds copy.
	placement.transform.compose(&(*(s_havok_transform_side_placement const *const volatile *)&description->placement)->transform, &shape->transform);
	c_havok_transform_child_agent *target = collector;
	s_havok_transform_query_side child(description, &placement, shape);
	target->slot1(&child, (long)b, (long)input, (long)out);
}

// selects the pair handler after composing the wrapper's child placement
struct s_havok_transform_penetration_table
{
	char field_0[0x118c];
	typedef void (__cdecl *handler)(s_havok_transform_query_side const *description, c_havok_typed_shape_view **other, void const *input, void *out);
	// Retail 0x2e5990 initializes 32 rows of 32 four-byte entries.
	handler handlers[32][32];
};

typedef char assert_dispatcher_2ecfa0_offset[(offsetof(s_havok_transform_penetration_table, handlers) == 0x118c) ? 1 : -1];
typedef char assert_dispatcher_2ecfa0_row[(sizeof(((s_havok_transform_penetration_table *)0)->handlers[0]) == 0x80) ? 1 : -1];
typedef char assert_dispatcher_2ecfa0_table[(sizeof(((s_havok_transform_penetration_table *)0)->handlers) == 0x1000) ? 1 : -1];

// Tests the child of a transform shape for overlap at its composed placement.
// @retail 0x2ecfa0
void __cdecl havok_transform_query_penetrations(void const *a, void const *b, void const *input, void *out)
{
	s_havok_transform_query_side const *description = (s_havok_transform_query_side const *)a;
	c_havok_typed_shape_view **other = (c_havok_typed_shape_view **)b;
	s_havok_transform_penetration_table **dispatcher = (s_havok_transform_penetration_table **)input;
	s_havok_transform_shape const *shape = description->shape;
	s_havok_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	// Retail reloads the placement pointer for composition after the bounds copy.
	placement.transform.compose(&(*(s_havok_transform_side_placement const *const volatile *)&description->placement)->transform, &shape->transform);
	s_havok_transform_query_side child(description, &placement, shape);
	long first = ((c_havok_typed_shape_view *)child.shape)->type();
	long second = (*other)->type();
	(*dispatcher)->handlers[first][second](&child, other, input, out);
}

// Passes a filter update to the agent of the transformed child.
// @retail 0x2ed030
void c_havok_transform_filter_view::havok_transform_agent_update_filter(void const *a, void const *b, void *out)
{
	s_havok_transform_query_side const *description = (s_havok_transform_query_side const *)a;
	s_havok_transform_shape const *shape = description->shape;
	s_havok_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	// Retail reloads the placement pointer for composition after the bounds copy.
	placement.transform.compose(&(*(s_havok_transform_side_placement const *const volatile *)&description->placement)->transform, &shape->transform);
	c_havok_transform_child_agent *target = collector;
	s_havok_transform_query_side child(description, &placement, shape);
	target->slot7(&child, (long)b, (long)out);
}
