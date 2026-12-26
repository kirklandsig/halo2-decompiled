/* Beam shaders can vary the appearance of a beam over the life of its event. */

#ifndef EFFECT_BEAM_SHADER_H
#define EFFECT_BEAM_SHADER_H

#include "base_definitions.h"

/* For a beam in the current view, returns event progress for system age and zero for other inputs. */
real __stdcall effect_beam_on_shader_input(long beam_index, long input_name);

#endif
