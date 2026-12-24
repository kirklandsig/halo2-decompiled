// The renderer uses this block as the shared s_shader_cache for vertex programs and their inputs.

#ifndef SHADER_STORAGE_H
#define SHADER_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

struct s_shader_storage
{
    byte binding_cache[0x2d8];
};

extern s_shader_storage g_shader_storage;
typedef char assert_shader_offset_0[(offsetof(s_shader_storage, binding_cache) == 0x0) ? 1 : -1];

typedef char assert_shader_size[(sizeof(s_shader_storage) == 0x2d8) ? 1 : -1];

#endif
