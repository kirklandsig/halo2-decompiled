/* Selects a creature to represent a swarm: the one from which the swarm looks and listens, and the one that others
   track when the swarm is their target. */

#ifndef SWARM_PERCEPTION_H
#define SWARM_PERCEPTION_H

union point3f;
struct s_actor_perception_origin;

/* Samples the motion of the creature nearest to point, so that the swarm can look or listen from there.
   Compares the cached positions of the creatures, but the sample is taken anew.
   Returns false for an empty swarm and leaves sample alone. */
bool __fastcall swarm_sample_nearest_creature(
	long swarm_handle, point3f const *point, s_actor_perception_origin *sample);

/* Chooses the creature that an observer of the swarm should track: the one with the smallest weighted
   distance. Returns its object index, or NONE for an empty swarm. Measures from the observer's position to
   each creature's cached position. Attached creatures count as 1.5 times as far away. The creature with
   the index tracked_index, if it is not attached, counts as 0.6 times as far away. */
long __fastcall swarm_choose_tracked_creature(
	long swarm_handle, s_actor_perception_origin const *observer, long tracked_index);

#endif
