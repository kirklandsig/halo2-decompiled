/* King of the Hill uses the same 32 vertices to draw the ring and test players for scoring.
   The polygon is the first part of the state at g_hill_game_state. */

#ifndef HILL_POLYGON_AND_SCORING_H
#define HILL_POLYGON_AND_SCORING_H

#include "real_math_types.h"

enum
{
	k_hill_minimum_markers = 4,
	k_hill_maximum_markers = 16,
	k_hill_maximum_segments = 8,
	k_hill_color_count = 4
};

#define k_hill_first_marker_type 11
#define k_hill_polygon_vertex_count 32

/* The parts of the hill state that the host marks as changed, to be sent to the clients. */
#define k_hill_index_update_flag 0x20
#define k_hill_occupants_update_flag 0x40

/* Pairs of scenario markers define a closed spline, a loop of joined curves. The enclosing circle and height range
   let the game reject distant players before it tests the edges of the polygon. */
struct s_hill_polygon
{
	/* Build the hill boundary from pairs of map markers.
	   Hill indices 0 through 7 select marker types 11 through 18. Drop an unpaired marker.
	   Fewer than four matches overwrite only the matching IDs and leave the old count and steps
	   in use. A valid old count still triggers a rebuild. NONE clears the count. */
	void hill_set(long hill_index);

	/* Each pair of marker indices supplies one segment, in scenario order. */
	long ids[k_hill_maximum_markers];
	/* The step counts divide the 32 vertices among the segments. */
	long steps[k_hill_maximum_segments];
	/* This counts markers. A valid hill uses an even number from 4 through 16. */
	long count;
	point2f vertices[k_hill_polygon_vertex_count];
	/* The center averages the outline markers in world coordinates. */
	point3f center;
	real radius; /* Horizontal distance to the farthest outline marker. */
	/* The inclusive range spans the outline and height markers, with 0.1 world units below
	   and 0.8 above. */
	real z_min;
	real z_max;
	real perimeter; /* Sum of the horizontal edge lengths in world units. */
};

/* The whole state of King of the Hill. After the polygon come the team timers, the hill index,
   the time until the next move, the occupant mask and the colors.
   hill_and_territories.cpp defines it with point3f colors and a signed mask.
   The update for clients uses the same signed mask and carries no colors.
   hill_game_engine.cpp reads the same state as s_hill_state_unsigned_view for unsigned player bits. */
struct s_hill_state;

extern s_hill_state *g_hill_game_state;

/* Set the four colors in the hill state to white when the map starts.
   The marker and ring get their colors separately from hill_color in hill_and_territories.cpp. */
void __fastcall hill_reset_colors();

/* Draw the hill's center marker on the HUD. Skip invalid outlines.
   local_user is the viewer's index in g_local_player_assignments->players_by_user or NONE.
   The marker fades in with horizontal distance, from invisible at one hill radius to the viewer's
   HUD opacity at two. A view without a unit skips the distance fade. */
void __fastcall hill_marker(long local_user, s_hill_polygon *hill);

/* Return true if the player's unit is inside the hill's scoring boundary.
   Return false without a player unit or a valid outline. Within the height range and strictly inside
   the radius, a horizontal segment of 100 world units must cross an odd number of edges. */
bool __fastcall hill_has_player_in_bounds(long player_index, s_hill_polygon *polygon);

/* Submit the transparent hill ring for drawing. The render queue sorts it by the depth of the hill center. */
void __fastcall hill_queue_ring(s_hill_polygon *hill);

/* Award points to hill occupants at whole seconds on each player's or team's timer during a round.
   With uncontested scoring, an empty or contested hill awards no points in team or individual games.
   Team timers pause, but each occupant's timer keeps running.
   A team awards all its occupants or just the one with the highest current hill timer.
   The higher player slot wins a tie. Only the last player selected for a point on each team
   restarts their timer at one tick, even if they stay in the hill. */
void __fastcall hill_update_scores();

#endif
