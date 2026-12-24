// @flags /O2 /Ob1 /arch:SSE /Gr
/* BINK_FRAME_DISPLAY.CPP: the Bink playback functions with float arithmetic
(movie_player.cpp holds the rest). Retail builds them with SSE: the
remaining ticks convert and scale through cvtsi2ss/mulss, and the sound
callback selects its volume through a movss stack slot. */

#include "base_definitions.h"
#include "globals.h"
#include "movie_player.h"
#include "slot_handler.h"

static __forceinline long real_to_long(real value);

/* per-track sound settings for the Bink sound callback */
struct s_bink_sound_track
{
	dword unknown00;
	real volume;
	byte unknown08[0x18];
};

/* retail keeps no array of its own here: the callback reads track * 0x20 + 0x4e9304 (verified at 0x156b4a), inside
   the 64 render entries of 0x20 bytes at g_effect_beam_queue (g_effect_beam_queue, src/effect_beam_render.cpp,
   whose count effect_beam_queue_draw bounds at 64), so the tracks are those entries seen from their +0x18 */
struct s_effect_beam_render_entry;
extern s_effect_beam_render_entry g_effect_beam_queue[64];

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

/* the Bink sound callback: a track's volume */
// @retail 0x156b30
real __stdcall effect_beam_on_shader_input(long track, long type)
{
	real result = 0.0f;

	if (type == 0x3000577)
		result = ((s_bink_sound_track *)((byte *)g_effect_beam_queue + 0x18))[track].volume;
	return result;
}

/* the screen rectangles (shader_pass_parameters.cpp) */
struct short_rect
{
	short v0, v1, v2, v3;
};

struct short_rect_pair
{
	short_rect a, b;
};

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

/* draws the movie frame: centered in the screen rectangle at the movie's
   size, or over the whole of it */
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
