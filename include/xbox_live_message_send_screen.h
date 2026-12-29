/* The Xbox Live message screen, also called the composer, lets players send requests, invitations and
   plain messages.
   The list offers text editing and voice recording when the player has voice permission. */

#ifndef XBOX_LIVE_MESSAGE_SEND_SCREEN_H
#define XBOX_LIVE_MESSAGE_SEND_SCREEN_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "screen_widgets.h"
#include "online_message_entries.h"
#include "layout_checks.h"

enum e_message_send_item
{
	_message_send_item_send = 0,
	_message_send_item_edit_text = 1,
	_message_send_item_record_voice = 2,
	k_message_send_item_count
};

/* The list that opened the composer selects the title for a game invite or plain message. */
enum e_message_send_opener
{
	_message_send_from_player = 0,
	_message_send_from_friends_options,
	_message_send_from_clan_options
};

/* The composer lends the recording screen a buffer and two counters. These fields follow
   the state and two timers in c_voice_message_record_screen, before the recording buttons.
   The sender writes the capacity as a long and the recorder reads it as a dword. */
struct s_voice_record_screen_view
{
	byte unknown000[0x61c];
	byte *buffer;
	long buffer_size; /* Buffer capacity in bytes. */
	dword *recorded_bytes; /* Bytes recorded. */
	dword *recorded_milliseconds; /* Duration in milliseconds. */
};
CHECK_SIZE(s_voice_record_screen_view, 0x62c);

/* The message screen keeps its draft and recipients in this list. Only Send is available
   without voice permission. */
class c_xbox_live_message_send_list : public c_ui_item_list
{
public:
	c_xbox_live_message_send_list(word user_flags);
	virtual ~c_xbox_live_message_send_list();

	/* Allocates the draft on the UI heap. A failed allocation leaves block null. */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	/* Returns the number of row widgets, even when only Send is available. */
	virtual long get_item_count() { return NUMBEROF(items); }
	/* Labels the row by its item ID. The skin index is unused. */
	virtual void bind_item_row(c_ui_widget *widget, long skin_index);

	/* Runs the chosen item. Offline or after a send attempt it plays only the error sound,
	   even for NONE. Otherwise it ignores NONE and reads the low 16 bits of the selected
	   record index as an e_message_send_item. */
	void handle_item(s_widget_event_header **controller, long *item);

	/* Tries to send the draft to the chosen recipients. If the draft block exists, a plain message needs
	   text or a recording with a WAVE header and a nonzero duration. Without either the list keeps the
	   draft, the message screen stays open and the error sound plays. Calling online_message_send_to_users or
	   online_message_send_to_gamertag transfers ownership of the block even if no task starts.
	   A missing block or a failure to start a task still counts as a send attempt. */
	void send(s_widget_event_header **controller);

	/* Opens the keyboard with the current text or, if empty, the default for this message type. */
	void open_text_editor(s_widget_event_header **controller);

	/* Fills in the default text and expands its substitutions. */
	void set_default_text();

	c_ui_list_entry items[k_message_send_item_count];
	/* An e_online_message_kind. Only a plain message requires text or a valid recording. */
	long message_kind;
	s_online_message_block *block;
	word text[k_online_message_text_length]; /* Includes the terminating zero. */
	/* The clan and friends options lists supply recipients here. Without a list, the sender uses
	   the selected player unless sending to a typed gamertag. */
	XUID const *recipients;
	long recipient_count;
	long task_index; /* NONE until a send task starts. */
	/* When set, the typed name from window_manager_get_target_gamertag takes priority. */
	bool to_gamertag;
	byte unknown41d[3];
	c_list_item_handler handler;
};

/* The screen around the list above. It shows the title, the draft's text and the length of the recording,
   and stays open while the send task runs. The voice meter fills at 15 seconds. */
class c_xbox_live_message_send_screen : public c_screen_with_menu
{
public:
	c_xbox_live_message_send_screen(long channel, long window_slot, word user_flags);

	/* Updates the title, text and voice meter. After a send attempt, the screen starts closing
	   as soon as its send task stops running, or immediately if no task started. */
	virtual void update_tree();
	/* Returns true when the screen handles the event. Until a send attempt the usual screen handler
	   decides. After that the screen consumes every event and returns true. */
	virtual bool handle_event(s_widget_event *event);
	/* Returns the loader for this message type and addressing mode, or null for an unknown type. */
	virtual screen_load_proc get_load_proc();

	c_xbox_live_message_send_list list;
	/* Set by send even if the draft block is missing or no task starts.
	   Rejecting an empty plain message leaves this flag clear. */
	bool send_attempted;
	byte unknowna4d[3];
	/* The calling menu sets this e_message_send_opener for group messages. */
	long opener;
};
CHECK_LAYOUT(offsetof(c_xbox_live_message_send_screen, list) +
	offsetof(c_xbox_live_message_send_list, recipients) == 0xa24);
CHECK_OFFSET(c_xbox_live_message_send_screen, opener, 0xa50);

/* Queues a composer for the given e_online_message_kind. A typed gamertag can address a friend request
   or clan invite. Returns null if allocation fails. The caller must supply a suitable window,
   since a rejected queue request frees the screen but the function still returns its address. */
c_ui_screen *xbox_live_message_send_screen_new(s_screen_parameters *parameters, long message_kind, bool to_gamertag);

/* Tries to open the voice recorder for a controller that can talk. Clears the previous byte
   count and duration even if the recorder fails to load. A controller that cannot talk gets
   the error sound and keeps its recording. */
void xbox_live_message_send_record_voice(s_widget_event_header **controller);

#endif
