/* Beams supply shader inputs through the same context as objects. */

#ifndef BEAM_SHADER_INPUTS_H
#define BEAM_SHADER_INPUTS_H

#include "layout_checks.h"
#include "base_definitions.h"

/* render_world_view resets this s_shader_input_context and installs effect_beam_on_shader_input.
   Each beam draw puts its queue index in beam_index, where objects store object_index.
   The callback supplies the effect event's progress as the beam's system age and returns zero
   for other shader inputs. */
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
