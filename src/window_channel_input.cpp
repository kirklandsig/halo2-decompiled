// @flags /O1 /Oi /arch:SSE /Gr /GL-
/* The focused widget's user mask determines whose input it accepts and which controllers
   it requires. A mask of NONE accepts everyone and requires no one. The reconnect dialog
   also waits for signed-in controllers. */

#include "base_definitions.h"
#include "window_channels.h"

// Returns true if the focused widget accepts input from this controller.
// Both NONE and the window manager's 0xff mask accept all four controllers.
// @retail 0x235276
bool c_window_channel::window_channel_has_user(long controller_index)
{
	c_ui_widget *focused_widget = focus;
	bool result = false;
	if (focused_widget)
		result = ((1 << controller_index) & (short)focused_widget->user_flags) != 0;
	return result;
}

// Returns true if the focused widget requires this controller.
// NONE requires no controller. The window manager's 0xff mask requires all four.
// @retail 0x235294
bool c_window_channel::window_channel_is_controller_required(long controller)
{
	c_ui_widget *focused_widget = focus;
	bool result = false;
	if (focused_widget)
	{
		short user_mask = focused_widget->user_flags;
		if (user_mask != NONE && ((1 << controller) & user_mask))
			result = true;
		else
			result = false;
	}
	return result;
}
