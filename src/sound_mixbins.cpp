// @flags /O2 /Ob1 /arch:SSE /Gr
/* Fills the list of mix bins that a voice is sent to. */

#include "base_definitions.h"
#include <xtl.h>
#include <math.h>
#include "sound_mixbins.h"

// Appends a mix bin at a level in decibels. Does not check that one of the eight places is free.
// @retail 0x21e230
void sound_mixbins_add(s_mixbin_settings *settings, long mixbin, s_decibels decibels)
{
	settings->pairs[settings->mixbins.dwMixBinCount].dwMixBin = mixbin;
	settings->pairs[settings->mixbins.dwMixBinCount].lVolume = sound_decibels_to_volume(decibels);
	settings->mixbins.dwMixBinCount++;
}
