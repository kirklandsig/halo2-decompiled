/* A sound effect can supply a curve for the driver to play repeatedly in one of two impulse buffers. */

#ifndef SOUND_EFFECT_IMPULSES_H
#define SOUND_EFFECT_IMPULSES_H

#include "base_definitions.h"
#include "sound_driver_channels.h"

struct s_tag_data;

/* The index selects buffer 0 or 1. The driver accepts mixbin values from 0 to 31 but both buffers
   feed bin 14. The data pointer and identifier both refer to the curve's tag data. The driver refills
   the buffer only when the identifier changes. It ignores trailing_word, the word after the curve. */
struct s_looping_impulse_parameters
{
	short index;
	short mixbin;
	long trailing_word;
	s_tag_data const *data;
	long identifier;
};

/* A handle of NONE selects the sound tag's default playback. Use the first template and entry,
   preferring the first function of the first override. Without an entry, set data to NULL and
   mixbin and identifier to NONE, leaving trailing_word alone. The caller supplies the buffer index. */
void sound_effect_get_impulse_parameters(long tag_index, long handle, s_looping_impulse_parameters *parameters);

#endif
