// @flags /O1 /arch:SSE /Gr
/* The player sees this task screen while leaving the squad to return to the main menu.
   session_lobby_begin_leave asks to leave the party and match before opening the screen. */

#include "base_definitions.h"

class c_online_task_screen
{
public:
	void set_description(long string_handle);
};

void online_task_screen_finish(c_online_task_screen *screen);
long session_lobby_get_menu_state(void);

/* A menu state of zero means there is no session left to wait for. */
// @retail 0x2523bc
void __stdcall session_leave_task_screen_begin(c_online_task_screen *screen)
{
	long leave_state = session_lobby_get_menu_state();

	screen->set_description(0xd000443);
	if (!leave_state)
	{
		online_task_screen_finish(screen);
	}
}
