/* Oddball home positions, the marker for an unknown death position and a shared empty callback. */

#ifndef GAME_ENGINE_DEFAULTS_H
#define GAME_ENGINE_DEFAULTS_H

#include "base_definitions.h"

struct s_game_engine_data;
union point3f;

/* Ball markers, time away from home and possession scoring. */
extern s_game_engine_data *g_oddball_game_state;

/* A teammate has no death marker at this position. */
extern point3f g_game_engine_invalid_death_position;

/* ball_index is an Oddball objective slot (0 to 2). Returns true only for an uncarried ball
   more than half a world unit from its known home marker. */
bool __fastcall ball_is_away_from_home(long ball_index);

/* A callback that does nothing. */
void __stdcall callback_ignore_argument(dword unused);

#endif
