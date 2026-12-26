/* Compatible sounds can share one positional voice while keeping separate streaming channels. */

#ifndef SOUND_VOICE_SHARING_H
#define SOUND_VOICE_SHARING_H

struct s_sound_voice_settings;
struct s_voice_playing_sound;

/* Create an empty voice pool sized for the requested maximum. Return false if allocation fails. */
bool __fastcall sound_voices_initialize(s_sound_voice_settings const *settings);

/* Finds the place of every voice in the level again from its position. */
void __fastcall sound_voices_update_locations(void);

/* Write whether this is the first placement. Only the first update at each sound system time
   copies the sound's position and returns true. */
bool __fastcall sound_voice_update(s_voice_playing_sound const *sound, bool *first_placement, long voice_index);

/* Ignore NONE. Release one reference and free the voice and its buffer on the last one. */
void __fastcall sound_voice_release(long voice_index);

/* Take a reference to a compatible voice or create one. Tracked sounds must match the object,
   callbacks and marker. Untracked sounds must agree on cluster and leaf and nearly match position
   and velocity. Return NONE if no match and no free voice or buffer. */
long __fastcall sound_voice_find_or_create(s_voice_playing_sound const *sound);

#endif
