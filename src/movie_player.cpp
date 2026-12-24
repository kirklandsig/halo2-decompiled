// @flags /O2 /Ob1 /arch:SSE /Gr
/* MOVIE_PLAYER.CPP: Bink movie playback

Bink allocates through bink_memory_allocate and
bink_memory_free, which video_playback_setup (bink_initialization.cpp)
registers: the allocations come from a permanent block of physical memory
and are tracked in g_bink_allocations. */

#include "base_definitions.h"
#include "globals.h"
#include "movie_player.h"
#include "game_state_module_callbacks.h"
#include "physical_memory.h"
#include "texture_cache_allocation_retry.h"
#include <xtl.h>
#include <d3d8.h>
#include <string.h>

enum
{
	k_maximum_bink_allocations = 16,
	k_bink_allocation_slack = 0x3000
};

/* the outstanding Bink allocations and their count */
void *g_bink_allocations[k_maximum_bink_allocations];
long g_bink_allocation_count;
/* the available physical memory, in kilobytes */
long g_bink_available_memory_kb = NONE;
dword g_attract_mode_idle_start_time;
#if !GAME_BUILD // a field of the window manager in the whole game (globals.h)
extern dword g_window_manager_time_ms;
#endif
extern byte g_main_time_vblank_sync_overridden;

void __stdcall main_menu_request(long a);
void texture_cache_take_back_block(long a);
bool main_time_is_synced_to_vblank(void);
bool input_is_button_down(long button);
void bink_render_movie_quad(void);
void __stdcall interface_quad_set_material(void *material);
void __stdcall interface_quad_draw_corners(void *vertices);
void __stdcall immediate_draw_begin_world(long a);
int __stdcall function_3e2330(void *movie);
int __stdcall function_3e2870(void *movie);
void __stdcall function_3e2e50(void *movie);
int __stdcall function_3e2830(void *movie, void *destination, long pitch, long height, long x, long y, dword flags);

byte g_immediate_draw_interrupted;

/* the texture cache's physical memory (texture_cache_bitmaps.cpp) */
byte g_main_time_vblank_sync_override;

/* the sound settings Bink plays through (movie_player.h) */
s_bink_sound_settings *g_sound_driver_globals;

/* the bitmap the movie's texture is drawn as */
struct s_bink_bitmap
{
	dword signature;
	short width;
	short height;
	byte depth;
	byte unknown09;
	short texture_type;
	short format;
	short flags;
	byte unknown10[0x28 - 0x10];
	long base_level_block_index;
	byte unknown2c[0x34 - 0x2c];
	long size;
	byte unknown38[0x4c - 0x38];
	long unknown4c;
	void *texture;
	long base_address;
};

s_bink_bitmap g_bink_bitmap;

bool cache_copy_is_pending(real *progress);
struct D3DTexture *bink_create_frame_texture(long width, long height, short format,
	void *(__stdcall *allocate)(long size, long alignment), long *size, void **data, struct D3DTexture *header);
short bitmap_format_bit_count(short format);
void __stdcall function_3e0450(void *open, void *direct_sound);
void *__stdcall function_3e0af0(char const *name, dword flags);
int __stdcall function_3e2630(void *movie, dword track, dword *bins, dword count);
int __stdcall function_3e2680(void *movie, dword track, dword *bins, long *volumes, dword count);
void *__stdcall function_3e3c90(void *a);

/* the shared body of bink_refresh_available_memory, which retail inlines into
   the memory callbacks */
PRIVATE inline void bink_update_memory_available(void)
{
	MEMORYSTATUS status;

	memset(&status, 0, sizeof(status));
	status.dwLength = sizeof(status);
	GlobalMemoryStatus(&status);
	g_bink_available_memory_kb = status.dwAvailPhys >> 10;
}

// Records the current amount of free physical memory in kilobytes.
// @retail 0x155e50
void bink_refresh_available_memory(void)
{
	bink_update_memory_available();
}

// Returns whether playback is initialized and a movie is open.
// @retail 0x155f60
bool bink_playback_has_open_movie(void)
{
	return g_movie_player_state.movie && g_movie_player_state.initialized;
}

// Returns the borrowed playback block to the texture cache and clears the memory and texture pointers.
// @retail 0x1565e0
void bink_release_memory(void)
{
	if (g_movie_player_state.initialized && g_movie_player_state.permanent_memory)
	{
		texture_cache_take_back_block((long)g_movie_player_state.permanent_memory);
		g_movie_player_state.permanent_memory = NULL;
		g_movie_player_state.texture = NULL;
		g_movie_player_state.permanent_memory_size = 0;
	}
}

// Closes the movie, returns its memory and clears its frame timing override.
// @retail 0x156560
void bink_close_movie(void)
{
	if (g_movie_player_state.initialized)
	{
		if (g_movie_player_state.movie)
		{
			function_3e2ff0(g_movie_player_state.movie);
			g_movie_player_state.movie = NULL;
		}
		bink_release_memory();
		if (g_movie_player_state.has_vblank_override)
		{
			g_movie_player_state.has_vblank_override = false;
			g_main_time_vblank_sync_overridden = 0;
		}
	}
}

/* a lifecycle callback with the body of bink_close_movie */
// @retail 0x1566c0
void __stdcall bink_on_memory_release(dword a, dword b)
{
	if (g_movie_player_state.initialized)
	{
		if (g_movie_player_state.movie)
		{
			function_3e2ff0(g_movie_player_state.movie);
			g_movie_player_state.movie = NULL;
		}
		bink_release_memory();
		if (g_movie_player_state.has_vblank_override)
		{
			g_movie_player_state.has_vblank_override = false;
			g_main_time_vblank_sync_overridden = 0;
		}
	}
}

// @retail 0x1565a0
void bink_playback_end(void)
{
	if (g_movie_player_state.initialized)
	{
		bink_close_movie();
		if (g_movie_player_state.flags & 0x20)
			main_menu_request(0);
		g_movie_player_state.flags = 0;
		g_attract_mode_idle_start_time = g_window_manager_time_ms;
	}
}

// Closes any movie, requests the main menu if specified and clears the playback state.
// @retail 0x155ed0
void bink_playback_shutdown(void)
{
	if (g_movie_player_state.initialized)
	{
		bink_close_movie();
		if (g_movie_player_state.flags & 0x20)
			main_menu_request(0);
		g_attract_mode_idle_start_time = g_window_manager_time_ms;
		memset(&g_movie_player_state, 0, sizeof(g_movie_player_state));
	}
}

/* takes size bytes, aligned, from the top of the permanent block (the texture
   allocator bink_create_frame_texture calls) */
// @retail 0x156620
void *__stdcall bink_texture_allocate(long size, long alignment)
{
	byte *result = g_movie_player_state.permanent_memory + (g_movie_player_state.permanent_memory_size - size);

	if (alignment)
	{
		unsigned long mask = (unsigned long)alignment - 1;

		if ((long)result & mask)
		{
			size += (alignment - (long)result) & mask;
			result -= (alignment - 1) & (alignment - (long)result);
		}
	}
	g_movie_player_state.permanent_memory_size -= size;
	return result;
}

// Returns whether all tracked Bink allocations have been freed.
// @retail 0x156690
bool bink_allocation_table_is_empty(void)
{
	bool result = true;

	for (short i = 0; i < g_bink_allocation_count; i++)
	{
		if (g_bink_allocations[i])
			result = false;
	}
	return result;
}

// Allocates and tracks a decoder buffer, reusing the block once all earlier allocations are free.
// @retail 0x156710
void *__stdcall bink_memory_allocate(unsigned long size)
{
	void *result = NULL;

	bink_update_memory_available();

	if (g_bink_allocation_count > 0 && !g_bink_allocations[0] && bink_allocation_table_is_empty())
	{
		g_bink_allocation_count = 0;
		g_movie_player_state.permanent_memory_used = 0;
	}

	if (g_movie_player_state.permanent_memory_used + size <= (unsigned long)g_movie_player_state.permanent_memory_size &&
		g_bink_allocation_count < k_maximum_bink_allocations && g_movie_player_state.permanent_memory)
	{
		result = g_movie_player_state.permanent_memory + g_movie_player_state.permanent_memory_used;
		g_movie_player_state.permanent_memory_used += size;
		XPhysicalProtect(result, size, PAGE_READWRITE);
		g_bink_allocations[g_bink_allocation_count++] = result;
		bink_refresh_available_memory();
		g_movie_player_state.permanent_memory_used += k_bink_allocation_slack;
		if (g_movie_player_state.permanent_memory_used > g_movie_player_state.permanent_memory_size)
			g_movie_player_state.permanent_memory_used = g_movie_player_state.permanent_memory_size;
	}
	return result;
}

// Marks a decoder buffer as free in the playback allocation table.
// @retail 0x156810
void __stdcall bink_memory_free(void *block)
{
	bink_update_memory_available();
	for (long i = 0; i < g_bink_allocation_count; i++)
	{
		if (g_bink_allocations[i] == block)
		{
			g_bink_allocations[i] = NULL;
			break;
		}
	}
	bink_update_memory_available();
}

// Checks whether a skip button is pressed on any controller.
// @retail 0x156ab0
bool bink_skip_button_is_down(void)
{
	long buttons[] = { 0, 1, 2, 3, 4, 5, 6, 7, 12, 13 };
	bool result = false;

	for (dword i = 0; i < sizeof(buttons) / sizeof(buttons[0]); i++)
	{
		if (input_is_button_down(buttons[i]))
		{
			result = true;
			break;
		}
	}
	return result;
}

// Advances the movie and copies decoded pixels into the playback texture.
// @retail 0x1568d0
void bink_decode_frame(void)
{
	D3DLOCKED_RECT locked;

	function_3e2870(g_movie_player_state.movie);
	function_3e2e50(g_movie_player_state.movie);
	g_movie_player_state.texture->LockRect(0, &locked, NULL, 0);
	if (locked.pBits)
		function_3e2830(g_movie_player_state.movie, locked.pBits, locked.Pitch, g_movie_player_state.height, 0, 0, g_movie_player_state.copy_flags | 0x80000000);
}

// Checks frame timing, skip buttons and the end of the movie, stopping playback when required.
// @retail 0x155f80
void bink_playback_poll_frame_and_skip(bool synchronous)
{
	if (g_movie_player_state.initialized && g_movie_player_state.movie)
	{
		if (main_time_is_synced_to_vblank())
		{
			if (!synchronous)
				g_movie_player_state.needs_frame_decode = !function_3e2330(g_movie_player_state.movie);
		}
		else if (synchronous)
		{
			while (function_3e2330(g_movie_player_state.movie))
				;
			g_movie_player_state.needs_frame_decode = true;
		}

		if ((g_movie_player_state.flags & 2) && (!(g_movie_player_state.flags & 0x100) || g_movie_player_state.can_skip) && bink_skip_button_is_down() ||
			g_movie_player_state.finished)
			bink_playback_end();

		s_bink_movie *movie = (s_bink_movie *)g_movie_player_state.movie;
		if ((!movie || movie->frame_number == movie->frames) && !(g_movie_player_state.flags & 1))
			g_movie_player_state.finished = true;
	}
}

// Decodes a frame when due, draws the movie and updates playback timing.
// @retail 0x156040
void bink_playback_present_frame(void)
{
	if (g_movie_player_state.initialized && g_movie_player_state.movie)
	{
		if (main_time_is_synced_to_vblank())
			g_movie_player_state.needs_frame_decode = true;
		if (g_movie_player_state.needs_frame_decode)
		{
			bink_decode_frame();
			g_movie_player_state.needs_frame_decode = false;
		}
		bink_render_movie_quad();
		bink_playback_poll_frame_and_skip(true);
	}
}

/* the surface format a movie is decoded to: Bink's name for it and the bitmap format */
struct s_bink_surface
{
	dword copy_flags;
	long pixel_format;

	s_bink_surface() { copy_flags = 0; }
};

/* what bink_playback_open_movie asks the texture for; only the format at +0x18 is known */
struct s_bink_texture_request
{
	byte unknown00[0x18];
	s_bink_surface surface;
};

/* a bitmap's pixels: their size in bytes and the texture that holds them */
struct s_bink_pixels
{
	long size;
	struct D3DTexture *texture;

	s_bink_pixels() { size = 0; }
};

/* what bink_playback_open_movie describes g_bink_bitmap with; only the pixels at +0x18 are known */
struct s_bink_image
{
	byte unknown00[0x18];
	s_bink_pixels pixels;
};

/* Opens a movie: its block of memory, its sound, the texture it is decoded to and the bitmap that is drawn.
   Retail clears the dword at +0x18 of two records on the frame before anything else: the first members of the two
   pairs here. The two records and their constructors are a guess: nothing outside this function shows them.
   Match-only: that each pair is filled in its record and then copied whole (it puts the 10 in EBP and the height
   in SI). */
// @retail 0x156090
void bink_playback_open_movie(char const *name, dword flags)
{
	s_bink_texture_request request;
	s_bink_image image;

	bink_update_memory_available();
	if (!g_movie_player_state.initialized)
		return;

	bool loading = cache_copy_is_pending(NULL);
	if (loading && !(flags & 0x100))
		return;
	g_movie_player_state.finished = false;
	if (flags & 0x200)
	{
		g_movie_player_state.can_skip = false;
	}
	else
	{
		bool allowed = true;
		loading = cache_copy_is_pending(NULL);
		if (loading)
			allowed = false;
		g_movie_player_state.can_skip = allowed;
	}
	g_movie_player_state.permanent_memory_size = (flags & 0x100) ? 0x1400000 : 0x400000;
	g_movie_player_state.permanent_memory_used = 0;
	g_movie_player_state.permanent_memory = NULL;
	g_movie_player_state.permanent_memory = (byte *)texture_cache_borrow_with_timeout(g_movie_player_state.permanent_memory_size, 0, 0, (long)bink_on_memory_release, 30, 0.1f);
	if (g_movie_player_state.permanent_memory)
	{
		XPhysicalProtect(g_movie_player_state.permanent_memory, g_movie_player_state.permanent_memory_size, PAGE_READONLY);
		bink_refresh_available_memory();
		void *direct_sound = g_sound_driver_globals->direct_sound;
		if (direct_sound)
		{
			bink_refresh_available_memory();
			function_3e0450(function_3e3c90, direct_sound);
			bink_refresh_available_memory();
		}
		if (flags & 0x100)
			g_movie_player_state.movie = function_3e0af0(name, 0x8002000);
		else
			g_movie_player_state.movie = function_3e0af0(name, 0);
		bink_refresh_available_memory();
		if (g_movie_player_state.movie)
		{
			if (g_sound_driver_globals->surround)
			{
				dword bins[4];
				long volumes[4];

				bins[0] = 0;
				volumes[0] = 0x8000;
				bins[1] = 1;
				volumes[1] = 0x8000;
				bins[2] = 4;
				volumes[2] = 0x5472;
				bins[3] = 5;
				volumes[3] = 0x5472;
				function_3e2630(g_movie_player_state.movie, 0, bins, 4);
				function_3e2680(g_movie_player_state.movie, 0, bins, volumes, 4);
			}
			else
			{
				dword bins[2];
				long volumes[2];

				bins[0] = 0;
				volumes[0] = 0x8000;
				bins[1] = 1;
				volumes[1] = 0x8000;
				function_3e2630(g_movie_player_state.movie, 0, bins, 2);
				function_3e2680(g_movie_player_state.movie, 0, bins, volumes, 2);
			}
			s_bink_movie *movie = (s_bink_movie *)g_movie_player_state.movie;
			long texture_size;
			void *texture_data;
			g_movie_player_state.width = (short)movie->width;
			g_movie_player_state.height = (short)movie->height;
			request.surface.copy_flags = 3;
			request.surface.pixel_format = 10;
			s_bink_surface surface = request.surface;
			g_movie_player_state.copy_flags = surface.copy_flags;
			g_movie_player_state.texture = bink_create_frame_texture(g_movie_player_state.width, g_movie_player_state.height, (short)request.surface.pixel_format, bink_texture_allocate, &texture_size, &texture_data,
				(struct D3DTexture *)g_movie_player_state.texture_header);
			if (g_movie_player_state.texture)
			{
				bink_refresh_available_memory();
				XPhysicalProtect(texture_data, texture_size, PAGE_READWRITE | PAGE_WRITECOMBINE);
				bink_refresh_available_memory();
				if (g_movie_player_state.texture)
				{
					memset(g_movie_player_state.material, 0, sizeof(g_movie_player_state.material));
					((real *)g_movie_player_state.material)[0x10] = 1.0f;
					((real *)g_movie_player_state.material)[0x11] = 1.0f;
					((real *)g_movie_player_state.material)[0xa] = 1.0f;
					((real *)g_movie_player_state.material)[0xb] = 1.0f;
					((long *)g_movie_player_state.material)[0] = 0;
					g_movie_player_state.material[0x96] = 0;
					*(short *)&g_movie_player_state.material[0x94] = 7;
					g_bink_bitmap.signature = 'bitm';
					g_bink_bitmap.width = g_movie_player_state.width;
					g_bink_bitmap.height = g_movie_player_state.height;
					g_bink_bitmap.depth = 1;
					g_bink_bitmap.texture_type = 0;
					g_bink_bitmap.format = (short)surface.pixel_format;
					g_bink_bitmap.flags = 0x10;
					image.pixels.size = bitmap_format_bit_count((short)request.surface.pixel_format) * g_movie_player_state.height * g_movie_player_state.width / 8;
					image.pixels.texture = g_movie_player_state.texture;
					s_bink_pixels pixels = image.pixels;
					g_bink_bitmap.size = pixels.size;
					g_bink_bitmap.unknown4c = NONE;
					g_bink_bitmap.base_level_block_index = NONE;
					g_bink_bitmap.texture = pixels.texture;
					g_bink_bitmap.base_address = NONE;
					*(s_bink_bitmap **)&g_movie_player_state.material[0xc] = &g_bink_bitmap;
					g_movie_player_state.flags = flags;
					if (flags & 4)
					{
						bink_refresh_available_memory();
						bink_refresh_available_memory();
					}
					bink_decode_frame();
					g_main_time_vblank_sync_override = 0;
					g_movie_player_state.has_vblank_override = true;
					g_main_time_vblank_sync_overridden = 1;
					return;
				}
			}
		}
	}
	bink_release_memory();
}
