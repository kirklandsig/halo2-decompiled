/* How swarm creatures follow scripts, wander, turn and leap, and how their leader samples their movement. */

#ifndef SWARM_CREATURE_MOTION_H
#define SWARM_CREATURE_MOTION_H

#include "base_definitions.h"

union point3f;
union vector3f;
struct s_swarm_creature_motion;

/* Solves a ballistic leap in world units per second. If the required minimum speed is positive and below
   maximum_speed, a failed shot gets one retry at that minimum plus 0.01, possibly above maximum_speed.
   Returns false without writing launch_velocity if neither shot works. */
bool __fastcall swarm_creature_solve_launch_velocity(
	long object_index, point3f const *target_position, real speed, real maximum_speed,
	vector3f *launch_velocity);

/* Returns true with full forward input for a running script's direction or a destination at nonzero distance.
   Otherwise clears movement_input, leaves forward alone and returns false. */
bool __fastcall swarm_creature_get_script_movement(
	long object_index, vector3f *forward, vector3f *movement_input);

/* Projects a grounded walker's facing onto the ground plane and uses its normal as up. Falls back to
   the object's axes if that fails. Other creatures derive up from their facing. */
void __fastcall swarm_creature_align_facing(long object_index, s_swarm_creature_motion *creature);

/* Turns gathering creatures toward the wander direction and adds it to other creatures' throttle.
   Clamps each input to [-1, 1]. Requires swarm control and character swarm settings. */
void __fastcall swarm_creature_apply_wander(long actor_index, long object_index);

/* With a leader, recounts the creatures, averages their positions (origin when empty) and refreshes
   the leader's motion from the first creature. */
void __fastcall swarm_refresh_actor_motion(long swarm_handle);

#endif
