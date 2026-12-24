// @flags /O1 /Oi /Gr
/* The screen that writes an Xbox Live message, with optional text and voice, and sends it to the chosen
   players. The message is a friend request, a clan or game invitation, or a plain message. */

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

struct s_message;
void screen_parameters_initialize(s_message *message, word a, dword *id, short b, long c, long d, long e);
void window_manager_get_target_player(s_window_manager_target_player *settings);
struct s_window_manager_text;
const char *window_manager_get_target_gamertag(s_window_manager_text *text);
void ui_play_sound(long sound);
void virtual_keyboard_open(long controller, long type, word *name, long maximum_count);
void unicode_string_copy(word *destination, const word *source, long maximum_count);
void parse_text_substitutions(word *string, long maximum_length);
bool online_is_logged_on();
bool player_slot_can_use_voice(long index);
bool voice_data_is_wave(const long *data, long size);
bool voice_port_can_talk(long port);
long online_task_poll(long task_index);
void online_message_block_initialize(s_state_block *block);
void online_message_block_set_text(s_state_block *block, const wchar_t *text);
void online_message_block_set_values(s_state_block *block, long value210, long value214, long value20c);
void online_message_block_free(s_state_block *block);
long online_message_send_to_users(s_state_block *block, long controller_index, XUID const *recipients, long recipient_count);
long online_message_send_to_gamertag(s_state_block *block, long controller_index, const char *gamertag);
c_ui_screen *__stdcall voice_message_record_screen_load(s_screen_parameters *parameters);

/* the voice message being recorded: its size in bytes, its data and its length in milliseconds, which the
   voice recording screen fills in */
dword g_voice_message_size;
byte g_voice_message_data[0x499a];
dword g_voice_message_length;

/* Makes the screen for a message of a type and puts it in its window. to_gamertag sends to a typed name. */
// @retail 0x2b8045
c_ui_screen *xbox_live_message_send_screen_new(s_screen_parameters *parameters, long type, bool to_gamertag)
{
	c_xbox_live_message_send_screen *screen = new c_xbox_live_message_send_screen(parameters->a, parameters->b, parameters->user_flags);

	if (screen)
	{
		screen->list.type = type;
		screen->is_heap_allocated = true;
		screen->list.to_gamertag = to_gamertag;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

/* The screen's load procedures: one for each type, and for types 1 and 2 another one for a typed name. */
// @retail 0x2b8099
c_ui_screen *__stdcall xbox_live_message_send_screen_load_type1(s_screen_parameters *parameters)
{
	return xbox_live_message_send_screen_new(parameters, 1, false);
}

// @retail 0x2b80a9
c_ui_screen *__stdcall xbox_live_message_send_screen_load_type2(s_screen_parameters *parameters)
{
	return xbox_live_message_send_screen_new(parameters, 2, false);
}

// @retail 0x2b80b9
c_ui_screen *__stdcall xbox_live_message_send_screen_load_type1_to_gamertag(s_screen_parameters *parameters)
{
	return xbox_live_message_send_screen_new(parameters, 1, true);
}

// @retail 0x2b80c9
c_ui_screen *__stdcall xbox_live_message_send_screen_load_type2_to_gamertag(s_screen_parameters *parameters)
{
	return xbox_live_message_send_screen_new(parameters, 2, true);
}

// @retail 0x2b80d9
c_ui_screen *__stdcall xbox_live_message_send_screen_load_type3(s_screen_parameters *parameters)
{
	return xbox_live_message_send_screen_new(parameters, 3, false);
}

// @retail 0x2b80e9
c_ui_screen *__stdcall xbox_live_message_send_screen_load_type4(s_screen_parameters *parameters)
{
	return xbox_live_message_send_screen_new(parameters, 4, false);
}

/* Returns the load procedure that makes this screen again. */
// @retail 0x2b80f9
screen_load_proc c_xbox_live_message_send_screen::get_load_proc()
{
	switch (list.type)
	{
	case 1:
		return list.to_gamertag ? xbox_live_message_send_screen_load_type1_to_gamertag : xbox_live_message_send_screen_load_type1;
	case 2:
		if (list.to_gamertag)
		{
			return xbox_live_message_send_screen_load_type2_to_gamertag;
		}
		else
		{
			return xbox_live_message_send_screen_load_type2;
		}
	case 3:
		return xbox_live_message_send_screen_load_type3;
	case 4:
		return xbox_live_message_send_screen_load_type4;
	}
	return 0;
}

// @retail 0x2b8143
c_xbox_live_message_send_screen::c_xbox_live_message_send_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0xd7, a, b, user_flags, &list),
	list(user_flags)
{
	opener = 0;
	sent = false;
}

// @retail 0x2b8186 deleting c_xbox_live_message_send_screen
// @retail 0x2b81a4 destructor c_xbox_live_message_send_screen

/* Blocks input as soon as the screen is marked sent, even while the task is running. */
// @retail 0x2b81b9
bool c_xbox_live_message_send_screen::v10(s_widget_event *event)
{
	if (sent)
		return sent;
	return c_ui_screen::v10(event);
}

/* Updates the title, the text and the recording's meter, which is full at 15 seconds. After a send attempt,
   only task states 0 and 1 delay the closing animation. A missing or failed task allows it to start. */
// @retail 0x2b81cb
void c_xbox_live_message_send_screen::v3()
{
	c_ui_widget *text = find_child(6, 2, false);
	c_ui_image *meter = (c_ui_image *)find_child(8, 6, false);
	c_label_widget_base *length_text = (c_label_widget_base *)find_child(6, 4, false);

	switch (list.type)
	{
	case 1:
		((c_label_widget_base *)&title)->widget_text_set_from_screen(0x1d0002cc);
		break;
	case 2:
		((c_label_widget_base *)&title)->widget_text_set_from_screen(0x1b0002d1);
		break;
	case 3:
		if (opener == 1)
			((c_label_widget_base *)&title)->widget_text_set_from_screen(0x260002cf);
		else if (opener == 2)
			((c_label_widget_base *)&title)->widget_text_set_from_screen(0x280002d0);
		else
			((c_label_widget_base *)&title)->widget_text_set_from_screen(0x1b0002ce);
		break;
	default:
		if (opener == 1)
			((c_label_widget_base *)&title)->widget_text_set_from_screen(0x1f0002d6);
		else if (opener == 2)
			((c_label_widget_base *)&title)->widget_text_set_from_screen(0x210002d7);
		else
			((c_label_widget_base *)&title)->widget_text_set_from_screen(0x140002d5);
		break;
	}
	if (text)
	{
		text->widget_get_text_buffer()->set_text(list.text);
	}
	if (meter)
	{
		meter->fill_fraction = (real)g_voice_message_length * 6.6666667e-5f;
	}
	if (length_text)
	{
		if (g_voice_message_length > 0)
			length_text->widget_text_set_from_screen(0x120002e1);
		else
			length_text->widget_text_set_from_screen(0x110002e2);
	}
	c_ui_widget::v3();
	if (sent && !ANIMATION_FLAG(animation, 1))
	{
		if (list.task_index != NONE)
		{
			switch (online_task_poll(list.task_index))
			{
			case 0:
				return;
			case 1:
				return;
			default:
				break;
			}
		}
		start_animation(3);
	}
}

/* Clears the last voice recording and adds the items. Only a user who may use voice gets text and voice. */
// @retail 0x2b7b48
c_xbox_live_message_send_list::c_xbox_live_message_send_list(word user_flags) :
	c_ui_item_list(user_flags),
	type(4),
	block(0),
	recipients(0),
	recipient_count(0),
	task_index(NONE),
	to_gamertag(false),
	handler(this, (list_item_method)&c_xbox_live_message_send_list::handle_item)
{
	bool online;

	text[0] = 0;
	memset(g_voice_message_data, 0, sizeof(g_voice_message_data));
	g_voice_message_size = 0;
	g_voice_message_length = 0;
	data = user_interface_data_new("xbox live message send list", 3, 4);
	record_pool_activate(data);
	online = player_slot_can_use_voice(get_controller_index());
	list_item_add(this, 0);
	if (online)
	{
		list_item_add(this, 1);
		list_item_add(this, 2);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2b7c6a deleting c_xbox_live_message_send_list

/* Frees the message block if it was not sent. */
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
void c_xbox_live_message_send_list::v1()
{
	s_state_block *memory = (s_state_block *)user_interface_memory_allocate(sizeof(s_state_block));
	s_state_block *allocated_block;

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
	((c_widget *)this)->c_widget::v9();
}

/* Sets an item's text. */
// @retail 0x2b7d00
void c_xbox_live_message_send_list::v20(c_ui_widget *widget, long index)
{
	s_list_item_text table[3];

	table[0].item = _message_send_item_send;
	table[0].string_handle = 0xc0002a6;
	table[1].item = _message_send_item_edit_text;
	table[1].string_handle = 0x13000601;
	table[2].item = _message_send_item_record_voice;
	table[2].string_handle = 0x14000602;
	list_item_set_table_text(this, widget, table, 0, 3);
}

/* Runs the chosen item, or only plays a sound if the screen is marked sent or nobody is logged on. */
// @retail 0x2b7d40
void c_xbox_live_message_send_list::handle_item(s_controller_reference **controller, long *item)
{
	if (!((c_xbox_live_message_send_screen *)get_screen())->sent && online_is_logged_on())
	{
		if (*item != NONE)
		{
			switch (*item & 0xffff)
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
		ui_play_sound(2);
	}
}

/* Opens the keyboard on the text, which starts as the default one if it is empty. */
// @retail 0x2b7da6
void c_xbox_live_message_send_list::open_text_editor(s_controller_reference **controller)
{
	unsigned long length = 0;

	while (length < 0x100 && text[length])
	{
		length++;
	}
	if (!length)
	{
		set_default_text();
	}
	virtual_keyboard_open((*controller)->controller_index, 0xe, text, 0x100);
}

/* Drops the last recording and opens the voice recording screen, if the controller's user can talk. */
// @retail 0x2b7de4
void xbox_live_message_send_record_voice(s_controller_reference **controller)
{
	if (voice_port_can_talk((*controller)->controller_index))
	{
		s_screen_parameters parameters;
		s_voice_record_screen_view *screen;

		parameters.field_c = 0;
		screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 1, 4, (long)voice_message_record_screen_load);
		screen = (s_voice_record_screen_view *)parameters.load(&parameters);
		g_voice_message_size = 0;
		g_voice_message_length = 0;
		if (screen)
		{
			screen->data = g_voice_message_data;
			screen->maximum_size = sizeof(g_voice_message_data);
			screen->size = &g_voice_message_size;
			screen->length = &g_voice_message_length;
		}
	}
	else
	{
		ui_play_sound(2);
	}
}

/* A typed gamertag takes priority over the recipient list and the selected player. The send routine
   passes the block to the task or frees it if no task starts. Even a missing block marks the screen
   sent, but an empty plain message with a block leaves the editor open. */
// @retail 0x2b7e69
void c_xbox_live_message_send_list::send(s_controller_reference **controller)
{
	XUID const *message_recipients;
	long count;
	bool voice;
	s_message_send_selection selection;
	s_window_manager_target_player settings;

	if (recipients && recipient_count > 0)
	{
		message_recipients = recipients;
		count = recipient_count;
	}
	else if (!to_gamertag)
	{
		XUID *xuid;

		window_manager_get_target_player((s_window_manager_target_player *)&selection);
		xuid = 0;
		switch (selection.type)
		{
		case 1:
			xuid = &selection.user.xuid;
			break;
		case 2:
			xuid = &selection.friend_.xuid;
			break;
		}
		message_recipients = xuid;
		if (xuid && *(unsigned __int64 *)xuid)
			count = 1;
		else
			count = 0;
	}
	voice = false;
	if (g_voice_message_size > 0 && g_voice_message_length > 0 && voice_data_is_wave((const long *)g_voice_message_data, g_voice_message_size))
	{
		voice = true;
	}
	if (block)
	{
		long task;

		if (type == 4 && !text[0] && !voice)
		{
			ui_play_sound(2);
			return;
		}
		online_message_block_set_text(block, (const wchar_t *)text);
		if (voice)
		{
			online_message_block_set_values(block, (long)g_voice_message_size, (long)g_voice_message_data, g_voice_message_length);
		}
		block->message_kind = type;
		if (!to_gamertag)
		{
			task = online_message_send_to_users(block, (*controller)->controller_index, message_recipients, count);
		}
		else
		{
			window_manager_get_target_player(&settings);
			task = online_message_send_to_gamertag(block, (*controller)->controller_index, window_manager_get_target_gamertag((s_window_manager_text *)&settings));
		}
		block = 0;
		task_index = task;
	}
	((c_xbox_live_message_send_screen *)get_screen())->sent = true;
}

/* Loads the default text for this message type and expands its substitutions. */
// @retail 0x2b7fc5
void c_xbox_live_message_send_list::set_default_text()
{
	word buffer[0x100];

	buffer[0] = 0;
	switch (type)
	{
	case 1:
		((c_widget *)get_screen())->screen_get_string(0x130002dc, buffer);
		break;
	case 2:
		((c_widget *)get_screen())->screen_get_string(0x110002dd, buffer);
		break;
	case 3:
		((c_widget *)get_screen())->screen_get_string(0x120002da, buffer);
		break;
	default:
		((c_widget *)get_screen())->screen_get_string(0x140002de, buffer);
		break;
	}
	unicode_string_copy(text, buffer, 0x100);
	parse_text_substitutions(text, 0x100);
}
