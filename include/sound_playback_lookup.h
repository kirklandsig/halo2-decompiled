/* Finds playback settings for a sound. */

#ifndef SOUND_PLAYBACK_LOOKUP_H
#define SOUND_PLAYBACK_LOOKUP_H

/* Checks whether any track of a looping sound uses sound class 0x20 or 0x26. Such a sound is played
   detached from its object, and sounds_after_load can let sounds of these classes go on. */
bool __fastcall looping_sound_has_detached_track(long tag_index);

long __fastcall sound_platform_playback_from_label(long label);

/* Returns the settings a handle stands for, or NULL. The tag index is needed only for the settings of the
   sound itself or of its class. */
void *__fastcall sound_get_platform_playback(long tag_index, long handle);

#endif
