/* Scripts control one active instance of a looping sound by tag. */

#ifndef LOOPING_SOUND_TAG_CONTROL_H
#define LOOPING_SOUND_TAG_CONTROL_H

#include "base_definitions.h"

union point3f;

/* Clear bit 5 on the previous instance. Set it on the replacement only if the tag matches. Passing NONE
   for looping_sound_index leaves the previous instance unmarked. */
void __fastcall looping_sound_set_active_instance(long tag_index, long looping_sound_index);

/* Ambient sources (0) and detached sources (4) trigger a timed fade of the tag's active instance if any
   track calls for detached playback. */
void __fastcall looping_sound_fade_detached_sources(void);

void __fastcall sound_adjust_local_player_spatialization(
	long object_index, char *audible, long *local_player_index);

/* Bit 2 on the sound tag preserves the requested spatial mode and leaves local_player_index untouched. */
char __fastcall sound_get_object_spatialization_mode(
	long tag_index, char audible, long object_index, long *local_player_index);

/* An active local camera exactly on the radius is close enough to hear the sound. */
bool __fastcall sound_has_listener_in_range(point3f const *point, real radius);

/* A timed stop uses the sound globals tag's fade duration in seconds, or four seconds for NONE. */
real __fastcall looping_sound_get_fade_duration(void);

#endif
