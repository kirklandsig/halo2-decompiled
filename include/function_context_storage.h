/* Beams supply shader inputs through the same context as objects. */

#ifndef FUNCTION_CONTEXT_STORAGE_H
#define FUNCTION_CONTEXT_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"

/* render_world_view resets this s_shader_input_context and installs effect_beam_on_shader_input.
   Each beam draw puts its queue index in entry. The callback supplies the effect event's progress
   as the beam's system age and returns zero for other shader inputs. */
struct s_function_context_storage
{
	long entry;
	void *callback;
	byte node_matrices_and_lighting[0x70]; /* Includes tints, camouflage and overlay opacity. */
};
CHECK_OFFSET(s_function_context_storage, entry, 0x0);
CHECK_OFFSET(s_function_context_storage, callback, 0x4);
CHECK_SIZE(s_function_context_storage, 0x78);

extern s_function_context_storage g_function_context_storage;

#endif
