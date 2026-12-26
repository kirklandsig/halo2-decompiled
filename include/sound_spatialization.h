/* The local player's own sounds can play without a world position. The range test checks
   whether any active local camera is close enough to a point in the world. */

#ifndef SOUND_SPATIALIZATION_H
#define SOUND_SPATIALIZATION_H

#include "base_definitions.h"

union point3f;

/* Takes the world position from a sound that belongs to a local player: in first-person or follow view, changes world
   sound to nonspatial for the local unit or an object attached above or below it. spatialization holds an
   e_sound_spatialization. Writes the first matching player or NONE if local_player_index is supplied. */
void __fastcall sound_adjust_local_player_spatialization(
	long object_index, char *spatialization, long *local_player_index);

/* Returns the e_sound_spatialization for a sound on an object: the mode adjusted as above, unless the sound
   definition keeps its position. In that case returns the requested mode and leaves local_player_index untouched. */
char __fastcall sound_get_object_spatialization_mode(
	long tag_index, char spatialization, long object_index, long *local_player_index);

/* Tells whether an active local camera is within the radius of a point. A camera exactly on the radius counts. */
bool __fastcall sound_has_listener_in_range(point3f const *point, real radius);

#endif
