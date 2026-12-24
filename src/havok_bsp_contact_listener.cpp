// @flags /O2 /arch:SSE /Gr
// The contact listener of the level's fixed body. It deals with the surfaces of the structure BSP that move
// what lies on them.
#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"

// The shape of one collision surface (c_vertex_shape, shape type 0x18). Other shapes have the same functions
// up to the type. surface_flags are the flags of the surface; surface_kind is 1 for a surface of the
// structure BSP itself and 0 for one of an instance or a collision model.
class c_havok_bsp_triangle_view
{
public:
	virtual void function_278371() {}
	virtual void function_278372() {}
	virtual void function_278373() {}
	virtual void function_278374() {}
	virtual void function_278375() {}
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

long havok_entity_component_index_get(hkEntity const *entity);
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
	return body->owner_kind == 1 ? body->entity : NULL;
}

// When a body touches a surface of the structure BSP with flag 0x20, whose material moves what lies on it,
// gives the contact a velocity of zero. A component with bit 18 of its flags set ignores surface velocities
// and is left out. Byte 0x48 of an entity is its material kind, normally 1.
// @retail 0x278370
void c_havok_bsp_contact_listener::havok_bsp_on_contact(s_havok_bsp_contact_event *event)
{
	s_havok_bsp_collision_body *const &first = event->first_body;
	hkEntity *first_entity = first->havok_bsp_get_root_entity();
	hkEntity *second_entity = event->second_body->havok_bsp_get_root_entity();
	if (first_entity && second_entity && *((byte *)first_entity + 0x48) == 1 && *((byte *)second_entity + 0x48) == 1 &&
		(first->collision_shape->havok_bsp_get_shape_type() == 0x18 || event->second_body->collision_shape->havok_bsp_get_shape_type() == 0x18))
	{
		bool surface_is_second = event->first_body->collision_shape->havok_bsp_get_shape_type() != 0x18;
		c_havok_bsp_triangle_view *surface = surface_is_second ? event->second_body->collision_shape : event->first_body->collision_shape;
		hkEntity *entity = first_entity;
		if (!surface_is_second)
			entity = second_entity;
		long component_index = havok_entity_component_index_get(entity);
		if (!(bool)((havok_component_get(component_index)->flags >> 18) & 1) &&
			(surface->surface_flags & 0x20) && surface->surface_kind)
		{
			static s_havok_contact_velocity zero_velocity;
			havok_contact_set_velocity(event->contact_manager, event->receiving_entity, &zero_velocity);
		}
	}
}
