/* The damage that an object's collision does to a breakable surface of the level. The physics code gathers
   these entries from the object's contacts and then tries to shatter the surfaces. */

#ifndef COLLISION_DAMAGE_ENTRY_H
#define COLLISION_DAMAGE_ENTRY_H
#include "base_definitions.h"
#include "real_math_types.h"

/* The entry starts as a damage event. object_value28 and object_value2c are the location of the object that
   hit the surface: the leaf, then the cluster and the structure. instance_index is NONE for a surface that
   belongs to the level itself and not to one of its instances. */
struct s_collision_damage_entry
{
	long definition_index;
	dword flags;
	byte unknown08[0x1c - 8];
	long object_value28;
	long object_value2c;
	point3f position;
	point3f origin;
	vector3f direction;
	byte unknown48[0x7c - 0x48];
	short material;
	byte unknown7e[0x84 - 0x7e];
	byte kind;
	byte unknown85[3];
	long instance_index;
	long material_index;
	long surface_index;
};

/* sets the material of a new entry to NONE and returns the entry */
void *__fastcall collision_damage_entry_initialize(void *entry);
#endif
