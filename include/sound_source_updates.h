/* Where sounds play: the callbacks that keep a sound on its object or around the listener, the locations
   of looping sounds and the clusters within earshot. */

#ifndef SOUND_SOURCE_UPDATES_H
#define SOUND_SOURCE_UPDATES_H

#include "base_definitions.h"

union point3f;
struct s_sound_source_location;

/* Finds the portal of a cluster whose center is nearest to a point. Returns its index and its distance, or
   NONE and the largest float for a cluster without portals. */
long __fastcall sound_cluster_find_nearest_portal(long cluster_index, point3f const *point, real *distance);

/* Updates unit animations for active impulse slots. */
void __fastcall sound_impulse_update_unit_animations(void);

/* Marks the clusters from which sound reaches an active listener. A distance of 256 stands for out of
   reach. */
void __fastcall sound_audible_clusters_update(void);

void __fastcall object_looping_sound_get_location(long looping_sound_index, s_sound_source_location *location);

extern dword g_sound_audible_clusters[16];

#endif
