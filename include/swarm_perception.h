/* Selects a creature to represent a swarm when sampling motion or tracking a target. */

#ifndef SWARM_PERCEPTION_H
#define SWARM_PERCEPTION_H

union point3f;
struct s_actor_perception_origin;
struct s_swarm_observer_context;

/* Chooses the nearest creature by its cached world position, then samples its current motion.
   Returns false for an empty swarm and leaves sample alone. */
bool __fastcall swarm_sample_nearest_creature(
	long swarm_handle, point3f const *point, s_actor_perception_origin *sample);

/* Returns the creature's object index or NONE for an empty swarm. Measures from the observer's
   position to each creature's cached position. Attached creatures count as 1.5 times as far away.
   An unattached creature matching tracked_index counts as 0.6 times as far away. */
long __fastcall swarm_choose_tracked_creature(
	long swarm_handle, s_swarm_observer_context const *observer, long tracked_index);

#endif
