// @flags /O2 /Ob1 /arch:SSE /Gr
/* Movie playback: the time left in the movie and the drawing of its current frame (movie_player.cpp holds the
   rest). */

#include "base_definitions.h"
#include "globals.h"
#include "movie_player.h"
#include "camera_storage.h"
#include "interface_rectangle.h"
#include "interface_bitmap_quad.h"
#include "bink_frame_display.h"
#include "x87_round.h"
#include "shader_pass_parameters.h"
#include "render_device.h"

#define k_milliseconds_per_second 1000
#define k_seconds_per_millisecond 0.001f
#define k_movie_ticks_per_second 30.0f
#define k_movie_flag_stretch_to_screen 0x10
#define k_opaque_white 0xffffffff

enum { k_right_corner_mask = 2, k_draw_opaque = 1 };

// Returns how much of the open movie is left, in ticks of 1/30 second, or 0 without a movie.
// @retail 0x1564e0
long bink_playback_ticks_remaining(void)
{
	s_bink_movie *movie = (s_bink_movie *)g_movie_player_state.movie;
	long result = 0;

	if (movie)
	{
		dword frames_left = movie->frames - movie->frame_number;
		dword milliseconds = movie->frame_rate_divisor * movie->frames * k_milliseconds_per_second / movie->frame_rate;
		real seconds;
		real ticks;

		milliseconds = milliseconds * frames_left / (movie->frames > 1 ? movie->frames : 1);
		seconds = (long)milliseconds * k_seconds_per_millisecond;
		ticks = seconds * k_movie_ticks_per_second;
		result = real_to_long(ticks);
		result = result > 0 ? result : 0;
	}
	return result;
}

/* Draws the current frame of the movie, centered on the screen at the movie's own size, or stretched over
   the whole screen if bit 4 of the player's flags is set. */
// @retail 0x156960
void bink_render_movie_quad(void)
{
	short_rectangle2d screen = g_render_display_setup.screen_rectangles.display;
	s_interface_quad_vertex vertices[k_quad_corner_count];

	if (!(g_movie_player_state.flags & k_movie_flag_stretch_to_screen))
	{
		short screen_width = screen.right - screen.left;
		short screen_height = screen.bottom - screen.top;

		screen.left = (screen_width - g_movie_player_state.width) / 2;
		screen.right = (screen_width + g_movie_player_state.width) / 2;
		screen.top = (screen_height - g_movie_player_state.height) / 2;
		screen.bottom = (screen_height + g_movie_player_state.height) / 2;
	}

	// Walk clockwise from the top left. In the one-based corner number,
	// the second bit selects the two corners on the right.
	for (short i = _quad_top_left; i < k_quad_corner_count; i++)
	{
		long corner = i + 1;
		real u, v, x, y;

		if (corner & k_right_corner_mask)
			u = g_movie_player_state.width;
		else
			u = 0.0f;
		if (i > _quad_top_right)
			v = g_movie_player_state.height;
		else
			v = 0.0f;
		if (corner & k_right_corner_mask)
			x = screen.right;
		else
			x = screen.left;
		if (i > _quad_top_right)
			y = screen.bottom;
		else
			y = screen.top;
		vertices[i].position.x = x;
		vertices[i].position.y = y;
		vertices[i].texture.x = u;
		vertices[i].texture.y = v;
		vertices[i].color = k_opaque_white;
	}

	interface_quad_set_material(g_movie_player_state.material);
	interface_quad_draw_corners(vertices);
	if (g_immediate_draw_interrupted)
	{
		immediate_draw_begin_world(k_draw_opaque);
		g_immediate_draw_interrupted = false;
	}
}
