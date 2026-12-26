/* Beam shaders can vary the appearance of a beam over the life of its event. */

#ifndef EFFECT_BEAM_SHADER_H
#define EFFECT_BEAM_SHADER_H

#include "base_definitions.h"

/* Returns the fraction of the event elapsed for the system age input.
   For this input, beam_index must name an entry in g_effect_beam_queue for the current view.
   Other inputs return zero without looking up the beam. */
real __stdcall effect_beam_on_shader_input(long beam_index, long input_name);

#endif
