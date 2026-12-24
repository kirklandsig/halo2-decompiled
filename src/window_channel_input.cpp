// @flags /O1 /Oi /arch:SSE /Gr /GL-
/* Tests of which controllers the focused widget of a window channel takes input from. They have a file and
   flags of their own because the original passes their arguments in the standard way for methods. */

#include "base_definitions.h"
#include "window_channels.h"

// Checks whether the focused widget takes the user's input. A widget for all users has every bit set.
// @retail 0x235276
bool c_window_channel::window_channel_has_user(long user_index)
{
	c_ui_screen *screen = focus;
	bool result = false;
	if (screen)
		result = ((1 << user_index) & (short)screen->user_flags) != 0;
	return result;
}

// Checks whether the focused widget names this controller; a widget for all users does not count.
// @retail 0x235294
bool c_window_channel::window_channel_is_controller_required(long controller)
{
	c_ui_screen *screen = focus;
	bool result = false;
	if (screen)
	{
		short mask = screen->user_flags;
		if (mask != NONE && ((1 << controller) & mask))
			result = true;
		else
			result = false;
	}
	return result;
}
