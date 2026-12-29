/* A line can have a different sound for each voice. line_name is a string handle.
   Scripts use the voice named in the actor's unit dialogue tag or the first variant on an object.
   Both look only in the scenario's first dialogue tag. If duration_seconds is not NULL, it receives
   the length of the line in seconds, or zero if nothing plays. It is cleared before the search. */

#ifndef AI_DIALOGUE_PLAYBACK_H
#define AI_DIALOGUE_PLAYBACK_H

#include "base_definitions.h"

/* Return true if the named line is submitted for playback in the actor's voice.
   Stop at the first matching voice. Return false if it has no sound or no match exists.
   The script waits for the line. With script_index set to NONE, extend the actor's fire delay
   to the length of the line if the existing delay is shorter. */
bool __fastcall ai_dialogue_play_actor_line(
	long line_name, long actor_index, long script_index, real *duration_seconds);

/* Return true if the line has a first variant and submit it for playback on the object.
   Use that variant regardless of voice, even for a sound index of NONE. */
bool __fastcall ai_dialogue_play_object_line(long object_index, long line_name, real *duration_seconds);

#endif
