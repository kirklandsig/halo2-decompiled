/* How swarm creatures follow scripts, wander, turn and leap, and how the actor that leads the swarm
   samples their movement. */

#ifndef SWARM_CREATURE_MOTION_H
#define SWARM_CREATURE_MOTION_H

#include "base_definitions.h"

union point3f;
union vector3f;
struct s_object_ai_data;

/* Tries a ballistic leap from the creature to target_position at speed. If that fails and the least
   speed that reaches the target is positive and below maximum_speed, tries once more at that minimum
   plus 0.01, possibly above maximum_speed.
   On success, writes launch_velocity in world units per second and returns true.
   On failure, leaves launch_velocity untouched and returns false. */
bool __fastcall swarm_creature_solve_launch_velocity(
	long object_index, point3f const *target_position, real speed, real maximum_speed,
	vector3f *launch_velocity);

/* Returns true if a running script sets forward and supplies full forward movement_input.
   Requires a swarm-controlled creature. The script must give a direction or a destination at
   nonzero distance. Otherwise clears movement_input, leaves forward alone and returns false. */
bool __fastcall swarm_creature_get_script_movement(
	long object_index, vector3f *forward, vector3f *movement_input);

/* Projects a grounded walker's facing onto the ground plane and uses its normal as up. Falls back to
   the object's axes if that fails. Other creatures derive up from their facing. */
void __fastcall swarm_creature_align_facing(long object_index, s_object_ai_data *creature);

/* Adds wandering to the creature's movement. On the gather order, a nonzero wander direction
   replaces the facing and sets forward throttle to wander_strength. On other orders, adds the
   scaled wander direction to the throttle. Clamps each input to [-1, 1].
   Requires swarm control and character swarm settings. */
void __fastcall swarm_creature_apply_wander(long actor_index, long object_index);

/* Recounts the creatures, sets the swarm center to their average position and refreshes the
   leader's position and motion from the first creature. Does nothing without a leader.
   A swarm with a leader must have a first creature to sample. */
void __fastcall swarm_refresh_actor_motion(long swarm_handle);

#endif
