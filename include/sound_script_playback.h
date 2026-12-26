/* Scripts can place a sound around the first local camera or start several copies at once. */

#ifndef SOUND_SCRIPT_PLAYBACK_H
#define SOUND_SCRIPT_PLAYBACK_H

#include "base_definitions.h"

/* Measure degrees from forward toward the left. Place the sound at its minimum distance in camera
   coordinates, then transform it to a fixed world point. scale controls playback.
   Requires a local player. Do nothing if that player's camera is inactive. */
void __fastcall sound_play_at_camera_angle(long tag_index, real angle, real scale);

/* Start count copies using the empty marker name (the first node if no marker matches),
   or without a position for object_index NONE. Pass a nonnegative count. Zero plays nothing. */
void __fastcall sound_play_multiple(long tag_index, long object_index, real scale, long count);

#endif
