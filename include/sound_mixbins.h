/* Levels in decibels, the mix bins a voice is sent to with the volume of each, and the volume fades of the
   sound classes. Also declares the filter coefficients of sound_filter_coefficients.cpp. */

#ifndef SOUND_MIXBINS_H
#define SOUND_MIXBINS_H

#include "base_definitions.h"
#include <xtl.h>
#include "biped_airborne.h"

struct s_mixbin_list;

/* The mix bins of the sound device that the driver uses. The speakers have two sets: the direct ones, and those
   that 3D buffers play into. */
enum e_sound_mixbin
{
	_mixbin_direct_front_left,
	_mixbin_direct_front_right,
	_mixbin_center,
	_mixbin_beside_center,	/* only used together with the center */
	_mixbin_direct_rear_left,
	_mixbin_direct_rear_right,
	_mixbin_front_left,
	_mixbin_front_right,
	_mixbin_rear_left,
	_mixbin_rear_right,
	_mixbin_reverb,
	_mixbin_impulse = 14,	/* the impulse buffers */
	_mixbin_first_reverb_output = 15,	/* four speakers for each of the two reverbs */
	_mixbin_left_send = 23,
	_mixbin_right_send,
	_mixbin_reverb_send,
	_mixbin_positional = 31,	/* the 3D buffer that the stream plays into */
	k_mixbin_count = 32
};

enum
{
	k_maximum_mixbin_pairs = 8
};

/* Up to eight mix bins with their volumes, in the form the sound library takes them. mixbins points to
   pairs. */
struct s_mixbin_settings
{
	DSMIXBINVOLUMEPAIR pairs[k_maximum_mixbin_pairs];
	DSMIXBINS mixbins;

	/* An unchanged list needs no update. A missing list or a change in bin count or order requires
	   the full settings. Volume changes normally send only volumes, but a repeated bin can also
	   require the full settings. */
	void set_on_buffer(s_mixbin_list *list, LPDIRECTSOUNDBUFFER buffer);
	void set_on_stream(s_mixbin_list *list, LPDIRECTSOUNDSTREAM stream);
};

/* The driver measures volume in hundredths of a decibel. */
#define k_sound_silence_db -64.0f
#define k_sound_volume_range 6400.0f

/* Silence as the bits of a real. */
#define k_sound_silence_bits 0xc2800000
/* the same with the type that the constructor of s_decibels takes */
#define k_sound_silence_dword 0xc2800000ul

/* A constant level in decibels. It is a plain record, so that it can lie in read-only data. */
struct s_decibel_constant
{
	real value;
};

/* Silence, -64 decibels. */
extern s_decibel_constant const g_sound_silence_db;

/* A level in decibels, passed and returned by value. Some constant levels are given by the bits of the
   number: 0ul is 0 and k_sound_silence_dword is -64. */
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

	/* Takes the base type, so that a level can be compared with g_sound_silence_db. */
	bool operator<(s_decibel_constant const &other) const
	{
		return value < other.value;
	}
};

extern s_decibels const g_sound_effect_send_unity_gain;
extern s_decibels const g_sound_mixbin_muted_level;

/* The volume fade of a sound class toward a target level (g_sound_class_fades). While fade_flag, bit 0 of
   flags, is set, the ambience does not lower the class (sound_class_apply_ducking). The flag has two forms to
   match the original's code. */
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

/* A level from -64 to 0 decibels as a volume in hundredths of a decibel, -6400 to 0. */
inline long sound_decibels_to_volume(s_decibels decibels)
{
	real fraction = real_inverse_lerp_clamped(k_sound_silence_db, 0.0f, decibels.value, true);

	return (long)(fraction * k_sound_volume_range - k_sound_volume_range);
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
