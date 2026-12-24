// @flags /O2 /arch:SSE /Gr
// Havok uses the materials on both sides of a contact to set friction and restitution.
#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "object_queries.h"
#include <math.h>

class c_material_shape;
void havok_get_contact_material(c_material_shape *shape, hkEntity const *entity,
	real *friction, real *restitution, short *material);

struct s_havok_material_body
{
	c_material_shape *collision_shape;
	byte field_4[8];
	s_havok_material_body *parent;
	byte field_10[8];
	long collidable_kind;
	long field_1c;
	hkEntity *entity;
};

__forceinline hkEntity *havok_material_get_root_entity(s_havok_material_body *body)
{
	while (body->parent)
		body = body->parent;
	return body->collidable_kind == 1 ? body->entity : NULL;
}

__forceinline real real_geometric_mean(real first, real second)
{
	return (real)sqrt(first * second);
}

// Each coefficient defaults to the geometric mean of the two material values. If both component
// indices are present and a vehicle (type 1) touches a biped (type 0), the vehicle's root object
// supplies the speed. A speed above 1 sets friction to 0 and restitution to 1.
// @retail 0x277ec0
void havok_combine_contact_materials(real *friction, real *restitution, short *own_id, short *other_id,
	s_havok_material_body *own_body, s_havok_material_body *other_body, long component_index, long other_index)
{
	s_havok_material_body *bodies[2];
	short *materials[2];
	materials[0] = own_id;
	materials[1] = other_id;
	bodies[0] = own_body;
	bodies[1] = other_body;
	real frictions[2];
	real restitutions[2];
	long side = 0;
	do
	{
		s_havok_material_body *body = bodies[side];
		c_material_shape *shape = body->collision_shape;
		hkEntity *root = havok_material_get_root_entity(body);
		havok_get_contact_material(shape, root, &frictions[side], &restitutions[side], materials[side]);
		side++;
	} while (side < 2);
	if (component_index != NONE && other_index != NONE)
	{
		s_havok_component *own = havok_component_get(component_index);
		s_havok_component *other = havok_component_get(other_index);
		long own_type = *((byte *)g_object_headers->data + (own->object_index & 0xffff) * 12 + 3);
		long other_type = *((byte *)g_object_headers->data + (other->object_index & 0xffff) * 12 + 3);
		if (own_type == 0 && other_type == 1 || other_type == 0 && own_type == 1)
		{
			vector3f velocity;
			object_root_read_velocities((own_type == 0 ? other : own)->object_index, &velocity, NULL);
			real speed_squared = velocity.k * velocity.k;
			speed_squared += velocity.j * velocity.j;
			speed_squared += velocity.i * velocity.i;
			if (speed_squared > 1.0f)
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
