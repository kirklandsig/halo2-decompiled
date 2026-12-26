/* Flock members form a chain of object indices. Steering uses this chain to visit the
   creatures in a flock and compare their directions. */

#ifndef SCENARIO_FLOCKS_H
#define SCENARIO_FLOCKS_H

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "layout_checks.h"

struct s_flock_member
{
	long flock_index;
	byte unknown04[4];
	long next_object_index;
	byte unknown0c[2];
	bool can_steer;
};
CHECK_OFFSET(s_flock_member, can_steer, 0xe);

/* Flock creatures use controller type 1 at offset 0x134 to indicate a membership record. */
struct s_flock_object
{
	byte unknown000[0x134];
	long controller_type;
	byte unknown138[2];
	short flock_member_offset;
};

struct s_flock_object_header
{
	byte unknown00[2];
	byte flags;
	byte unknown03[5];
	s_flock_object *object;
};
CHECK_SIZE(s_flock_object_header, 0xc);
CHECK_OFFSET(s_flock_object_header, flags, 2);

inline s_flock_member *flock_object_get_member(s_flock_object *object)
{
	s_flock_member *member;
	if (object->controller_type == 1)
		member = (s_flock_member *)((byte *)object + object->flock_member_offset);
	else
		member = NULL;
	return member;
}

struct s_flock_member_iterator
{
	long next_object_index;
	long object_index;
};

/* Like flock_member_iterator_next, this records the current index and returns NULL at the end.
   An object without a membership record ends the walk after that object. */
PRIVATE __forceinline s_flock_object *flock_member_iterator_next_inlined(s_flock_member_iterator *iterator)
{
	long current_index = iterator->next_object_index;
	s_flock_object *member_object = NULL;
	iterator->object_index = current_index;
	if (current_index != NONE)
	{
		member_object = ((s_flock_object_header *)g_object_headers->data)[current_index & 0xffff].object;
		s_flock_member *membership = flock_object_get_member(member_object);
		iterator->next_object_index = membership ? membership->next_object_index : NONE;
	}
	return member_object;
}

/* Both flock_compute_boundary_steering and flock_member_update_steering sum the components
   in k, j, i order to match the original code. */
PRIVATE __forceinline real vector3d_dot_product_zyx(vector3f const *left, vector3f const *right)
{
	real product = left->k * right->k;
	product += left->j * right->j;
	product += left->i * right->i;
	return product;
}

struct s_scenario_flock;
struct s_ai_wander_state;

/* New members go at the head of the list. */
bool __fastcall flock_add_member(long flock_index, long object_index);

/* Removes a dead member and marks its position for avoidance if no other disturbance is active. */
void __fastcall flock_on_member_death(long object_index);

/* Removes a deleted object from its flock if it still belongs to one. */
void __fastcall flock_on_object_deleted(long object_index);

/* Clear each member's link to the flock before requesting deletion of its object. */
void __fastcall flock_destroy_with_members(long flock_index);

/* The definition must specify a creature tag. Bit 1 starts the flock with spawning disabled. */
bool __fastcall flock_create_from_definition(long definition_index);

void __fastcall flock_create_for_current_bsp(void);

/* Steer away from nearby faces. Bit 0 also clamps the point to the volume along the tested axes. */
void __fastcall flock_compute_boundary_steering(
	s_scenario_flock const *definition, point3f *point, real *strength, vector3f *direction,
	bool horizontal_only, bool *moved);

/* Return the scenario definition index or NONE if the name is absent. */
short __fastcall flock_definition_find(long name);

/* Makes nearby active flocks avoid the event location for three seconds. */
void __fastcall flock_on_nearby_event(point3f const *point);

/* Blends between random vectors over a random duration and optionally limits motion to the horizontal
   plane. */
void __fastcall ai_update_wander_direction(
	s_ai_wander_state *state, bool planar, real magnitude, real minimum_time, real maximum_time,
	vector3f *result);

#endif
