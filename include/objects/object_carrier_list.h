/* The list of the objects that carry riders, such as moving platforms. Each slot also stores the last two
   motion samples. platform_update_motion in moving_platforms.cpp takes them. Some ticks skip sampling.
   carrier_point_velocity computes the velocity of a point on a carrier. */

#ifndef OBJECT_CARRIER_LIST_H
#define OBJECT_CARRIER_LIST_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum { k_object_carrier_capacity = 32 };

/* A slot of the list keeps two successive samples of a carrier's rigid body for its riders. When another
   carrier takes over the slot, the previous sample can still be that of the old one.
   Centers are centers of mass. Linear velocities are in world units per second, angular ones in radians
   per second. */
struct s_object_carrier_list_entry
{
	point3f previous_center;
	point3f center;
	vector3f previous_linear_velocity;
	vector3f linear_velocity;
	vector3f previous_angular_velocity;
	vector3f angular_velocity;
	transform4x3f previous_transform;
	transform4x3f current_transform;
	transform4x3f delta_transform;  /* moves a rider from the previous pose to the current one */
	bool valid;  /* both samples are available */
	bool active;  /* the last call to platform_update_motion found a body */
	byte unknowne6[0xe8 - 0xe6];
};
CHECK_SIZE(s_object_carrier_list_entry, 0xe8);
CHECK_OFFSET(s_object_carrier_list_entry, previous_transform, 0x48);
CHECK_OFFSET(s_object_carrier_list_entry, delta_transform, 0xb0);
CHECK_OFFSET(s_object_carrier_list_entry, active, 0xe5);

/* Game state keeps carrier indices and motion samples in parallel. The first object_count slots are in use. */
struct s_object_carrier_list_state
{
	s_object_carrier_list_entry entries[k_object_carrier_capacity];
	long object_indices[k_object_carrier_capacity];
	long object_count;
	bool locked;  /* set at map start and cleared at map end, never read */
};

extern s_object_carrier_list_state *g_object_carrier_list;

/* Writes into result the velocity of a point on a body that moves and turns about center.
   The velocity is linear + angular x (point - center). The full cross product is computed before
   result is written. result must be separate from linear. */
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

/* Drops the list pointer. The game state owns the storage. */
void object_carrier_list_dispose(void);

/* Empties the list for a new map. */
void object_carrier_list_initialize_for_new_map(void);

/* Clears the locked flag when a map ends. The next map clears the entries. */
void object_carrier_list_dispose_from_old_map(void);

/* Adds an object to the list if its definition says that it carries others and there is room. */
void __fastcall object_carrier_list_insert(long object_index);

/* Removes a carrier and fills the gap with the last object index. The motion samples stay in their slots.
   Wakes active weapons, equipment, garbage and bipeds it carries or carried last tick, except those
   marked for deletion. Ends ragdoll motion for any of these bipeds that are in that state. */
void __stdcall object_carrier_list_erase(long object_index);

#endif
