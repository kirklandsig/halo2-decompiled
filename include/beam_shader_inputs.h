/* Beams supply shader inputs through the same context as objects. */

#ifndef BEAM_SHADER_INPUTS_H
#define BEAM_SHADER_INPUTS_H

#include "layout_checks.h"
#include "base_definitions.h"

/* This record has the layout of s_shader_input_context in object_drawing_state.h.
   Each beam draw puts its index in g_effect_beam_queue in place of object_index.
   render_world_view resets the record and installs effect_beam_on_shader_input.
   The callback returns the effect event's progress for the system age shader input and zero for all others. */
struct s_beam_shader_inputs
{
	long beam_index;
	void *read_function_value;
	byte node_matrices_and_lighting[0x70]; /* Includes tints, camouflage and overlay opacity. */
};
CHECK_OFFSET(s_beam_shader_inputs, beam_index, 0x0);
CHECK_OFFSET(s_beam_shader_inputs, read_function_value, 0x4);
CHECK_SIZE(s_beam_shader_inputs, 0x78);

extern s_beam_shader_inputs g_beam_shader_inputs;

#endif
