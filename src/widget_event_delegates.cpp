// @flags /O1 /Ob1 /arch:SSE /Gr
/* A widget keeps lists of delegates, which others hang there to learn that it was chosen or pressed. These
   functions call every delegate of a list. */

#include "base_definitions.h"
#include "screen_widgets.h"
#include "widget_event_delegates.h"

/* The two kinds of delegate that a widget keeps in its lists. */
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

// Passes the input event and the selected entry's index to each registered delegate.
// For a list, key points to a temporary copy of the selected record index.
// For a button, it points to the button's short index in the screen's first pane.
// @retail 0x24c7e4
void delegate_broadcast_widget_activation(void *list_pointer, s_widget_event **event, long *key)
{
	s_list_head *list = (s_list_head *)list_pointer;
	for (s_list_node *link = list->first; link; link = link->next)
	{
		static_cast<c_event_delegate *>(link)->call(event, key);
	}
}
