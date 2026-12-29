/* Converts between linear gain and decibels and blends gains along a curve. */

#ifndef SOUND_GAIN_CURVES_H
#define SOUND_GAIN_CURVES_H

#include "base_definitions.h"

/* The curves along which a gain changes. Any other number gives the end of the range at once. */
enum e_sound_gain_curve
{
	_sound_gain_curve_decibels,	/* even in decibels, without a limit */
	_sound_gain_curve_linear,	/* even in linear gain */
	_sound_gain_curve_square_root,	/* changes fast at the quieter end */
	_sound_gain_curve_smooth_step	/* slow at both ends, in linear gain */
};

/* Converts decibels, limited to -64 to 0, to a linear gain from about 0.0006 to 1. */
real __fastcall sound_decibels_to_gain(real decibels);

/* Converts a linear gain to decibels, from -64 (silence) to 0, and returns the bits of the real result.
   Nonpositive gain gives silence, gain above 1 gives 0 dB. */
long __fastcall sound_gain_to_decibels(real gain);

/* Blends from silence (-64 dB) to target_db, a level in decibels, along curve (e_sound_gain_curve) as scale goes
   from 0 to 1, and returns the bits of the real result. Clamps scale to [0, 1]. */
long __stdcall sound_gain_from_silence(long curve, real target_db, real scale);

#endif
