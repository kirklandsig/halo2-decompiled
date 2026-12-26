/* Each channel plays a stream of sound data. Every frame the driver updates the streams,
   their effects and the echoes around the listener. */

#ifndef SOUND_DRIVER_CHANNELS_H
#define SOUND_DRIVER_CHANNELS_H

#include "base_definitions.h"

enum
{
	k_sound_effect_word_count = 0x100,
	k_effect_word_shift = 2
};

class c_sound_driver_effects;
struct s_sound_driver_channel_usage;
struct s_looping_impulse_parameters;
struct s_sound_channel_parameters;
struct s_sound_driver_listener;
struct s_sound_driver_reverb;

extern real g_sound_driver_reverb_gain;
extern const s_sound_driver_reverb g_sound_driver_default_reverb;

/* Dispose of the previous sends and initialize effects with the current mix and room settings.
   Passing the current effects resets them. */
void __fastcall sound_driver_set_effects(c_sound_driver_effects *effects);

/* Create a two-packet stream of the given channel type. Return false if creation fails. */
bool __fastcall sound_driver_create_channel(long channel_index, long type);

void __fastcall sound_driver_pause_impulses(void);
void __fastcall sound_driver_resume_impulses(void);

/* Clamp headroom to 0 through 7. Ignore mix bins outside 0 through 31. */
void __fastcall sound_driver_set_mixbin_headroom(long mixbin, long headroom);

/* Starts the active streams of one controller at the same moment. */
void __stdcall sound_driver_synchronize_controller_streams(long controller_index);

/* Return playback speed relative to the recording, with 1 for normal speed. Sample rates
   other than 22050 and 44100 Hz use the pitch adjustment for 32000 Hz. */
real __fastcall sound_driver_channel_playback_rate(long channel_index, long sample_rate_index);

/* Fill in the inclusive channel ranges by type and the channel masks by stream state.
   Read the free voice mask only up to standard_voice_count. The last word can have spare bits set. */
void __stdcall sound_driver_get_channel_usage(s_sound_driver_channel_usage *usage);

/* Stops the channel and saves a nonnegative byte offset for the next ADPCM chunk. WMA ignores it. A
   channel with a controller stays paused until sound_driver_synchronize_controller_streams starts it. */
void __fastcall sound_driver_reset_channel(long channel_index, long offset);

/* Copy front and rear levels for direct and split sends, in decibels stored as real bits.
   Copy k_sound_effect_settings_bytes from settings and reinitialize the sends with the new mix. */
void __stdcall sound_driver_apply_mix(dword const *direct_levels, dword const *split_levels, void const *settings);

/* Ignore invalid mix bins or buffer indices. Restart the loop at full volume on bin 14.
   A changed identifier resamples the curve at intervals of 0.001 from 0 through 0.999. */
void __stdcall sound_driver_trigger_impulse(s_looping_impulse_parameters const *impulse);

/* Release streams, voices, the sound device and the WMA decoder. */
void __fastcall sound_driver_dispose(void);

/* size counts bytes including the first dword, which counts components. One component can supply
   four speaker blocks. Walk the blocks by size, skipping those marked to be skipped.
   A NULL buffer or zero size does nothing. */
void __fastcall sound_driver_apply_effect_blocks(dword size, dword const *buffer);

/* Ignore NULL parameters. Send effect data even when the filter stays the same. Update the filter
   if interpolation has changed by at least 0.0001 since the previous call with parameters.
   With force, set the filter and oscillators and clear unused settings. Only mono accepts both filters together. */
void __fastcall sound_driver_apply_channel_effects(
	long channel_index, s_sound_channel_parameters const *parameters, bool force);

/* Send changed room and reverb settings, commit deferred changes and feed the streams. */
void __fastcall sound_driver_end_frame(void);

/* Use the listener in sound_driver_listener.h. Send its position only at startup and both direction
   vectors whenever any component changes by at least 0.05. The driver uses its two reverb slots for the first
   two environments and silences unused slots. sound_driver_end_frame sends the changed reverb settings. */
void __fastcall sound_driver_set_listener(s_sound_driver_listener const *listener);

/* Reload effects after a device reset, service the device and flush stopped streams with no chunks. */
void __fastcall sound_driver_begin_frame(void);

#endif
