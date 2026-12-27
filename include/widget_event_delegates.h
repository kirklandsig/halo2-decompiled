/* A widget keeps lists of delegates, which others hang there to learn that it was chosen or pressed. These
   functions call every delegate of a list. */

#ifndef WIDGET_EVENT_DELEGATES_H
#define WIDGET_EVENT_DELEGATES_H

struct s_list_head;
struct s_widget_event;

/* Calls each delegate in order with the same argument. A list passes the address of a temporary
   record index when focus changes. A list item passes the address of its event pointer on activation. */
void __fastcall delegate_broadcast_argument(s_list_head *list, long argument);

/* Passes the input event and the selected entry's index to each registered delegate.
   For a list, key points to a temporary copy of the selected record index.
   For a button, it points to the button's short index in the screen's first pane. */
void __fastcall delegate_broadcast_widget_activation(void *list_pointer, s_widget_event **event, long *key);

#endif
