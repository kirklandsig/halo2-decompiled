/* A widget keeps lists of delegates, which others hang there to learn that it was chosen or pressed. These
   functions call every delegate of a list. */

#ifndef WIDGET_EVENT_DELEGATES_H
#define WIDGET_EVENT_DELEGATES_H

struct s_list_head;
struct s_widget_event;

/* Calls each delegate in order with the same argument. A list passes the address of a temporary
   record index when focus changes. A list item passes the address of its event pointer on activation. */
void __fastcall delegate_broadcast_argument(s_list_head *list, long argument);

/* Passes the input event and selected list item or button key to each registered delegate. */
void __fastcall delegate_broadcast_widget_activation(void *list_pointer, s_widget_event **event, long *key);

#endif
