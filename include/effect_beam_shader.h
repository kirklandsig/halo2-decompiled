#ifndef EFFECT_BEAM_SHADER_H
#define EFFECT_BEAM_SHADER_H

#include "base_definitions.h"

/* The callback that gives shaders their inputs from a queued effect beam; render_world_view installs it.
   track is the beam's index in the queue. */
real __stdcall effect_beam_on_shader_input(long beam_index, long type);

#endif
