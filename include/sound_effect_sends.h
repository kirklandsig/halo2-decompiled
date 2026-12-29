/* Routes a sound to the speakers and the reverb. Each route, called a send, feeds a mixing bin
   at a chosen level. The device collects the sounds sent to each bin. */

#ifndef SOUND_EFFECT_SENDS_H
#define SOUND_EFFECT_SENDS_H

#include "base_definitions.h"
#include "sound_mixbins.h"

struct s_sound_effect_buffers;
struct s_sound_i3dl2_parameters;
struct s_sound_send_parameters;
struct s_sound_mixbin_source;

/* The levels of the sends, in decibels. The direct and split levels set the front and rear speakers for the
   two kinds of sends that c_sound_effects describes. mono_send_level and stereo_send_level go by the
   channel_type of the call. The surround_speakers and stereo_speakers levels go by the speakers instead.
   A direct send with equal_front_levels uses them in place of the others: the surround pair if the call
   allows rear speakers, the stereo pair if not.
   The driver adds stereo_pair_gain_adjustment to both channels in add_send and when they share the reverb
   buffer. When the driver routes sound straight to the speakers with separate left and right gains, stereo
   uses those gains for reverb too. Mono sends the reverb level alone.
   The driver copies unused_mix_level from the mix but never uses it in the sends. */
struct s_sound_effect_settings
{
	s_decibels direct_front_level;
	s_decibels direct_rear_level;
	s_decibels split_front_level;
	s_decibels split_rear_level;
	s_decibels mono_send_level;
	s_decibels stereo_pair_gain_adjustment;
	real unused_mix_level;
	s_decibels surround_speakers_front_level;
	s_decibels surround_speakers_center_level;
	s_decibels stereo_speakers_front_level;
	s_decibels stereo_speakers_center_level;
	s_decibels stereo_send_level;
	byte unknown30[0x10];
};

// Sets up the left, right and reverb sends and lists the mix bins (the device's 32 mixing buses) that a channel
// plays into. These methods add to the list:
//   add_effect_sends    the direct or split levels of the mix
//   add_send            a single mix bin
//   add_source_mixbins  the speakers and the mix bin that the sound chooses for itself
//   add_sends           a gain of its own for each of the four speakers, and the reverb
// Split sends use the mix's split front and rear levels and go straight to the speakers.
// Direct sends can also go through the left, right and reverb buffers.
// The flags are in s_sound_send_parameters (sound_mixbins.h). use_split_sends selects split sends.
// use_direct_speaker_bins selects the corner speakers' bins for direct output. Direct and split sends can both use it.
// channel_type is mono or stereo (e_sound_channel_type). Stereo needs one entry per channel in the list
// even when both use the same level. rear allows rear speakers for this call. The driver can leave it
// off even with surround speakers.
class c_sound_effects
{
public:
	virtual void initialize(s_sound_effect_settings *settings, s_sound_effect_buffers *buffers, bool rear);
	// Does nothing in this implementation. The driver calls dispose before replacing the old effects.
	virtual void dispose() {}
	// Sets the device's I3DL2 parameters on the reverb buffer and the filter on the left and right sends.
	// I3DL2 includes reverb, obstruction and occlusion. Obstruction measures how much of the path
	// to the listener is blocked. Occlusion measures the loss through doors.
	virtual void set_i3dl2(s_sound_i3dl2_parameters *parameters, long unused_surround);
	virtual void add_effect_sends(s_sound_send_parameters *parameters, bool rear, long channel_type, s_mixbin_settings *mixbins);
	virtual void add_send(long mixbin, long channel_type, s_decibels gain, s_mixbin_settings *mixbins);
	virtual void add_source_mixbins(s_sound_mixbin_source *source, bool rear, long channel_type, s_mixbin_settings *mixbins);
	virtual void add_sends(s_sound_send_parameters *parameters, long unused_surround, long channel_type, s_mixbin_settings *mixbins);

	void add_effect_sends_direct(s_sound_send_parameters *parameters, bool rear, long channel_type, s_mixbin_settings *mixbins);
	void add_effect_sends_split(s_sound_send_parameters *parameters, bool rear, long channel_type, s_mixbin_settings *mixbins);

	s_sound_effect_settings m_settings;
	s_sound_effect_buffers *m_buffers;
};

#endif
