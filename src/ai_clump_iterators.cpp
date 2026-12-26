// @flags /O2 /Gr
/* Iterators visit the actors in a clump and each actor's prop references. The ground checks tell
   pathfinding when it can update an object's location or use its root object's ground contact. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "ai_clumps.h"
#include "globals.h"
#include "ai_clump_iterators.h"
#include "props.h"
#include "unit_record.h"
#include "biped_airborne.h"
#include "creature_datum.h"

enum
{
	_creature_physics_walking = 1
};

// next_index links clump members. next_actor_index links squad members or unassigned actors.
CHECK_OFFSET(s_actor_view, next_index, 0x80);
CHECK_OFFSET(s_biped_record, ground_surface_index, 0x354);

// @retail 0x26bda0
void clump_actor_iterator_begin(long clump_index, s_iterator *iterator)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump));
	iterator->next = clump->first_actor_index;
}

// Returns the next actor of the clump and keeps its index in the iterator, or returns null at the end.
// @retail 0x26bdd0
s_actor_view *clump_advance_member_walk(s_iterator *iterator)
{
	s_actor_view *actor = NULL;
	long index = iterator->next;

	if (index != NONE)
	{
		actor = (s_actor_view *)(g_actors->data + (index & 0xffff) * sizeof(s_actor_view));
		iterator->index = index;
		iterator->next = actor->next_index;
	}

	return actor;
}

// @retail 0x26be00
void actor_prop_iterator_begin(long actor_index, s_iterator *iterator)
{
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
	iterator->next = actor->first_prop_ref_index;
}

// Returns the actor's next prop reference and keeps its index in the iterator, or returns null at the end.
// @retail 0x26be30
s_prop_datum *actor_advance_contact_walk(s_iterator *iterator)
{
	s_prop_datum *node = NULL;
	long index = iterator->next;

	if (index != NONE)
	{
		node = (s_prop_datum *)(g_prop_references->data + (index & 0xffff) * sizeof(s_prop_datum));
		iterator->index = index;
		iterator->next = node->next_index;
	}

	return node;
}

// Tells whether the biped's ground location can be updated. Only an airborne biped in walking mode must wait.
// @retail 0x26be60
bool biped_can_update_ground_location(long object_index)
{
	s_biped_record *object = (s_biped_record *)OBJECT_DATUM_AT(object_index);

	if (object->physics_mode == _biped_physics_walking)
	{
		return (bool)!(object->biped_flags_low & k_biped_airborne_flag);
	}
	return true;
}

// Tells whether pathfinding can update the location of the root object.
// Returns false only for an airborne biped or creature in walking mode.
// @retail 0x26be90
bool path_can_update_root_location(long object_index)
{
	long root = NONE;

	while (object_index != NONE)
	{
		root = object_index;
		object_index = OBJECT_DATUM_AT(object_index)->parent_index;
	}

	s_object_common_datum *object = OBJECT_DATUM_AT(root);
	long type = object->signed_object_type;

	switch (type)
	{
	case _object_kind_biped:
		if (((s_biped_record *)object)->physics_mode == _biped_physics_walking)
		{
			return (bool)!(((s_biped_record *)object)->biped_flags_low & k_biped_airborne_flag);
		}
		return true;
	case _object_kind_creature:
		if ((byte)((s_creature_datum *)object)->mode == _creature_physics_walking)
		{
			return (bool)!(((s_creature_datum *)object)->flags.low & k_creature_contact_airborne_flag);
		}
		return true;
	default:
		return true;
	}
}

// Tells whether pathfinding can use the root object's ground contact.
// A root biped qualifies if it has a ground surface or checked for one this tick.
// A root creature qualifies unless it is walking and airborne. Other roots never qualify.
// @retail 0x26bf10
bool path_can_use_ground_contact(long object_index)
{
	bool root_check_outcome = false;
	long root = NONE;

	while (object_index != NONE)
	{
		root = object_index;
		object_index = OBJECT_DATUM_AT(object_index)->parent_index;
	}

	s_object_common_datum *object = OBJECT_DATUM_AT(root);
	long type = object->signed_object_type;

	switch (type)
	{
	case _object_kind_biped:
		if (((s_biped_record *)object)->ground_surface_index != NONE ||
			((s_biped_record *)object)->ground_probe_time == g_game_time_globals->game_time)
			root_check_outcome = true;
		break;
	case _object_kind_creature:
		if ((byte)((s_creature_datum *)object)->mode == _creature_physics_walking)
			root_check_outcome = (bool)!(((s_creature_datum *)object)->flags.low & k_creature_contact_airborne_flag);
		else
			root_check_outcome = true;
		break;
	default:
		return false;
	}
	return root_check_outcome;
}
