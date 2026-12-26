/* King of the Hill uses the same 32 vertices to draw the ring and test players for scoring.
   The polygon is the first part of the state at g_hill_game_state. */

#ifndef HILL_AND_TERRITORIES_H
#define HILL_AND_TERRITORIES_H

#include "real_math_types.h"

enum
{
	k_hill_maximum_markers = 16,
	k_hill_maximum_segments = 8
};

#define k_hill_polygon_vertex_count 32

/* Pairs of scenario markers define a closed spline. The enclosing circle and height range
   let the game reject distant players before it tests the edges of the polygon. */
struct s_hill_polygon
{
	/* Hill indices 0 through 7 select marker types 11 through 18. NONE clears the hill. */
	void hill_set(long index);

	/* Each pair of marker indices supplies one segment, in scenario order. */
	long ids[k_hill_maximum_markers];
	/* The step counts divide the 32 vertices among the segments. */
	long steps[k_hill_maximum_segments];
	/* This counts markers. A valid hill uses an even number from 4 through 16. */
	long count;
	point2f vertices[k_hill_polygon_vertex_count];
	real center_x;
	real center_y;
	real center_z;
	real radius;
	real z_min;
	real z_max;
	real perimeter;
};

struct s_hill_state;

void __fastcall hill_reset_colors();

/* The center marker fades in with horizontal distance, from invisible at one hill radius to fully visible
   at two. A view without a unit gets full opacity. */
void __fastcall hill_marker(long local_player, s_hill_polygon *hill);

/* After the height and radius checks, a horizontal segment extends 100 units from the player. */
bool __fastcall hill_has_player_in_bounds(long player_index, s_hill_polygon *polygon);

/* The render queue sorts the transparent ring by the depth of the hill center. */
void __fastcall hill_queue_ring(s_hill_polygon *hill);

/* Each team scores at whole seconds on its shared timer. Individuals use their own time inside. When bit 0
   is set, only a single team or a lone player can score. An empty or contested hill then leaves team
   timers untouched. */
void __fastcall hill_update_scores();

extern s_hill_state *g_hill_game_state;

#endif
