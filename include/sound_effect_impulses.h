/* A sound effect can supply a curve for the driver to play repeatedly in one of two impulse buffers. */

#ifndef SOUND_EFFECT_IMPULSES_H
#define SOUND_EFFECT_IMPULSES_H

#include "base_definitions.h"
#include "sound_driver_channels.h"

struct s_tag_data;

/* What sound_driver_trigger_impulse plays. The index selects buffer 0 or 1. The driver accepts mixbin values
   from 0 to 31 (the sound device's 32 mixing buses) but both buffers feed _mixbin_impulse. The data pointer
   and identifier both refer to the curve's tag data. The driver refills the buffer only when the identifier
   changes. It ignores trailing_word, the word after the curve. */
struct s_looping_impulse_parameters
{
	short index;
	short mixbin;
	long trailing_word;
	s_tag_data const *data;
	long identifier;
};

/* Fills in the mix bin and the curve of a sound effect's impulse. handle selects the playback settings, or
   NONE the default ones of the sound tag. The first entry of the first template's definition supplies the mix
   bin and the curve. The first function of the first override replaces only the curve and its trailing word.
   Without an entry, data is NULL, mixbin and identifier are NONE and trailing_word is left alone.
   The caller supplies the buffer index. */
void sound_effect_get_impulse_parameters(long tag_index, long handle, s_looping_impulse_parameters *parameters);

#endif
