// @flags /O1 /Ob1 /arch:SSE /Gr
/* Calls every delegate in one of a widget's lists. A delegate is an object that calls a method of its owner.
   Screens and lists add one with delegate_register to learn that a row was chosen, that a button was pressed
   or which row of a list has the focus. */

#include "base_definitions.h"
#include "screen_widgets.h"
#include "widget_event_delegates.h"

/* These classes only describe the two forms of the call, with one argument or with two. No delegate is declared
   with them. The real ones are c_screen_delegate, which takes one argument, and the classes derived from
   c_list_item_delegate, which take two. Both are in screen_widgets.h and name the function invoke. */
class c_argument_handler
{
public:
	virtual void call(long argument) = 0;
};

class c_argument_delegate : public c_argument_handler, public s_list_node
{
};

class c_event_handler
{
public:
	virtual void call(s_widget_event **event, long *key) = 0;
};

class c_event_delegate : public c_event_handler, public s_list_node
{
};

// Calls each delegate in order with the same argument. A list passes the address of a temporary
// record index when focus changes. A list item passes the address of its event pointer on activation.
// @retail 0x24c7c1
void delegate_broadcast_argument(s_list_head *list, long argument)
{
	for (s_list_node *link = list->first; link; link = link->next)
	{
		static_cast<c_argument_delegate *>(link)->call(argument);
	}
}

// Passes the input event and the selected entry's index to each delegate in order.
// For a list, key points to a temporary copy of the selected record index.
// For a button, it points to the button's short index in the screen's first pane.
// @retail 0x24c7e4
void delegate_broadcast_widget_activation(s_list_head *list, s_widget_event **event, long *key)
{
	for (s_list_node *link = list->first; link; link = link->next)
	{
		static_cast<c_event_delegate *>(link)->call(event, key);
	}
}
