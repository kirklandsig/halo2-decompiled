/* The list of moving objects that carry what stands on them, such as platforms, with their motion in the
   current tick, and the velocity of a point on such an object. */

#ifndef OBJECT_CARRIER_LIST_H
#define OBJECT_CARRIER_LIST_H

#include "base_definitions.h"
#include "real_math_types.h"

/* platform_update_motion records the motion of one carrier here. */
struct s_object_carrier_list_entry
{
	byte unknown00[0xc];
	point3f center;
	byte unknown18[0x24 - 0x18];
	vector3f linear_velocity;
	byte unknown30[0x3c - 0x30];
	vector3f angular_velocity;
	byte unknown48[0xe5 - 0x48];
	bool active;
	byte unknowne6[0xe8 - 0xe6];
};

/* Each entry uses the same index as its carrier in object_indices. The list is locked during a map. */
struct s_object_carrier_list_state
{
	s_object_carrier_list_entry entries[32];
	long object_indices[32];
	long object_count;
	bool locked;
};

extern s_object_carrier_list_state *g_object_carrier_list;

/* The velocity at a point of a body that moves and turns about center: linear + angular x (point - center).
   The cross product is computed in full before result is written. */
static inline void carrier_point_velocity(point3f const *center, vector3f const *linear,
	vector3f const *angular, point3f const *point, vector3f *result)
{
	vector3f const *velocity = linear;
	vector3f offset;
	offset.i = point->x - center->x;
	offset.j = point->y - center->y;
	offset.k = point->z - center->z;
	real k = angular->i * offset.j - angular->j * offset.i;
	real j = angular->k * offset.i - angular->i * offset.k;
	real i = angular->j * offset.k - angular->k * offset.j;
	result->i = i;
	result->j = j;
	result->k = k;
	result->i = velocity->i + result->i;
	result->j = velocity->j + result->j;
	result->k = velocity->k + result->k;
}

/* Takes the list's memory from the game state and adds its size to the checksum of the allocation sizes. */
void object_carrier_list_initialize(void);

void object_carrier_list_dispose(void);

/* Empties the list for a new map. */
void object_carrier_list_initialize_for_new_map(void);

void object_carrier_list_dispose_from_old_map(void);

/* Adds an object to the list if its definition says that it carries others and there is room. */
void __fastcall object_carrier_list_insert(long object_index);

/* Removes a carrier and fills the gap with the last index. Wakes active weapons, equipment, garbage and
   bipeds it carries or carried last tick, except those marked for deletion. */
void __stdcall object_carrier_list_erase(long object_index);

#endif
