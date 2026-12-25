/* The wait screen that is shown while an online task runs. It takes its title and description from the task's
   type; the code that opens it says what happens when the task ends or the player backs out. */
#ifndef ONLINE_TASK_SCREEN_H
#define ONLINE_TASK_SCREEN_H
#include "screen_widgets.h"

class c_online_task_screen;
typedef void (__stdcall *online_task_screen_callback)(c_online_task_screen *screen);

/* the wait screen (0x624 bytes, screen id 0xb6) */
class c_online_task_screen : public c_ui_screen
{
public:
	c_online_task_screen(long channel, long window_slot, word user_flags);
	virtual ~c_online_task_screen();
	virtual void update_tree();
	virtual bool handle_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	void set_title(long string_handle);
	void set_description(long string_handle);
	void set_title_from_block(long block_index, long index);
	void set_description_from_block(long block_index, long index);

	/* Each update calls this callback. An update that finds it cleared starts closing the screen. */
	online_task_screen_callback finished;
	/* B and Back cancel the wait only when this callback is set. */
	online_task_screen_callback cancelled;
	byte callback_argument[4];
	long task_index;
	/* The error dialog uses the result saved when the screen releases the task. */
	HRESULT result;
};

#endif
