/* Requests textures before drawing. bitmap_predict_texture requests full size at raised priority and
   returns the texture pointer. bitmap_predict_inline takes the caller's flags and ignores the result. */

#ifndef BITMAP_TEXTURE_FETCH_H
#define BITMAP_TEXTURE_FETCH_H

#include "base_definitions.h"
#include <xmmintrin.h>

struct s_bitmap_data;
struct D3DTexture;

/* the parts of a bitmap (0x74 bytes) that are read here */
struct s_bitmap_predict_view
{
	byte unknown00[0xe];
	word flags;
	byte unknown10[0x28 - 0x10];
	long data_offset;
	long data_offset1;
	long data_offset2;
	byte unknown34[0x50 - 0x34];
	D3DTexture *texture;
	byte unknown54[0x70 - 0x54];
	long last_frame; /* the last frame of the texture cache in which texture is valid */
};

extern long g_texture_cache_frame_index;

/* The first looks up a resident texture or returns NULL. The second can request a load and return a
   fallback while it waits. Flag 1 asks to wait, 2 requests a load, 4 asks for full size, 8 raises the
   priority of the request and 16 lowers it. */
D3DTexture *texture_cache_bitmap_get_texture(s_bitmap_data *bitmap, dword flags, real bias);
D3DTexture *texture_cache_bitmap_fetch_texture(s_bitmap_data *bitmap, dword flags, real bias);

/* Does nothing if the bitmap has a texture that stays valid after the current frame. */
static __forceinline void bitmap_predict_inline(s_bitmap_predict_view *bitmap, dword flags)
{
	D3DTexture *texture = NULL;

	if (bitmap->last_frame > g_texture_cache_frame_index)
	{
		texture = bitmap->texture;
	}
	if (!texture)
	{
		_mm_prefetch((char const *)&bitmap->flags, _MM_HINT_T0);
		_mm_prefetch((char const *)&bitmap->data_offset, _MM_HINT_T0);
		_mm_prefetch((char const *)&bitmap->data_offset1, _MM_HINT_T0);
		_mm_prefetch((char const *)&bitmap->data_offset2, _MM_HINT_T0);
		_mm_prefetch((char const *)bitmap->texture, _MM_HINT_T0);
		if (!texture_cache_bitmap_get_texture((s_bitmap_data *)bitmap, flags, 0.0f))
		{
			texture_cache_bitmap_fetch_texture((s_bitmap_data *)bitmap, flags, 0.0f);
		}
	}
}

D3DTexture *bitmap_predict_texture(s_bitmap_data *bitmap);

#endif
