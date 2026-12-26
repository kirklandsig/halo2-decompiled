/* Sounds can use their own playback settings or ones named in the scenario or globals.
   Music tracks can keep playing after their object is gone. */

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

/* Return true if any track names a sound in the music or cinematic music class. */
bool __fastcall looping_sound_has_detached_track(long tag_index);

/* Search the scenario first, then globals. Return NONE for zero, NONE or an unknown label.
   The explicit no-settings label has its own handle so it can suppress the default. */
long __fastcall sound_platform_playback_from_label(long label);

/* Resolve a handle to settings or NULL. NONE and kind zero use the sound tag. Other kinds
   select globals, the scenario or no settings. */
void *__fastcall sound_get_platform_playback(long tag_index, long handle);

#endif
