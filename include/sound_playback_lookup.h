/* Finds playback settings for a sound. */

#ifndef SOUND_PLAYBACK_LOOKUP_H
#define SOUND_PLAYBACK_LOOKUP_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_sound_impulse_template;

/* A sound or a label selects these settings. Its first template supplies the impulse curve. */
struct s_sound_platform_playback_settings
{
	byte unknown00[0x2c];
	long template_count;
	s_sound_impulse_template *templates;
};
CHECK_SIZE(s_sound_platform_playback_settings, 0x34);

/* Checks whether any track of a looping sound uses sound class 0x20 or 0x26. Such a sound is played
   detached from its object, and sounds_after_load can let sounds of these classes go on. */
bool __fastcall looping_sound_has_detached_track(long tag_index);

long __fastcall sound_platform_playback_from_label(long label);

/* Resolves a platform playback handle, using the sound tag for NONE and kind zero. */
void *__fastcall sound_get_platform_playback(long tag_index, long handle);

#endif
