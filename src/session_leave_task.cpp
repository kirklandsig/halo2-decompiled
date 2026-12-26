// @flags /O1 /arch:SSE /Gr
// The wait screen covers the return to the main menu while this machine leaves the squad.

#include "session_leave_task.h"
#include "session_lobby.h"
#include "friends_and_clan_lists.h"
#include "online_task_screen.h"

#define k_leaving_squad_text 0xd000443

// The screen calls this each update until networking stops or the session manager finishes leaving.
// @retail 0x2523bc
void __stdcall session_leave_task_screen_begin(c_online_task_screen *screen)
{
	long menu_state = session_lobby_get_menu_state();

	screen->set_description(k_leaving_squad_text);
	if (menu_state == _session_menu_none)
		online_task_screen_finish(screen);
}
