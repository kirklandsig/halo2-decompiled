/* The water renderer clears this block and uses it as the shader input context
   when it sets up the water material. */

#ifndef MATERIAL_SHADER_STORAGE_H
#define MATERIAL_SHADER_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "object_drawing_state.h"

/* The render queue supplies a zeroed input context for the water pass. */
struct s_material_shader_storage
{
	byte data[sizeof(s_shader_input_context)];
};

CHECK_OFFSET(s_material_shader_storage, data, 0x0);
CHECK_SIZE(s_material_shader_storage, 0x78);

extern s_material_shader_storage g_material_shader_storage;

#endif
