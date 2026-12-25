// @flags /O1 /arch:SSE /Gr
/* This task screen appears when the whole local machine leaves the squad.
   session_lobby_begin_leave asks to leave the party and match before opening the screen. */

#include "base_definitions.h"
#include "session_leave_task.h"
#include "session_lobby.h"

class c_online_task_screen
{
public:
	void set_description(long string_handle);
};

void online_task_screen_finish(c_online_task_screen *screen);

/* The task finishes immediately if networking is off or the session manager is in state zero. */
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
