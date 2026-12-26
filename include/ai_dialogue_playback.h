/* Plays lines of scripted dialogue. */

#ifndef AI_DIALOGUE_PLAYBACK_H
#define AI_DIALOGUE_PLAYBACK_H

#include "base_definitions.h"

/* Returns true if the first variant matching the unit's dialogue definition has a sound. */
bool __fastcall ai_dialogue_play_actor_line(
	long line_name, long actor_index, long script_index, real *duration_seconds);

// Returns whether the line had a first variant to send to playback.
bool __fastcall ai_dialogue_play_object_line(long object_index, long line_name, real *duration_seconds);

#endif
