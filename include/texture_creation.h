/* Creates the textures and palettes of the graphics device, and holds the palettes of the current
   lightmap. */

#ifndef TEXTURE_CREATION_H
#define TEXTURE_CREATION_H

#include "base_definitions.h"
#include <xtl.h>
#include "bitmap_sequences.h"
#include "texture_stage_storage.h"

enum e_texture_layout
{
	_texture_layout_swizzled = 0,
	_texture_layout_linear = 1,
	k_texture_layout_count
};

/* Releases the two 64 by 64 render target textures and their surfaces. */
void __fastcall small_render_targets_dispose(void);

/* Releases the flat, volume and cube textures that stand in for a bitmap that is not loaded. */
void __fastcall placeholder_textures_dispose(void);

bool __fastcall texture_create_2d(
	short format, byte is_linear, long width, long height, long levels, long usage_index, D3DTexture **out);

/* Puts the default palette on the four texture stages and prepares the palettes of the loaded structure
   bsp's lightmap, 32 at most. They keep using the colors in the tag. */
void __fastcall lightmap_palettes_load(void);

/* Puts one of the lightmap palettes on a texture stage. The palette selected last is remembered for all
   stages together, so selecting it for a second stage right after the first does nothing. */
void __fastcall lightmap_palette_select(long stage, long index);

dword __fastcall lightmap_palette_get_color(long index, dword entry);

extern long g_texture_hardware_format_table[k_texture_layout_count][k_bitmap_format_count];
extern long g_lightmap_stage_palette_indices[k_texture_stage_count];

#endif
