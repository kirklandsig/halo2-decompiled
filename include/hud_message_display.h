/* Each local player has an action prompt, a queue of four messages and a timed event line. */

#ifndef HUD_MESSAGE_DISPLAY_H
#define HUD_MESSAGE_DISPLAY_H

#include "base_definitions.h"

struct s_item_list;
struct s_event;
struct s_hud_state;
struct s_view_globals;

/* Calls each delegate in order with the same argument, such as a focused record or an input event. */
void __fastcall delegate_broadcast_argument(s_item_list *list, long a);

/* Passes the input event and selected list item or button key to each registered delegate. */
void __fastcall delegate_broadcast_widget_activation(void *list_pointer, s_event **event, long *key);

/* Selects a tutorial message by index when tutorials are enabled and the map has a message tag. */
void __fastcall hud_set_tutorial_message(short index);

/* Only an element in state 1 with a clear flag can start a timed message. The countdown includes both the
   display time and the fade. */
void __fastcall hud_start_timed_message(short index);

/* The script supplies minutes in a and seconds in b. The corner setting ranges from 0 through 4. */
void __fastcall hud_timer_start(short a, short b);

/* Pausing subtracts elapsed ticks from timer_ticks. Resuming adds them back to keep the original start
   time. Each call adjusts a positive count even if the pause flag is unchanged. */
void __fastcall hud_timer_set_paused(bool flag);

/* Enabling a prompt clears its old text. Any change in visibility stays recorded until a message is added
   to the queue. */
void __fastcall hud_prompt_set_visible(long index, bool flag);

/* The sound argument identifies the prompt. A new key restarts its quarter-second flash. The sound in
   tag_index plays only after more than a quarter second with no prompt key. */
void __fastcall hud_prompt_set_text(long player_index, word const *text, long sound, long tag_index);

void __fastcall hud_prompt_set_from_string(long player_index, long string_handle, long sound, long tag_index);

/* Each pickup refreshes the message time. The accumulated total selects the singular or plural text. */
void __fastcall hud_message_add_count(long player_index, word const *text, word const *plural_text, long count);

/* Ends accumulation for active messages with the given singular or plural text without hiding them. */
void __fastcall hud_message_expire_count(long player_index, word const *text, word const *plural_text);

/* Passing no text to the slot search keeps ordinary messages separate even if their text matches. */
void __fastcall hud_message_queue_text(long player_index, word const *text);

void __fastcall hud_message_queue_string_id(long player_index, long string_handle);
void __fastcall hud_set_timed_event_text(long player_index, word const *text, long value);
void __fastcall hud_messages_clear_all(void);

/* Each of the four slots that passes the HUD checks uses one tick of the shared timed message. */
void __fastcall hud_messages_update(long player_index);

void __fastcall hud_draw_player_messages(long local_player_index);

extern s_hud_state *g_hud_state;
extern s_view_globals *g_hud_visibility_flags;

#endif
