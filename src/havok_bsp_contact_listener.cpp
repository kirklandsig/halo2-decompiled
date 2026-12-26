// @flags /O2 /arch:SSE /Gr
// The level's fixed body listens for contacts with moving surfaces of the structure BSP.
#include "havok_contact_response.h"
#include "havok_shape_type_names.h"
#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "havok_world_object_descriptions.h"

#define k_havok_surface_moving_flag 0x20

enum
{
	_havok_collidable_owner_rigid_body = 1
};

// A collision polygon (c_vertex_shape) uses shape type _havok_shape_type_surface. All shapes share the type query slot.
// Only polygons of the structure BSP itself have surface_kind 1. Instance and collision model polygons use 0.
class c_havok_bsp_triangle_view
{
public:
	virtual void havok_bsp_shape_destroy() {}
	virtual void havok_bsp_shape_copy_name() {}
	virtual void havok_bsp_shape_set_name() {}
	virtual void havok_bsp_shape_get_type_descriptor() {}
	virtual void add_referenced_object() {}
	virtual long havok_bsp_get_shape_type() { return 0; }
	byte field_4[0x1a - 4];
	byte surface_flags;
	byte surface_kind;
};

// A part of a body that takes part in a contact. parent is the part that contains it, NULL for the root. In
// the root, owner_kind is 1 if entity is a rigid body.
struct s_havok_bsp_collision_body
{
	c_havok_bsp_triangle_view *collision_shape;
	byte field_4[8];
	s_havok_bsp_collision_body *parent;
	byte field_10[8];
	long owner_kind;
	long field_1c;
	hkEntity *entity;
	hkEntity *havok_bsp_get_root_entity();
};

struct s_havok_bsp_contact_event
{
	long field_0;
	void *contact_manager;
	s_havok_bsp_collision_body *first_body;
	s_havok_bsp_collision_body *second_body;
	void *receiving_entity;
};

struct s_havok_contact_velocity
{
	real field_0, field_4, field_8, field_c;
	s_havok_contact_velocity() : field_0(0.0f), field_4(0.0f), field_8(0.0f), field_c(0.0f) {}
};

class c_havok_bsp_contact_listener
{
public:
	virtual void havok_bsp_on_contact(s_havok_bsp_contact_event *event);
};

void __cdecl havok_contact_set_velocity(void *manager, void *body, void const *velocity);

// Follows the parents to the root and returns its entity, or NULL if that is not a rigid body. next is a
// reference to match the original's code.
__forceinline hkEntity *s_havok_bsp_collision_body::havok_bsp_get_root_entity()
{
	s_havok_bsp_collision_body *body = this;
	for (;;)
	{
		s_havok_bsp_collision_body *const &next = body->parent;
		if (!next)
			break;
		body = next;
	}
	return body->owner_kind == _havok_collidable_owner_rigid_body ? body->entity : NULL;
}

// Material kind 1 on both bodies selects a contact constraint. A moving structure surface can then
// request a velocity modifier if the other component allows it. The receiving entity determines the sign.
// The solver gets the velocity from body A's HAVOK_PROPERTY_SURFACE_VELOCITY_POINTER and ignores the
// zero vector passed here.
// @retail 0x278370
void c_havok_bsp_contact_listener::havok_bsp_on_contact(s_havok_bsp_contact_event *event)
{
	s_havok_bsp_collision_body *const &first = event->first_body;
	hkEntity *first_entity = first->havok_bsp_get_root_entity();
	hkEntity *second_entity = event->second_body->havok_bsp_get_root_entity();
	if (first_entity && second_entity &&
		((c_havok_entity_configuration *)first_entity)->material_kind == _contact_response_constraint &&
		((c_havok_entity_configuration *)second_entity)->material_kind == _contact_response_constraint &&
		(first->collision_shape->havok_bsp_get_shape_type() == _havok_shape_type_surface ||
			event->second_body->collision_shape->havok_bsp_get_shape_type() == _havok_shape_type_surface))
	{
		bool surface_is_second = event->first_body->collision_shape->havok_bsp_get_shape_type() != _havok_shape_type_surface;
		c_havok_bsp_triangle_view *surface = surface_is_second
			? event->second_body->collision_shape : event->first_body->collision_shape;
		hkEntity *other_entity = first_entity;
		if (!surface_is_second)
			other_entity = second_entity;
		long component_index = havok_entity_component_index_get(other_entity);
		if (!TEST_FIELD_BIT(havok_component_get(component_index)->ignores_surface_velocity) &&
			(surface->surface_flags & k_havok_surface_moving_flag) && surface->surface_kind)
		{
			static s_havok_contact_velocity zero_velocity;
			havok_contact_set_velocity(event->contact_manager, event->receiving_entity, &zero_velocity);
		}
	}
}
