// @flags /O1 /Gr
// Finds the controller that a widget of the user interface belongs to.

#include "base_definitions.h"
#include "screen_widgets.h"

enum
{
	_controller_first = 0,
	_controller_second = 1,
	_controller_third = 2,
	_controller_fourth = 3
};

// Returns the lowest controller index whose bit is set in user_flags, or NONE if all four bits are clear.
// Keep the inline declaration.
// @retail 0x1a2c81
inline long c_ui_widget::get_controller_index()
{
	word flags = user_flags;

	if (flags & (1 << _controller_first))
	{
		return _controller_first;
	}
	if (flags & (1 << _controller_second))
	{
		return _controller_second;
	}
	if (flags & (1 << _controller_third))
	{
		return _controller_third;
	}
	return (flags & (1 << _controller_fourth)) ? _controller_fourth : NONE;
}
