/* Converts between linear gain and decibels and blends gains along a curve. */

#ifndef SOUND_GAIN_CURVES_H
#define SOUND_GAIN_CURVES_H

#include "base_definitions.h"

/* Converts decibels, limited to -64 to 0, to a linear gain from about 0.0006 to 1. */
real __fastcall sound_decibels_to_gain(real decibels);

/* Converts linear gain to decibels and limits the result to the range from -64 to 0. */
long __fastcall sound_gain_to_decibels(real gain);

/* Blends from silence to a gain in decibels along a curve, as scale goes from 0 to 1. */
long __stdcall sound_gain_from_silence(long curve, real gain, real scale);

#endif
