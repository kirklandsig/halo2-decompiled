/* Default platform playback settings for a sound tag. */

#ifndef SOUND_DEFAULT_PLATFORM_PLAYBACK_H
#define SOUND_DEFAULT_PLATFORM_PLAYBACK_H

struct s_default_platform_playback;

/* Returns NULL for a non-sound tag or a sound without default settings. */
s_default_platform_playback *__fastcall sound_get_default_platform_playback(long tag_index);

#endif
