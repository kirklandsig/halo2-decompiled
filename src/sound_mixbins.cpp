// @flags /O2 /Ob1 /arch:SSE /Gr
/* SOUND_MIXBINS.CPP: DirectSound mix bin and filter helpers */

#include "base_definitions.h"
#include <xtl.h>
#include <math.h>
#include "sound_mixbins.h"

// @retail 0x21e230
void sound_mixbins_add(s_mixbin_settings *settings, long mixbin, s_decibels decibels)
{
	settings->pairs[settings->mixbins.dwMixBinCount].dwMixBin = mixbin;
	settings->pairs[settings->mixbins.dwMixBinCount].lVolume = sound_decibels_to_volume(decibels);
	settings->mixbins.dwMixBinCount++;
}
