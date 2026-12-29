/* A sound tag can select default settings for the sound processor: a filter, oscillators and effects. */

#ifndef SOUND_DEFAULT_PLATFORM_PLAYBACK_H
#define SOUND_DEFAULT_PLATFORM_PLAYBACK_H

struct s_sound_platform_playback_settings;

/* Returns the default settings that the sound tag selects from the sound globals. Returns NULL for NONE,
   a non-sound tag or a sound without default settings. */
s_sound_platform_playback_settings *__fastcall sound_get_default_platform_playback(long tag_index);

#endif
