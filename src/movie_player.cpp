// @flags /O2 /Ob1 /arch:SSE /Gr
/* The game plays movies during startup, loading, attract mode and the credits. Attract mode is the movie that the
   main menu starts when nobody touches a controller.
   Decoder buffers and the frame texture share a block borrowed from the texture cache.
   Start at bink_playback_open_movie, at the end. The renderer calls bink_playback_present_frame for each draw. */

#include "base_definitions.h"
#include "globals.h"
#include "movie_player.h"
#include "game_state_module_callbacks.h"
#include "texture_cache_allocation_retry.h"
#include <xtl.h>
#include <d3d8.h>
#include <string.h>
#include "main_map_resources.h"
#include "texture_cache_bitmaps.h"
#include "main_frame_timing.h"
#include "input_gamepads.h"
#include "bink_frame_display.h"
#include "render_pass_states.h"
#include "map_transfer_status.h"
#include "bitmap_pixels.h"
#include "interface_rectangle.h"
#include "bitmap_sequences.h"
#include "tag_groups.h"
#include "layout_checks.h"
#include "sound_mixbins.h"
#include "window_manager_variables.h"

#define k_bink_frame_copy_high_bit 0x80000000

enum
{
	k_maximum_bink_allocations = 16,
	k_bink_allocation_slack = 0x3000,
	k_bink_default_memory_size = 0x400000,
	k_bink_map_copy_memory_size = 0x1400000,
	k_bink_surround_bin_count = 4,
	k_bink_stereo_bin_count = 2,
	k_bink_front_speaker_volume = 0x8000,
	k_bink_rear_speaker_volume = 0x5472,
	k_bink_sound_track = 0,
	k_bink_open_default = 0,
	k_bink_open_during_map_copy = 0x8002000,
	k_bytes_to_kilobytes_shift = 10,
	k_bits_per_byte = 8,
	_main_menu_reason_default = 0
};

// The decoder and the bitmap use different codes for the same 32-bit pixels.
enum
{
	_bink_copy_format_32bit = 3
};

/* The count includes empty slots left by freed buffers. */
void *g_bink_allocations[k_maximum_bink_allocations];
long g_bink_allocation_count;
long g_bink_available_memory_kb = NONE;
dword g_attract_mode_idle_start_time;

/* The calls into the Bink library, which decodes the movies. */
int __stdcall bink_is_frame_pending(void *movie);
int __stdcall bink_decode_current_frame(void *movie);
void __stdcall bink_advance_movie_frame(void *movie);
int __stdcall bink_copy_decoded_frame(void *movie, void *destination, long pitch, long height,
	long destination_x, long destination_y, dword flags);

byte g_immediate_draw_interrupted;

/* Playback clears this value to let the movie set the frame timing. */
bool g_main_time_vblank_sync_override;

s_bink_sound_settings *g_sound_driver_globals;

/* A decoded frame needs only the prefix of s_bitmap_element through base_address.
   Like s_bitmap_data in texture_cache_bitmaps.cpp, it has a spare fourth level address. */
struct s_bink_bitmap
{
	dword signature;
	short width;
	short height;
	byte depth;
	byte more_flags;
	short type;
	short format;
	short flags;
	short registration_point[s_bitmap_element::k_registration_axis_count];
	short mipmap_count;
	byte level_bias;
	byte cache_format;
	byte unknown18[4];
	long data_locations[s_bitmap_element::k_bitmap_level_count];
	long block_indices[s_bitmap_element::k_bitmap_level_count];
	long level_sizes[s_bitmap_element::k_bitmap_level_count];
	long level_addresses[s_bitmap_element::k_bitmap_level_count + 1];
	void *texture;
	long base_address;
};

CHECK_OFFSET(s_bink_bitmap, block_indices, offsetof(s_bitmap_element, block_indices));
CHECK_OFFSET(s_bink_bitmap, level_sizes, offsetof(s_bitmap_element, level_sizes));
CHECK_OFFSET(s_bink_bitmap, level_addresses, offsetof(s_bitmap_element, level_addresses));
CHECK_OFFSET(s_bink_bitmap, texture, offsetof(s_bitmap_element, texture));
CHECK_SIZE(s_bink_bitmap, 0x58);
CHECK_LAYOUT(sizeof(g_movie_player_state.material) == sizeof(s_interface_quad_request));

s_bink_bitmap g_bink_bitmap;

struct D3DTexture *bink_create_frame_texture(long width, long height, short format,
	void *(__stdcall *allocate)(long size, long alignment), long *texture_size, void **texture_data,
	struct D3DTexture *header);

/* More calls into the Bink library, for opening a movie and its sound. */
void __stdcall bink_register_sound_opener(void *open, void *direct_sound);
void *__stdcall bink_open_movie(char const *name, dword flags);
int __stdcall bink_track_set_mix_bins(void *movie, dword track, dword *bins, dword count);
int __stdcall bink_track_set_bin_volumes(void *movie, dword track, dword *bins, long *volumes, dword count);
void *__stdcall bink_on_direct_sound_open(void *direct_sound);

/* Samples the free physical memory in kilobytes, as both memory callbacks do on each call. Nothing in the game reads
   the sample. */
PRIVATE inline void bink_update_memory_available(void)
{
	MEMORYSTATUS status;

	memset(&status, 0, sizeof(status));
	status.dwLength = sizeof(status);
	GlobalMemoryStatus(&status);
	g_bink_available_memory_kb = status.dwAvailPhys >> k_bytes_to_kilobytes_shift;
}

// Samples the free physical memory while a movie opens and after each allocation by the decoder.
// @retail 0x155e50
void bink_refresh_available_memory(void)
{
	bink_update_memory_available();
}

// Tells whether the player is set up and has a movie open.
// @retail 0x155f60
bool bink_playback_has_open_movie(void)
{
	return g_movie_player_state.movie && g_movie_player_state.initialized;
}

// Gives the borrowed block back to the texture cache, and with it the frame texture stored there.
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

// Closes the movie, gives its memory back and restores the game's usual frame timing.
// @retail 0x156560
void bink_close_movie(void)
{
	if (g_movie_player_state.initialized)
	{
		if (g_movie_player_state.movie)
		{
			bink_close_decoder(g_movie_player_state.movie);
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

/* Closes the movie because the texture cache needs the borrowed block back.
   The callback repeats the body of bink_close_movie to match the original's code. */
// @retail 0x1566c0
void __stdcall bink_on_memory_release(dword address, dword user_data)
{
	if (g_movie_player_state.initialized)
	{
		if (g_movie_player_state.movie)
		{
			bink_close_decoder(g_movie_player_state.movie);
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

// Closes the movie and restarts the idle timer of attract mode.
// With k_movie_flag_request_main_menu set, it also requests the main menu.
// @retail 0x1565a0
void bink_playback_end(void)
{
	if (g_movie_player_state.initialized)
	{
		bink_close_movie();
		if (g_movie_player_state.flags & k_movie_flag_request_main_menu)
		{
			main_menu_request(_main_menu_reason_default);
		}
		g_movie_player_state.flags = 0;
		g_attract_mode_idle_start_time = g_window_manager_time_ms;
	}
}

// Closes the movie and clears the player state. The player must be set up again before use.
// Like bink_playback_end, shutdown restarts the attract mode idle timer and requests the main menu if flagged.
// @retail 0x155ed0
void bink_playback_shutdown(void)
{
	if (g_movie_player_state.initialized)
	{
		bink_close_movie();
		if (g_movie_player_state.flags & k_movie_flag_request_main_menu)
		{
			main_menu_request(_main_menu_reason_default);
		}
		g_attract_mode_idle_start_time = g_window_manager_time_ms;
		memset(&g_movie_player_state, 0, sizeof(g_movie_player_state));
	}
}

/* Reserves space for the frame texture at the top of the block shared with the decoder.
   The padding calculation does not guarantee an aligned address.
   The caller must make sure the texture and its padding fit. */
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

// Tells whether the decoder has freed all its buffers.
// @retail 0x156690
bool bink_allocation_table_is_empty(void)
{
	bool result = true;

	for (short i = 0; i < g_bink_allocation_count; i++)
	{
		if (g_bink_allocations[i])
		{
			result = false;
		}
	}
	return result;
}

// Gives the decoder a buffer from the bottom of the borrowed block, or NULL if the space or the slots run out.
// The decoder can take up to 16 buffers before it must free them all to start over.
// Each allocation leaves up to 12 KB of padding before the next buffer.
// bink_playback_register_memory_callbacks registers this allocator and bink_memory_free.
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
		{
			g_movie_player_state.permanent_memory_used = g_movie_player_state.permanent_memory_size;
		}
	}
	return result;
}

// Marks a decoder buffer as free. The allocator reuses space only after the last buffer is free.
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

// Tells whether somebody asks to skip the movie by holding any analog button, Start or Back on any controller.
// @retail 0x156ab0
bool bink_skip_button_is_down(void)
{
	long buttons[] =
	{
		_gamepad_button_a,
		_gamepad_button_b,
		_gamepad_button_x,
		_gamepad_button_y,
		_gamepad_button_black,
		_gamepad_button_white,
		_gamepad_button_left_trigger,
		_gamepad_button_right_trigger,
		_gamepad_button_start,
		_gamepad_button_back
	};
	bool result = false;

	for (dword i = 0; i < NUMBEROF(buttons); i++)
	{
		if (input_is_button_down(buttons[i]))
		{
			result = true;
			break;
		}
	}
	return result;
}

// Decodes the current frame, moves the movie on to the next one and copies the decoded frame into the texture
// for the next draw.
// @retail 0x1568d0
void bink_decode_frame(void)
{
	D3DLOCKED_RECT locked;

	bink_decode_current_frame(g_movie_player_state.movie);
	bink_advance_movie_frame(g_movie_player_state.movie);
	g_movie_player_state.texture->LockRect(0, &locked, NULL, 0);
	if (locked.pBits)
	{
		bink_copy_decoded_frame(g_movie_player_state.movie, locked.pBits, locked.Pitch,
			g_movie_player_state.height, 0, 0, g_movie_player_state.copy_flags | k_bink_frame_copy_high_bit);
	}
}

// Ends playback on a permitted skip or a finished movie.
// With vertical sync, only a nonsynchronous poll checks whether the next frame is due.
// Without vertical sync, only a synchronous poll waits for the next frame and requests a decode.
// Skipping requires k_movie_flag_skippable and, with k_movie_flag_allow_during_map_copy, loader_allows_skip set to true.
// Unless k_movie_flag_keep_open is set, the last frame marks the movie for closing on the next poll.
// @retail 0x155f80
void bink_playback_poll_frame_and_skip(bool synchronous)
{
	if (g_movie_player_state.initialized && g_movie_player_state.movie)
	{
		if (main_time_is_synced_to_vblank())
		{
			if (!synchronous)
			{
				g_movie_player_state.needs_frame_decode = !bink_is_frame_pending(g_movie_player_state.movie);
			}
		}
		else if (synchronous)
		{
			while (bink_is_frame_pending(g_movie_player_state.movie))
			{
			}
			g_movie_player_state.needs_frame_decode = true;
		}

		if (((g_movie_player_state.flags & k_movie_flag_skippable) &&
			(!(g_movie_player_state.flags & k_movie_flag_allow_during_map_copy) || g_movie_player_state.loader_allows_skip) &&
			bink_skip_button_is_down()) ||
			g_movie_player_state.finished)
		{
			bink_playback_end();
		}

		s_bink_movie *movie = (s_bink_movie *)g_movie_player_state.movie;
		if ((!movie || movie->frame_number == movie->frames) && !(g_movie_player_state.flags & k_movie_flag_keep_open))
		{
			g_movie_player_state.finished = true;
		}
	}
}

// Draws the open movie, after decoding its next frame if that is due, and then polls for a skip.
// With vertical sync, every presentation advances the movie by one frame.
// Otherwise the poll after drawing waits for the next frame and requests a decode for the next draw.
// @retail 0x156040
void bink_playback_present_frame(void)
{
	if (g_movie_player_state.initialized && g_movie_player_state.movie)
	{
		if (main_time_is_synced_to_vblank())
		{
			g_movie_player_state.needs_frame_decode = true;
		}
		if (g_movie_player_state.needs_frame_decode)
		{
			bink_decode_frame();
			g_movie_player_state.needs_frame_decode = false;
		}
		bink_render_movie_quad();
		bink_playback_poll_frame_and_skip(true);
	}
}

/* The pixel format of a frame in the two codes it needs, copy_flags for the decoder and pixel_format for the bitmap
   (_bitmap_format_color_8). */
struct s_bink_surface
{
	dword copy_flags;
	long pixel_format;

	s_bink_surface()
	{
		copy_flags = 0;
	}
};

/* bink_playback_open_movie keeps this record and s_bink_image on its stack and uses only the pair at the end of
   each. What the space before it was for is unknown. */
struct s_bink_texture_request
{
	byte unknown00[0x18];
	s_bink_surface surface;
};

/* The size counts the bytes of image data in the texture. */
struct s_bink_pixels
{
	long size;
	struct D3DTexture *texture;

	s_bink_pixels()
	{
		size = 0;
	}
};

struct s_bink_image
{
	byte unknown00[0x18];
	s_bink_pixels pixels;
};

/* Opens the movie at name, sets up its sound and decodes the first frame. flags are the k_movie_flag_ values.
   k_movie_flag_allow_during_map_copy permits playback during a map copy and raises the memory budget from 4 MB to
   20 MB. A pending copy or k_movie_flag_start_unskippable clears loader_allows_skip until the loader finishes waiting. */
// @retail 0x156090
void bink_playback_open_movie(char const *name, dword flags)
{
	// Clearing both fields at offset 0x18 before copying the pairs matches the original's code.
	s_bink_texture_request request;
	s_bink_image image;

	// Check player readiness and map copy state, then set initial skip permission.
	bink_update_memory_available();
	if (!g_movie_player_state.initialized)
	{
		return;
	}

	bool copy_pending = cache_copy_is_pending(NULL);
	if (copy_pending && !(flags & k_movie_flag_allow_during_map_copy))
	{
		return;
	}
	g_movie_player_state.finished = false;
	if (flags & k_movie_flag_start_unskippable)
	{
		g_movie_player_state.loader_allows_skip = false;
	}
	else
	{
		bool skip_allowed = true;
		copy_pending = cache_copy_is_pending(NULL);
		if (copy_pending)
		{
			skip_allowed = false;
		}
		g_movie_player_state.loader_allows_skip = skip_allowed;
	}

	// Borrow the shared decoder and frame texture block from the texture cache.
	g_movie_player_state.permanent_memory_size = (flags & k_movie_flag_allow_during_map_copy) ?
		k_bink_map_copy_memory_size : k_bink_default_memory_size;
	g_movie_player_state.permanent_memory_used = 0;
	g_movie_player_state.permanent_memory = NULL;
	g_movie_player_state.permanent_memory = (byte *)texture_cache_borrow_with_timeout(
		g_movie_player_state.permanent_memory_size, 0, 0, (long)bink_on_memory_release,
		k_texture_loan_short_updates, k_texture_loan_short_seconds);
	if (g_movie_player_state.permanent_memory)
	{
		XPhysicalProtect(g_movie_player_state.permanent_memory, g_movie_player_state.permanent_memory_size, PAGE_READONLY);
		bink_refresh_available_memory();

		// Register the sound device and open the movie decoder.
		void *direct_sound = g_sound_driver_globals->direct_sound;
		if (direct_sound)
		{
			bink_refresh_available_memory();
			bink_register_sound_opener(bink_on_direct_sound_open, direct_sound);
			bink_refresh_available_memory();
		}
		if (flags & k_movie_flag_allow_during_map_copy)
		{
			g_movie_player_state.movie = bink_open_movie(name, k_bink_open_during_map_copy);
		}
		else
		{
			g_movie_player_state.movie = bink_open_movie(name, k_bink_open_default);
		}
		bink_refresh_available_memory();
		if (g_movie_player_state.movie)
		{
			// Surround playback adds the rear speakers at lower volume.
			if (g_sound_driver_globals->surround)
			{
				dword bins[k_bink_surround_bin_count];
				long volumes[k_bink_surround_bin_count];

				bins[0] = _mixbin_direct_front_left;
				volumes[0] = k_bink_front_speaker_volume;
				bins[1] = _mixbin_direct_front_right;
				volumes[1] = k_bink_front_speaker_volume;
				bins[2] = _mixbin_direct_rear_left;
				volumes[2] = k_bink_rear_speaker_volume;
				bins[3] = _mixbin_direct_rear_right;
				volumes[3] = k_bink_rear_speaker_volume;
				bink_track_set_mix_bins(g_movie_player_state.movie, k_bink_sound_track, bins, k_bink_surround_bin_count);
				bink_track_set_bin_volumes(g_movie_player_state.movie, k_bink_sound_track,
					bins, volumes, k_bink_surround_bin_count);
			}
			else
			{
				dword bins[k_bink_stereo_bin_count];
				long volumes[k_bink_stereo_bin_count];

				bins[0] = _mixbin_direct_front_left;
				volumes[0] = k_bink_front_speaker_volume;
				bins[1] = _mixbin_direct_front_right;
				volumes[1] = k_bink_front_speaker_volume;
				bink_track_set_mix_bins(g_movie_player_state.movie, k_bink_sound_track, bins, k_bink_stereo_bin_count);
				bink_track_set_bin_volumes(g_movie_player_state.movie, k_bink_sound_track,
					bins, volumes, k_bink_stereo_bin_count);
			}

			// Allocate the 32-bit frame texture at the top of the borrowed block.
			s_bink_movie *movie = (s_bink_movie *)g_movie_player_state.movie;
			long texture_size;
			void *texture_data;
			g_movie_player_state.width = (short)movie->width;
			g_movie_player_state.height = (short)movie->height;
			request.surface.copy_flags = _bink_copy_format_32bit;
			request.surface.pixel_format = _bitmap_format_color_8;
			s_bink_surface surface = request.surface;
			g_movie_player_state.copy_flags = surface.copy_flags;
			g_movie_player_state.texture = bink_create_frame_texture(
				g_movie_player_state.width, g_movie_player_state.height, (short)request.surface.pixel_format,
				bink_texture_allocate, &texture_size, &texture_data,
				(struct D3DTexture *)g_movie_player_state.texture_header);
			if (g_movie_player_state.texture)
			{
				bink_refresh_available_memory();
				XPhysicalProtect(texture_data, texture_size, PAGE_READWRITE | PAGE_WRITECOMBINE);
				bink_refresh_available_memory();

				// Keep the second texture check after the memory calls as in the original.
				if (g_movie_player_state.texture)
				{
					// Draw the movie at unit scale with premultiplied alpha. The player's state keeps the quad's
					// settings as plain bytes, hence the casts.
					memset(g_movie_player_state.material, 0, sizeof(g_movie_player_state.material));
					((s_interface_quad_request *)g_movie_player_state.material)->transform_scale_x = 1.0f;
					((s_interface_quad_request *)g_movie_player_state.material)->transform_scale_y = 1.0f;
					((s_interface_quad_request *)g_movie_player_state.material)->shader_scale_x = 1.0f;
					((s_interface_quad_request *)g_movie_player_state.material)->shader_scale_y = 1.0f;
					((s_interface_quad_request *)g_movie_player_state.material)->signed_flags = 0;
					((s_interface_quad_request *)g_movie_player_state.material)->point_sampled = 0;
					((s_interface_quad_request *)g_movie_player_state.material)->blend_mode = _blend_mode_premultiplied_alpha;

					// Wrap the frame as a linear bitmap so the quad can use pixel coordinates.
					g_bink_bitmap.signature = _tag_code_bitmap;
					g_bink_bitmap.width = g_movie_player_state.width;
					g_bink_bitmap.height = g_movie_player_state.height;
					g_bink_bitmap.depth = 1;
					g_bink_bitmap.type = _bitmap_type_flat;
					g_bink_bitmap.format = (short)surface.pixel_format;
					g_bink_bitmap.flags = k_bitmap_linear_flag;
					image.pixels.size = bitmap_format_bit_count((short)request.surface.pixel_format) *
						g_movie_player_state.height * g_movie_player_state.width / k_bits_per_byte;
					image.pixels.texture = g_movie_player_state.texture;
					s_bink_pixels pixels = image.pixels;
					g_bink_bitmap.level_sizes[0] = pixels.size;
					g_bink_bitmap.level_addresses[s_bitmap_element::k_bitmap_level_count] = NONE;
					g_bink_bitmap.block_indices[0] = NONE;
					g_bink_bitmap.texture = pixels.texture;
					g_bink_bitmap.base_address = NONE;
					((s_interface_quad_request *)g_movie_player_state.material)->bitmaps[0] = (s_bitmap_element *)&g_bink_bitmap;
					g_movie_player_state.flags = flags;
					if (flags & k_movie_flag_measures_memory)
					{
						// The two consecutive checks match the original's code.
						bink_refresh_available_memory();
						bink_refresh_available_memory();
					}

					// Decode the first frame and switch frame timing to the movie player.
					bink_decode_frame();
					g_main_time_vblank_sync_override = false;
					g_movie_player_state.has_vblank_override = true;
					g_main_time_vblank_sync_overridden = 1;
					return;
				}
			}
		}
	}
	// If texture creation fails after the movie opens, the decoder stays open.
	bink_release_memory();
}
