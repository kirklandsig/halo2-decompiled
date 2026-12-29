/* Calls every delegate in one of a widget's lists. A delegate is an object that calls a method of its owner.
   Screens and lists add one with delegate_register (screen_widgets.h) to learn that a row was chosen, that a
   button was pressed or which row of a list has the focus. */

#ifndef WIDGET_EVENT_DELEGATES_H
#define WIDGET_EVENT_DELEGATES_H

struct s_list_head;
struct s_widget_event;

/* Calls each delegate in order with the same argument. A list passes the address of a temporary
   record index when focus changes. A list item passes the address of its event pointer on activation. */
void __fastcall delegate_broadcast_argument(s_list_head *list, long argument);

/* Passes the input event and the selected entry's index to each delegate in order.
   For a list, key points to a temporary copy of the selected record index.
   For a button, it points to the button's short index in the screen's first pane. */
void __fastcall delegate_broadcast_widget_activation(s_list_head *list, s_widget_event **event, long *key);

#endif
