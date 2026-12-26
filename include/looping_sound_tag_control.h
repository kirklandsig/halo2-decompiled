/* Scripts control one active instance of a looping sound by tag. */

#ifndef LOOPING_SOUND_TAG_CONTROL_H
#define LOOPING_SOUND_TAG_CONTROL_H

#include "base_definitions.h"

/* How the active loop of a tag is told to stop. */
enum e_looping_sound_ending
{
	_looping_sound_stop_with_end_tracks,	/* with the end of its tracks */
	_looping_sound_stop_timed_fade,	/* looping_sound_get_fade_duration */
	_looping_sound_stop_fast_fade
};

/* Makes another looping sound the active one of a tag, if it has that tag. NONE for looping_sound_index
   leaves the tag without one. */
void __fastcall looping_sound_set_active_instance(long tag_index, long looping_sound_index);

/* Fades out the active instance of the tag of each ambient or detached sound, if a track of it calls for
   detached playback. */
void __fastcall looping_sound_fade_detached_sources(void);

/* A timed stop uses the sound globals tag's fade duration in seconds, or four seconds for NONE. */
real __fastcall looping_sound_get_fade_duration(void);

#endif
