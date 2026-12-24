/* The renderer keeps the current and requested textures for four stages and the current color and depth
   surfaces so it can skip redundant changes to the graphics device. */
#ifndef TEXTURE_STAGE_STORAGE_H
#define TEXTURE_STAGE_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "xtl.h"

/* textures[0] holds the textures set on the device, textures[1] those wanted for the next draw.
   texture_stages_apply (src/render_device.cpp) steps from one row to the other by address, so the two rows
   must lie side by side. render_target_bind_surfaces saves target_flag only when a surface changes. */
struct s_texture_stage_storage
{
	D3DBaseTexture *textures[2][4];
	byte unknown20[8];
	byte unknown28;
	D3DSurface *target;
	D3DSurface *depth;
	byte target_flag;
};

extern s_texture_stage_storage g_texture_stage_storage;
typedef char assert_texture_stage_offset_28[(offsetof(s_texture_stage_storage, unknown28) == 0x28) ? 1 : -1];
typedef char assert_texture_stage_offset_2c[(offsetof(s_texture_stage_storage, target) == 0x2c) ? 1 : -1];
typedef char assert_texture_stage_offset_34[(offsetof(s_texture_stage_storage, target_flag) == 0x34) ? 1 : -1];

#endif
