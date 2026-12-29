// @flags /O2 /GL-
// A transform shape wraps one child shape and places it by a rotation and a translation.
// Each query combines the wrapper's world transform with the child's local transform.
// The child keeps the wrapper's shape key and the first two vectors of its placement.
// For a moving body these hold the previous and current centers of mass.
// The physlib_transform_agent_ functions use the stored child agent for contacts, closest points,
// overlaps, sweeps and filter updates.
// The physlib_transform_query_ functions use the two shape types to select a handler for closest
// points, overlaps or sweeps without a stored agent.
// A collector receives the hits that a query finds.
#include "physlib_shape_extents.h"
#include "physlib_agent_queries.h"
#include "physlib_query_transform.h"
#include "physlib_dispatcher_views.h"
#include "layout_checks.h"
#include "physlib_transform_child_queries.h"
#include "physlib_wrapped_shape_queries.h"

CHECK_LAYOUT(sizeof(void *) == 4 && sizeof(long) == 4);

// This view of the transform shape holds the address of the child and the child's placement in the wrapper.
// The factory in physlib_transform_agent.h uses a typed child pointer and a placement copy constructor.
// Queries copy the two positions separately before composing the transforms.
struct s_physlib_transform_shape
{
	char shape_base[0xc]; // Reference header and user value.
	long child;
	s_extent_transform transform;
};

struct s_physlib_placement_vector
{
	__m128 value;

	void operator=(s_physlib_placement_vector const &other) { value = other.value; }
};

struct s_physlib_transform_side_placement
{
	s_physlib_placement_vector previous_center;
	s_physlib_placement_vector current_center;
	s_extent_transform transform;
};

// One body of the pair in a query: its shape, its key in the parent shape, its placement and its parent.
// The second constructor describes the child of a wrapper. The child keeps the wrapper's key.
// Only the outer shape must be a wrapper. The child can have any shape type.
struct s_physlib_transform_query_side
{
	s_physlib_transform_shape const *shape;
	long shape_key;
	s_physlib_transform_side_placement const *placement;
	s_physlib_transform_query_side const *parent;

	s_physlib_transform_query_side() {}
	s_physlib_transform_query_side(s_physlib_transform_query_side const *parent_,
		s_physlib_transform_side_placement const *placement_, s_physlib_transform_shape const *outer)
	{
		parent = parent_;
		placement = placement_;
		s_physlib_transform_shape const *inner = (s_physlib_transform_shape const *)outer->child;
		shape_key = parent->shape_key;
		shape = inner;
	}
};

// This view of the stored child agent has the five functions that the queries below call.
// The long arguments carry addresses. The three unused slots mark the positions of
// destruction, cleanup and the body order query in the child agent's virtual table.
class c_physlib_transform_child_agent
{
public:
	virtual void destroy() = 0;
	virtual void get_penetrations(s_physlib_transform_query_side const *description,
		long other_body, long input, long collector) = 0;
	virtual void get_closest_points(s_physlib_transform_query_side const *description,
		long other_body, long input, long collector) = 0;
	virtual void linear_cast(s_physlib_transform_query_side const *description,
		long other_body, long input, long cast_collector, long start_collector) = 0;
	virtual void process_contacts(s_physlib_transform_query_side const *description,
		long other_body, long input, long hits) = 0;
	virtual void cleanup() = 0;
	virtual void is_swapped() = 0;
	virtual void update_filter(s_physlib_transform_query_side const *description,
		long other_body, long input) = 0;
};

CHECK_SIZE(s_physlib_transform_query_side, 0x10);
CHECK_OFFSET(c_physlib_transform_distance_view, child_agent, 0xc);
CHECK_OFFSET(c_physlib_transform_overlap_view, child_agent, 0xc);
CHECK_OFFSET(c_physlib_transform_filter_view, child_agent, 0xc);

// The stored agent appends contacts between the transformed child and the other body.
// Each query reloads the placement pointer after copying both centers to match the original's code.
// @retail 0x2ecc80
void c_physlib_transform_agent_view::physlib_transform_agent_collect_contacts(
	s_physlib_transform_query_side const *transform_body, long other_body, long input, long hits)
{
	s_physlib_transform_shape const *shape = transform_body->shape;
	s_physlib_transform_side_placement placement;
	placement.previous_center = transform_body->placement->previous_center;
	placement.current_center = transform_body->placement->current_center;
	placement.transform.compose(
		&(*(s_physlib_transform_side_placement const *const volatile *)&transform_body->placement)->transform,
		&shape->transform);
	c_physlib_transform_child_agent *target = child_agent;
	s_physlib_transform_query_side child(transform_body, &placement, shape);
	target->process_contacts(&child, other_body, input, hits);
}

// Sweeps the child and sends initial contacts to start_collector when supplied.
// @retail 0x2ecd00
void c_physlib_transform_agent_view::physlib_transform_agent_linear_cast(
	s_physlib_transform_query_side const *transform_body, long other_body, long input, long cast_collector, long start_collector)
{
	s_physlib_transform_shape const *shape = transform_body->shape;
	s_physlib_transform_side_placement placement;
	placement.previous_center = transform_body->placement->previous_center;
	placement.current_center = transform_body->placement->current_center;
	placement.transform.compose(
		&(*(s_physlib_transform_side_placement const *const volatile *)&transform_body->placement)->transform,
		&shape->transform);
	c_physlib_transform_child_agent *target = child_agent;
	s_physlib_transform_query_side child(transform_body, &placement, shape);
	target->linear_cast(&child, other_body, input, cast_collector, start_collector);
}

// Only type is called through this view of the child and opposing shapes.
class c_physlib_typed_shape_view
{
public:
	virtual void destroy() {}
	virtual void copy_name() {}
	virtual void set_name() {}
	virtual void get_type_descriptor() {}
	virtual void add_referenced_object() {}
	virtual long type() { return 0; }
};

typedef void (__cdecl *t_physlib_transform_cast_query)(s_physlib_transform_query_side const *description,
	c_physlib_typed_shape_view **other_body, void *cast_input, long cast_collector, long start_collector);

// This view of the collision dispatcher has its table of cast handlers. The type of the first shape selects
// the row and the type of the second shape selects the column.
// Each body begins with its shape pointer and each query input begins with its dispatcher.
// The table lookup uses those first fields. The selected handler receives the complete records.
// s_physlib_agent_reset_view::reset initializes all three query tables with 32 rows of 32 four-byte entries.
struct s_physlib_transform_cast_table
{
	char dispatcher_prefix[offsetof(s_physlib_agent_reset_view, linear_cast)];
	t_physlib_transform_cast_query handlers[k_dispatch_shape_count][k_dispatch_shape_count];
};

CHECK_OFFSET(s_physlib_transform_cast_table, handlers, 0x318c);
CHECK_LAYOUT(sizeof(((s_physlib_transform_cast_table *)0)->handlers[0]) == 0x80);
CHECK_LAYOUT(sizeof(((s_physlib_transform_cast_table *)0)->handlers) == 0x1000);

// Casts the transformed child against the other shape without a stored agent.
// The two shape types select the cast handler. The interface names each record by its first
// field, so the lookup casts back to the body and query input. The handler gets both in full.
// @retail 0x2ecd80
void __cdecl physlib_transform_query_linear_cast(
	s_physlib_transform_query_side const *transform_body, c_physlib_typed_shape_view **other_body,
	s_physlib_transform_cast_table **cast_input, long cast_collector, long start_collector)
{
	s_physlib_transform_shape const *shape = transform_body->shape;
	s_physlib_transform_side_placement placement;
	placement.previous_center = transform_body->placement->previous_center;
	placement.current_center = transform_body->placement->current_center;
	placement.transform.compose(
		&(*(s_physlib_transform_side_placement const *const volatile *)&transform_body->placement)->transform,
		&shape->transform);
	s_physlib_transform_query_side child(transform_body, &placement, shape);
	long first = ((c_physlib_typed_shape_view *)child.shape)->type();
	long second = ((c_physlib_typed_shape_view *)((s_physlib_child_query_body const *)other_body)->shape)->type();
	((s_physlib_transform_cast_table const *)
		((s_physlib_contact_query_input const *)cast_input)->dispatcher)->handlers[first][second](
		&child, other_body, cast_input, cast_collector, start_collector);
}

// The stored agent reports closest points between the child and the other shape.
// @retail 0x2ece10
void c_physlib_transform_distance_view::physlib_transform_agent_closest_points(
	void const *transform_body, void const *other_body, void const *input, void *collector)
{
	s_physlib_transform_query_side const *description = (s_physlib_transform_query_side const *)transform_body;
	s_physlib_transform_shape const *shape = description->shape;
	s_physlib_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	placement.transform.compose(
		&(*(s_physlib_transform_side_placement const *const volatile *)&description->placement)->transform,
		&shape->transform);
	c_physlib_transform_child_agent *target = child_agent;
	s_physlib_transform_query_side child(description, &placement, shape);
	target->get_closest_points(&child, (long)other_body, (long)input, (long)collector);
}

struct s_physlib_transform_closest_table
{
	char dispatcher_prefix[offsetof(s_physlib_agent_reset_view, closest)];
	typedef void (__cdecl *handler)(s_physlib_transform_query_side const *description,
		s_physlib_child_query_body const *other_body, void const *input, void *collector);
	handler handlers[k_dispatch_shape_count][k_dispatch_shape_count];
};

CHECK_OFFSET(s_physlib_transform_closest_table, handlers, 0x218c);
CHECK_LAYOUT(sizeof(((s_physlib_transform_closest_table *)0)->handlers[0]) == 0x80);
CHECK_LAYOUT(sizeof(((s_physlib_transform_closest_table *)0)->handlers) == 0x1000);

// Reports closest points without a stored agent.
// The closest-point handler depends on the child shape type and the other shape type.
// @retail 0x2ece90
void __cdecl physlib_transform_query_closest_points(
	void const *transform_body, void const *other_body, void const *input, void *collector)
{
	s_physlib_transform_query_side const *description = (s_physlib_transform_query_side const *)transform_body;
	s_physlib_child_query_body const *other = (s_physlib_child_query_body const *)other_body;
	s_physlib_contact_query_input const *query_input = (s_physlib_contact_query_input const *)input;
	s_physlib_transform_shape const *shape = description->shape;
	s_physlib_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	placement.transform.compose(
		&(*(s_physlib_transform_side_placement const *const volatile *)&description->placement)->transform,
		&shape->transform);
	s_physlib_transform_query_side child(description, &placement, shape);
	long first = ((c_physlib_typed_shape_view *)child.shape)->type();
	long second = ((c_physlib_typed_shape_view *)other->shape)->type();
	((s_physlib_transform_closest_table const *)query_input->dispatcher)->handlers[first][second](
		&child, other, input, collector);
}

// The stored agent reports overlaps between the child and the other shape.
// @retail 0x2ecf20
void c_physlib_transform_overlap_view::physlib_transform_agent_penetrations(
	void const *transform_body, void const *other_body, void const *input, void *collector)
{
	s_physlib_transform_query_side const *description = (s_physlib_transform_query_side const *)transform_body;
	s_physlib_transform_shape const *shape = description->shape;
	s_physlib_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	placement.transform.compose(
		&(*(s_physlib_transform_side_placement const *const volatile *)&description->placement)->transform,
		&shape->transform);
	c_physlib_transform_child_agent *target = child_agent;
	s_physlib_transform_query_side child(description, &placement, shape);
	target->get_penetrations(&child, (long)other_body, (long)input, (long)collector);
}

struct s_physlib_transform_penetration_table
{
	char dispatcher_prefix[offsetof(s_physlib_agent_reset_view, penetration)];
	typedef void (__cdecl *handler)(s_physlib_transform_query_side const *description,
		s_physlib_child_query_body const *other_body, void const *input, void *collector);
	handler handlers[k_dispatch_shape_count][k_dispatch_shape_count];
};

CHECK_OFFSET(s_physlib_transform_penetration_table, handlers, 0x118c);
CHECK_LAYOUT(sizeof(((s_physlib_transform_penetration_table *)0)->handlers[0]) == 0x80);
CHECK_LAYOUT(sizeof(((s_physlib_transform_penetration_table *)0)->handlers) == 0x1000);

// Reports overlaps without a stored agent.
// The overlap test uses the child shape type in place of the wrapper type.
// @retail 0x2ecfa0
void __cdecl physlib_transform_query_penetrations(
	void const *transform_body, void const *other_body, void const *input, void *collector)
{
	s_physlib_transform_query_side const *description = (s_physlib_transform_query_side const *)transform_body;
	s_physlib_child_query_body const *other = (s_physlib_child_query_body const *)other_body;
	s_physlib_contact_query_input const *query_input = (s_physlib_contact_query_input const *)input;
	s_physlib_transform_shape const *shape = description->shape;
	s_physlib_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	placement.transform.compose(
		&(*(s_physlib_transform_side_placement const *const volatile *)&description->placement)->transform,
		&shape->transform);
	s_physlib_transform_query_side child(description, &placement, shape);
	long first = ((c_physlib_typed_shape_view *)child.shape)->type();
	long second = ((c_physlib_typed_shape_view *)other->shape)->type();
	((s_physlib_transform_penetration_table const *)query_input->dispatcher)->handlers[first][second](
		&child, other, input, collector);
}

// Updates the stored agent's filter with the child in its current world placement.
// @retail 0x2ed030
void c_physlib_transform_filter_view::physlib_transform_agent_update_filter(
	void const *transform_body, void const *other_body, void *input)
{
	s_physlib_transform_query_side const *description = (s_physlib_transform_query_side const *)transform_body;
	s_physlib_transform_shape const *shape = description->shape;
	s_physlib_transform_side_placement placement;
	placement.previous_center = description->placement->previous_center;
	placement.current_center = description->placement->current_center;
	placement.transform.compose(
		&(*(s_physlib_transform_side_placement const *const volatile *)&description->placement)->transform,
		&shape->transform);
	c_physlib_transform_child_agent *target = child_agent;
	s_physlib_transform_query_side child(description, &placement, shape);
	target->update_filter(&child, (long)other_body, (long)input);
}
