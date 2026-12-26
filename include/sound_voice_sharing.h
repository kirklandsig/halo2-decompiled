/* Compatible sounds share a voice and its positional buffer. */

#ifndef SOUND_VOICE_SHARING_H
#define SOUND_VOICE_SHARING_H

struct s_sound_voice_settings;
struct s_voice_playing_sound;

bool __fastcall sound_voices_initialize(s_sound_voice_settings const *settings);

/* Finds the place of every voice in the level again from its position. */
void __fastcall sound_voices_update_locations(void);

/* Moves a voice to where its sound is, only for the first of its sounds at each system time. Returns
   whether it did. first_placement tells whether the voice had never been placed before. */
bool __fastcall sound_voice_update(s_voice_playing_sound const *sound, bool *first_placement, long voice_index);

/* Takes a sound off a voice. The last sound frees the voice and its positional buffer. */
void __fastcall sound_voice_release(long voice_index);

/* Finds the voice that a playing sound can share, or makes a new one, and counts the sound in it. Returns
   NONE when there is no free voice or buffer. */
long __fastcall sound_voice_find_or_create(s_voice_playing_sound const *sound);

#endif
