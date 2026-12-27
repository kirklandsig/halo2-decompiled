// @flags /O2 /GL-
// A query volume tests its shape against the bodies overlapping its bounds, starting with
// the last body in the list. The two shape kinds select the handler for each pair.
#include "havok_transform_query_volume.h"
#include "havok_agent_table.h"

class c_havok_volume_query_shape
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual long kind() const { return 0; }
};

struct s_havok_volume_query_body
{
	c_havok_volume_query_shape *shape;
};

struct s_havok_volume_query_input;

typedef void (__cdecl *s_havok_volume_query_callback)(s_havok_volume_query_body const *first, s_havok_volume_query_body const *second,
	s_havok_volume_query_input const *input, long collector);

struct s_havok_volume_query_dispatcher
{
	char unknown0[0x118c];
	s_havok_volume_query_callback penetration_handlers[s_havok_collision_dispatcher::k_havok_shape_type_count]
		[s_havok_collision_dispatcher::k_havok_shape_type_count];
	s_havok_volume_query_callback closest_point_handlers[s_havok_collision_dispatcher::k_havok_shape_type_count]
		[s_havok_collision_dispatcher::k_havok_shape_type_count];
};

struct s_havok_volume_query_input
{
	s_havok_volume_query_dispatcher *dispatcher;
};

struct s_havok_volume_query_world
{
	char unknown0[0xcc];
	s_havok_volume_query_input *input;
};

// This view exposes the volume body at the start of its collidable and the pointers in its overlap list.
class c_havok_volume_pair_query
{
public:
	char unknown0[8];
	s_havok_volume_query_world *world;
	s_havok_volume_query_body volume_body;
	char unknown10[0x44];
	long shape_kind;
	char unknown58[0x68];
	s_havok_volume_query_body **overlapping_bodies;
	int overlap_count;

	void havok_volume_query_closest_points(long collector);
	void havok_volume_query_penetrations(long collector);
};

// Finds the closest points between the volume's shape and each body in its overlap list.
// The handlers in the second table send all results to the same collector.
// @retail 0x30b940
void c_havok_volume_pair_query::havok_volume_query_closest_points(long collector)
{
	s_havok_volume_query_input *input = world->input;
	s_havok_volume_query_dispatcher *dispatcher = input->dispatcher;
	for (int i = overlap_count - 1; i >= 0; i--)
	{
		s_havok_volume_query_body *const &entry = overlapping_bodies[i];
		long other_kind = entry->shape->kind();
		dispatcher->closest_point_handlers[shape_kind][other_kind](&volume_body, entry, input, collector);
	}
}

// Tests each body in the overlap list for penetration of the volume's shape.
// The handlers in the first table report penetrating pairs to the collector.
// @retail 0x30b9b0
void c_havok_volume_pair_query::havok_volume_query_penetrations(long collector)
{
	s_havok_volume_query_input *input = world->input;
	s_havok_volume_query_dispatcher *dispatcher = input->dispatcher;
	for (int i = overlap_count - 1; i >= 0; i--)
	{
		s_havok_volume_query_body *const &entry = overlapping_bodies[i];
		long other_kind = entry->shape->kind();
		dispatcher->penetration_handlers[shape_kind][other_kind](&volume_body, entry, input, collector);
	}
}

void c_contact_query_transform_volume::query_closest_points(long collector)
{
	((c_havok_volume_pair_query *)this)->havok_volume_query_closest_points(collector);
}

void c_contact_query_transform_volume::query_penetrations(long collector)
{
	((c_havok_volume_pair_query *)this)->havok_volume_query_penetrations(collector);
}
