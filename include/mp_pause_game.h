/* The multiplayer pause menu, and the rules of the session that decide which rows it has. */

#ifndef MP_PAUSE_GAME_H
#define MP_PAUSE_GAME_H

#include "layout_checks.h"
#include "base_definitions.h"

/* The pause menu reads the session's game variant. Change Teams requires a custom game that allows
   switching. It must also enable teams or allow players to play without a team. */
struct s_mp_pause_session_view
{
	byte unknown00[0x48];
	dword teams_enabled : 1;
	dword flags1 : 4;
	dword allows_no_team : 1;
	dword allows_team_switching : 1;
};
CHECK_SIZE(s_mp_pause_session_view, 0x4c);

class c_ui_screen;
struct s_screen_parameters;

/* Create the screen for the requested users, queue it in their window and return it. */
c_ui_screen *__stdcall mp_pause_game_open(s_screen_parameters *parameters);

#endif
