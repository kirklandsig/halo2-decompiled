/* A mix bin of the sound device collects the sound for one speaker or for further processing, such as reverb.
   A voice sends its sound to one or more bins and gives each a level in decibels. Here are the bins, the levels, the
   list of bins that a voice builds and the fades of whole sound classes, and the functions that turn levels and
   filter settings into the device's units. */

#ifndef SOUND_MIXBINS_H
#define SOUND_MIXBINS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "sound_level_constants.h"
#include "sound_speaker_gains.h"
#include <xtl.h>
#include "clamped_inverse_lerp.h"

struct s_mixbin_list;

/* The bins that the driver names. The first six play straight to the speakers: the four corners, the center and the
   low-frequency speaker. The corners have a second set of bins for sound from 3D buffers.
   sound_effects_image.cpp names 13 and 27 to 30. */
enum e_sound_mixbin
{
	_mixbin_direct_front_left,
	_mixbin_direct_front_right,
	_mixbin_center,
	_mixbin_low_frequency,	/* a sound for the center speaker plays here too (add_source_mixbins) */
	_mixbin_direct_rear_left,
	_mixbin_direct_rear_right,
	_mixbin_front_left,
	_mixbin_front_right,
	_mixbin_rear_left,
	_mixbin_rear_right,
	_mixbin_reverb,
	_mixbin_impulse = 14,	/* the impulse buffers */
	_mixbin_first_reverb_output = 15,	/* four speakers for each of the two reverbs */
	_mixbin_left_send = 23,	/* this and the next two are the inputs of the driver's three effect buffers */
	_mixbin_right_send,
	_mixbin_reverb_send,
	_mixbin_positional = 31,	/* the 3D buffer that the stream plays into */
	k_mixbin_count = 32
};

enum
{
	k_maximum_mixbin_pairs = 8,	/* bins in the list of one voice */
	k_minimum_volume = -10000	/* hundredths of a decibel */
};

/* The driver measures volume in hundredths of a decibel. */
#define k_sound_volume_range 6400.0f

/* Silence as the bits of a real. */
#define k_sound_silence_bits 0xc2800000
/* The constructor of s_decibels takes the unsigned long form. */
#define k_sound_silence_dword 0xc2800000ul

/* The mix bins and volumes for one stream or buffer. mixbins holds the count and points to pairs. */
struct s_mixbin_settings
{
	DSMIXBINVOLUMEPAIR pairs[k_maximum_mixbin_pairs];
	DSMIXBINS mixbins;

	/* Both send the settings to the device. list holds what the device has now, or is NULL to set everything.
	   An unchanged list needs no update. A change in bin count or order requires the full settings.
	   Volume changes normally send only volumes, but a repeated bin can also require the full settings. */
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

	/* Returns true if this level is lower than the other. Takes the base type so that a level can be
	   compared with g_sound_silence_db. */
	bool operator<(s_decibel_constant const &other) const
	{
		return value < other.value;
	}
};

// A send routes a copy of a sound to a mix bin at a given level.
// These parameters tell c_sound_effects which sends to add to a channel's list of mix bins.
// The channel can supply four individual speaker gains or left and right send gains. If the source already
// mixes the sound and there are no individual speaker gains, the channel supplies neither set.
// sound_driver_channel_update builds the flags as a dword (e_sound_send_bit) and copies all four speaker gains
// together when present. It tests the first two flags and has_speaker_gains to choose which sends to add.
// The sends test effect_sends again and read the other flags to choose the bins and levels.
struct s_sound_send_parameters
{
	union
	{
		dword flags;
		struct
		{
			dword effect_sends : 1;	/* level, level_offset and the left and right send gains are set */
			dword has_voice_gain : 1;	/* voice_gain is set */
			dword equal_front_levels : 1;	/* the front speakers get one level and the center its own */
			dword use_direct_speaker_bins : 1;	/* the corners' bins for direct output */
			dword use_split_sends : 1;	/* the split levels of the mix, sent straight to the speakers */
			dword has_speaker_gains : 1;	/* speaker_gains are set, and level comes from them */
			dword use_unity_send_gain : 1;	/* 0 dB in place of the mix's stereo send level */
			dword : 25;
		};
	};
	s_decibels level;
	s_decibels level_offset;	/* for the reverb, in some sends on top of level */
	s_decibels left_send_gain;
	s_decibels right_send_gain;
	s_decibels voice_gain;	/* for the 3D buffer that places the sound */
	s_decibels speaker_gains[k_sound_corner_speaker_count];
};
CHECK_OFFSET(s_sound_send_parameters, left_send_gain, 0xc);
CHECK_OFFSET(s_sound_send_parameters, right_send_gain, 0x10);
CHECK_OFFSET(s_sound_send_parameters, voice_gain, 0x14);
CHECK_OFFSET(s_sound_send_parameters, speaker_gains, 0x18);
CHECK_SIZE(s_sound_send_parameters, 0x28);

/* The volume fade of a sound class toward a target level (g_sound_class_fades). While ignores_ducking, bit 0 of
   flags, is set, an ambience such as a cutscene does not lower the class's volume (sound_class_apply_ducking).
   The flag has two forms to match the original's code. */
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
			word ignores_ducking : 1;
			word unknown_bits : 15;
		};
	};
	byte unknown0e[2];
};
CHECK_OFFSET(s_sound_class_fade, unknown0e, 0xe);
CHECK_SIZE(s_sound_class_fade, 0x10);

/* Silence, -64 decibels. */
extern s_decibel_constant const g_sound_silence_db;

extern s_decibels const g_sound_effect_send_unity_gain;	/* 0 decibels */
extern s_decibels const g_sound_mixbin_muted_level;	/* -64 decibels */
extern s_sound_class_fade *g_sound_class_fades;

/* Converts a level in decibels to a volume in hundredths of a decibel, limited to -6400 (silence) through 0. */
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

/* Return the device's filter coefficient for a cutoff frequency in hertz. It is 0x8000 below 30 Hz and zero above
   8000 Hz. */
long sound_filter_frequency_coefficient(real frequency);

/* Return the device's filter coefficient for a gain in decibels. Positive decibels attenuate the signal.
   Zero gives 0x8000. The function limits the input to at most 22.5 dB and the coefficient to 0xffff. */
dword sound_filter_gain_coefficient(real decibels);

#endif
