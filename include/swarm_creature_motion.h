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

/* Requires a swarm-controlled creature. Returns true with full forward input for a running script's
   direction or a destination at nonzero distance.
   Otherwise clears movement_input, leaves forward alone and returns false. */
bool __fastcall swarm_creature_get_script_movement(
	long object_index, vector3f *forward, vector3f *movement_input);

/* Projects a grounded walker's facing onto the ground plane and uses its normal as up. Falls back to
   the object's axes if that fails. Other creatures derive up from their facing. */
void __fastcall swarm_creature_align_facing(long object_index, s_swarm_creature_motion *creature);

/* On the gather order, a nonzero wander direction replaces the facing and sets forward throttle
   to wander_strength. On other orders, adds the scaled wander direction to the throttle.
   Clamps each input to [-1, 1]. Requires swarm control and character swarm settings. */
void __fastcall swarm_creature_apply_wander(long actor_index, long object_index);

/* Does nothing without a leader. Otherwise recounts the creatures and sets the swarm center to their
   average position. Requires a first creature to sample for the leader's position and motion. */
void __fastcall swarm_refresh_actor_motion(long swarm_handle);

#endif
