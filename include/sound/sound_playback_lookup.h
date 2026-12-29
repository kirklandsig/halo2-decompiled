/* Finding a sound's platform playback settings: the filters, oscillators and effects that the sound device applies to
   it. Sounds can use their own settings or ones named in the scenario or globals.
   A music track can make the whole looping sound independent of its object. */

#ifndef SOUND_PLAYBACK_LOOKUP_H
#define SOUND_PLAYBACK_LOOKUP_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_sound_impulse_template;

/* The settings that a sound or a label selects. The first template supplies the impulse curve.
   sound_transmission_and_effects.cpp reads the same record as s_platform_playback_view, with the filters and
   oscillators, and calls the templates effects. */
struct s_sound_platform_playback_settings
{
	byte unknown00[0x2c];
	long template_count;
	s_sound_impulse_template *templates;
};
CHECK_SIZE(s_sound_platform_playback_settings, 0x34);

/* Tells whether the normal loop sound of any track is music or cinematic music.
   The test ignores start, end and alternate sounds. */
bool __fastcall looping_sound_has_music_track(long tag_index);

/* Returns the handle of the settings with a label, for sound_get_platform_playback. Searches the scenario first, then
   globals. Returns NONE for zero, NONE or an unknown label.
   The explicit no-settings label has its own handle so it can suppress the default. */
long __fastcall sound_platform_playback_from_label(long label);

/* Returns the settings (s_sound_platform_playback_settings) that a handle names, or NULL if there are none.
   The handle NONE uses the sound tag's defaults and accepts a tag index of NONE. Otherwise the top two bits select
   the sound tag (0), globals (1), scenario (2) or no settings (3). Source 0 requires a valid tag index.
   For globals and scenario the low 30 bits index the playback entry. */
void *__fastcall sound_get_platform_playback(long tag_index, long handle);

#endif
