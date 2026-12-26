#ifndef EFFECT_BEAM_SHADER_H
#define EFFECT_BEAM_SHADER_H

#include "base_definitions.h"

// The shader's system age is the progress of the effect event that queued the beam.
real __stdcall effect_beam_on_shader_input(long beam_index, long input_name);

#endif
