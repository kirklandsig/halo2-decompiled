/* SOUND_EFFECT_IMPULSES.H: the impulse parameters of a sound effect (src/sound_effect_impulses.cpp),
   which the driver's impulse buffers play (sound_driver_trigger_impulse, src/sound_driver_channels.cpp) */

#ifndef SOUND_EFFECT_IMPULSES_H
#define SOUND_EFFECT_IMPULSES_H

#include "base_definitions.h"

struct s_tag_data;

/* the impulse a sound effect plays (16 bytes) */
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
