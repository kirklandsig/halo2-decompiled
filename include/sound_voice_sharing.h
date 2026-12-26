/* Compatible sounds can share one positional voice while keeping separate streaming channels. */

#ifndef SOUND_VOICE_SHARING_H
#define SOUND_VOICE_SHARING_H

struct s_sound_voice_settings;
struct s_voice_playing_sound;

/* Create an empty voice pool sized for the requested maximum. Return false if allocation fails. */
bool __fastcall sound_voices_initialize(s_sound_voice_settings const *settings);

/* Find each voice's BSP, leaf and cluster again from its stored world position. */
void __fastcall sound_voices_update_locations(void);

/* Set first_placement if the voice has never been updated. Only the first update at each
   sound system tick copies the sound's position, facing, velocity and location and returns true. */
bool __fastcall sound_voice_update(s_voice_playing_sound const *sound, bool *first_placement, long voice_index);

/* Ignore NONE. Release one reference and free the voice and its buffer on the last one. */
void __fastcall sound_voice_release(long voice_index);

/* Take a reference to a matching voice or create one. Sharing requires the same ambient flag
   and callback table. Different classes must have equal base reverb gains and obstruction scales
   differing by less than 0.0001. With callbacks, the object must match and compare must accept
   the markers. Without callbacks, cluster and leaf must match and each position and velocity
   component must differ by less than 0.0001. Return NONE if a new voice or buffer is needed
   but unavailable. */
long __fastcall sound_voice_find_or_create(s_voice_playing_sound const *sound);

#endif
