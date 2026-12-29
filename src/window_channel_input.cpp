// @flags /O1 /Oi /arch:SSE /Gr /GL-
/* Tests whether the focused widget of a window accepts input from a controller and whether it requires
   that controller to stay connected. The widget's user_flags decide both, with one bit per controller.
   k_any_controller_mask, which as a short is NONE, accepts everyone and requires no one. k_all_controllers_mask
   accepts and requires all four. Without a focused widget both tests return false.
   The dialog that asks for an unplugged controller waits for the required controllers and also for
   signed-in ones. */

#include "base_definitions.h"
#include "window_channels.h"

// Returns true if the focused widget accepts input from this controller.
// Both NONE and k_all_controllers_mask (0xff, in window_manager.h) accept all four controllers.
// @retail 0x235276
bool c_channel_window::channel_window_has_user(long controller_index)
{
	c_ui_widget *focused_widget = focus;
	bool result = false;
	if (focused_widget)
		result = ((1 << controller_index) & (short)focused_widget->user_flags) != 0;
	return result;
}

// Returns true if the focused widget requires this controller.
// NONE requires no controller. k_all_controllers_mask (0xff, in window_manager.h) requires all four.
// @retail 0x235294
bool c_channel_window::channel_window_is_controller_required(long controller_index)
{
	c_ui_widget *focused_widget = focus;
	bool result = false;
	if (focused_widget)
	{
		short user_mask = focused_widget->user_flags;
		if (user_mask != NONE && ((1 << controller_index) & user_mask))
			result = true;
		else
			result = false;
	}
	return result;
}
