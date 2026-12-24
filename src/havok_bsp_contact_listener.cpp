#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
// @flags /O2 /arch:SSE /Gr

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
	virtual void havok_bsp_on_contact(s_havok_bsp_contact_event *arg_0);
};

long havok_entity_component_index_get(hkEntity const *entity);
void __cdecl havok_contact_set_velocity(void *arg_0, void *arg_1, void const *arg_2);

__forceinline hkEntity *s_havok_bsp_collision_body::havok_bsp_get_root_entity()
{
	s_havok_bsp_collision_body *local_0 = this;
	for (;;)
	{
		s_havok_bsp_collision_body *const &next = local_0->parent;
		if (!next)
			break;
		local_0 = next;
	}
	return local_0->owner_kind == 1 ? local_0->entity : NULL;
}

// Adds a zero velocity modifier for flagged BSP triangles when the opposing component allows it.
// @retail 0x278370
void c_havok_bsp_contact_listener::havok_bsp_on_contact(s_havok_bsp_contact_event *arg_0)
{
	s_havok_bsp_collision_body *const &local_6 = arg_0->first_body;
	hkEntity *local_0 = local_6->havok_bsp_get_root_entity();
	hkEntity *local_1 = arg_0->second_body->havok_bsp_get_root_entity();
	if (local_0 && local_1 && *((byte *)local_0 + 0x48) == 1 && *((byte *)local_1 + 0x48) == 1 &&
		(local_6->collision_shape->havok_bsp_get_shape_type() == 0x18 || arg_0->second_body->collision_shape->havok_bsp_get_shape_type() == 0x18))
	{
		bool local_2 = arg_0->first_body->collision_shape->havok_bsp_get_shape_type() != 0x18;
		c_havok_bsp_triangle_view *local_3 = local_2 ? arg_0->second_body->collision_shape : arg_0->first_body->collision_shape;
		hkEntity *entity = local_0;
		if (!local_2)
			entity = local_1;
		long local_4 = havok_entity_component_index_get(entity);
		if (!(bool)((havok_component_get(local_4)->flags >> 18) & 1) &&
			(local_3->surface_flags & 0x20) && local_3->surface_kind)
		{
			static s_havok_contact_velocity local_5;
			havok_contact_set_velocity(arg_0->contact_manager, arg_0->receiving_entity, &local_5);
		}
	}
}
