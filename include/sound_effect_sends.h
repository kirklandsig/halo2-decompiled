/* A sound reaches the speakers and the reverberation through sends. The effects set their levels and choose
   the mixing bins of each. */

#ifndef SOUND_EFFECT_SENDS_H
#define SOUND_EFFECT_SENDS_H

#include "base_definitions.h"
#include "sound_mixbins.h"

struct s_sound_effect_buffers;
struct s_sound_i3dl2_parameters;
struct s_sound_send_parameters;
struct s_sound_mixbin_source;

/* The levels of the sends, in decibels. */
struct s_sound_effect_settings
{
	s_decibels direct_front_level;
	s_decibels direct_rear_level;
	s_decibels split_front_level;
	s_decibels split_rear_level;
	s_decibels mono_send_level;
	s_decibels gain;
	real unknown18;
	s_decibels surround_front_level;
	s_decibels surround_center_level;
	s_decibels stereo_front_level;
	s_decibels stereo_center_level;
	s_decibels stereo_send_level;
	byte unknown30[0x10];
};

// Stereo sends need one entry per channel even when both use the same level.
// use_alternate_mixbins routes the sound to the direct speakers.
class c_sound_effects
{
public:
	virtual void initialize(s_sound_effect_settings *settings, s_sound_effect_buffers *buffers, bool rear);
	// The driver calls this slot to dispose of the old effects before replacing them.
	virtual void v1() {}
	virtual void set_i3dl2(s_sound_i3dl2_parameters *parameters, long unused);
	virtual void add_effect_sends(s_sound_send_parameters *parameters, bool rear, long mode, s_mixbin_settings *mixbins);
	virtual void add_send(long mixbin, long mode, s_decibels gain, s_mixbin_settings *mixbins);
	virtual void add_source_mixbins(s_sound_mixbin_source *source, bool rear, long mode, s_mixbin_settings *mixbins);
	virtual void add_sends(s_sound_send_parameters *parameters, long unused, long mode, s_mixbin_settings *mixbins);

	void add_effect_sends_direct(s_sound_send_parameters *parameters, bool rear, long mode, s_mixbin_settings *mixbins);
	void add_effect_sends_split(s_sound_send_parameters *parameters, bool rear, long mode, s_mixbin_settings *mixbins);

	s_sound_effect_settings m_settings;
	s_sound_effect_buffers *m_buffers;
};

#endif
