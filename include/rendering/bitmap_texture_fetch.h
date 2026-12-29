/* Defines bitmap fetch flags, looks up cached textures (texture_cache_bitmap_get_texture) and requests
   textures before drawing. bitmap_predict_inline uses the caller's flags and ignores the result.
   bitmap_predict_texture (render_queue.h) requests full size at raised priority without asking
   to wait. It can return null. The cache can change the priority or wait anyway. */

#ifndef BITMAP_TEXTURE_FETCH_H
#define BITMAP_TEXTURE_FETCH_H

#include "base_definitions.h"
#include <xmmintrin.h>
#include "texture_cache_bitmaps.h"
#include "render_queue.h"

enum
{
	k_bitmap_fetch_wait_flag = 1,  /* Waiting for a read also requires k_bitmap_fetch_load_flag. */
	k_bitmap_fetch_load_flag = 2,
	k_bitmap_fetch_full_size_flag = 4,
	k_bitmap_fetch_raised_priority_flag = 8,
	k_bitmap_fetch_lowered_priority_flag = 16,
	k_bitmap_fetch_load_and_wait = k_bitmap_fetch_load_flag | k_bitmap_fetch_wait_flag,
};

struct s_bitmap_data;
struct D3DTexture;

/* Gives the renderer the fields of s_bitmap_element it uses to predict a texture request.
   Before a lookup it prefetches the flags, the three block indices and the texture itself. */
struct s_bitmap_predict_view
{
	byte unknown00[0xe];
	word flags;
	byte unknown10[0x28 - 0x10];
	long block_index_0; /* Full, half and quarter size cache entries, or NONE. */
	long block_index_1;
	long block_index_2;
	byte unknown34[0x50 - 0x34];
	D3DTexture *texture;
	byte unknown54[0x70 - 0x54];
	long last_valid_frame; /* the last frame of the texture cache in which texture is valid */
};

extern long g_texture_cache_frame_index;

/* Returns a loaded or shared texture, or null, without starting a read. The scale counts halvings of
   the size: below 1 selects full size, 1 to below 2 half size, and 2 or more quarter size. It starts
   as bias. Dynamic scaling adds the biases of the bitmap and the cache. k_bitmap_fetch_full_size_flag
   then sets it to zero.
   Uncached bitmaps supply their own texture. Shared textures use permanently loaded map pixels in place
   of unloaded levels. When the cache prefers shared pixels for this format, it tries only those pixels.
   If the caller also requests full size, it tries neither shared pixels nor loaded levels.
   Otherwise it looks for the loaded level that the scale selects, but only if the scale is below the
   bitmap's minimum_scale (s_bitmap_element in bitmap_sequences.h). A full-size texture still valid
   this frame takes precedence at any scale. */
D3DTexture *texture_cache_bitmap_get_texture(s_bitmap_data *bitmap, dword flags, real bias);

/* Looks for a texture for an upcoming draw and calls the fetch routine if it finds neither a loaded
   nor a shared texture. Starting a read requires k_bitmap_fetch_load_flag. Does nothing if the bitmap
   has a texture that stays valid after the current frame. */
static __forceinline void bitmap_predict_inline(s_bitmap_predict_view *bitmap, dword flags)
{
	D3DTexture *texture = NULL;

	if (bitmap->last_valid_frame > g_texture_cache_frame_index)
	{
		texture = bitmap->texture;
	}
	if (!texture)
	{
		_mm_prefetch((char const *)&bitmap->flags, _MM_HINT_T0);
		_mm_prefetch((char const *)&bitmap->block_index_0, _MM_HINT_T0);
		_mm_prefetch((char const *)&bitmap->block_index_1, _MM_HINT_T0);
		_mm_prefetch((char const *)&bitmap->block_index_2, _MM_HINT_T0);
		_mm_prefetch((char const *)bitmap->texture, _MM_HINT_T0);
		if (!texture_cache_bitmap_get_texture((s_bitmap_data *)bitmap, flags, 0.0f))
		{
			texture_cache_bitmap_fetch_texture((s_bitmap_data *)bitmap, flags, 0.0f);
		}
	}
}

#endif
