/* The Xbox Live wait screen shows the current task and lets the player cancel when the caller allows it.
   online_task_screen_open (window_manager.h) opens it. Its code is in friends_and_clan_lists.cpp. */

#ifndef ONLINE_TASK_SCREEN_H
#define ONLINE_TASK_SCREEN_H

#include "screen_widgets.h"

class c_online_task_screen;
typedef void (__stdcall *online_task_screen_callback)(c_online_task_screen *screen);

/* The window manager gives this screen a task to close and callbacks to poll or cancel it.
   A poll callback ends the wait with online_task_screen_finish (friends_and_clan_lists.h), which closes
   the task and clears poll_task. */
class c_online_task_screen : public c_ui_screen
{
public:
	c_online_task_screen(long channel, long window_slot, word user_flags);
	/* Releases the task. If still connected with a change of users pending, the controller's player slot treats
	   a pending sign-in as failed and a pending sign-out as complete. */
	virtual ~c_online_task_screen();

	/* Calls poll_task on every update after refreshing the task text. Closes when poll_task is NULL. */
	virtual void update_tree();

	/* Handles B and Back only when cancelled is set. Calls it and ends the wait. */
	virtual bool handle_event(s_widget_event *event);

	/* Builds the screen from its layout. Ignores parameters. */
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	/* Sets the title or description label. The first pair takes a handle from the screen's string list.
	   The second looks up the handle in a value block, a list of string handles in the screen definition. */
	void set_title(long string_handle);
	void set_description(long string_handle);
	void set_title_from_block(long block_index, long string_index);
	void set_description_from_block(long block_index, long string_index);

	online_task_screen_callback poll_task;
	online_task_screen_callback cancelled;
	byte callback_argument[sizeof(long)]; /* The caller can pass a profile or message pointer. */
	long task_index; /* NONE when no task is attached. */
	/* The error dialog uses the result saved when the screen releases the task. */
	HRESULT result;
};

#endif
