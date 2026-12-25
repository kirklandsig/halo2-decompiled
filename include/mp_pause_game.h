/* The multiplayer pause menu reads the session's team rules and the local player's
   message flag to decide which controls and indicators to show. */

#ifndef MP_PAUSE_GAME_H
#define MP_PAUSE_GAME_H

#include <stddef.h>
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
typedef char assert_mp_pause_session_view_size[(sizeof(s_mp_pause_session_view) == 0x4c) ? 1 : -1];

/* Bitmap 4 follows the message flag at offset 0x46d in each 0xc70-byte entry of g_player_slots.
   Opening the online menu clears the flag after it reads the player's messages. */
struct s_player_slot_pause_view
{
	byte unknown000[0x46d];
	bool bitmap_shown;
	byte unknown46e[0xc70 - 0x46e];
};
typedef char assert_player_slot_pause_view_size[(sizeof(s_player_slot_pause_view) == 0xc70) ? 1 : -1];
typedef char assert_player_slot_pause_view_bitmap_shown[(offsetof(s_player_slot_pause_view, bitmap_shown) == 0x46d) ? 1 : -1];

class c_ui_screen;
struct s_screen_parameters;

c_ui_screen *__stdcall mp_pause_game_open(s_screen_parameters *parameters);

#endif
