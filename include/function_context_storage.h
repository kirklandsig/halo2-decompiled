/* Beams supply shader inputs through the same context as objects. */

#ifndef FUNCTION_CONTEXT_STORAGE_H
#define FUNCTION_CONTEXT_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"

/* render_world_view resets this s_shader_input_context and installs effect_beam_on_shader_input.
   Each beam draw puts its queue index in beam_index, where objects store object_index.
   The callback supplies the effect event's progress as the beam's system age and returns zero
   for other shader inputs. */
struct s_function_context_storage
{
	long beam_index;
	void *read_function_value;
	byte node_matrices_and_lighting[0x70]; /* Includes tints, camouflage and overlay opacity. */
};
CHECK_OFFSET(s_function_context_storage, beam_index, 0x0);
CHECK_OFFSET(s_function_context_storage, read_function_value, 0x4);
CHECK_SIZE(s_function_context_storage, 0x78);

extern s_function_context_storage g_function_context_storage;

#endif
