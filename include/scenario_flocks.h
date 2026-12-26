/* The scenario places flocks of creatures in each BSP. Members steer together, turn away from
   the edges of their volume and scatter around disturbances. */

#ifndef SCENARIO_FLOCKS_H
#define SCENARIO_FLOCKS_H

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "layout_checks.h"

/* The creature keeps its links and steering state in its flock controller. */
struct s_flock_member
{
	long flock_index; /* NONE after removal. */
	short destination_index; /* NONE if the creature has no destination. */
	byte unknown06[2];
	long next_object_index; /* NONE at the end of the flock's list. */
	bool is_pending_deletion; /* The next member update requests deletion. */
	bool is_moving; /* A moving member needs 70 percent of the usual steering strength to keep moving. */
	bool can_steer; /* Set while the creature is active. */
};
CHECK_OFFSET(s_flock_member, can_steer, 0xe);

/* The controller fields of s_creature_datum used by the flock update. */
struct s_flock_object
{
	enum { _creature_controller_flock = 1 };

	byte unknown000[0x134];
	long controller_type; /* 0 for a swarm, 1 for a flock, NONE without a controller. */
	short ai_size; /* Bytes of controller data. */
	short flock_member_offset; /* Bytes from the start of the creature. */
};

/* The object pool slot for a creature, viewed as an s_flock_object. */
struct s_flock_object_header
{
	short identifier;
	byte flags;
	byte type;
	short cluster_index; /* NONE outside the structure. */
	byte unknown06[2];
	s_flock_object *object;
};
CHECK_SIZE(s_flock_object_header, 0xc);
CHECK_OFFSET(s_flock_object_header, flags, 2);

/* A walk saves the next object before the caller can remove the current one. NONE ends the chain. */
struct s_flock_member_iterator
{
	long next_object_index;
	long object_index;
};

struct s_scenario_flock;
struct s_ai_wander_state;

/* Return the controller data inside the creature, or NULL for a different controller. */
inline s_flock_member *flock_object_get_member(s_flock_object *object)
{
	s_flock_member *member;
	if (object->controller_type == s_flock_object::_creature_controller_flock)
		member = (s_flock_member *)((byte *)object + object->flock_member_offset);
	else
		member = NULL;
	return member;
}

/* Like flock_member_iterator_next, this records the current index and returns NULL at the end.
   An object without a membership record ends the walk after that object. */
PRIVATE __forceinline s_flock_object *flock_member_iterator_next_inlined(s_flock_member_iterator *iterator)
{
	long current_index = iterator->next_object_index;
	s_flock_object *member_object = NULL;
	iterator->object_index = current_index;
	if (current_index != NONE)
	{
		member_object = ((s_flock_object_header *)g_object_headers->data)
			[current_index & k_record_pool_index_mask].object;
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

/* Add the object at the head of the list. Return false if it has no flock controller. */
bool __fastcall flock_add_member(long flock_index, long object_index);

/* Removes a dead member. If no disturbance is active, the flock avoids its position for three seconds. */
void __fastcall flock_on_member_death(long object_index);

/* Removes a deleted object from its flock if it still belongs to one. */
void __fastcall flock_on_object_deleted(long object_index);

/* Clear each member's link to the flock before requesting deletion of its object. */
void __fastcall flock_destroy_with_members(long flock_index);

/* Return false for a bad scenario index, a missing creature tag or a full flock pool.
   A definition that disables spawning still creates a flock. */
bool __fastcall flock_create_from_definition(long definition_index);

/* Tries every definition in the loaded BSP, continuing if one fails to create a flock. */
void __fastcall flock_create_for_current_bsp(void);

/* Combine the inward pushes from nearby faces. Return their direction and the strongest push (0 to 3).
   horizontal_only omits the volume's up axis. If the definition clamps the point, moved reports a correction.
   Without a usable volume the direction and strength are zero and moved is false. */
void __fastcall flock_compute_boundary_steering(
	s_scenario_flock const *definition, point3f *point, real *strength, vector3f *direction,
	bool horizontal_only, bool *moved);

/* Return the scenario definition index or NONE if the name is absent. */
short __fastcall flock_definition_find(long name);

/* An explosion within the flock volume or its proximity radius plus one world unit replaces any
   previous disturbance for three seconds. Ignores inactive flocks and does nothing while AI is inactive. */
void __fastcall flock_on_nearby_event(point3f const *point);

/* Advance one tick and write the blended direction. Each new component ranges from -magnitude to
   magnitude, with zero vertical motion for planar wander. The two time limits are in seconds. */
void __fastcall ai_update_wander_direction(
	s_ai_wander_state *state, bool planar, real magnitude, real minimum_time, real maximum_time,
	vector3f *result);

#endif
