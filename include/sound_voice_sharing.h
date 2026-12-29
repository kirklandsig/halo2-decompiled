/* Lets compatible sounds share a voice, which mixes them in one driver buffer and places them
   at one position around the listener. Each sound keeps its own channel to feed samples to that buffer. */

#ifndef SOUND_VOICE_SHARING_H
#define SOUND_VOICE_SHARING_H

/* sound_voice_sharing.cpp reads s_sound_driver_counts through the first type and
   s_sound_playback through the second. */
struct s_sound_voice_settings;
struct s_voice_playing_sound;

/* Return true when the empty voice pool is ready for the requested maximum. Return false if allocation fails. */
bool __fastcall sound_voices_initialize(s_sound_voice_settings const *settings);

/* Find the leaf and cluster of every voice again from its stored position, and record the currently
   loaded level section. A leaf is a small convex part of the level's space. A cluster is
   a region connected to other regions by openings called portals.
   Both indices are NONE outside the section or when no section is loaded. */
void __fastcall sound_voices_update_locations(void);

/* Place a shared voice where the sound is, once at each time of the sound system. The first sound to call at a
   new time copies its position, facing, velocity and location and gets true. The others get false and leave
   the voice where it is. Set first_placement to true if the voice has never been updated, false otherwise. */
bool __fastcall sound_voice_update(s_voice_playing_sound const *sound, bool *first_placement, long voice_index);

/* Release one reference and free the voice and its buffer on the last one. Ignore NONE. */
void __fastcall sound_voice_release(long voice_index);

/* Take a reference to a matching voice or create one. Sharing requires the same ambient flag
   and callback table. Different classes must have equal base reverb gains and obstruction scales
   differing by less than 0.0001. With callbacks, object_index must match and compare must accept
   the two markers. A marker describes the place on an object that the sound follows.
   A looping sound stores its loop index in object_index and uses the marker storage for
   track links or a detail offset.
   Without callbacks, cluster and leaf must match and each position and velocity
   component must differ by less than 0.0001. Return NONE if a new voice or buffer is needed
   but unavailable. */
long __fastcall sound_voice_find_or_create(s_voice_playing_sound const *sound);

#endif
