/* The water renderer clears this block and uses it as the shader input context
   when it sets up the water material. */

#ifndef MATERIAL_SHADER_STORAGE_H
#define MATERIAL_SHADER_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

struct s_material_shader_storage
{
    byte data[0x78];
};

extern s_material_shader_storage g_material_shader_storage;
typedef char assert_material_shader_offset_0[(offsetof(s_material_shader_storage, data) == 0x0) ? 1 : -1];

typedef char assert_material_shader_size[(sizeof(s_material_shader_storage) == 0x78) ? 1 : -1];

#endif
