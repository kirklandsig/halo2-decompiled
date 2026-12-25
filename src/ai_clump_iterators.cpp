// @flags /O2 /Gr
/* Iterators visit the actors in a clump and each actor's prop references. The ground checks tell
   pathfinding when it can update an object's location or use its root object's ground contact. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "ai_clumps.h"
#include "globals.h"
#include "ai_clump_iterators.h"

struct s_clump_view
{
	byte unknown0[0x18];
	long first_actor_index;
	byte unknown1c[0x34];
};

/* Each actor in g_actors links to its first prop reference and the next actor in its clump. */
struct s_clump_actor_links
{
	byte unknown0[0x58];
	long first_prop_ref_index;
	byte unknown5c[0x24];
	long next_index;
	byte unknown84[0x804];
};

/* This link follows the actor's list of references in g_prop_references. */
struct s_node_view
{
	byte unknown0[0x2c];
	long next;
	byte unknown30[0x0c];
};

struct s_flag_byte
{
	byte is_biped_airborne : 1;
	byte flag1 : 1;
	byte flag2 : 1;
	byte flag3 : 1;
	byte flag4 : 1;
	byte flag5 : 1;
	byte flag6 : 1;
	byte is_creature_airborne : 1;
};

struct s_game_object
{
	byte unknown00[0x14];
	long parent;
	byte unknown18[0x92];
	char type;
	byte unknownab[0x81];
	s_flag_byte creature_flags;
	byte unknown12d[0x4f];
	byte creature_physics_mode;
	byte unknown17d[0x1cb];
	s_flag_byte biped_flags;
	byte unknown349[7];
	long last_ground_probe_time;
	long ground_surface_index;
	byte unknown358[0x84];
	byte biped_physics_mode;
};

struct s_game_object_header
{
	byte unknown0[8];
	s_game_object *object;
};

#define OBJECT(index) (((s_game_object_header *)(g_object_headers->data) + ((index) & 0xffff))->object)

// @retail 0x26bda0
void clump_actor_iterator_begin(long clump_index, s_iterator *iterator)
{
	s_clump_view *clump = (s_clump_view *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump_view));
	iterator->next = clump->first_actor_index;
}

// Returns the next actor of the clump and keeps its index in the iterator, or returns null at the end.
// @retail 0x26bdd0
s_clump_actor_links *clump_advance_member_walk(s_iterator *iterator)
{
	s_clump_actor_links *actor = 0;
	long index = iterator->next;

	if (index != NONE)
	{
		actor = (s_clump_actor_links *)(g_actors->data + (index & 0xffff) * sizeof(s_clump_actor_links));
		iterator->index = index;
		iterator->next = actor->next_index;
	}

	return actor;
}

// Starts a walk over the prop references of an actor.
// @retail 0x26be00
void actor_prop_iterator_begin(long actor_index, s_iterator *iterator)
{
	s_clump_actor_links *actor = (s_clump_actor_links *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_clump_actor_links));
	iterator->next = actor->first_prop_ref_index;
}

// Returns the actor's next prop reference and keeps its index in the iterator, or returns null at the end.
// @retail 0x26be30
s_node_view *actor_advance_contact_walk(s_iterator *iterator)
{
	s_node_view *node = 0;
	long index = iterator->next;

	if (index != NONE)
	{
		node = (s_node_view *)(g_prop_references->data + (index & 0xffff) * sizeof(s_node_view));
		iterator->index = index;
		iterator->next = node->next;
	}

	return node;
}

// Tells whether the biped's location on the ground can be updated: not while it is airborne in physics mode
// 1. In the other modes it always can.
// @retail 0x26be60
bool biped_can_update_ground_location(long object_index)
{
	s_game_object *object = OBJECT(object_index);

	if (object->biped_physics_mode == 1)
	{
		return (bool)!object->biped_flags.is_biped_airborne;
	}
	return true;
}

// Tells whether the location of the object at the top of the hierarchy can be updated: not while it is a
// biped (type 0) or creature (type 12) that is airborne in physics mode 1.
// @retail 0x26be90
bool path_can_update_root_location(long object_index)
{
	long root = NONE;

	while (object_index != NONE)
	{
		root = object_index;
		object_index = OBJECT(object_index)->parent;
	}

	s_game_object *object = OBJECT(root);
	long type = object->type;

	switch (type)
	{
	case _object_kind_biped:
		if (object->biped_physics_mode == 1)
		{
			return (bool)!object->biped_flags.is_biped_airborne;
		}
		return true;
	case _object_kind_creature:
		if (object->creature_physics_mode == 1)
		{
			return (bool)!object->creature_flags.is_creature_airborne;
		}
		return true;
	default:
		return true;
	}
}

// A root biped qualifies if it has a ground surface or checked for one this tick.
// A root creature qualifies unless it is airborne in physics mode 1. Other roots never qualify.
// @retail 0x26bf10
bool path_can_use_ground_contact(long object_index)
{
	bool root_check_outcome = false;
    long root = NONE;

	while (object_index != NONE)
	{
		root = object_index;
		object_index = OBJECT(object_index)->parent;
	}

	s_game_object *object = OBJECT(root);
	long type = object->type;

    switch (type)
    {
    case _object_kind_biped:
        if (object->ground_surface_index != NONE || object->last_ground_probe_time == g_game_time_globals->game_time)
            root_check_outcome = true;
        break;
    case _object_kind_creature:
        if (object->creature_physics_mode == 1)
            root_check_outcome = (bool)!object->creature_flags.is_creature_airborne;
        else
            root_check_outcome = true;
        break;
    default:
        return false;
    }
    return root_check_outcome;
}
