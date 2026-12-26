/* The color of a team in a multiplayer game. */

#ifndef GAME_ENGINE_TEAM_COLOR_H
#define GAME_ENGINE_TEAM_COLOR_H

struct color3f;

/* Writes the team's color to *color. Reads team_index as a signed short.
   Uses pink if the multiplayer globals tag index is NONE or the resulting index falls outside
   the team color table. */
void __fastcall game_engine_get_team_color(long team_index, color3f *color);

#endif
