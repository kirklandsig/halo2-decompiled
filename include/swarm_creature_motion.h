/* The movement of the creatures of a swarm: leaps, the orders of command scripts, alignment with the
   ground and wandering. */

#ifndef SWARM_CREATURE_MOTION_H
#define SWARM_CREATURE_MOTION_H

#include "base_definitions.h"

union point3f;
union vector3f;
struct s_swarm_creature_motion;

/* Finds the velocity for a leap to the target. */
bool __fastcall swarm_creature_solve_launch_velocity(
	long object_index, point3f const *target_position, real speed, real maximum_speed,
	vector3f *launch_velocity);

/* Gives the movement that a command script asks of the creature: straight on along a direction (action
   flag 0x1) or to a point (0x40), as long as the order goes on (its result at +0x2c is 0). */
bool __fastcall swarm_creature_get_script_movement(
	long object_index, vector3f *forward, vector3f *movement_input);

/* Makes the forward and up vectors of a creature fit together. On the ground, up is the normal of the
   ground and forward is turned into its plane; if that fails, both come from the object. Otherwise up
   follows from forward. */
void __fastcall swarm_creature_align_facing(long object_index, s_swarm_creature_motion *creature);

/* Adds wandering, a horizontal direction that keeps changing, to the movement of a creature. */
void __fastcall swarm_creature_apply_wander(long actor_index, long object_index);

/* Recounts the creatures of a swarm and averages their positions. Then clears what the swarm's actor
   caches about its place and motion (0xbc bytes at +0x22c) and samples it anew from the first creature. */
void __fastcall swarm_refresh_actor_motion(long swarm_handle);

#endif
