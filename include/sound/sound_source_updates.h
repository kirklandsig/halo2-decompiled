/* Places looping sounds, tracks the clusters within earshot and keeps unit animations in time with recorded sounds.
   Start at object_looping_sound_get_location for the place of a loop and at sound_audible_clusters_update for the
   clusters, the regions of the level that portals join.
   The callbacks that keep a playing sound on its object, such as sound_source_update_object, are defined in
   sound_source_updates.cpp too, but sound_sources.h declares them. */

#ifndef SOUND_SOURCE_UPDATES_H
#define SOUND_SOURCE_UPDATES_H

#include "base_definitions.h"
#include "globals.h"

union point3f;
struct s_sound_source_location;

/* One bit per cluster audible to at least one active listener, 32 to a dword. */
extern dword g_sound_audible_clusters[k_game_cluster_mask_words];

/* Return the index of the cluster portal whose center is nearest to point. Write the distance
   to that center in world units. With no portals, return NONE and write the largest float. */
long __fastcall sound_cluster_find_nearest_portal(long cluster_index, point3f const *point, real *distance);

/* Sets the animation of the unit in each active impulse slot to the time since the starting game tick. Impulse slots
   track one-shot script and dialogue sounds (g_object_looping_sound_globals->slots), and an active slot holds a unit
   to animate. Frees the slot if the unit is gone or that time exceeds the calculated duration of the sound by more
   than ten ticks. */
void __fastcall sound_impulse_update_unit_animations(void);

/* Marks a cluster in g_sound_audible_clusters if the distance sound travels to an active listener's
   cluster is below k_sound_out_of_reach_distance (256 world units). Ignores blockage between clusters. */
void __fastcall sound_audible_clusters_update(void);

/* Fills in the location, gain and scale of a loop from its cluster, impact, effect or object marker.
   A stopped impact or effect, or a failed effect lookup, sets has_no_position and clears the scale.
   For sound scenery, explicit control bypasses the placement overrides. */
void __fastcall object_looping_sound_get_location(long looping_sound_index, s_sound_source_location *location);

#endif
