// @flags /O2 /Ob1 /arch:SSE /Gr
/* Movie playback: the time left in the movie and the drawing of its current frame (movie_player.cpp holds the
   rest). Also the shader input that gives the progress of an effect beam. */

#include "base_definitions.h"
#include "globals.h"
#include "movie_player.h"
#include "slot_handler.h"
#include "bink_frame_display.h"
#include "x87_round.h"
#include "effect_beam_render.h"
#include "shader_pass_parameters.h"
#include "render_device.h"

/* The end of one entry of g_effect_beam_queue and the start of the next, seen from the entry's offset
   0x18: volume is the progress value of the beam. */
struct s_effect_beam_progress_view
{
	dword unknown00;
	real progress;
	byte unknown08[0x18];
};

/* effect_beam_render.cpp stores up to 64 beams for the current view. */
struct s_effect_beam_render_entry;

// Returns how much of the open movie is left, in ticks of 1/30 second, or 0 without a movie.
// @retail 0x1564e0
long bink_playback_ticks_remaining(void)
{
	s_bink_movie *movie = (s_bink_movie *)g_movie_player_state.movie;
	long result = 0;

	if (movie)
	{
		dword remaining = movie->frames - movie->frame_number;
		dword milliseconds = movie->frame_rate_divisor * movie->frames * 1000 / movie->frame_rate;
		real seconds;
		real ticks;

		milliseconds = milliseconds * remaining / (movie->frames > 1 ? movie->frames : 1);
		seconds = (long)milliseconds * 0.001f;
		ticks = seconds * 30.0f;
		result = real_to_long(ticks);
		result = result > 0 ? result : 0;
	}
	return result;
}

/* The callback that gives shaders their inputs from a queued effect beam; render_world_view installs it.
   track is the beam's index in the queue. For the input name 0x3000577 it returns the beam's progress, for
   others 0. */
// @retail 0x156b30
real __stdcall effect_beam_on_shader_input(long beam_index, long type)
{
	real result = 0.0f;

	if (type == 0x3000577)
		result = ((s_effect_beam_progress_view *)((byte *)g_effect_beam_queue + 0x18))[beam_index].progress;
	return result;
}

/* The coordinates are top, left, bottom and right, in that order. */
#include "camera_storage.h"

struct short_rect_pair
{
	short_rectangle2d a, b;
};

/* The flag records device readiness. The first rectangle covers the full screen. */
struct s_display_setup
{
    byte flag;
    short_rect_pair screen_rectangles;
};

struct s_bink_vertex
{
	real x;
	real y;
	real u;
	real v;
	dword color;
};

/* Draws the current frame of the movie, centered on the screen at the movie's own size, or stretched over
   the whole screen if bit 4 of the player's flags is set. */
// @retail 0x156960
void bink_render_movie_quad(void)
{
	short_rectangle2d screen = g_render_display_setup.screen_rectangles.a;
	s_bink_vertex vertices[4];

	if (!(g_movie_player_state.flags & 0x10))
	{
		short screen_width = screen.right - screen.left;
		short screen_height = screen.bottom - screen.top;

		screen.left = (screen_width - g_movie_player_state.width) / 2;
		screen.right = (screen_width + g_movie_player_state.width) / 2;
		screen.top = (screen_height - g_movie_player_state.height) / 2;
		screen.bottom = (screen_height + g_movie_player_state.height) / 2;
	}

	for (short i = 0; i < 4; i++)
	{
		long corner = i + 1;
		real u, v, x, y;

		if (corner & 2)
			u = g_movie_player_state.width;
		else
			u = 0.0f;
		if (i > 1)
			v = g_movie_player_state.height;
		else
			v = 0.0f;
		if (corner & 2)
			x = screen.right;
		else
			x = screen.left;
		if (i > 1)
			y = screen.bottom;
		else
			y = screen.top;
		vertices[i].x = x;
		vertices[i].y = y;
		vertices[i].u = u;
		vertices[i].v = v;
		vertices[i].color = 0xffffffff;
	}

	interface_quad_set_material(g_movie_player_state.material);
	interface_quad_draw_corners(vertices);
	if (g_immediate_draw_interrupted)
	{
		immediate_draw_begin_world(1);
		g_immediate_draw_interrupted = 0;
	}
}
