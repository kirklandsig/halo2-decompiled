// @flags /O2 /arch:SSE /Gr
// The level's fixed body listens for contacts with moving surfaces of the structure BSP,
// the level section's collision geometry.
#include "physlib_contact_response.h"
#include "physlib_shape_type_names.h"
#include "base_definitions.h"
#include "globals.h"
#include "physlib_components.h"
#include "physlib_collision_listeners.h"
#include "physlib_world_object_descriptions.h"

#define k_physlib_surface_moving_flag 0x20

enum
{
	_physlib_collidable_owner_rigid_body = 1
};

// A collision polygon (c_vertex_shape) uses shape type _physlib_shape_type_surface. All shapes share the type query
// slot. Only polygons of the structure BSP itself have is_structure_surface set.
class c_physlib_bsp_polygon_view
{
public:
	virtual void physlib_bsp_shape_destroy() {}
	virtual void physlib_bsp_shape_copy_name() {}
	virtual void physlib_bsp_shape_set_name() {}
	virtual void physlib_bsp_shape_get_type_descriptor() {}
	virtual void add_referenced_object() {}
	virtual long physlib_bsp_get_shape_type() { return 0; }
	word size_and_flags;
	word reference_count;
	long user_value;
	float radius;
	long surface_index;
	long vertex_count;
	short material;
	byte surface_flags;
	byte is_structure_surface;
};

// Each side of a contact names a shape and its placement. parent leads to the containing
// body and is NULL at the root. Only the root has the fields from sweep_box_index onward.
// There, owner_kind is 1 if entity is a rigid body.
struct s_physlib_bsp_collision_body
{
	c_physlib_bsp_polygon_view *collision_shape;
	long key;
	long placement;
	s_physlib_bsp_collision_body *parent;
	long sweep_box_index;
	long object_id;
	long owner_kind;
	long collision_filter;
	c_physlib_entity_view *entity;
	c_physlib_entity_view *physlib_bsp_get_root_entity();
};

struct s_physlib_bsp_contact_event
{
	unsigned short contact_id;
	byte pad_2[2];
	void *contact_manager;
	s_physlib_bsp_collision_body *first_body;
	s_physlib_bsp_collision_body *second_body;
	void *receiving_entity;
};

struct s_physlib_contact_velocity
{
	real x, y, z, w;
	s_physlib_contact_velocity() : x(0.0f), y(0.0f), z(0.0f), w(0.0f) {}
};

CHECK_OFFSET(c_physlib_bsp_polygon_view, surface_flags, 0x1a);
CHECK_OFFSET(s_physlib_bsp_collision_body, parent, 0xc);
CHECK_OFFSET(s_physlib_bsp_collision_body, entity, 0x20);
CHECK_OFFSET(s_physlib_bsp_contact_event, contact_manager, 4);
CHECK_OFFSET(s_physlib_bsp_contact_event, receiving_entity, 0x10);
CHECK_SIZE(s_physlib_contact_velocity, 0x10);

void __cdecl physlib_contact_set_velocity(void *manager, void *body, void const *velocity);

// Follows the parents to the root and returns its entity, or NULL if that is not a rigid body. next is a
// reference to match the original's code.
__forceinline c_physlib_entity_view *s_physlib_bsp_collision_body::physlib_bsp_get_root_entity()
{
	s_physlib_bsp_collision_body *body = this;
	for (;;)
	{
		s_physlib_bsp_collision_body *const &next = body->parent;
		if (!next)
			break;
		body = next;
	}
	return body->owner_kind == _physlib_collidable_owner_rigid_body ? body->entity : NULL;
}

// For contact with a moving surface of the structure BSP, requests a surface velocity bias on friction when both
// bodies use contact constraints and the other component allows it. The solver reads the velocity from body A's
// PHYSLIB_PROPERTY_SURFACE_VELOCITY_POINTER and ignores the zero vector passed here. It negates the velocity if the
// receiving entity is body A.
// @retail 0x278370
void c_physlib_bsp_contact_listener::physlib_bsp_on_contact(s_physlib_bsp_contact_event *event)
{
	s_physlib_bsp_collision_body *const &first = event->first_body;
	c_physlib_entity_view *first_entity = first->physlib_bsp_get_root_entity();
	c_physlib_entity_view *second_entity = event->second_body->physlib_bsp_get_root_entity();
	if (first_entity && second_entity &&
		((c_physlib_entity_configuration *)first_entity)->response_type == _contact_response_constraint &&
		((c_physlib_entity_configuration *)second_entity)->response_type == _contact_response_constraint &&
		(first->collision_shape->physlib_bsp_get_shape_type() == _physlib_shape_type_surface ||
			event->second_body->collision_shape->physlib_bsp_get_shape_type() == _physlib_shape_type_surface))
	{
		bool surface_is_second = event->first_body->collision_shape->physlib_bsp_get_shape_type() != _physlib_shape_type_surface;
		c_physlib_bsp_polygon_view *surface = surface_is_second
			? event->second_body->collision_shape : event->first_body->collision_shape;
		c_physlib_entity_view *other_entity = first_entity;
		if (!surface_is_second)
			other_entity = second_entity;
		long component_index = physlib_entity_component_index_get(other_entity);
		if (!TEST_FIELD_BIT(physlib_component_get(component_index)->ignores_surface_velocity) &&
			(surface->surface_flags & k_physlib_surface_moving_flag) && surface->is_structure_surface)
		{
			static s_physlib_contact_velocity zero_velocity;
			physlib_contact_set_velocity(event->contact_manager, event->receiving_entity, &zero_velocity);
		}
	}
}
