// @flags /O2 /arch:SSE /Gr
// The level's fixed body listens for contacts with moving surfaces of the structure BSP,
// the level section's collision geometry.
#include "havok_contact_response.h"
#include "havok_shape_type_names.h"
#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "havok_collision_listeners.h"
#include "havok_world_object_descriptions.h"

#define k_havok_surface_moving_flag 0x20

enum
{
	_havok_collidable_owner_rigid_body = 1
};

// A collision polygon (c_vertex_shape) uses shape type _havok_shape_type_surface. All shapes share the type query slot.
// Only polygons of the structure BSP itself have is_structure_surface set.
class c_havok_bsp_polygon_view
{
public:
	virtual void havok_bsp_shape_destroy() {}
	virtual void havok_bsp_shape_copy_name() {}
	virtual void havok_bsp_shape_set_name() {}
	virtual void havok_bsp_shape_get_type_descriptor() {}
	virtual void add_referenced_object() {}
	virtual long havok_bsp_get_shape_type() { return 0; }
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
struct s_havok_bsp_collision_body
{
	c_havok_bsp_polygon_view *collision_shape;
	long key;
	long placement;
	s_havok_bsp_collision_body *parent;
	long sweep_box_index;
	long object_id;
	long owner_kind;
	long collision_filter;
	hkEntity *entity;
	hkEntity *havok_bsp_get_root_entity();
};

struct s_havok_bsp_contact_event
{
	unsigned short contact_id;
	byte pad_2[2];
	void *contact_manager;
	s_havok_bsp_collision_body *first_body;
	s_havok_bsp_collision_body *second_body;
	void *receiving_entity;
};

struct s_havok_contact_velocity
{
	real x, y, z, w;
	s_havok_contact_velocity() : x(0.0f), y(0.0f), z(0.0f), w(0.0f) {}
};

CHECK_OFFSET(c_havok_bsp_polygon_view, surface_flags, 0x1a);
CHECK_OFFSET(s_havok_bsp_collision_body, parent, 0xc);
CHECK_OFFSET(s_havok_bsp_collision_body, entity, 0x20);
CHECK_OFFSET(s_havok_bsp_contact_event, contact_manager, 4);
CHECK_OFFSET(s_havok_bsp_contact_event, receiving_entity, 0x10);
CHECK_SIZE(s_havok_contact_velocity, 0x10);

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

// For contact with a moving surface of the structure BSP, requests a surface velocity bias on friction when both
// bodies use contact constraints and the other component allows it. The solver reads the velocity from body A's
// HAVOK_PROPERTY_SURFACE_VELOCITY_POINTER and ignores the zero vector passed here. It negates the velocity if the
// receiving entity is body A.
// @retail 0x278370
void c_havok_bsp_contact_listener::havok_bsp_on_contact(s_havok_bsp_contact_event *event)
{
	s_havok_bsp_collision_body *const &first = event->first_body;
	hkEntity *first_entity = first->havok_bsp_get_root_entity();
	hkEntity *second_entity = event->second_body->havok_bsp_get_root_entity();
	if (first_entity && second_entity &&
		((c_havok_entity_configuration *)first_entity)->response_type == _contact_response_constraint &&
		((c_havok_entity_configuration *)second_entity)->response_type == _contact_response_constraint &&
		(first->collision_shape->havok_bsp_get_shape_type() == _havok_shape_type_surface ||
			event->second_body->collision_shape->havok_bsp_get_shape_type() == _havok_shape_type_surface))
	{
		bool surface_is_second = event->first_body->collision_shape->havok_bsp_get_shape_type() != _havok_shape_type_surface;
		c_havok_bsp_polygon_view *surface = surface_is_second
			? event->second_body->collision_shape : event->first_body->collision_shape;
		hkEntity *other_entity = first_entity;
		if (!surface_is_second)
			other_entity = second_entity;
		long component_index = havok_entity_component_index_get(other_entity);
		if (!TEST_FIELD_BIT(havok_component_get(component_index)->ignores_surface_velocity) &&
			(surface->surface_flags & k_havok_surface_moving_flag) && surface->is_structure_surface)
		{
			static s_havok_contact_velocity zero_velocity;
			havok_contact_set_velocity(event->contact_manager, event->receiving_entity, &zero_velocity);
		}
	}
}
