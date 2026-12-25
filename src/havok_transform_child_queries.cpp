// @flags /O2 /GL-
// Havok combines the wrapper's world transform with the child's local transform for collision queries.
// The child keeps the parent's shape key and both center positions.
#include "havok_shape_extents.h"
#include "havok_agent_queries.h"
#include <stddef.h>
#include "havok_transform_child_queries.h"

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
	virtual void slot3(s_havok_transform_query_side const *description, long b, long input, long cast_collector, long start) = 0;
	virtual void slot4(s_havok_transform_query_side const *description, long b, long input, long hits) = 0;
	virtual void slot5() = 0;
	virtual void slot6() = 0;
	virtual void slot7(s_havok_transform_query_side const *description, long a, long b) = 0;
};

class c_havok_transform_agent_view
{
public:
	char field_0[0xc];
	c_havok_transform_child_agent *collector;

	void havok_transform_agent_collect_contacts(s_havok_transform_query_side const *description, long b, long input, long hits);
	void havok_transform_agent_linear_cast(s_havok_transform_query_side const *description, long b, long input, long cast_collector, long start);
};

typedef char assert_description_2ecc80_size[(sizeof(s_havok_transform_query_side) == 0x10) ? 1 : -1];
typedef char assert_class_2ecc80_collector[(offsetof(c_havok_transform_agent_view, collector) == 0xc) ? 1 : -1];
typedef char assert_class_2ece10_collector[(offsetof(c_havok_transform_distance_view, collector) == 0xc) ? 1 : -1];
typedef char assert_class_2ecf20_collector[(offsetof(c_havok_transform_overlap_view, collector) == 0xc) ? 1 : -1];
typedef char assert_class_2ed030_collector[(offsetof(c_havok_transform_filter_view, collector) == 0xc) ? 1 : -1];

// Each query reloads the placement pointer after copying both centers to match the original's code.
// @retail 0x2ecc80
void c_havok_transform_agent_view::havok_transform_agent_collect_contacts(s_havok_transform_query_side const *description, long b, long input, long hits)
{
	s_havok_transform_shape const *shape = description->shape;
	s_havok_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	placement.transform.compose(&(*(s_havok_transform_side_placement const *const volatile *)&description->placement)->transform, &shape->transform);
	c_havok_transform_child_agent *target = collector;
	s_havok_transform_query_side child(description, &placement, shape);
	target->slot4(&child, b, input, hits);
}

// @retail 0x2ecd00
void c_havok_transform_agent_view::havok_transform_agent_linear_cast(s_havok_transform_query_side const *description, long b, long input, long cast_collector, long start)
{
	s_havok_transform_shape const *shape = description->shape;
	s_havok_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	placement.transform.compose(&(*(s_havok_transform_side_placement const *const volatile *)&description->placement)->transform, &shape->transform);
	c_havok_transform_child_agent *target = collector;
	s_havok_transform_query_side child(description, &placement, shape);
	target->slot3(&child, b, input, cast_collector, start);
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

typedef void (__cdecl *t_havok_transform_cast_query)(s_havok_transform_query_side const *description, c_havok_typed_shape_view **other, void *dispatcher, long cast_collector, long start);

// s_havok_agent_reset_view::reset initializes all three query tables with 32 rows of 32 four-byte entries.
struct s_havok_transform_cast_table
{
	char field_0[0x318c];
	t_havok_transform_cast_query handlers[32][32];
};

typedef char assert_dispatcher_2ecd80_offset[(offsetof(s_havok_transform_cast_table, handlers) == 0x318c) ? 1 : -1];
typedef char assert_dispatcher_2ecd80_row[(sizeof(((s_havok_transform_cast_table *)0)->handlers[0]) == 0x80) ? 1 : -1];
typedef char assert_dispatcher_2ecd80_table[(sizeof(((s_havok_transform_cast_table *)0)->handlers) == 0x1000) ? 1 : -1];

// Without a stored agent, the child and the other shape supply the two type indices for the cast handler.
// @retail 0x2ecd80
void __cdecl havok_transform_query_linear_cast(s_havok_transform_query_side const *description, c_havok_typed_shape_view **other, s_havok_transform_cast_table **dispatcher, long cast_collector, long start)
{
	s_havok_transform_shape const *shape = description->shape;
	s_havok_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	placement.transform.compose(&(*(s_havok_transform_side_placement const *const volatile *)&description->placement)->transform, &shape->transform);
	s_havok_transform_query_side child(description, &placement, shape);
	long first = ((c_havok_typed_shape_view *)child.shape)->type();
	long second = (*other)->type();
	(*dispatcher)->handlers[first][second](&child, other, dispatcher, cast_collector, start);
}

// @retail 0x2ece10
void c_havok_transform_distance_view::havok_transform_agent_closest_points(void const *a, void const *b, void const *input, void *out)
{
	s_havok_transform_query_side const *description = (s_havok_transform_query_side const *)a;
	s_havok_transform_shape const *shape = description->shape;
	s_havok_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	placement.transform.compose(&(*(s_havok_transform_side_placement const *const volatile *)&description->placement)->transform, &shape->transform);
	c_havok_transform_child_agent *target = collector;
	s_havok_transform_query_side child(description, &placement, shape);
	target->slot2(&child, (long)b, (long)input, (long)out);
}

struct s_havok_transform_closest_table
{
	char field_0[0x218c];
	typedef void (__cdecl *handler)(s_havok_transform_query_side const *description, c_havok_typed_shape_view **other, void const *input, void *out);
	handler handlers[32][32];
};

typedef char assert_dispatcher_2ece90_offset[(offsetof(s_havok_transform_closest_table, handlers) == 0x218c) ? 1 : -1];
typedef char assert_dispatcher_2ece90_row[(sizeof(((s_havok_transform_closest_table *)0)->handlers[0]) == 0x80) ? 1 : -1];
typedef char assert_dispatcher_2ece90_table[(sizeof(((s_havok_transform_closest_table *)0)->handlers) == 0x1000) ? 1 : -1];

// The closest-point handler depends on the child shape type and the other shape type.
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
	placement.transform.compose(&(*(s_havok_transform_side_placement const *const volatile *)&description->placement)->transform, &shape->transform);
	s_havok_transform_query_side child(description, &placement, shape);
	long first = ((c_havok_typed_shape_view *)child.shape)->type();
	long second = (*other)->type();
	(*dispatcher)->handlers[first][second](&child, other, input, out);
}

// @retail 0x2ecf20
void c_havok_transform_overlap_view::havok_transform_agent_penetrations(void const *a, void const *b, void const *input, void *out)
{
	s_havok_transform_query_side const *description = (s_havok_transform_query_side const *)a;
	s_havok_transform_shape const *shape = description->shape;
	s_havok_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	placement.transform.compose(&(*(s_havok_transform_side_placement const *const volatile *)&description->placement)->transform, &shape->transform);
	c_havok_transform_child_agent *target = collector;
	s_havok_transform_query_side child(description, &placement, shape);
	target->slot1(&child, (long)b, (long)input, (long)out);
}

struct s_havok_transform_penetration_table
{
	char field_0[0x118c];
	typedef void (__cdecl *handler)(s_havok_transform_query_side const *description, c_havok_typed_shape_view **other, void const *input, void *out);
	handler handlers[32][32];
};

typedef char assert_dispatcher_2ecfa0_offset[(offsetof(s_havok_transform_penetration_table, handlers) == 0x118c) ? 1 : -1];
typedef char assert_dispatcher_2ecfa0_row[(sizeof(((s_havok_transform_penetration_table *)0)->handlers[0]) == 0x80) ? 1 : -1];
typedef char assert_dispatcher_2ecfa0_table[(sizeof(((s_havok_transform_penetration_table *)0)->handlers) == 0x1000) ? 1 : -1];

// The overlap test uses the child shape type in place of the wrapper type.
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
	placement.transform.compose(&(*(s_havok_transform_side_placement const *const volatile *)&description->placement)->transform, &shape->transform);
	s_havok_transform_query_side child(description, &placement, shape);
	long first = ((c_havok_typed_shape_view *)child.shape)->type();
	long second = (*other)->type();
	(*dispatcher)->handlers[first][second](&child, other, input, out);
}

// @retail 0x2ed030
void c_havok_transform_filter_view::havok_transform_agent_update_filter(void const *a, void const *b, void *out)
{
	s_havok_transform_query_side const *description = (s_havok_transform_query_side const *)a;
	s_havok_transform_shape const *shape = description->shape;
	s_havok_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	placement.transform.compose(&(*(s_havok_transform_side_placement const *const volatile *)&description->placement)->transform, &shape->transform);
	c_havok_transform_child_agent *target = collector;
	s_havok_transform_query_side child(description, &placement, shape);
	target->slot7(&child, (long)b, (long)out);
}
