/* The screen that shows the progress of a task, such as saving a game. */

#ifndef PROGRESS_SCREEN_H
#define PROGRESS_SCREEN_H

#include "layout_checks.h"
#include "screen_widgets.h"

/* Reports on the task: returns 1 when it is done, and may set the text to show and the fraction done. */
typedef long (__stdcall *progress_screen_poll)(void *context, long *description, real *fraction, long *error);
typedef void (__stdcall *progress_screen_cleanup)(void *context);

/* Asks poll in each frame how far the task is, and closes when it is done. cleanup runs at the end of the task, or when
   the screen goes away before that. */
class c_progress_screen : public c_ui_screen
{
public:
	c_progress_screen(long channel, long window_slot, word user_flags);
	virtual ~c_progress_screen();
	virtual void update_tree();
	virtual bool handle_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	void configure(long string_handle, progress_screen_poll poll, progress_screen_cleanup cleanup, void *context);

	void *context;
	real fraction;
	bool finished;
	progress_screen_poll poll;
	progress_screen_cleanup cleanup;
	long string_handle;
	long description;
};
CHECK_SIZE(c_progress_screen, 0x62c);

c_ui_screen *__stdcall progress_screen_load(s_screen_parameters *parameters);

#endif
