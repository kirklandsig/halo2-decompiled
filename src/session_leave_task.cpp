// @flags /O1 /arch:SSE /Gr
/* SESSION_LEAVE_TASK.CPP: the online task screen's procedure for leaving the
   network sessions (opened by session_lobby_begin_leave on the way back to the main
   menu) */

#include "base_definitions.h"

/* the online task screen (declared in full by friends_and_clan_lists.cpp; only the
   method called here) */
class c_online_task_screen
{
public:
	void set_description(long string_handle);
};

void online_task_screen_finish(c_online_task_screen *screen);
long session_lobby_get_menu_state(void);

/* starts the task screen of leaving the squad: shows its description, and
   finishes at once when there was nothing to leave */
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
