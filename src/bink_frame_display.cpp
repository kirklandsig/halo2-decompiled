// @flags /O2 /Ob1 /arch:SSE /Gr
/* Movie playback: the time left in the movie and the drawing of its current frame (movie_player.cpp holds the
   rest). Also the shader input that gives the progress of an effect beam. */

#include "base_definitions.h"
#include "globals.h"
#include "movie_player.h"
#include "slot_handler.h"

static __forceinline long real_to_long(real value);

/* The end of one entry of g_effect_beam_queue and the start of the next, seen from the entry's offset
   0x18: volume is the progress value of the beam. */
struct s_bink_sound_track
{
	dword unknown00;
	real volume;
	byte unknown08[0x18];
};

/* effect_beam_render.cpp stores up to 64 beams for the current view. */
struct s_effect_beam_render_entry;
extern s_effect_beam_render_entry g_effect_beam_queue[64];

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
real __stdcall effect_beam_on_shader_input(long track, long type)
{
	real result = 0.0f;

	if (type == 0x3000577)
		result = ((s_bink_sound_track *)((byte *)g_effect_beam_queue + 0x18))[track].volume;
	return result;
}

/* The coordinates are top, left, bottom and right, in that order. */
struct short_rect
{
	short v0, v1, v2, v3;
};

struct short_rect_pair
{
	short_rect a, b;
};

/* The flag records device readiness. The first rectangle covers the full screen. */
struct s_display_setup
{
    byte flag;
    short_rect_pair screen_rectangles;
};
extern s_display_setup g_render_display_setup;
extern byte g_immediate_draw_interrupted;

struct s_bink_vertex
{
	real x;
	real y;
	real u;
	real v;
	dword color;
};

void __stdcall interface_quad_set_material(void *material);
void __stdcall interface_quad_draw_corners(void *vertices);
void __stdcall immediate_draw_begin_world(long a);

/* Draws the current frame of the movie, centered on the screen at the movie's own size, or stretched over
   the whole screen if bit 4 of the player's flags is set. */
// @retail 0x156960
void bink_render_movie_quad(void)
{
	short_rect screen = g_render_display_setup.screen_rectangles.a;
	s_bink_vertex vertices[4];

	if (!(g_movie_player_state.flags & 0x10))
	{
		short screen_width = screen.v3 - screen.v1;
		short screen_height = screen.v2 - screen.v0;

		screen.v1 = (screen_width - g_movie_player_state.width) / 2;
		screen.v3 = (screen_width + g_movie_player_state.width) / 2;
		screen.v0 = (screen_height - g_movie_player_state.height) / 2;
		screen.v2 = (screen_height + g_movie_player_state.height) / 2;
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
			x = screen.v3;
		else
			x = screen.v1;
		if (i > 1)
			y = screen.v2;
		else
			y = screen.v0;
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
