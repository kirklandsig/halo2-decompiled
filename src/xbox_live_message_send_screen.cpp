// @flags /O1 /Oi /Gr
/* The screen that writes an Xbox Live message, with optional text and voice, and sends it to the chosen
   players. The message is a friend request, a clan or game invitation, or a plain message.
   Start at c_xbox_live_message_send_list::handle_item for the player's choices. */

#include <string.h>
#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "screen_widgets.h"
#include "dialog_screens.h"
#include "ui_widget_base.h"
#include "window_channels.h"
#include "online_message_entries.h"
#include "xbox_live_message_send_screen.h"

#include "menu_screens.h"
#include "screen_parameters.h"
#include "window_manager.h"
#include "ui_drawing_and_resources.h"
#include "screen_text_entry.h"
#include "unicode_characters.h"
#include "user_interface_text_parser.h"
#include "online_tasks.h"
#include "player_slot_state.h"
#include "network_voice.h"
#include "online_message_entry.h"
#include "online_messages.h"
#include "voice_message_record_screen.h"
#include "record_pool.h"
#include "screen_ids.h"

/* the voice message being recorded: its size in bytes, its data and its length in milliseconds, which the
   voice recording screen fills in */
dword g_voice_message_size;
byte g_voice_message_data[k_voice_mail_capacity];
dword g_voice_message_length;

/* The meter shows the length of the recording. It is full at 15 seconds: this is one over 15000 milliseconds. */
#define k_voice_meter_per_millisecond 6.6666667e-5f

/* The titles of the screen, by what it sends and which list opened it. */
enum
{
	_text_send_title_friend_request = 0x1d0002cc,
	_text_send_title_game_invite = 0x1b0002ce,
	_text_send_title_game_invite_to_friends = 0x260002cf,
	_text_send_title_game_invite_to_clan = 0x280002d0,
	_text_send_title_clan_invite = 0x1b0002d1,
	_text_send_title_message = 0x140002d5,
	_text_send_title_message_to_friends = 0x1f0002d6,
	_text_send_title_message_to_clan = 0x210002d7
};

/* What the keyboard starts with, by what the screen sends. */
enum
{
	_text_send_default_game_invite = 0x120002da,
	_text_send_default_friend_request = 0x130002dc,
	_text_send_default_clan_invite = 0x110002dd,
	_text_send_default_message = 0x140002de
};

enum
{
	_text_send_voice_recorded = 0x120002e1,
	_text_send_no_voice = 0x110002e2,

	_text_send = 0xc0002a6,
	_text_send_edit_text = 0x13000601,
	_text_send_record_voice = 0x14000602
};

/* The widgets that show the draft. Each number is an index among the screen's children of that type (find_child). */
enum
{
	_message_send_label_draft_text = 2,
	_message_send_label_voice_status = 4,
	_message_send_image_voice_meter = 6
};

/* Creates and queues the message screen and returns its address, or null if allocation fails.
   to_gamertag sends to a typed name. A rejected window request frees the screen but still returns its address. */
// @retail 0x2b8045
c_ui_screen *xbox_live_message_send_screen_new(s_screen_parameters *parameters, long message_kind, bool to_gamertag)
{
	c_xbox_live_message_send_screen *screen = new c_xbox_live_message_send_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	if (screen)
	{
		screen->list.message_kind = message_kind;
		screen->is_heap_allocated = true;
		screen->list.to_gamertag = to_gamertag;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

/* Opens the screen for a friend request to the selected player. The load procedures below do the same for the other
   types. Friend requests and clan invitations have a second one for a typed name. */
// @retail 0x2b8099
c_ui_screen *__stdcall xbox_live_message_send_screen_load_friend_request(s_screen_parameters *parameters)
{
	return xbox_live_message_send_screen_new(parameters, _online_message_kind_friend_request, false);
}

// Returns the message screen for a clan invitation to the selected player.
// @retail 0x2b80a9
c_ui_screen *__stdcall xbox_live_message_send_screen_load_clan_invite(s_screen_parameters *parameters)
{
	return xbox_live_message_send_screen_new(parameters, _online_message_kind_clan_invite, false);
}

// Returns the message screen for a friend request to a typed gamertag.
// @retail 0x2b80b9
c_ui_screen *__stdcall xbox_live_message_send_screen_load_friend_request_to_gamertag(s_screen_parameters *parameters)
{
	return xbox_live_message_send_screen_new(parameters, _online_message_kind_friend_request, true);
}

// Returns the message screen for a clan invitation to a typed gamertag.
// @retail 0x2b80c9
c_ui_screen *__stdcall xbox_live_message_send_screen_load_clan_invite_to_gamertag(s_screen_parameters *parameters)
{
	return xbox_live_message_send_screen_new(parameters, _online_message_kind_clan_invite, true);
}

// Returns the message screen for a game invitation.
// @retail 0x2b80d9
c_ui_screen *__stdcall xbox_live_message_send_screen_load_game_invite(s_screen_parameters *parameters)
{
	return xbox_live_message_send_screen_new(parameters, _online_message_kind_game_invite, false);
}

// Returns the message screen for a plain message.
// @retail 0x2b80e9
c_ui_screen *__stdcall xbox_live_message_send_screen_load_message(s_screen_parameters *parameters)
{
	return xbox_live_message_send_screen_new(parameters, _online_message_kind_plain, false);
}

/* Returns the load procedure that makes this screen again. */
// @retail 0x2b80f9
screen_load_proc c_xbox_live_message_send_screen::get_load_proc()
{
	switch (list.message_kind)
	{
	case _online_message_kind_friend_request:
		return list.to_gamertag ? xbox_live_message_send_screen_load_friend_request_to_gamertag :
			xbox_live_message_send_screen_load_friend_request;
	case _online_message_kind_clan_invite:
		if (list.to_gamertag)
		{
			return xbox_live_message_send_screen_load_clan_invite_to_gamertag;
		}
		else
		{
			return xbox_live_message_send_screen_load_clan_invite;
		}
	case _online_message_kind_game_invite:
		return xbox_live_message_send_screen_load_game_invite;
	case _online_message_kind_plain:
		return xbox_live_message_send_screen_load_message;
	}
	return 0;
}

/* Makes the screen with its list. Until the calling menu says otherwise, opener stands for the menu of one player. */
// @retail 0x2b8143
c_xbox_live_message_send_screen::c_xbox_live_message_send_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_message_send, channel, window_slot, user_flags, &list),
	list(user_flags)
{
	opener = _message_send_from_player;
	send_attempted = false;
}

// Destroys the screen with its list, which frees a draft that was not sent. The destructors have no code of their own.
// @retail 0x2b8186 deleting c_xbox_live_message_send_screen
// @retail 0x2b81a4 destructor c_xbox_live_message_send_screen

/* Returns true if the screen handles the event. Before a send attempt the usual screen handler decides.
   After a send attempt the screen consumes every event without acting on it, even while the task runs. */
// @retail 0x2b81b9
bool c_xbox_live_message_send_screen::handle_event(s_widget_event *event)
{
	if (send_attempted)
	{
		return send_attempted;
	}
	return c_ui_screen::handle_event(event);
}

/* Updates the title, the text and the recording's meter, which is full at 15 seconds. After a send attempt, only a
   task that is still at work delays the closing animation. A missing or failed task allows it to start. */
// @retail 0x2b81cb
void c_xbox_live_message_send_screen::update_tree()
{
	c_ui_widget *text = find_child(_ui_widget_label, _message_send_label_draft_text, false);
	c_ui_image *meter = (c_ui_image *)find_child(_ui_widget_image, _message_send_image_voice_meter, false);
	c_label_widget_base *voice_status_text = (c_label_widget_base *)find_child(_ui_widget_label,
		_message_send_label_voice_status, false);

	// Game invites and messages get different titles for friends and clanmates.
	switch (list.message_kind)
	{
	case _online_message_kind_friend_request:
		title.widget_text_set_from_screen(_text_send_title_friend_request);
		break;
	case _online_message_kind_clan_invite:
		title.widget_text_set_from_screen(_text_send_title_clan_invite);
		break;
	case _online_message_kind_game_invite:
		if (opener == _message_send_from_friends_options)
		{
			title.widget_text_set_from_screen(_text_send_title_game_invite_to_friends);
		}
		else if (opener == _message_send_from_clan_options)
		{
			title.widget_text_set_from_screen(_text_send_title_game_invite_to_clan);
		}
		else
		{
			title.widget_text_set_from_screen(_text_send_title_game_invite);
		}
		break;
	default:
		if (opener == _message_send_from_friends_options)
		{
			title.widget_text_set_from_screen(_text_send_title_message_to_friends);
		}
		else if (opener == _message_send_from_clan_options)
		{
			title.widget_text_set_from_screen(_text_send_title_message_to_clan);
		}
		else
		{
			title.widget_text_set_from_screen(_text_send_title_message);
		}
		break;
	}
	// The preview shows the draft and the recording length.
	if (text)
	{
		text->widget_get_text()->set_text(list.text);
	}
	if (meter)
	{
		meter->fill_fraction = (real)g_voice_message_length * k_voice_meter_per_millisecond;
	}
	if (voice_status_text)
	{
		if (g_voice_message_length > 0)
		{
			voice_status_text->widget_text_set_from_screen(_text_send_voice_recorded);
		}
		else
		{
			voice_status_text->widget_text_set_from_screen(_text_send_no_voice);
		}
	}
	c_ui_widget::update_tree();
	// The screen stays open even after the first results arrive.
	if (send_attempted && !ANIMATION_FLAG(animation, _animation_closing_bit))
	{
		if (list.task_index != NONE)
		{
			switch (online_task_poll(list.task_index))
			{
			case _online_task_started:
				return;
			case _online_task_has_first_results:
				return;
			default:
				break;
			}
		}
		start_animation(_widget_animation_close);
	}
}

/* Clears the last voice recording and adds the items. Only a user who may use voice gets text and voice. */
// @retail 0x2b7b48
c_xbox_live_message_send_list::c_xbox_live_message_send_list(word user_flags) :
	c_ui_item_list(user_flags),
	message_kind(_online_message_kind_plain),
	block(0),
	recipients(0),
	recipient_count(0),
	task_index(NONE),
	to_gamertag(false),
	handler(this, (list_item_method)&c_xbox_live_message_send_list::handle_item)
{
	bool can_use_voice;

	text[0] = 0;
	memset(g_voice_message_data, 0, sizeof(g_voice_message_data));
	g_voice_message_size = 0;
	g_voice_message_length = 0;
	data = user_interface_data_new("xbox live message send list", k_message_send_item_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	can_use_voice = player_slot_can_use_voice(get_controller_index());
	list_item_add(this, _message_send_item_send);
	if (can_use_voice)
	{
		list_item_add(this, _message_send_item_edit_text);
		list_item_add(this, _message_send_item_record_voice);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2b7c6a deleting c_xbox_live_message_send_list

/* Frees the draft if the list still owns it. Both send routines take ownership even on failure. */
// @retail 0x2b7c86
c_xbox_live_message_send_list::~c_xbox_live_message_send_list()
{
	if (block)
	{
		online_message_block_free(block);
		block = 0;
	}
}

/* Makes the message block when the list is loaded. */
// @retail 0x2b7cd8
void c_xbox_live_message_send_list::initialize()
{
	s_online_message_block *memory =
		(s_online_message_block *)user_interface_memory_allocate(sizeof(s_online_message_block));
	s_online_message_block *allocated_block;

	if (memory)
	{
		online_message_block_initialize(memory);
		allocated_block = memory;
	}
	else
	{
		allocated_block = 0;
	}
	block = allocated_block;
	((c_widget *)this)->c_widget::initialize();
}

/* Labels a row by its item. The skin index is unused. */
// @retail 0x2b7d00
void c_xbox_live_message_send_list::bind_item_row(c_ui_widget *widget, long skin_index)
{
	s_list_item_text table[k_message_send_item_count];

	table[0].item = _message_send_item_send;
	table[0].string_handle = _text_send;
	table[1].item = _message_send_item_edit_text;
	table[1].string_handle = _text_send_edit_text;
	table[2].item = _message_send_item_record_voice;
	table[2].string_handle = _text_send_record_voice;
	list_item_set_table_text(this, widget, table, 0, k_message_send_item_count);
}

/* Runs the chosen item, or only plays a sound after a send attempt or while nobody is logged on. */
// @retail 0x2b7d40
void c_xbox_live_message_send_list::handle_item(s_widget_event_header **controller, long *item)
{
	if (!((c_xbox_live_message_send_screen *)get_screen())->send_attempted && online_is_logged_on())
	{
		if (*item != NONE)
		{
			switch (*item & k_record_pool_index_mask)
			{
			case _message_send_item_send:
				send(controller);
				break;
			case _message_send_item_edit_text:
				open_text_editor(controller);
				break;
			case _message_send_item_record_voice:
				xbox_live_message_send_record_voice(controller);
				break;
			}
		}
	}
	else
	{
		ui_play_sound(_ui_sound_error);
	}
}

/* Opens the keyboard on the text, which starts as the default one if it is empty. */
// @retail 0x2b7da6
void c_xbox_live_message_send_list::open_text_editor(s_widget_event_header **controller)
{
	unsigned long length = 0;

	while (length < k_online_message_text_length && text[length])
	{
		length++;
	}
	if (!length)
	{
		set_default_text();
	}
	virtual_keyboard_open((*controller)->controller_index, _virtual_keyboard_message_text, text,
		k_online_message_text_length);
}

/* Opens the voice recorder if this controller's user can talk, otherwise plays the error sound. Clears the old byte
   count and duration even if the recorder fails to load. */
// @retail 0x2b7de4
void xbox_live_message_send_record_voice(s_widget_event_header **controller)
{
	if (voice_port_can_talk((*controller)->controller_index))
	{
		s_screen_parameters parameters;
		s_voice_record_screen_view *screen;

		parameters.unused0c = 0;
		screen_parameters_initialize(&parameters, 0, 0, 1 << (*controller)->controller_index,
			_window_channel_dialog, k_window_channel_shared_window, (long)voice_message_record_screen_load);
		screen = (s_voice_record_screen_view *)parameters.load(&parameters);
		g_voice_message_size = 0;
		g_voice_message_length = 0;
		if (screen)
		{
			screen->buffer = g_voice_message_data;
			screen->buffer_size = sizeof(g_voice_message_data);
			screen->recorded_bytes = &g_voice_message_size;
			screen->recorded_milliseconds = &g_voice_message_length;
		}
	}
	else
	{
		ui_play_sound(_ui_sound_error);
	}
}

/* Prepares the draft and tries to start a task that sends it. A typed gamertag takes priority over the
   recipient list and the selected player. If the block exists, an empty plain message only plays the error
   sound, and the message screen stays open without a send attempt. The send routine passes the block to the
   task or frees it if no task starts.
   A missing block or a task that does not start still counts as a send attempt. The screen then closes. */
// @retail 0x2b7e69
void c_xbox_live_message_send_list::send(s_widget_event_header **controller)
{
	XUID const *message_recipients;
	long count;
	bool voice;
	s_target_player_selection selection;
	s_target_player_selection gamertag_selection;

	/* Delivery by Xbox Live user ID (XUID) uses the supplied list or the selected player.
	   Delivery by name skips these IDs. */
	if (recipients && recipient_count > 0)
	{
		message_recipients = recipients;
		count = recipient_count;
	}
	else if (!to_gamertag)
	{
		XUID *xuid;

		window_manager_get_target_player(&selection);
		xuid = 0;
		switch (selection.type)
		{
		case _target_player_user:
			xuid = &selection.user.xuid;
			break;
		case _target_player_friend:
			xuid = &selection.friend_record.xuid;
			break;
		}
		message_recipients = xuid;
		if (xuid && xuid->qwUserID)
		{
			count = 1;
		}
		else
		{
			count = 0;
		}
	}

	/* The meter needs only a duration. Here the recording counts as voice only if it also has a byte count and a
	   recognizable WAVE header. One that fills the buffer still counts, so it passes the test for an empty message,
	   but online_message_block_set_voice leaves it out. */
	voice = false;
	if (g_voice_message_size > 0 && g_voice_message_length > 0 &&
		voice_data_is_wave((const long *)g_voice_message_data, g_voice_message_size))
	{
		voice = true;
	}
	if (block)
	{
		long task;

		if (message_kind == _online_message_kind_plain && !text[0] && !voice)
		{
			ui_play_sound(_ui_sound_error);
			return;
		}
		online_message_block_set_text(block, (const wchar_t *)text);
		if (voice)
		{
			online_message_block_set_voice(block, (long)g_voice_message_size, (long)g_voice_message_data,
				g_voice_message_length);
		}

		// Either send routine takes ownership of the draft, even if it cannot start the task.
		block->message_kind = message_kind;
		if (!to_gamertag)
		{
			task = online_message_send_to_users(block, (*controller)->controller_index, message_recipients, count);
		}
		else
		{
			window_manager_get_target_player(&gamertag_selection);
			task = online_message_send_to_gamertag(block, (*controller)->controller_index,
				window_manager_get_target_gamertag(&gamertag_selection));
		}
		block = 0;
		task_index = task;
	}
	((c_xbox_live_message_send_screen *)get_screen())->send_attempted = true;
}

/* Loads the default text for this message type and expands its substitutions. */
// @retail 0x2b7fc5
void c_xbox_live_message_send_list::set_default_text()
{
	word buffer[k_online_message_text_length];

	buffer[0] = 0;
	switch (message_kind)
	{
	case _online_message_kind_friend_request:
		((c_widget *)get_screen())->screen_get_string(_text_send_default_friend_request, buffer);
		break;
	case _online_message_kind_clan_invite:
		((c_widget *)get_screen())->screen_get_string(_text_send_default_clan_invite, buffer);
		break;
	case _online_message_kind_game_invite:
		((c_widget *)get_screen())->screen_get_string(_text_send_default_game_invite, buffer);
		break;
	default:
		((c_widget *)get_screen())->screen_get_string(_text_send_default_message, buffer);
		break;
	}
	unicode_string_copy(text, buffer, k_online_message_text_length);
	parse_text_substitutions(text, k_online_message_text_length);
}
