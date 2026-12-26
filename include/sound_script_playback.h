/* Scripts can place a sound around the first local player's camera or start several copies at once. */

#ifndef SOUND_SCRIPT_PLAYBACK_H
#define SOUND_SCRIPT_PLAYBACK_H

#include "base_definitions.h"

/* Plays a sound at a fixed point of the world beside the first assigned local player's camera. The point lies at the
   sound's minimum distance and at an angle in degrees from the camera's forward toward its left. scale selects gain,
   pitch and skip chance (sound_play_requests.h).
   Requires a local player. Does nothing if that player's camera is inactive. */
void __fastcall sound_play_at_camera_angle(long tag_index, real angle_degrees, real scale);

/* Starts a sound count times on an object (by the empty marker name, the first node if no marker matches), or without
   a position for object_index NONE. Pass a nonnegative count. Zero plays nothing. */
void __fastcall sound_play_multiple(long tag_index, long object_index, real scale, long count);

#endif
