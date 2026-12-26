/* Oddball home positions, the marker for an unknown death position and a shared empty callback. */

#ifndef GAME_ENGINE_DEFAULTS_H
#define GAME_ENGINE_DEFAULTS_H

#include "base_definitions.h"
#include "layout_checks.h"

union point3f;

enum
{
	k_maximum_balls = 3,
	_weapon_objective_ball = 2
};

// Each ball has its own home marker, scoring streak and return timer.
struct s_oddball_state
{
	byte unknown00[0xc];
	long home_marker_indices[k_maximum_balls]; /* the home markers, or NONE */
	// Pickup starts a one-second timer. Dropping the ball sets it to NONE.
	char next_point_ticks[k_maximum_balls];
	// Counts intervals even without a point. Resets when an update finds no player carrier.
	char possession_intervals[k_maximum_balls];
	// Only a loose ball away from home advances this timer.
	short ticks_away[k_maximum_balls];
};
CHECK_OFFSET(s_oddball_state, home_marker_indices, 0xc);
CHECK_OFFSET(s_oddball_state, next_point_ticks, 0x18);
CHECK_SIZE(s_oddball_state, 0x24);

/* Ball markers, time away from home and possession scoring. */
extern s_oddball_state *g_oddball_game_state;

/* A teammate has no death marker at this position. */
extern point3f g_game_engine_invalid_death_position;

/* ball_index is an Oddball objective slot (0 to 2). Returns true only for an uncarried ball
   more than half a world unit from its known home marker. */
bool __fastcall ball_is_away_from_home(long ball_index);

/* A callback that does nothing. */
void __stdcall callback_ignore_argument(dword unused);

#endif
