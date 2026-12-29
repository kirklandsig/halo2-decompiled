/* Scripts control one active instance of a looping sound by tag. */

#ifndef LOOPING_SOUND_TAG_CONTROL_H
#define LOOPING_SOUND_TAG_CONTROL_H

#include "base_definitions.h"

/* How the active loop of a tag is told to stop. */
enum e_looping_sound_ending
{
	_looping_sound_stop_with_end_tracks,	/* use each track's own end sound and fade settings */
	_looping_sound_stop_timed_fade,	/* looping_sound_get_fade_duration */
	_looping_sound_stop_fast_fade	/* ten milliseconds */
};

/* Makes a loop the active instance of its tag, the one that scripts control by naming the tag.
   Clears the first active mark for this tag. Sets a new one only if the supplied index is not NONE and the
   replacement has the same tag. */
void __fastcall looping_sound_set_active_instance(long tag_index, long looping_sound_index);

/* Requests a timed fade for the active instance of each tag found on an ambient or detached
   loop with a music or cinematic music track. The active instance can differ from the loop visited. */
void __fastcall looping_sound_fade_detached_sources(void);

/* Returns the fade duration in seconds from the sound mix tag, or four seconds if the sound mix
   reference is NONE. The sound globals block must exist. */
real __fastcall looping_sound_get_fade_duration(void);

#endif
