/* Maps bitmap formats to device formats, creates flat textures, manages lightmap palettes and releases the
   small render targets and placeholder textures. */

#ifndef TEXTURE_CREATION_H
#define TEXTURE_CREATION_H

#include "base_definitions.h"
#include "bitmap_sequences.h"
#include <xtl.h>
#include "texture_stage_storage.h"

/* How the pixels lie in memory. */
enum e_texture_layout
{
	_texture_layout_swizzled = 0,  /* rows and columns interleaved, so that neighbors in both lie close together */
	_texture_layout_linear = 1,  /* row after row */
	k_texture_layout_count
};

/* What a texture is for. The device flags by this number are in g_texture_usage_flags_table (src/texture_creation.cpp). */
enum e_texture_usage
{
	_texture_usage_plain = 0,
	_texture_usage_render_target = 1,
};

/* Device format by e_texture_layout and e_bitmap_format. NONE marks an unsupported combination. */
extern long g_texture_hardware_format_table[k_texture_layout_count][k_bitmap_format_count];

/* One palette per texture stage, NONE for the default. */
extern long g_lightmap_stage_palette_indices[k_texture_stage_count];

/* Releases the two 64 by 64 render target textures and their surfaces. */
void __fastcall small_render_targets_dispose(void);

/* Releases the flat, volume and cube textures that stand in for a bitmap that is not loaded. */
void __fastcall placeholder_textures_dispose(void);

/* Creates an empty flat texture and writes it to *out. Returns true on success and sets *out to NULL on failure.
   format is an e_bitmap_format. Width and height are pixels. levels counts mipmaps below full size.
   Use _texture_layout_swizzled or _texture_layout_linear for is_linear.
   usage_index is an e_texture_usage. */
bool __fastcall texture_create_2d(
	short format, byte is_linear, long width, long height, long levels, long usage_index, D3DTexture **out);

/* Puts the default palette on the four texture stages and prepares the palettes of the lightmap that belongs
   to the loaded structure BSP (the section of the level in memory), 32 at most. They keep using the colors
   in the tag. */
void __fastcall lightmap_palettes_load(void);

/* Puts one of the lightmap palettes on a texture stage. Ignores invalid palette indices and repeats on this
   stage. The palette selected last is remembered for all stages together, so selecting it for a second stage
   right after the first does nothing. */
void __fastcall lightmap_palette_select(long stage, long index);

/* Returns a color of a lightmap palette, picked by the low byte of entry. A missing palette gives bright
   red (0xff4060). */
dword __fastcall lightmap_palette_get_color(long index, dword entry);

#endif
