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

// Gets the lowest of the four controllers that the widget's user_flags name, one bit each, or NONE. Declared
// inline to match the original's code.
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
