/* Each channel of the sound driver plays a stream of sound data. Two impulse buffers repeat short curves
   beside them. sound_driver_begin_frame and sound_driver_end_frame bracket a frame's updates to the streams,
   their effects and the echoes around the listener. Also here are the mix, which sets the levels of the effect sends,
   and the driver's shutdown. */

#ifndef SOUND_DRIVER_CHANNELS_H
#define SOUND_DRIVER_CHANNELS_H

#include "base_definitions.h"

enum
{
	k_sound_effect_word_count = 0x100,	/* room for the effect blocks of one sound */
	k_effect_word_shift = 2	/* from bytes to 32-bit words */
};

class c_sound_driver_effects;
struct s_sound_driver_channel_usage;
struct s_looping_impulse_parameters;
struct s_sound_channel_parameters;
struct s_sound_driver_listener;
struct s_sound_driver_reverb;

extern real g_sound_driver_reverb_gain;	/* linear, for all reverbs */
extern const s_sound_driver_reverb g_sound_driver_default_reverb;	/* silent, for a listener without an environment */

/* Replace the left, right and reverb sends and apply the current mix and room settings.
   A send routes a copy of a sound at a chosen level to a mix bin, which collects sound for
   a speaker or effect. The driver calls dispose on the previous effects first.
   Passing the same c_sound_effects object resets its sends on the same buffers. */
void __fastcall sound_driver_set_effects(c_sound_driver_effects *effects);

/* Creates a channel's stream for up to two packets and returns true on success.
   type is an e_sound_channel_type: mono or stereo, which the device plays from its own packed format (ADPCM),
   or WMA, a compressed stereo stream that is decoded first.
   Even on failure the driver tries to set the stream's headroom. */
bool __fastcall sound_driver_create_channel(long channel_index, long type);

/* Pauses both impulse buffers. */
void __fastcall sound_driver_pause_impulses(void);

/* Lets both impulse buffers go on after a pause. */
void __fastcall sound_driver_resume_impulses(void);

/* Sets how much headroom a mix bin keeps against clipping, clamped to 0 through 7. Mix bins outside 0 through
   31 are ignored. */
void __fastcall sound_driver_set_mixbin_headroom(long mixbin, long headroom);

/* Starts the active streams of one looping sound controller at the same moment.
   A controller groups sounds that must start together. */
void __stdcall sound_driver_synchronize_controller_streams(long controller_index);

/* Return playback speed relative to the recording, with 1 for normal speed.
   Pass an e_sound_sample_rate index in sample_rate_index. The driver uses the 32000 Hz
   pitch adjustment for every index except _sound_sample_rate_22050 and _sound_sample_rate_44100. */
real __fastcall sound_driver_channel_playback_rate(long channel_index, long sample_rate_index);

/* Fill in the inclusive channel ranges by type, the channel masks by stream state and the mask of
   standard voices that no active stream uses. A voice is a buffer that places a sound around the listener.
   Playback checks its own reservations separately.
   Read only the first SOUND_DRIVER_GLOBALS->standard_voice_count bits of the free voice mask.
   The last word can have spare bits set. */
void __stdcall sound_driver_get_channel_usage(s_sound_driver_channel_usage *usage);

/* Stops the channel and saves a nonnegative byte offset for the next ADPCM chunk.
   The codec leaves at least 72 bytes if possible and clears the offset on submission.
   WMA ignores the offset. Channels with a controller pause for a synchronized start.
   sound_driver_synchronize_controller_streams starts them together. */
void __fastcall sound_driver_reset_channel(long channel_index, long offset);

/* Applies a sound mix and initializes the effect sends again. Split sends go straight to the speakers
   and reverb. Direct sends can also go through the left, right and reverb buffers.
   Each set of sends has front and rear levels in decibels stored as real bits.
   settings supplies k_sound_effect_settings_bytes. */
void __stdcall sound_driver_apply_mix(dword const *direct_levels, dword const *split_levels, void const *settings);

/* Rewinds one impulse buffer and sets it to full volume on _mixbin_impulse. A changed identifier
   makes the driver pause the buffer, sample the curve at intervals of 0.001 from 0 through 0.999
   and resume playback. With the same identifier, a paused buffer stays paused.
   Invalid mix bins and buffer indices are ignored. */
void __stdcall sound_driver_trigger_impulse(s_looping_impulse_parameters const *impulse);

/* Shuts down the driver: releases streams, voices, the sound device and the WMA decoder. */
void __fastcall sound_driver_dispose(void);

/* Applies enabled blocks to the sound processor and marks their effects as used this frame.
   The driver always sends whole descriptions. Partial settings count as use even if they exceed
   the effect's memory or match its current settings, in which case the driver skips the write.
   size counts bytes including the initial component count but excluding alignment padding.
   One component can supply four speaker blocks, so size determines where the scan ends.
   A NULL buffer or zero size does nothing. */
void __fastcall sound_driver_apply_effect_blocks(dword size, dword const *buffer);

/* Sets a channel's filter and sends its effect blocks to the sound processor. The blocks are applied on
   every call, the filter only if interpolation has changed by at least 0.0001 since the last call with parameters.
   force is for a new sound. It bypasses that threshold, sets both oscillators, which other calls leave unchanged, and
   clears the filter or an oscillator if parameters has none. Only mono accepts both filters together. For
   those a stereo channel keeps its previous filter, or has it cleared with force. NULL parameters do nothing. */
void __fastcall sound_driver_apply_channel_effects(
	long channel_index, s_sound_channel_parameters const *parameters, bool force);

/* Ends a frame: sends changed room and reverb settings, commits deferred changes, feeds the streams and
   restores speaker effects that fell out of use. */
void __fastcall sound_driver_end_frame(void);

/* Updates the listener's direction and the first two environments, silencing unused reverbs.
   The device gets the position and direction at startup, then both direction vectors whenever
   any component differs by at least 0.05 from the last value sent. Reverbs update at frame end. */
void __fastcall sound_driver_set_listener(s_sound_driver_listener const *listener);

/* Starts a frame and services the device. After a processor reset, first try to reload
   the effects image and mark both reverbs for update. Flush streams out of chunks
   once the device finishes playing them. */
void __fastcall sound_driver_begin_frame(void);

#endif
