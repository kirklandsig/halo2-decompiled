/* Selects a creature to represent a swarm when sampling motion or tracking a target. */

#ifndef SWARM_PERCEPTION_H
#define SWARM_PERCEPTION_H

union point3f;
struct s_actor_object_sample;
struct s_swarm_observer_context;

/* Samples the creature nearest the world point. Returns false for an empty swarm and leaves sample alone. */
bool __fastcall swarm_sample_nearest_creature(
	long swarm_handle, point3f const *point, s_actor_object_sample *sample);

/* Returns the nearest creature after weighting distances, or NONE for an empty swarm. Attached creatures
   count as 1.5 times as far away. Only an unattached creature gets the 0.6 distance multiplier for
   being the current target. */
long __fastcall swarm_choose_tracked_creature(
	long swarm_handle, s_swarm_observer_context const *observer, long tracked_index);

#endif
