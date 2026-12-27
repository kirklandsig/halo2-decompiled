// @flags /O2 /arch:SSE /Gr
// Havok uses the materials on both sides of a contact to set friction and restitution (how much the bodies bounce).
#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "object_queries.h"
#include "object_datum.h"
#include <math.h>
#include "havok_material_pair.h"
#include "havok_contact_properties.h"

enum
{
	_collidable_kind_rigid_body = 1,
	k_contact_side_count = 2
};

#define k_vehicle_biped_bounce_speed_squared 1.0f

// One side of a contact. It starts like s_havok_collidable_body, and a child shape leads to its parent.
// Only the outermost link has the fields after parent.
struct s_havok_material_body
{
	c_material_shape *collision_shape;
	long key; // Child key in the parent shape, NONE for a standalone shape.
	long placement; // Address of the body's placement.
	s_havok_material_body *parent;
	byte unknown10[8];
	long collidable_kind;
	long collision_filter;
	hkEntity *entity;
};

__forceinline hkEntity *havok_material_get_root_entity(s_havok_material_body *body)
{
	while (body->parent)
	{
		body = body->parent;
	}
	return body->collidable_kind == _collidable_kind_rigid_body ? body->entity : NULL;
}

__forceinline real real_geometric_mean(real first, real second)
{
	return (real)sqrt(first * second);
}

// Writes the material index of each side and the friction and restitution of the contact.
// Each coefficient defaults to the geometric mean of the two material values. If both component
// indices are present and a vehicle touches a biped, the vehicle's root object supplies the speed.
// A speed above one world unit per second sets friction to 0 and restitution to 1.
// @retail 0x277ec0
void havok_combine_contact_materials(real *friction, real *restitution, short *own_material_index, short *other_material_index,
	s_havok_material_body *own_body, s_havok_material_body *other_body, long component_index, long other_component_index)
{
	s_havok_material_body *bodies[k_contact_side_count];
	short *materials[k_contact_side_count];
	materials[0] = own_material_index;
	materials[1] = other_material_index;
	bodies[0] = own_body;
	bodies[1] = other_body;
	real frictions[k_contact_side_count];
	real restitutions[k_contact_side_count];
	long side = 0;
	do
	{
		s_havok_material_body *body = bodies[side];
		c_material_shape *shape = body->collision_shape;
		hkEntity *root = havok_material_get_root_entity(body);
		havok_get_contact_material(shape, root, &frictions[side], &restitutions[side], materials[side]);
		side++;
	}
	while (side < k_contact_side_count);
	if (component_index != NONE && other_component_index != NONE)
	{
		s_havok_component *own = havok_component_get(component_index);
		s_havok_component *other = havok_component_get(other_component_index);
		// The pool stores the object type in the header, separate from the object.
		long own_type = ((s_object_header_datum *)g_object_headers->data)[own->object_index & k_object_pool_index_mask].type;
		long other_type = ((s_object_header_datum *)g_object_headers->data)[other->object_index & k_object_pool_index_mask].type;
		if (own_type == _object_kind_biped && other_type == _object_kind_vehicle ||
			other_type == _object_kind_biped && own_type == _object_kind_vehicle)
		{
			vector3f velocity;
			object_root_read_velocities((own_type == _object_kind_biped ? other : own)->object_index, &velocity, NULL);
			real speed_squared = velocity.k * velocity.k;
			speed_squared += velocity.j * velocity.j;
			speed_squared += velocity.i * velocity.i;
			if (speed_squared > k_vehicle_biped_bounce_speed_squared)
			{
				*friction = 0.0f;
				*restitution = 1.0f;
				return;
			}
		}
	}
	*friction = real_geometric_mean(frictions[0], frictions[1]);
	*restitution = real_geometric_mean(restitutions[0], restitutions[1]);
}
