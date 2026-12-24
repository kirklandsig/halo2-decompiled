// @flags /O1 /Oi /arch:SSE /Gr /GL-
/* WINDOW_CHANNEL_INPUT.CPP: the window channel's input tests, built without
   link-time code generation: retail keeps their thiscall convention (this in
   ecx, the index on the stack) where LTCG would move this into a register */

#include "base_definitions.h"
#include "window_channels.h"

// Checks whether the focused widget accepts the specified user or all users.
// @retail 0x235276
bool c_window_channel::window_channel_has_user(long user_index)
{
	c_ui_screen *screen = focus;
	bool result = false;
	if (screen)
		result = ((1 << user_index) & (short)screen->user_flags) != 0;
	return result;
}

// Checks whether the focused widget explicitly includes the controller, ignoring the all-users mask.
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
