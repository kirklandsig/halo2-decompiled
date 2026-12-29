// @flags /O2 /GL-
// Finds the closest points or the penetrations between a query volume, a region of the world with a shape, and the
// bodies that overlap its bounds. Both queries start with the last body in the list. The two shape kinds select
// the handler for each pair in the tables of the collision dispatcher.
#include "physlib_transform_query_volume.h"
#include "physlib_agent_table.h"

// The virtual functions of a shape. Only kind is called here.
class c_physlib_volume_query_shape
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual long kind() const { return 0; }
};

// The start of a body's collidable, its record for collision tests.
struct s_physlib_volume_query_body
{
	c_physlib_volume_query_shape *shape;
};

struct s_physlib_volume_query_input;

typedef void (__cdecl *s_physlib_volume_query_callback)(s_physlib_volume_query_body const *first, s_physlib_volume_query_body const *second,
	s_physlib_volume_query_input const *input, long collector);

// This view of s_physlib_collision_dispatcher names two of its handler tables. The bytes before them hold
// its header, the contact factories, the type masks and the table of functions that create agents.
struct s_physlib_volume_query_dispatcher
{
	char unknown0[0x118c];
	s_physlib_volume_query_callback penetration_handlers[s_physlib_collision_dispatcher::k_physlib_shape_type_count]
		[s_physlib_collision_dispatcher::k_physlib_shape_type_count];
	s_physlib_volume_query_callback closest_point_handlers[s_physlib_collision_dispatcher::k_physlib_shape_type_count]
		[s_physlib_collision_dispatcher::k_physlib_shape_type_count];
};

// The start of s_physlib_collision_input_fields in physlib_world.h.
struct s_physlib_volume_query_input
{
	s_physlib_volume_query_dispatcher *dispatcher;
};

// This view of c_physlib_world has only collision_input, the settings that every collision query takes.
struct s_physlib_volume_query_world
{
	char unknown0[0xcc];
	s_physlib_volume_query_input *input;
};

// This view of c_contact_query_transform_volume names what a pair query needs: the volume's own body
// at the start of its collidable, the kind of its shape and the pointers in its overlap list.
class c_physlib_volume_pair_query
{
public:
	char unknown0[8];
	s_physlib_volume_query_world *world;
	s_physlib_volume_query_body volume_body;
	char unknown10[0x44];
	long shape_kind;
	char unknown58[0x68];
	s_physlib_volume_query_body **overlapping_bodies;
	int overlap_count;

	void physlib_volume_query_closest_points(long collector);
	void physlib_volume_query_penetrations(long collector);
};

// Finds the closest points between the volume's shape and each body in its overlap list.
// The handlers in closest_point_handlers send all results to the same collector, the object that
// receives the hits. The argument holds its address.
// @retail 0x30b940
void c_physlib_volume_pair_query::physlib_volume_query_closest_points(long collector)
{
	s_physlib_volume_query_input *input = world->input;
	s_physlib_volume_query_dispatcher *dispatcher = input->dispatcher;
	for (int i = overlap_count - 1; i >= 0; i--)
	{
		s_physlib_volume_query_body *const &entry = overlapping_bodies[i];
		long other_kind = entry->shape->kind();
		dispatcher->closest_point_handlers[shape_kind][other_kind](&volume_body, entry, input, collector);
	}
}

// Tests each body in the overlap list for penetration of the volume's shape.
// The handlers in penetration_handlers report penetrating pairs to the collector.
// The argument holds the collector's address.
// @retail 0x30b9b0
void c_physlib_volume_pair_query::physlib_volume_query_penetrations(long collector)
{
	s_physlib_volume_query_input *input = world->input;
	s_physlib_volume_query_dispatcher *dispatcher = input->dispatcher;
	for (int i = overlap_count - 1; i >= 0; i--)
	{
		s_physlib_volume_query_body *const &entry = overlapping_bodies[i];
		long other_kind = entry->shape->kind();
		dispatcher->penetration_handlers[shape_kind][other_kind](&volume_body, entry, input, collector);
	}
}

void c_contact_query_transform_volume::query_closest_points(long collector)
{
	((c_physlib_volume_pair_query *)this)->physlib_volume_query_closest_points(collector);
}

void c_contact_query_transform_volume::query_penetrations(long collector)
{
	((c_physlib_volume_pair_query *)this)->physlib_volume_query_penetrations(collector);
}
