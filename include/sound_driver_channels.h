/* The channels of the sound driver, each a stream that plays chunks of sound data, and what the driver
   does once a frame: the filters and effects of the channels, the listener and the reverbs around it. */

#ifndef SOUND_DRIVER_CHANNELS_H
#define SOUND_DRIVER_CHANNELS_H

#include "base_definitions.h"

class c_sound_driver_effects;
struct s_sound_driver_channel_usage;
struct s_looping_impulse_parameters;
struct s_sound_channel_parameters;
struct s_sound_listener;
struct s_sound_driver_reverb;

/* Takes new effect sends into use in place of the old ones, or sets up the same ones again, with the
   current mix and room. */
void __fastcall sound_driver_set_effects(c_sound_driver_effects *effects);

/* Creates the stream of a channel, which can hold two packets at a time. */
bool __fastcall sound_driver_create_channel(long channel_index, long type);

void __fastcall sound_driver_pause_impulses(void);
void __fastcall sound_driver_resume_impulses(void);

/* Sets the headroom, from 0 to 7, of one of the 32 mix bins. The scripts use it. */
void __fastcall sound_driver_set_mixbin_headroom(long mixbin, long headroom);

/* Starts the active streams of one controller at the same moment. */
void __stdcall sound_driver_synchronize_controller_streams(long controller_index);

/* Returns how fast a channel plays its sound, 1 being the normal speed. mode is the index of the sound's
   sample rate (0 for 22050, 1 for 44100, 2 for 32000 samples a second). */
real __fastcall sound_driver_channel_playback_rate(long channel_index, long mode);

/* Tells the game which channels and voices it can give to a sound. */
void __stdcall sound_driver_get_channel_usage(s_sound_driver_channel_usage *usage);

/* Stops the channel and saves a nonnegative byte offset for the next ADPCM chunk. WMA ignores it. A
   channel with a controller stays paused until sound_driver_synchronize_controller_streams starts it. */
void __fastcall sound_driver_reset_channel(long channel_index, long offset);

/* Takes over the levels and settings of a sound mix for the effect sends (sound_mix_apply). */
void __stdcall sound_driver_apply_mix(dword const *levels_a, dword const *levels_b, void const *settings);

/* Restarts the looping buffer at full volume. A new identifier replaces its 1000 samples with values from
   the curve at 0.001 intervals from 0 through 0.999. The buffer still feeds bin 14 for any valid bin. */
void __stdcall sound_driver_trigger_impulse(s_looping_impulse_parameters const *parameters_);

/* Shuts the driver down: releases its streams, its voices, the sound device and the WMA decoder. */
void __fastcall sound_driver_dispose(void);

/* Skips the first four bytes of the buffer. */
void __fastcall sound_driver_apply_effect_blocks(dword size, dword const *buffer);

/* Sets the filter of a channel when interpolation has changed, and sends the effect data. */
void __fastcall sound_driver_apply_channel_effects(
	long channel_index, s_sound_channel_parameters const *parameters, bool force);

/* Ends the driver's frame: sends the room and reverb settings that have changed, lets the sound device
   take over all settings of the frame at once, and gives the streams more data. */
void __fastcall sound_driver_end_frame(void);

/* Takes over the listener's direction and the environments around it. Reverb settings that differ are
   marked, and sound_driver_end_frame sends them. The position goes to the sound device only while the
   driver starts up. */
void __fastcall sound_driver_set_listener(s_sound_listener const *listener);

void __fastcall sound_driver_begin_frame(void);

extern real g_sound_driver_reverb_gain;
extern const s_sound_driver_reverb g_sound_driver_default_reverb;

#endif
