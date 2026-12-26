/* Scripts can place a sound around the first local camera or start several copies at once. */

#ifndef SOUND_SCRIPT_PLAYBACK_H
#define SOUND_SCRIPT_PLAYBACK_H

#include "base_definitions.h"

/* Measure degrees from forward toward the left. Place the sound at its minimum distance after
   applying the camera transform. Do nothing if the first local camera is inactive. */
void __fastcall sound_play_at_camera_angle(long tag_index, real angle, real scale);

/* Start count copies at marker 0, or without a position for object_index NONE. Pass a nonnegative
   count. Zero plays nothing. */
void __fastcall sound_play_multiple(long tag_index, long object_index, real scale, long count);

#endif
