/* The multiplayer pause menu, and the rules of the session that decide which rows it has. */

#ifndef MP_PAUSE_GAME_H
#define MP_PAUSE_GAME_H

#include "layout_checks.h"
#include "base_definitions.h"

/* In custom games, Change Teams requires bit 6 and either bit 0 or bit 5
   in the session settings at offset 0x48. */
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

c_ui_screen *__stdcall mp_pause_game_open(s_screen_parameters *parameters);

#endif
