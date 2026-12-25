// The renderer uses this block as the shared s_shader_cache for vertex programs and their inputs.

#ifndef SHADER_STORAGE_H
#define SHADER_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"

struct s_shader_storage
{
    byte binding_cache[0x2d8];
};

extern s_shader_storage g_shader_storage;
CHECK_OFFSET(s_shader_storage, binding_cache, 0x0);

CHECK_SIZE(s_shader_storage, 0x2d8);

#endif
