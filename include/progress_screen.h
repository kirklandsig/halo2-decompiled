/* The screen that shows the progress of a task, such as saving a game. */

#ifndef PROGRESS_SCREEN_H
#define PROGRESS_SCREEN_H

#include "layout_checks.h"
#include "screen_widgets.h"

/* Returns 1 when done. May supply a description string ID and the fraction complete.
   The screen ignores the error code. */
typedef long (__stdcall *progress_screen_poll)(void *context, long *description, real *fraction, long *error);
typedef void (__stdcall *progress_screen_cleanup)(void *context);

/* Polls once per update until the task finishes. Runs the optional cleanup once, on completion
   or when the screen is destroyed early. */
class c_progress_screen : public c_ui_screen
{
public:
	c_progress_screen(long channel, long window_slot, word user_flags);
	virtual ~c_progress_screen();
	/* Polls the task and updates the description and progress bar. When the task finishes,
	   runs the optional cleanup and starts closing the screen. The final report stays visible
	   during the closing animation. */
	virtual void update_tree();
	/* Returns true for button presses so the player cannot dismiss the screen. Returns false
	   for other events. */
	virtual bool handle_event(s_widget_event *event);
	/* Builds the screen's one pane. The parameters go unused. */
	virtual void load(void *parameters);
	/* Returns progress_screen_load, which opens the screen. */
	virtual screen_load_proc get_load_proc();

	/* Stores the title and installs the poll and optional cleanup callbacks.
	   Both callbacks receive the same context. */
	void configure(long string_handle, progress_screen_poll poll, progress_screen_cleanup cleanup, void *context);

	void *context;
	real fraction;  /* 0 is empty, 1 or more is full. A negative value hides the bar. */
	bool finished;
	progress_screen_poll poll;
	progress_screen_cleanup cleanup;
	long string_handle;  /* The caller's title. configure stores it, but update_tree never displays it. */
	long description;  /* Screen string ID, initially zero. A poll may leave the previous value in place. */
};
CHECK_SIZE(c_progress_screen, 0x62c);

/* Opens the progress screen for a task as a dialog and gives it the title and the callbacks.
   Both callbacks receive context. The cleanup is optional. user_flags selects controllers by bit.
   The screen stores the title in string_handle but never displays it. */
void __stdcall progress_screen_show(long window_slot, long user_flags, long string_handle,
	progress_screen_poll poll, progress_screen_cleanup cleanup, void *context);

/* Queues the screen in the requested window and returns it for the caller to configure. */
c_ui_screen *__stdcall progress_screen_load(s_screen_parameters *parameters);

#endif
