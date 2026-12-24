#ifndef COLLISION_DAMAGE_ENTRY_H
#define COLLISION_DAMAGE_ENTRY_H
#include "base_definitions.h"
#include "real_math_types.h"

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
	short unknown7c;
	byte unknown7e[0x84 - 0x7e];
	byte kind;
	byte unknown85[3];
	long instance_index;
	long material_index;
	long surface_index;
};

/* an entry's construction: marks +0x7c unset (NONE) */
void *__fastcall collision_damage_entry_initialize(void *entry);
#endif
