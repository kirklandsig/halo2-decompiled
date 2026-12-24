/* The impulse of a sound effect: a curve that one of the two impulse buffers of the sound driver plays.
   sound_effect_get_impulse_parameters finds it in the tags and sound_driver_trigger_impulse plays it. */

#ifndef SOUND_EFFECT_IMPULSES_H
#define SOUND_EFFECT_IMPULSES_H

#include "base_definitions.h"

struct s_tag_data;

/* What an impulse plays: index is the impulse buffer, 0 or 1. The impulse is not played unless mixbin is from
   0 to 31. data points to the curve, a tag function; data_size is not read. identifier is the address of the
   curve too; the buffer is filled again only when it changes. */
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
