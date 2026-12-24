#ifndef SHADER_STORAGE_H
#define SHADER_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

struct s_shader_storage
{
    byte data[0x2d8];
};

extern s_shader_storage g_shader_storage;
#define g_vertex_shader_binding_cache (g_shader_storage.data)
typedef char assert_shader_offset_0[(offsetof(s_shader_storage, data) == 0x0) ? 1 : -1];

typedef char assert_shader_size[(sizeof(s_shader_storage) == 0x2d8) ? 1 : -1];

#endif
