/* SOUND_MIXBINS.H: DirectSound mix bin and filter helpers
   (src/sound_mixbins.cpp) */

#ifndef SOUND_MIXBINS_H
#define SOUND_MIXBINS_H

#include "base_definitions.h"
#include <xtl.h>

/* mix bin volume pairs and the DSMIXBINS naming them (also used by
   sound_driver_voices_and_fades.cpp) */
struct s_mixbin_list;
struct s_mixbin_settings
{
	DSMIXBINVOLUMEPAIR pairs[8];
	DSMIXBINS mixbins;

	/* 0x2216f0 and 0x2215d0: only what differs from the list the voice has now is sent */
	void set_on_buffer(s_mixbin_list *list, LPDIRECTSOUNDBUFFER buffer);
	void set_on_stream(s_mixbin_list *list, LPDIRECTSOUNDSTREAM stream);
};

/* a constant level in decibels: a plain record, so it can sit in read-only data */
struct s_decibel_constant
{
	real value;
};

/* silence, -64 dB (sound_level_constants.cpp) */
extern s_decibel_constant const g_sound_silence_db;

/* a level in decibels, passed and returned by value; constant levels are
   built from their bits (s_decibels(0ul), or 0xc2800000ul for -64) */
struct s_decibels : s_decibel_constant
{
	s_decibels() {}
	s_decibels(real decibels) { value = decibels; }
	s_decibels(s_decibel_constant const &decibels) : s_decibel_constant(decibels) {}
	explicit s_decibels(dword bits) { *(dword *)&value = bits; }

	s_decibels operator+(s_decibels const &other) const
	{
		return s_decibels(other) += *this;
	}

	s_decibels &operator+=(s_decibels const &other)
	{
		value += other.value;
		return *this;
	}

	bool operator>(s_decibels const &other) const
	{
		return value > other.value;
	}

	/* against silence too: sound_decibels_to_gain and sound_gain_to_decibels compare with g_sound_silence_db itself
   */
	bool operator<(s_decibel_constant const &other) const
	{
		return value < other.value;
	}
};

extern s_decibels const g_sound_effect_send_unity_gain;
extern s_decibels const g_sound_mixbin_muted_level;

/* a sound class's volume fade toward a target level, 16 bytes
   (g_sound_class_fades, src/sound_driver_voices_and_fades.cpp); the flags word at 0xc holds the fade
   flag in bit 0: set_fade_flag writes that bit by name, sound_class_apply_ducking reads
   the flags byte (retail does byte operations on both) */
struct s_sound_class_fade
{
	s_decibels target;
	s_decibels current;
	real time;
	union
	{
		byte flags;
		struct
		{
			word fade_flag : 1;
			word unknown_bits : 15;
		};
	};
	byte unknownd[2];
};

extern s_sound_class_fade *g_sound_class_fades;

real real_inverse_lerp_clamped(real a, real b, real c, bool flag);

/* decibels (-64 to 0) to a DirectSound volume (-6400 to 0) */
inline long sound_decibels_to_volume(s_decibels decibels)
{
	real fraction = real_inverse_lerp_clamped(-64.0f, 0.0f, decibels.value, true);

	return (long)(fraction * 6400.0f - 6400.0f);
}

inline void sound_mixbins_initialize(s_mixbin_settings *settings)
{
	settings->mixbins.dwMixBinCount = 0;
	settings->mixbins.lpMixBinVolumePairs = settings->pairs;
}

void sound_mixbins_add(s_mixbin_settings *settings, long mixbin, s_decibels decibels);
long sound_filter_frequency_coefficient(real frequency);
dword sound_filter_gain_coefficient(real decibels);

#endif
