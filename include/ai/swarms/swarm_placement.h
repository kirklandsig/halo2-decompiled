/* Creates a swarm and its creatures at a squad's starting location or where an effect launches them.
   The caller supplies the leader later. */

#ifndef SWARM_PLACEMENT_H
#define SWARM_PLACEMENT_H

#include "layout_checks.h"
#include "path_point_positions.h"
#include "hs_scheduler.h"

/* The supplied yaw and pitch take precedence over a random upward throw. */
enum
{
	k_swarm_spawn_throw_flag = 2,
	k_swarm_spawn_use_angles_flag = 4
};

/* Where a swarm starts and how many creatures it gets. The record has the layout of s_squad_starting_location,
   from which the swarm reads the path point, and of s_actor_spawn_placement, from which it reads the full flags.
   It has no constructor, because swarm_build_spawn_placement constructs an effect's placement only after it
   has checked the source node. */
struct s_swarm_placement
{
	long location_name;
	s_path_node_position position;
	real yaw;
	real pitch;
	long flags;
	short character_type_index;
	short primary_weapon_index;
	short secondary_weapon_index;
	byte unknown26[2];
	short vehicle_type_index;
	short vehicle_seat_mode;
	short grenade_type;
	short creature_count;
	long variant;
	long vehicle_variant;
	real movement_distance;
	short placement_index;
	short movement_mode;
	byte command_script_name[k_hs_name_capacity];
	short command_script_index;
	byte unknown62[2];
};
CHECK_SIZE(s_swarm_placement, 0x64);
CHECK_OFFSET(s_swarm_placement, flags, 0x1c);
CHECK_OFFSET(s_swarm_placement, creature_count, 0x2e);
CHECK_OFFSET(s_swarm_placement, variant, 0x30);

/* Creates a swarm and its creatures. Returns the swarm handle if at least one creature joins, otherwise NONE.
   Requires the swarm flag in the character's general settings and a creature definition. Tries the
   requested number of spawns, or ten for a nonpositive count. */
long __stdcall swarm_create_from_placement(long character_index, s_swarm_placement const *placement);

#endif
