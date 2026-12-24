/* The impulse of a sound effect: a curve that one of the two impulse buffers of the sound driver plays.
   sound_effect_get_impulse_parameters finds it in the tags and sound_driver_trigger_impulse plays it. */

#ifndef SOUND_EFFECT_IMPULSES_H
#define SOUND_EFFECT_IMPULSES_H

#include "base_definitions.h"

struct s_tag_data;

/* The index selects buffer 0 or 1. The driver accepts mixbin values from 0 to 31 but both buffers
   feed bin 14. The data pointer and identifier both refer to the curve's tag data. The driver refills
   the buffer only when the identifier changes. It ignores data_size, which holds the address field. */
struct s_looping_impulse_parameters
{
	short index;
	short mixbin;
	long data_size;
	s_tag_data const *data;
	long identifier;
};

void sound_effect_get_impulse_parameters(long tag_index, long handle, s_looping_impulse_parameters *parameters);
void __stdcall sound_driver_trigger_impulse(s_looping_impulse_parameters const *parameters);

#endif
