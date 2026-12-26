// @flags /O2 /Gr
/* Passes the death and the removal of a creature on to the swarm or flock that controls it. */

#include "base_definitions.h"
#include "creature_datum.h"
#include "globals.h"
#include "creature_controller_events.h"
#include "scenario_flocks.h"
#include "swarm_creature_death.h"

enum e_creature_controller_type
{
	_creature_controller_swarm = 0,
	_creature_controller_flock = 1
};

void swarm_creature_dispose(long object_index);

// Tells the creature's swarm or flock that it died. A swarm reports the loss as damage to its actor.
// A flock removes the member and may mark the death position for avoidance.
// The damage type is read through a pointer to match the original's code.
// @retail 0x211600
void creature_controller_on_death(long object_index, word damage_type, long attacker_index)
{
	long const *damage_type_reference = (long const *)&damage_type;
	s_creature_datum *creature = CREATURE_GET(object_index);
	switch (creature->controller_type)
	{
	case _creature_controller_swarm:
		swarm_on_creature_death(object_index, (word)*damage_type_reference, attacker_index);
		break;
	case _creature_controller_flock:
		flock_on_member_death(object_index);
		break;
	}
}

// Takes a deleted creature out of its swarm or flock.
// @retail 0x211640
void creature_controller_on_object_deleted(long object_index)
{
	s_creature_datum *creature = CREATURE_GET(object_index);
	switch (creature->controller_type)
	{
	case _creature_controller_swarm:
		swarm_creature_dispose(object_index);
		break;
	case _creature_controller_flock:
		flock_on_object_deleted(object_index);
		break;
	}
}
