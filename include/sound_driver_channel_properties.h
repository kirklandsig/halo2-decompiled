/* Sets up a channel of the sound driver for a sound, and passes the sound's gain, routing and pitch on to
   the sound device while it plays. */

#ifndef SOUND_DRIVER_CHANNEL_PROPERTIES_H
#define SOUND_DRIVER_CHANNEL_PROPERTIES_H

struct s_looping_channel_properties;
struct s_looping_effect_playback;

/* Updates stream gain, routing and pitch. */
void __fastcall sound_driver_channel_update(
	long channel_index, s_looping_channel_properties const *properties,
	s_looping_effect_playback const *effects, bool keep_pitch);

/* Gets a channel ready for a new sound: its envelope (a release of 0.1 seconds), its voice and all its
   settings. */
void __fastcall sound_driver_channel_prepare(
	long channel_index, s_looping_channel_properties const *properties,
	s_looping_effect_playback const *effects);

#endif
