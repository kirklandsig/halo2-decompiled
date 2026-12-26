/* What the multiplayer game engines do unless they have a rule of their own (c_game_engine), the points
   for kills (c_kill_scoring_engine) and most rules of the ball game (c_ball_possession_engine), with
   the markers of its balls. */

#ifndef GAME_ENGINE_DEFAULTS_H
#define GAME_ENGINE_DEFAULTS_H

#include "base_definitions.h"

struct s_game_engine_data;
union point3f;

/* Tells whether a ball that nobody carries is more than half a world unit away from its home marker. */
bool __fastcall ball_is_away_from_home(long ball_index);

/* A callback that does nothing. */
void __stdcall callback_ignore_argument(dword unused);

extern s_game_engine_data *g_oddball_game_state;
extern point3f g_game_engine_invalid_death_position;

#endif
