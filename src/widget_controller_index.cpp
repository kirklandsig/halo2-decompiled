// @flags /O1 /Gr
// Finds the controller that a widget of the user interface belongs to.

#include "base_definitions.h"
#include "screen_widgets.h"
#include "record_pool.h"

// Gets the lowest of the four controllers that the widget's user_flags name, one bit each, or NONE. Declared
// inline to match the original's code.
// @retail 0x1a2c81
inline long c_ui_widget::get_controller_index()
{
	word flags = user_flags;

	if (flags & 1)
	{
		return 0;
	}
	if (flags & 2)
	{
		return 1;
	}
	if (flags & 4)
	{
		return 2;
	}
	return (flags & 8) ? 3 : NONE;
}
