/* A voice sends sound to a list of mix bins, each with a level in decibels. The driver converts levels
   to device volumes, sets filter coefficients and fades whole classes of sounds. */

#ifndef SOUND_MIXBINS_H
#define SOUND_MIXBINS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "sound_level_constants.h"
#include "sound_speaker_gains.h"
#include <xtl.h>
#include "clamped_inverse_lerp.h"

struct s_mixbin_list;

/* The four corner speakers have separate mix bins for direct output and sound from 3D buffers. */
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
	k_maximum_mixbin_pairs = 8,
	k_minimum_volume = -10000	/* hundredths of a decibel */
};

/* The driver measures volume in hundredths of a decibel. */
#define k_sound_volume_range 6400.0f

/* Silence as the bits of a real. */
#define k_sound_silence_bits 0xc2800000
/* The constructor of s_decibels takes the unsigned long form. */
#define k_sound_silence_dword 0xc2800000ul

/* The driver builds a list for each stream or buffer. mixbins points to pairs. */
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

/* A constant level in decibels. It is a plain record, so that it can lie in read-only data. */
struct s_decibel_constant
{
	real value;
};

/* A level passed by value. The dword constructor reads the bits of a real, so 0ul gives 0 dB
   and k_sound_silence_dword gives -64 dB. */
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

// The channel supplies either left and right send gains or four individual speaker gains. It builds the
// flags as a word and copies all four speaker gains together. The codec tests each flag by name.
struct s_sound_send_parameters
{
	union
	{
		dword flags;
		struct
		{
			dword effect_sends : 1;
			dword : 1;
			dword equal_front_levels : 1;
			dword use_alternate_mixbins : 1;
			dword use_split_sends : 1;
			dword : 1;
			dword use_unity_send_gain : 1;
			dword : 25;
		};
	};
	s_decibels level;
	s_decibels level_offset;
	s_decibels left_send_gain;
	s_decibels right_send_gain;
	s_decibels voice_gain;
	s_decibels speaker_gains[k_sound_corner_speaker_count];
};
CHECK_OFFSET(s_sound_send_parameters, left_send_gain, 0xc);
CHECK_OFFSET(s_sound_send_parameters, right_send_gain, 0x10);
CHECK_OFFSET(s_sound_send_parameters, voice_gain, 0x14);
CHECK_OFFSET(s_sound_send_parameters, speaker_gains, 0x18);
CHECK_SIZE(s_sound_send_parameters, 0x28);

/* The volume fade of a sound class toward a target level (g_sound_class_fades). While fade_flag, bit 0 of
   flags, is set, the ambience does not lower the class (sound_class_apply_ducking). The flag has two forms to
   match the original's code. */
struct s_sound_class_fade
{
	s_decibels target;
	s_decibels current;
	real time; /* seconds remaining */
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

/* Silence, -64 decibels. */
extern s_decibel_constant const g_sound_silence_db;

extern s_decibels const g_sound_effect_send_unity_gain;
extern s_decibels const g_sound_mixbin_muted_level;
extern s_sound_class_fade *g_sound_class_fades;

/* A level from -64 to 0 decibels as a volume in hundredths of a decibel, -6400 to 0. */
inline long sound_decibels_to_volume(s_decibels decibels)
{
	real fraction = real_inverse_lerp_clamped(k_sound_silence_db, 0.0f, decibels.value, true);

	return (long)(fraction * k_sound_volume_range - k_sound_volume_range);
}

/* Empty the list and point it at its own storage. */
inline void sound_mixbins_initialize(s_mixbin_settings *settings)
{
	settings->mixbins.dwMixBinCount = 0;
	settings->mixbins.lpMixBinVolumePairs = settings->pairs;
}

/* Append a bin at the given level. The caller must leave room for the pair. */
void sound_mixbins_add(s_mixbin_settings *settings, long mixbin, s_decibels decibels);

/* Return the device coefficient for hertz, 0x8000 below 30 Hz and zero above 8000 Hz. */
long sound_filter_frequency_coefficient(real frequency);

/* Positive decibels attenuate the signal. Zero gives 0x8000. Limit the input to at most
   22.5 dB and the resulting coefficient to 0xffff. */
dword sound_filter_gain_coefficient(real decibels);

#endif
