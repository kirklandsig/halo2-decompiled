/* The renderer shares one cache of vertex programs, stream layouts and buffers between draws. */

#ifndef SHADER_CACHE_BLOCK_H
#define SHADER_CACHE_BLOCK_H

#include "layout_checks.h"
#include "base_definitions.h"

enum { k_shader_cache_bytes = 0x2d8 };

/* The renderer constructs s_shader_cache in this block at startup. */
struct s_shader_cache_block
{
	byte binding_cache[k_shader_cache_bytes];
};

CHECK_OFFSET(s_shader_cache_block, binding_cache, 0x0);
CHECK_SIZE(s_shader_cache_block, 0x2d8);

extern s_shader_cache_block g_shader_cache;

#endif
