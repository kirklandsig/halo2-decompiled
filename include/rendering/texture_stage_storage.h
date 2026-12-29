/* The renderer keeps the current and requested textures for four stages and the current color and depth
   surfaces so it can skip redundant changes to the graphics device. A texture stage is one of the four
   slots through which a draw reads its textures. */

#ifndef TEXTURE_STAGE_STORAGE_H
#define TEXTURE_STAGE_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "xtl.h"

enum
{
	k_texture_stage_count = 4,

	_texture_stage_row_device = 0,
	_texture_stage_row_next_draw = 1,
	k_texture_stage_row_count
};

/* textures[0] holds the textures set on the device, textures[1] those wanted for the next draw.
   texture_stages_apply (src/rendering/render_device.cpp) steps from one row to the other by address, so the two rows
   must lie side by side. When either surface changes, render_target_bind_surfaces saves its
   is_frame_buffer argument in last_target_is_frame_buffer. This tells whether the target lies
   in frame buffer or depth buffer memory. Nothing reads the field. */
struct s_texture_stage_storage
{
	D3DBaseTexture *textures[k_texture_stage_row_count][k_texture_stage_count];
	byte unknown20[8];
	byte unused_cache_flag; /* Cleared at initialization and never read. */
	D3DSurface *target;
	D3DSurface *depth;
	byte last_target_is_frame_buffer;
};

CHECK_OFFSET(s_texture_stage_storage, unused_cache_flag, 0x28);
CHECK_OFFSET(s_texture_stage_storage, target, 0x2c);
CHECK_OFFSET(s_texture_stage_storage, last_target_is_frame_buffer, 0x34);

extern s_texture_stage_storage g_texture_stage_storage;

#endif
