/* Each local player has an action prompt, a queue of four messages and a timed event line. */

#ifndef HUD_MESSAGE_DISPLAY_H
#define HUD_MESSAGE_DISPLAY_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_item_list;
struct s_widget_event;
struct s_hud_element;

/* A macro, since hud_draw_player_messages subtracts a condition from it. */
#define k_hud_message_count 4

enum
{
	k_hud_message_length = 0x3f,
	k_hud_prompt_length = 0xff
};

/* A counted message can stay visible after it stops accepting new pickups. */
struct s_hud_message
{
	long time;
	word text[k_hud_message_length];
	bool active;
	byte sequence;
	bool has_count;
	bool expired;
	short count;
};

/* What one local player reads: the queue of messages, the action prompt and the event line. Nothing sets
   prompt_override to anything but 0. */
struct s_hud_player
{
	s_hud_message messages[k_hud_message_count];
	word prompt_text[0x110];
	long prompt_override;
	bool is_prompt_visible;
	byte unknown445;
	short prompt_age_ticks;
	long prompt_key;
	byte unknown44c[2];
	bool prompt_visibility_changed;
	bool last_prompt_visibility;
	long event_set_time;
	word event_text[k_hud_message_length];
	bool is_event_active;
	byte event_sequence;
	byte unknown4d4[4];
	long event_start_time;
	long event_duration_ticks;
};

/* The tutorial, the timed message and the countdown belong to all local players. */
struct s_hud_state
{
	s_hud_player players[4];
	byte unknown1380[4];
	bool is_tutorial_highlighted;
	byte next_sequence;
	byte unknown1386[6];
	s_hud_element *tutorial_message;
	s_hud_element *timed_message;
	short message_remaining_ticks;
	byte unknown1396[2];
	long timer_start_time;
	short timer_ticks;
	byte unknown139e[6];
	short timer_corner;
	byte is_timer_paused;
	byte is_timer_enabled;
};
CHECK_SIZE(s_hud_state, 0x13a8);
CHECK_OFFSET(s_hud_state, next_sequence, 0x1385);

/* All local players share these flags. Scripts can change the tutorial and message flags independently. */
struct s_hud_flags
{
	bool draw_items;
	bool tutorials_enabled;
	bool draw_messages;
};

/* Calls each delegate in order with the same argument, such as a focused record or an input event. */
void __fastcall delegate_broadcast_argument(s_item_list *list, long argument);

/* Passes the input event and selected list item or button key to each registered delegate. */
void __fastcall delegate_broadcast_widget_activation(void *list_pointer, s_widget_event **event, long *key);

/* Selects a tutorial message by index when tutorials are enabled and the map has a message tag. */
void __fastcall hud_set_tutorial_message(short index);

/* Only an element in state 1 with a clear flag can start a timed message. The countdown includes both the
   display time and the fade. */
void __fastcall hud_start_timed_message(short index);

/* Starts the countdown that all local players share. */
void __fastcall hud_timer_start(short minutes, short seconds);

/* Pausing subtracts elapsed ticks from timer_ticks. Resuming adds them back to keep the original start
   time. Each call adjusts a positive count even if the pause flag is unchanged. */
void __fastcall hud_timer_set_paused(bool is_paused);

/* Enabling a prompt clears its old text. Any change in visibility stays recorded until a message is added
   to the queue. */
void __fastcall hud_prompt_set_visible(long player_index, bool is_visible);

/* A new key restarts the flash and plays a sound if the prompt was absent for over a quarter second. */
void __fastcall hud_prompt_set_text(long player_index, word const *text, long prompt_key, long sound_tag_index);

void __fastcall hud_prompt_set_from_string(long player_index, long string_handle, long prompt_key, long sound_tag_index);

/* Each pickup refreshes the message time. The accumulated total selects the singular or plural text. */
void __fastcall hud_message_add_count(long player_index, word const *text, word const *plural_text, long count);

/* Ends accumulation for active messages with the given singular or plural text without hiding them. */
void __fastcall hud_message_expire_count(long player_index, word const *text, word const *plural_text);

/* Passing no text to the slot search keeps ordinary messages separate even if their text matches. */
void __fastcall hud_message_queue_text(long player_index, word const *text);

void __fastcall hud_message_queue_string_id(long player_index, long string_handle);

/* Shows a line near the bottom of the view that fades over a number of ticks. */
void __fastcall hud_set_timed_event_text(long player_index, word const *text, long duration_ticks);

void __fastcall hud_messages_clear_all(void);

/* Each of the four slots that passes the HUD checks uses one tick of the shared timed message. */
void __fastcall hud_messages_update(long player_index);

void __fastcall hud_draw_player_messages(long local_player_index);

extern s_hud_state *g_hud_state;
extern s_hud_flags *g_hud_visibility_flags;

#endif
