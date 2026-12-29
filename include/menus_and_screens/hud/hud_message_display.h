/* The messages on a player's HUD. Each local player has a prompt, four message slots and a timed event line. All
   players share the tutorial, timed map message and countdown. */

#ifndef HUD_MESSAGE_DISPLAY_H
#define HUD_MESSAGE_DISPLAY_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "hud_status.h"

/* Split screen keeps the whole queue but shows at most three messages, or two when the prompt,
   tutorial or timed message occupies the top of the display.
   A macro, since hud_draw_player_messages subtracts a condition from it. */
#define k_hud_message_count 4

enum
{
	k_hud_message_length = 0x3f,
	k_hud_prompt_length = 0xff,
	k_hud_prompt_capacity = 0x110
};

struct s_hud_element;

/* One entry in the local player's queue. Pickup totals can stay visible after counting stops. */
struct s_hud_message
{
	long time; /* Last update in game ticks. While the geometry wait flag is set, each draw that reaches
	              this message advances it by one tick. */
	word text[k_hud_message_length];
	bool active;
	byte sequence; /* Breaks ties between messages from the same tick. */
	bool has_count;
	bool expired; /* Stop adding pickups to this entry. */
	short count;
};

/* The HUD keeps one queue, action prompt and event line per local player slot. */
struct s_hud_player
{
	s_hud_message messages[k_hud_message_count];

	word prompt_text[k_hud_prompt_capacity]; /* The copy limit k_hud_prompt_length includes the terminator. */
	long prompt_override; /* A nonzero value suppresses prompt text. The setters clear it. */
	bool is_prompt_visible;
	byte unknown445;
	short prompt_age_ticks;
	long prompt_key; /* Identifies the action and often the object. NONE allows a new sound. */
	byte unknown44c[2];
	bool prompt_visibility_changed; /* The visibility setter reads this to preserve earlier changes. */
	bool last_prompt_visibility; /* The visibility setter writes this. Nothing reads it. */

	long event_set_time; /* Game tick when the line was set. Nothing reads it. Drawing uses event_start_time. */
	word event_text[k_hud_message_length];
	bool was_event_set; /* Stays set. Drawing tests the start time and duration instead. */
	byte event_sequence; /* Numbered with the messages, but nothing reads it. */
	byte unknown4d4[4];
	long event_start_time; /* First game tick of the fade. */
	long event_duration_ticks;
};

/* The tutorial, the timed message and the countdown belong to all local players.
   Scripts can ask for the time left on the countdown. Nothing draws it.
   The script evaluators group the countdown fields in s_hud_timer_view and read the flags as bools. */
struct s_hud_state
{
	s_hud_player players[k_hud_user_count];

	long highlight_start_time; /* Game tick when a script enabled or restarted the highlight. */
	bool is_tutorial_highlighted;
	byte next_sequence; /* hud_tick_all_players resets this before updating the local slots. */
	byte unknown1386[6];
	s_hud_element *tutorial_message;
	s_hud_element *timed_message;
	short message_remaining_ticks;
	byte unknown1396[2];

	long timer_start_time; /* Game tick when the countdown began. */
	short timer_ticks; /* Duration, or ticks left while paused. If this is NONE and the timer is enabled, scripts get NONE. */
	short secondary_ticks; /* A separate time set by script in game ticks. */
	short offset_x;
	short offset_y;
	short timer_corner; /* The script offsets the timer from here: 0 top left, 1 top right, 2 bottom left, 3 bottom right, 4 center. */
	byte is_timer_paused;
	byte is_timer_enabled;
};
CHECK_SIZE(s_hud_state, 0x13a8);
CHECK_OFFSET(s_hud_state, highlight_start_time, 0x1380);
CHECK_OFFSET(s_hud_state, next_sequence, 0x1385);
CHECK_OFFSET(s_hud_state, timer_start_time, 0x1398);
CHECK_OFFSET(s_hud_state, secondary_ticks, 0x139e);
CHECK_OFFSET(s_hud_state, offset_x, 0x13a0);
CHECK_OFFSET(s_hud_state, offset_y, 0x13a2);

/* All local players share these flags. draw_prompt_and_markers lets the action prompt update and draws the teammate
   markers and the scripted waypoints. draw_messages lets the messages update and draws them with the prompt.
   Scripts can change the tutorial and message flags independently. */
struct s_hud_flags
{
	bool draw_prompt_and_markers;
	bool tutorials_enabled;
	bool draw_messages;
};

extern s_hud_state *g_hud_state;
extern s_hud_flags *g_hud_visibility_flags;

/* Selects a tutorial message by index when tutorials are enabled and the map has a message tag. */
void __fastcall hud_set_tutorial_message(short message_index);

/* Starts the timed message that all local players share. message_index names an entry in the map's message tag.
   The entry must have type 1 and the first byte of its flag pair must be zero.
   message_remaining_ticks starts at the display time plus the fade. */
void __fastcall hud_start_timed_message(short message_index);

/* Starts the shared countdown from the current tick for the given minutes and seconds, enabling and unpausing it.
   Clamps the corner to the range 0 through 4. */
void __fastcall hud_timer_start(short minutes, short seconds);

/* Pauses or resumes the countdown. Pausing subtracts elapsed ticks from timer_ticks. Resuming adds them back to keep
   the original start time. Each call adjusts a positive count even if the pause flag is unchanged. */
void __fastcall hud_timer_set_paused(bool is_paused);

/* Shows or hides a local player's action prompt. Enabling it clears its old text. Hiding it leaves the key and its age
   intact. Visibility changes made here stay recorded until a message is added to the queue or gains a count. */
void __fastcall hud_prompt_set_visible(long local_player_index, bool is_visible);

/* Sets the text of a local player's action prompt and shows it. Changing the key restarts the flash. The sound plays
   only when the old key was NONE for over a quarter second and the sound tag is present. */
void __fastcall hud_prompt_set_text(long local_player_index, word const *text, long prompt_key, long sound_tag_index);

/* Look up the localized text and set the prompt even if the text is empty. */
void __fastcall hud_prompt_set_from_string(
	long local_player_index, long string_handle, long prompt_key, long sound_tag_index);

/* Adds to the count in a message about a pickup or a game event, or queues a new one. Takes the first free slot or
   matching unexpired count, otherwise the slot of the oldest entry. Refreshes its time and uses the plural text for
   totals above one. Ignores NONE players. */
void __fastcall hud_message_add_count(long local_player_index, word const *text, word const *plural_text, long count);

/* Ends accumulation for active messages with the given singular or plural text without hiding them. */
void __fastcall hud_message_expire_count(long local_player_index, word const *text, word const *plural_text);

/* Queue nonempty text separately even when it matches another message. Replace the oldest entry
   when full. Ignore NONE players. */
void __fastcall hud_message_queue_text(long local_player_index, word const *text);

/* Queue the localized message if it has text. */
void __fastcall hud_message_queue_string_id(long local_player_index, long string_handle);

/* Shows a line near the bottom of the view that fades over a number of ticks. */
void __fastcall hud_set_timed_event_text(long local_player_index, word const *text, long duration_ticks);

/* Deactivate queued messages for all local players. Prompts, events and the shared timer survive. */
void __fastcall hud_messages_clear_all(void);

/* Advances a local player's messages by a tick: ages the prompt and retires faded messages, unless a cutscene plays or
   the HUD cannot draw. Each eligible local slot uses one tick of the shared timed message, even without a player. */
void __fastcall hud_messages_update(long local_player_index);

/* Draw the prompt, sort the queue in place and draw newest messages first, then the event and
   game status lines. Skip cutscenes and views without an eligible HUD. Timed and tutorial messages
   reserve space above the queue, but only the prompt supplies text there. */
void __fastcall hud_draw_player_messages(long local_player_index);

#endif
