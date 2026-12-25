/* Sounds that scripts start: one sound several times, on an object or without a position, or a sound at an
   angle around the player's camera. */

#ifndef SOUND_SCRIPT_PLAYBACK_H
#define SOUND_SCRIPT_PLAYBACK_H

#include "base_definitions.h"

/* Places a sound at its minimum distance in the first local camera's coordinates, then applies the
   camera's scale and rotation. */
void __fastcall sound_play_at_camera_angle(long tag_index, real angle, real scale);

/* Starts a sound count times at once, on the object's marker with the name 0, or without a position when
   object_index is NONE. */
void __fastcall sound_play_multiple(long tag_index, long object_index, real scale, long count);

#endif
