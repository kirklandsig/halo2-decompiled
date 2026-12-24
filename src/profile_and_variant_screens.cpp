// @flags /O1 /Oi /Gr
/* Lists and screens of the menus: the profile's settings (controls, appearance, voice, subtitles), the
   settings of game variants, the choice of campaign level, difficulty and map, the ranks of clan members and
   the messages received on Xbox Live. In a list, v1 focuses the present choice, v20 fills in an item and
   handle_item acts on the chosen item. */

#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include <xtl.h>
#include <xonline.h>
#include "screen_widgets.h"
#include "dialog_screens.h"
#include "user_interface_lists.h"
#include "ui_widget_base.h"
#include "window_channels.h"
#include "saved_preferences.h"
#include "saved_game_storage.h"

c_ui_screen *__stdcall message_display_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_category_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_category_screen_load_session(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_setting_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_setting_screen_load_session(s_screen_parameters *parameters);
c_ui_screen *__stdcall emblem_foreground_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall emblem_background_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall player_color_screen_load_first(s_screen_parameters *parameters);
c_ui_screen *__stdcall player_color_screen_load_second(s_screen_parameters *parameters);
c_ui_screen *__stdcall player_color_screen_load_third(s_screen_parameters *parameters);
c_ui_screen *__stdcall player_color_screen_load_fourth(s_screen_parameters *parameters);
c_ui_screen *__stdcall player_model_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall squad_settings_screen_load(s_screen_parameters *parameters);

/* ---- opening screens ---- */

struct s_message;
void screen_parameters_initialize(s_message *message, word a, dword *id, short b, long c, long d, long e);

/* the fields that the two functions below set in the screen they open: setting_index in one that shows a
   setting's values, category_id in one that lists a category's settings */
struct s_variant_screen_ids_view
{
	byte unknown00[0x9b4];
	long setting_index;
	byte unknown9b8[0xc9c - 0x9b8];
	long category_id;
};

// Opens the settings for one category. Parameters a and b give the window channel and index.
// Categories 0x16 to 0x1e show the variant of the session, all others the variant being edited. The reference
// to type is there to match the original's code.
// @retail 0x2c83e6 standard
void __stdcall variant_category_screen_open(long type, long a, long b, word user_flags)
{
	long types[9] = { 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e };
	s_screen_parameters parameters;
	screen_load_proc load;
	s_variant_screen_ids_view *screen;
	long const *type_reference = &type;

	parameters.field_c = 0;
	load = variant_category_screen_load;
	for (dword i = 0; i < 9; i++)
	{
		if (*type_reference == types[i])
		{
			load = variant_category_screen_load_session;
			break;
		}
	}
	screen_parameters_initialize((s_message *)&parameters, 0, 0, user_flags, a, b, (long)load);
	screen = (s_variant_screen_ids_view *)parameters.load(&parameters);
	screen->category_id = *type_reference;
}

// Opens the screen with the values of one setting, for the variant being edited or, with alternate, the
// session's.
// @retail 0x2c8474
void variant_setting_screen_open(long value, long a, long b, word user_flags, bool alternate)
{
	s_screen_parameters parameters;
	s_variant_screen_ids_view *screen;
	screen_load_proc load = alternate ? variant_setting_screen_load_session : variant_setting_screen_load;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, user_flags, a, b, (long)load);
	screen = (s_variant_screen_ids_view *)parameters.load(&parameters);
	screen->setting_index = value;
}

/* ---- bit vectors ---- */

// Sets every bit in the words that hold the given number of bits.
// @retail 0x2cb220
void bit_vector_fill_ones(long count, dword *bits)
{
	memset(bits, 0xff, ((count + 31) >> 5) * 4);
}

// Fills the bits of the emblems that can be chosen: all 64 foregrounds or all 32 backgrounds.
// @retail 0x2cb200
void player_emblem_get_available_mask(dword *bits, long small)
{
	long count;

	memset(bits, 0, 8);
	switch (small)
	{
	case 0:
		count = 64;
		break;
	case 1:
		count = 32;
		break;
	default:
		__assume(0);
	}
	bit_vector_fill_ones(count, bits);
}

// @retail 0x2c4e9c
long c_campaign_level_handles_list::get_item_count()
{
	return 15;
}

// @retail 0x2c55f4
long c_game_engine_variant_category_list::get_item_count()
{
	return 9;
}

// @retail 0x2c6a7d
long c_xbox_live_message_list::get_item_count()
{
	return 14;
}

/* ---- the settings of a variant's category ---- */

/* the settings of one category; alternate is set for the variant of the session */
class c_variant_category_options_list : public c_ui_item_list
{
public:
	c_variant_category_options_list(word user_flags);

	virtual void v17();
	/* the original shares this code with c_legalese_acceptance_list's */
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	/* shows the setting's name and its current value */
	virtual void v20(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[12];
	long category_id;
	long category_options;
	c_list_item_handler handler;
	bool alternate;
};

// Lists the settings of one category of a game variant with their current values.
// @retail 0x2c7ac7
c_variant_category_options_list::c_variant_category_options_list(word user_flags) :
	c_ui_item_list(user_flags),
	category_id(NONE),
	category_options(0),
	handler(this, (list_item_method)&c_variant_category_options_list::handle_item)
{
	alternate = false;
}

/* the item's datum: value points at the definition of the setting, which starts with the setting's index */
struct s_variant_category_option_datum
{
	byte unknown00[4];
	long *value;
};

// @retail 0x2c7d86
void c_variant_category_options_list::handle_item(s_controller_reference **controller, long *item)
{
	s_variant_category_option_datum *datum = (s_variant_category_option_datum *)record_pool_lookup(data, *item);

	if (datum && datum->value)
	{
		variant_setting_screen_open(*datum->value, 3, 4, user_flags, alternate);
	}
}

/* a category as game_variant_settings_find_category finds it: references to the tags of its settings */
struct s_option_reference
{
	long group;
	long index;
};

struct s_option_reference_list
{
	long id;
	byte unknown04[4];
	long count;
	s_option_reference *references;
};

struct s_game_variant_setting_category;
s_game_variant_setting_category *game_variant_settings_find_category(long category_id);

/* Makes a row for each setting of the category. A category without settings gets one empty row. */
// @retail 0x2c7b7d
void c_variant_category_options_list::v17()
{
	category_options = (long)(s_option_reference_list *)game_variant_settings_find_category(category_id);
	if (category_options && ((s_option_reference_list *)category_options)->count > 0)
	{
		data = user_interface_data_new("variant category options list", ((s_option_reference_list *)category_options)->count, 8);
		record_pool_activate(data);
		for (long i = 0; i < data->maximum_count; i++)
		{
			s_option_reference *reference = &((s_option_reference_list *)category_options)->references[i];
			long *value = 0;
			s_variant_category_option_datum *datum = &((s_variant_category_option_datum *)data->data)[record_pool_allocate(data) & 0xffff];

			if (reference->index != NONE)
			{
				value = (long *)g_tag_instances[reference->index & 0xffff].data;
			}
			datum->value = value;
		}
		delegate_register(&item_handlers, &handler);
	}
	else
	{
		data = user_interface_data_new("EMPTY variant category options list", 1, 8);
		record_pool_activate(data);
		((s_variant_category_option_datum *)data->data)[record_pool_allocate(data) & 0xffff].value = 0;
	}
	((c_widget *)this)->c_widget::v1();
}

// @retail 0x2c7b29 deleting c_variant_category_options_list
// @retail 0x2c7b47 destructor c_variant_category_options_list

// @retail 0x2c7a9b
long c_variant_category_options_list::get_item_count()
{
	return 12;
}

/* ---- the received messages ---- */

#pragma pack(push, 4)
struct s_clan_task_target
{
	unsigned __int64 xuid;
	long unknown8;
};
#pragma pack(pop)

/* a received message, laid out like s_entry in online_message_entries.h; flag13 to flag15 stand for the
   service's message types 5 to 7 */
#pragma pack(push, 4)
struct s_online_message_view
{
	s_clan_task_target xuid;
	byte unknown0c[0x1c - 0x0c];
	union
	{
		dword flags;
		struct
		{
			dword unknown_bits0 : 10;
			dword is_friend_request : 1;
			dword is_game_invite : 1;
			dword is_clan_invite : 1;
			dword flag13 : 1;
			dword flag14 : 1;
			dword flag15 : 1;
			dword is_personal_message : 1;
		} flag_bits;
	};
	dword message_id;
	dword title_id;
	union
	{
		s_clan_task_target sender;
		struct
		{
			byte unknown28[8];
			FILETIME sent_time;
		} times;
	};
	byte unknown38[0x40 - 0x38];
};
#pragma pack(pop)

/* Shows the messages of the selected player one after the other. menu_mode tells which menu the screen came
   from: 1 friends, 2 clan, 4 the game played last, 0 and 3 recent players. */
class c_xbox_live_message_display_screen : public c_screen_with_menu
{
public:
	c_xbox_live_message_display_screen(long a, long b, word user_flags);

	/* Stops any voice mail, closes the message tasks and restores the voice port mode. */
	virtual void v2();
	/* Updates the message and voice meter or returns to the previous menu. */
	virtual void v3();
	/* Sorts the user's messages and finds the first one that matches the selected player and menu. */
	virtual void v19();
	virtual screen_load_proc get_load_proc();

	/* Shows the standard message text until the message details supply text of their own. */
	void update_details();
	void read_details();
	/* checks the voice attachment once its download is done */
	void update_attachment();
	void play_voice_mail(long controller_index);
	/* shows the next message the screen's mode lists, or marks the screen to
	   go back when none is left */
	void show_next_message();

	c_xbox_live_message_list list;
	long menu_mode;
	byte unknowndbc[4];
	s_online_message_view messages[0x7d];
	long message_count;
	long next_message_index;
	long details_task_index;
	long attachment_task_index;
	word message_text[0x400];
	long text_language;
	byte attachment[0x499a];
	byte unknown7eae[2];
	dword voice_mail_length;
	bool shows_voice_status;
	word voice_format;
	dword voice_mail_duration;
	byte unknown7ebc[4];
	unsigned __int64 session_id;
	long voice_port_mode;
	bool is_return_pending;
};

void voice_mail_stop(long port);
void voice_set_port_mode(long port, long mode);
void online_task_close(long task_index);

/* the list whose question a dialog is asking, or null once the list is gone */
c_xbox_live_message_list *g_online_message_confirmation_list;

// @retail 0x2c6aa5
c_xbox_live_message_list::c_xbox_live_message_list(word user_flags) :
	c_ui_item_list(user_flags),
	message(0),
	handler(this, (list_item_method)&c_xbox_live_message_list::handle_item)
{
	data = user_interface_data_new("xbox live message list", 14, 4);
	record_pool_activate(data);
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c6a3a
c_xbox_live_message_list::~c_xbox_live_message_list()
{
	g_online_message_confirmation_list = 0;
}

// @retail 0x2c6a81 deleting c_xbox_live_message_list

// Looks up the action label by item number because each message offers a different set of actions.
// @retail 0x2c6dd8
void c_xbox_live_message_list::v20(c_ui_widget *item, long unused)
{
	s_list_item_text table[14];

	table[0].item = 0;
	table[0].string_handle = 0x150002b5;
	table[1].item = 1;
	table[1].string_handle = 0x160002b6;
	table[2].item = 2;
	table[2].string_handle = 0x200002b7;
	table[3].item = 3;
	table[3].string_handle = 0x130002bb;
	table[4].item = 4;
	table[4].string_handle = 0x140002bc;
	table[5].item = 5;
	table[5].string_handle = 0x1e0002bd;
	table[6].item = 6;
	table[6].string_handle = 0x120002b0;
	table[7].item = 7;
	table[7].string_handle = 0x130002b1;
	table[8].item = 8;
	table[8].string_handle = 0x130002b2;
	table[9].item = 9;
	table[9].string_handle = 0x140002b3;
	table[10].item = 10;
	table[10].string_handle = 0xc0002e4;
	table[11].item = 12;
	table[11].string_handle = 0xe0002e5;
	table[12].item = 13;
	table[12].string_handle = 0xd0002ac;
	table[13].item = 11;
	table[13].string_handle = 0x100002ad;
	list_item_set_table_text(this, item, table, 0, 14);
}

bool session_party_has_xuid(XUID const *xuid);
bool online_title_is_this_title(DWORD title_id);

// Items 0 to 2 accept, decline or block friend requests. Items 3 to 5 do the same for clan invitations.
// Items 6 and 7 accept and decline game invitations for another title, 8 and 9 for this one.
// Items 10 to 13 show the next message, reply, delete and give feedback on the sender, respectively.
// @retail 0x2c6b65
void c_xbox_live_message_list::set_message(s_online_message_view *message)
{
	bool item0 = false;
	bool item1 = false;
	bool item2 = false;
	bool item3 = false;
	bool item4 = false;
	bool item5 = false;
	bool item6 = false;
	bool item7 = false;
	bool item11 = false;
	bool item12;

	this->message = message;
	record_pool_release_all(data);
	if (this->message)
	{
		bool not_in_session = !session_party_has_xuid((XUID const *)&message->xuid);
		bool other_title;

		if (TEST_FIELD_BIT(this->message->flag_bits.is_friend_request))
		{
			item2 = true;
			item1 = true;
			item0 = true;
		}
		else if (TEST_FIELD_BIT(this->message->flag_bits.is_game_invite))
		{
			item6 = not_in_session;
			item7 = true;
		}
		else if (TEST_FIELD_BIT(this->message->flag_bits.is_clan_invite))
		{
			item5 = true;
			item4 = true;
			item3 = true;
		}
		else
		{
			if (!TEST_FIELD_BIT(this->message->flag_bits.flag13) &&
				!TEST_FIELD_BIT(this->message->flag_bits.flag14) &&
				!TEST_FIELD_BIT(this->message->flag_bits.flag15) &&
				TEST_FIELD_BIT(this->message->flag_bits.is_personal_message))
			{
				item11 = true;
			}
		}
		item12 = !item0 && !item7 && !item3;
		other_title = !online_title_is_this_title(this->message->title_id);
		if (item0)
			list_item_add(this, 0);
		if (item1)
			list_item_add(this, 1);
		if (item2)
			list_item_add(this, 2);
		if (item3)
			list_item_add(this, 3);
		if (item4)
			list_item_add(this, 4);
		if (item5)
			list_item_add(this, 5);
		if (item6)
			list_item_add(this, other_title ? 6 : 8);
		if (item7)
			list_item_add(this, other_title ? 7 : 9);
		list_item_add(this, 10);
		if (item11)
			list_item_add(this, 11);
		if (item12)
			list_item_add(this, 12);
		list_item_add(this, 13);
	}
	list_assign_initial_records((c_widget *)this);
	v7(child);
}

void online_message_delete(unsigned long controller_index, unsigned long message_id, bool block_sender);
void online_message_open_composer(long controller_index, long type);
void online_friend_request_decline(long controller_index);
void online_friend_request_block(long controller_index);

/* opens the composer for a reply and deletes the message at once */
// @retail 0x2c6ea7
void __stdcall message_list_reply(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	online_message_open_composer((*controller)->controller_index, 4);
	online_message_delete((*controller)->controller_index, list->message->message_id, false);
}

// @retail 0x2c6fe5
void message_list_decline_friend_request(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	c_ui_screen *screen = list->get_screen();

	online_friend_request_decline((*controller)->controller_index);
	screen->start_animation(3);
}

/* blocks the sender, once the user confirms */
// @retail 0x2c7008
bool __stdcall message_list_block_friend_confirmed(long controller_index)
{
	online_friend_request_block(controller_index);
	if (g_online_message_confirmation_list)
	{
		g_online_message_confirmation_list->get_screen()->start_animation(3);
	}
	return true;
}

// Asks the user to confirm that the sender of the friend request is to be blocked.
// @retail 0x2c702e
void message_list_ask_block_friend(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	g_online_message_confirmation_list = list;
	dialog_choice_show(1, 0xa4, 4, 1 << (*controller)->controller_index, message_list_block_friend_confirmed, 0, 0);
}

/* The invitation's context identifies the clan to which the window manager sends the answer. */
#define g_clan_invite_sender (*(s_clan_task_target *)g_window_manager.clan_invite_sender)
void __stdcall clan_invite_decline(long controller_index);
void __stdcall clan_invite_block(long controller_index);

// @retail 0x2c7089
void message_list_decline_clan_invite(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	c_ui_screen *screen = list->get_screen();
	s_online_message_view *message = list->message;

	g_clan_invite_sender = message->sender;
	clan_invite_decline((*controller)->controller_index);
	screen->start_animation(3);
}

// Declines the clan invitation and blocks further ones, as the user has confirmed, and closes the screen.
// @retail 0x2c70c1
bool __stdcall message_list_block_clan_confirmed(long controller_index)
{
	clan_invite_block(controller_index);
	if (g_online_message_confirmation_list)
	{
		g_online_message_confirmation_list->get_screen()->start_animation(3);
	}
	return true;
}

/* asks the user to confirm that further invitations of the clan are to be blocked */
// @retail 0x2c70e7
void message_list_ask_block_clan(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	g_online_message_confirmation_list = list;
	s_online_message_view *message = list->message;

	g_clan_invite_sender = message->sender;
	dialog_choice_show(1, 0xa4, 4, 1 << (*controller)->controller_index, message_list_block_clan_confirmed, 0, 0);
}

// @retail 0x2b54b2
c_ui_screen *__stdcall message_display_screen_load(s_screen_parameters *parameters)
{
	c_xbox_live_message_display_screen *screen = new c_xbox_live_message_display_screen(parameters->a, parameters->b, parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

// @retail 0x2c7224
c_xbox_live_message_display_screen::c_xbox_live_message_display_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0xd3, a, b, user_flags, &list),
	list(user_flags)
{
	details_task_index = NONE;
	attachment_task_index = NONE;
	menu_mode = 0;
	next_message_index = 0;
	text_language = 0;
	voice_mail_length = 0;
	shows_voice_status = false;
	voice_format = 0;
	voice_mail_duration = 0;
	session_id = 0;
	voice_port_mode = 0;
	is_return_pending = false;
	message_text[0] = 0;
	message_count = 0x7d;
}

// @retail 0x2c72bd deleting c_xbox_live_message_display_screen
// @retail 0x2c72db destructor c_xbox_live_message_display_screen

// @retail 0x2c73ac
void c_xbox_live_message_display_screen::v2()
{
	if (voice_mail_length > 0)
	{
		voice_mail_stop(get_controller_index());
	}
	voice_set_port_mode(get_controller_index(), voice_port_mode);
	if (attachment_task_index != NONE)
	{
		online_task_close(attachment_task_index);
		attachment_task_index = NONE;
	}
	if (details_task_index != NONE)
	{
		online_task_close(details_task_index);
		details_task_index = NONE;
	}
	c_ui_widget::v2();
}

// @retail 0x2c6a9f
screen_load_proc c_xbox_live_message_display_screen::get_load_proc()
{
	return message_display_screen_load;
}

long online_task_poll(long task_index);
bool online_message_details_get_property(long task_index, long property, void *buffer, DWORD size, bool *too_small, DWORD *required_size);
long online_message_download_attachment(long details_task_index, long property, void *buffer, DWORD size);
bool online_message_download_get_results(long task_index, DWORD *received_size, BYTE **data, DWORD *total_size);
bool online_title_is_this_title(DWORD title_id);
bool player_slot_can_use_voice(long index);
void parse_replace_missing_characters(word *string, long count);
void widget_text_set_subtitle(c_long_label_widget *widget, long subtitle_type);
bool screen_lower_channel_window_in_use(c_ui_screen *screen);
void voice_play_voice_mail(long port, const long *data, long size);
void ui_play_sound(long sound);
c_ui_screen *__stdcall y_menu_load_default_actions(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_load_friend_actions(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_load_clan_actions(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_load_recent_actions(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_load_postgame_actions(s_screen_parameters *parameters);

/* the local time at which the shown message was sent; a field of the window manager */
#define g_online_message_local_time (*(SYSTEMTIME *)g_window_manager.message_local_time)

// Shows the message's text, or a standard text for its kind when it has none, the time it was sent (with one
// of two texts for before and after noon) and whether there is a voice mail.
// @retail 0x2c74f9
void c_xbox_live_message_display_screen::update_details()
{
	c_label_widget_base *text = (c_label_widget_base *)find_child(6, 3, false);
	c_label_widget_base *time_text = (c_label_widget_base *)find_child(6, 2, false);
	c_label_widget_base *voice_text = (c_label_widget_base *)find_child(6, 5, false);

	read_details();
	if (text)
	{
		if (message_text[0] == 0)
		{
			s_online_message_view *message = list.message;

			if (TEST_FIELD_BIT(message->flag_bits.is_game_invite))
			{
				if (!online_title_is_this_title(message->title_id))
				{
					text->widget_text_set_from_screen(0x110002db);
				}
				else
				{
					text->widget_text_set_from_screen(0x120002da);
				}
			}
			else if (TEST_FIELD_BIT(message->flag_bits.is_friend_request))
			{
				text->widget_text_set_from_screen(0x130002dc);
			}
			else if (TEST_FIELD_BIT(message->flag_bits.is_clan_invite))
			{
				text->widget_text_set_from_screen(0x110002dd);
			}
			else
			{
				text->widget_text_set_from_screen(0x140002de);
			}
		}
		else
		{
			text->widget_get_text_buffer()->set_text(message_text);
		}
	}
	if (time_text)
	{
		s_online_message_view *message = list.message;
		FILETIME local_time;
		SYSTEMTIME system_time;

		if (FileTimeToLocalFileTime(&message->times.sent_time, &local_time) &&
			FileTimeToSystemTime(&local_time, &system_time))
		{
			g_online_message_local_time = system_time;
			if (system_time.wHour < 12)
			{
				time_text->widget_text_set_from_screen(0x70002df);
			}
			else
			{
				time_text->widget_text_set_from_screen(0x70002e0);
			}
		}
	}
	if (voice_text)
	{
		if (shows_voice_status)
		{
			voice_text->is_visible = true;
			if (voice_mail_duration > 0)
			{
				voice_text->widget_text_set_from_screen(0x120002e1);
			}
			else
			{
				voice_text->widget_text_set_from_screen(0x110002e2);
			}
		}
		else
		{
			voice_text->is_visible = false;
		}
	}
	if (shows_voice_status && voice_mail_duration > 0)
	{
		subtitle.widget_text_set_from_screen(0xb0002e3);
	}
	else
	{
		widget_text_set_subtitle(&subtitle, 1);
	}
}

// Voice permission gates both message text (property 3, language 4) and voice mail (0, format 1,
// duration 2 in milliseconds). A recording too large for the property read starts a separate download.
// The screen reads the invitation's session ID (5) even without voice permission.
__forceinline void c_xbox_live_message_display_screen::read_details()
{
	if (details_task_index != NONE)
	{
		switch (online_task_poll(details_task_index))
		{
		case 0:
			return;
		case 1:
			return;
		case 2:
		{
			bool too_small = false;
			DWORD required_size;

			if (player_slot_can_use_voice(get_controller_index()) &&
				online_message_details_get_property(details_task_index, 3, message_text, sizeof(message_text), &too_small, &required_size))
			{
				parse_replace_missing_characters(message_text, 0x400);
				if (online_message_details_get_property(details_task_index, 4, &text_language, sizeof(text_language), &too_small, &required_size))
				{
					XGetLanguage();
				}
			}
			voice_mail_length = 0;
			voice_format = 0;
			voice_mail_duration = 0;
			if (!player_slot_can_use_voice(get_controller_index()))
			{
				shows_voice_status = true;
			}
			else if (online_message_details_get_property(details_task_index, 1, &voice_format, sizeof(voice_format), &too_small, &required_size) &&
				voice_format == 1 &&
				online_message_details_get_property(details_task_index, 2, &voice_mail_duration, sizeof(voice_mail_duration), &too_small, &required_size))
			{
				if (online_message_details_get_property(details_task_index, 0, attachment, sizeof(attachment), &too_small, &required_size) || too_small)
				{
					shows_voice_status = true;
					if (too_small)
					{
						attachment_task_index = online_message_download_attachment(details_task_index, 0, attachment, sizeof(attachment));
					}
				}
			}
			session_id = 0;
			online_message_details_get_property(details_task_index, 5, &session_id, 8, &too_small, &required_size);
		}
		}
		online_task_close(details_task_index);
		details_task_index = NONE;
	}
}

// Plays a complete download. If the result is missing or short, clears the recording length and format
// and resets the duration used by the meter.
// @retail 0x2c77fe
void c_xbox_live_message_display_screen::update_attachment()
{
	if (attachment_task_index != NONE)
	{
		switch (online_task_poll(attachment_task_index))
		{
		case 0:
			return;
		case 1:
			return;
		case 2:
		{
			BYTE *data;
			DWORD total_size;
			bool success = online_message_download_get_results(attachment_task_index, &voice_mail_length, &data, &total_size);

			if (success)
			{
				if (voice_mail_length == total_size)
				{
					play_voice_mail(get_controller_index());
				}
				else
				{
					success = false;
				}
			}
			if (!success)
			{
				voice_mail_length = 0;
				voice_format = 0;
				voice_mail_duration = 0;
			}
		}
		}
		online_task_close(attachment_task_index);
		attachment_task_index = NONE;
	}
}

// @retail 0x2c7a6a
void c_xbox_live_message_display_screen::play_voice_mail(long controller_index)
{
	voice_mail_stop(controller_index);
	if (voice_mail_length > 0)
	{
		voice_play_voice_mail(controller_index, (const long *)attachment, voice_mail_length);
	}
	else
	{
		ui_play_sound(2);
	}
}

bool xuid_equal(XUID const *a, XUID const *b, bool compare_guest_number);
long online_message_details(DWORD controller_index, const s_entry *entry);
void window_manager_get_target_player(s_window_manager_target_player *settings);

/* the selected player as window_manager_get_target_player copies it: the kind of selection and the user id */
struct s_screen_settings_view
{
	long mode;
	dword xuid[2];
	byte unknown0c[0x78 - 0x0c];
};

// Shows the next message from the selected player and starts reading its details. Friend requests count only
// when the screen came from the friends menu, clan invitations only from the clan menu.
// @retail 0x2c788a
void c_xbox_live_message_display_screen::show_next_message()
{
	s_screen_settings_view settings;

	window_manager_get_target_player((s_window_manager_target_player *)&settings);
	/* both kinds of selection keep the player's user id in the same place */
	XUID const *self_xuid;
	switch (settings.mode)
	{
	case 1:
		self_xuid = (XUID const *)settings.xuid;
		break;
	case 2:
		self_xuid = (XUID const *)settings.xuid;
		break;
	default:
		__assume(0);
	}
	message_text[0] = 0;
	text_language = 0;
	voice_mail_length = 0;
	voice_format = 0;
	voice_mail_duration = 0;
	shows_voice_status = false;
	if (next_message_index < message_count) do
	{
		c_label_widget_base *text = (c_label_widget_base *)find_child(6, 0, false);
		long controller_index = get_controller_index();
		s_online_message_view *message = &messages[next_message_index];
		XUID const *xuid = NULL;
		byte other_title;

		if (message)
			xuid = (XUID const *)&message->xuid;
		if (details_task_index != NONE)
		{
			online_task_close(details_task_index);
			details_task_index = NONE;
		}
		if (attachment_task_index != NONE)
		{
			online_task_close(attachment_task_index);
			attachment_task_index = NONE;
		}
		other_title = !online_title_is_this_title(message->title_id);
		if (xuid_equal(xuid, self_xuid, false) &&
			(!TEST_FIELD_BIT(message->flag_bits.is_friend_request) || menu_mode == 1) &&
			(!TEST_FIELD_BIT(message->flag_bits.is_clan_invite) || menu_mode == 2))
		{
			if (text)
			{
				long string_handle;

				if (TEST_FIELD_BIT(message->flag_bits.is_friend_request))
					string_handle = 0x1d0002cc;
				else if (TEST_FIELD_BIT(message->flag_bits.is_game_invite))
				{
					string_handle = 0x1b0002ce;
					if (other_title)
						string_handle = 0x1a0002cd;
				}
				else if (TEST_FIELD_BIT(message->flag_bits.is_clan_invite))
					string_handle = 0x1b0002d1;
				else if (TEST_FIELD_BIT(message->flag_bits.flag13))
					string_handle = 0x220002d2;
				else if (TEST_FIELD_BIT(message->flag_bits.flag14))
					string_handle = 0x180002d3;
				else if (TEST_FIELD_BIT(message->flag_bits.flag15))
					string_handle = 0x150002d4;
				else
					string_handle = TEST_FIELD_BIT(message->flag_bits.is_personal_message) ? 0x140002d5 : 0x160002d8;
				text->widget_text_set_from_screen(string_handle);
			}
			details_task_index = online_message_details(controller_index, (const s_entry *)message);
			list.set_message(message);
			next_message_index++;
			return;
		}
		next_message_index++;
	} while (next_message_index < message_count);
	is_return_pending = true;
}

// @retail 0x2c7215
void message_list_show_next(c_xbox_live_message_list *list)
{
	((c_xbox_live_message_display_screen *)list->get_screen())->show_next_message();
}

void online_friend_request_accept(long controller_index);
void clan_invite_begin_acceptance(long controller_index);

// @retail 0x2c6fcf
void message_list_accept_friend_request(s_controller_reference **controller, c_xbox_live_message_list *list)
{
	online_friend_request_accept((*controller)->controller_index);
	message_list_show_next(list);
}

// Starts the clan invitation checks and shows the next message before any confirmation dialog is answered.
// @retail 0x2c705c
void message_list_accept_clan_invite(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	s_online_message_view *message = list->message;

	g_clan_invite_sender = message->sender;
	clan_invite_begin_acceptance((*controller)->controller_index);
	message_list_show_next(list);
}

void __stdcall online_message_join_invited_game(long controller_index, void *message, unsigned __int64 value);
void __stdcall online_message_decline_game_invite(void *message, long controller_index, unsigned __int64 value);
void live_feedback_open_for_message(long controller_index);

// @retail 0x2c7142
void message_list_join_game(c_xbox_live_message_list *list, long controller_index)
{
	c_xbox_live_message_display_screen *screen = (c_xbox_live_message_display_screen *)list->get_screen();

	online_message_join_invited_game(controller_index, list->message, screen->session_id);
}

// Joins the game of the invitation after the user agreed to leave the campaign.
// @retail 0x2c712a
bool __stdcall message_list_join_game_confirmed(long controller_index)
{
	if (g_online_message_confirmation_list)
	{
		message_list_join_game(g_online_message_confirmation_list, controller_index);
	}
	return true;
}

/* accepts the game invitation; during the campaign the user has to confirm it first */
// @retail 0x2c7165
void message_list_accept_game_invite(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	if (g_current_game_options->state == 1)
	{
		g_online_message_confirmation_list = list;
		dialog_choice_show(1, 9, 4, 1 << (*controller)->controller_index, message_list_join_game_confirmed, 0, 0);
	}
	else
	{
		message_list_join_game(list, (*controller)->controller_index);
	}
}

/* declines the invitation or friend request, or deletes any other message, then shows the next one */
// @retail 0x2c71a0
void message_list_dismiss_message(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	long controller_index = list->get_controller_index();
	s_online_message_view *message = list->message;

	if (TEST_FIELD_BIT(message->flag_bits.is_game_invite))
	{
		c_xbox_live_message_display_screen *screen = (c_xbox_live_message_display_screen *)list->get_screen();

		online_message_decline_game_invite(message, (*controller)->controller_index, screen->session_id);
	}
	else if (TEST_FIELD_BIT(message->flag_bits.is_clan_invite))
	{
		clan_invite_decline((*controller)->controller_index);
	}
	else if (TEST_FIELD_BIT(message->flag_bits.is_friend_request))
	{
		online_friend_request_decline(controller_index);
	}
	else
	{
		online_message_delete(controller_index, message->message_id, false);
	}
	message_list_show_next(list);
}

/* plays the voice mail again */
// @retail 0x2c6fbc
void message_list_play_voice(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	((c_xbox_live_message_display_screen *)list->get_screen())->play_voice_mail((*controller)->controller_index);
}

// B leaves the screen and X plays the voice mail. The event itself serves as the controller reference, since
// both have the controller's index in the same place.
// @retail 0x2c6b20
bool c_xbox_live_message_list::v10(s_widget_event *event)
{
	c_xbox_live_message_display_screen *screen = (c_xbox_live_message_display_screen *)get_screen();
	bool handled = false;

	if (event->type == 5)
	{
		switch (event->param)
		{
		case 1:
			if (screen)
			{
				handled = true;
				screen->is_return_pending = handled;
			}
			break;
		case 2:
			message_list_play_voice(this, (s_controller_reference **)&event);
			handled = true;
			break;
		}
	}
	if (!handled)
	{
		handled = ((c_widget *)this)->c_widget::v18((s_event *)event);
	}
	return handled;
}

// The voice mail meter is full at 15 seconds, the longest recording. Before reopening the previous menu,
// the screen waits for the same window index to be free on every lower channel.
// @retail 0x2c7410
void c_xbox_live_message_display_screen::v3()
{
	c_ui_image *meter = (c_ui_image *)find_child(8, 6, false);

	if (meter)
	{
		meter->fill_fraction = (real)voice_mail_duration * (1.0f / 15000.0f);
	}
	if (!is_return_pending && list.message)
	{
		update_details();
		update_attachment();
	}
	else if (!screen_lower_channel_window_in_use(this))
	{
		s_screen_parameters parameters;

		parameters.field_c = 0;
		screen_parameters_initialize((s_message *)&parameters, 0, 0, (word)(1 << get_controller_index()), 3, 4, (long)y_menu_load_default_actions);
		switch (menu_mode)
		{
		case 0:
			parameters.load = y_menu_load_recent_actions;
			break;
		case 1:
			parameters.load = y_menu_load_friend_actions;
			break;
		case 2:
			parameters.load = y_menu_load_clan_actions;
			break;
		case 3:
			parameters.load = y_menu_load_recent_actions;
			break;
		case 4:
			parameters.load = y_menu_load_postgame_actions;
			break;
		}
		parameters.load(&parameters);
		start_animation(3);
		is_return_pending = false;
	}
	c_ui_widget::v3();
}

/* Sorts game invitations first, then the newest messages first. True means that a goes after b. */
// @retail 0x2c72f0
bool __stdcall message_compare(const void *a, const void *b, const void *context)
{
	s_online_message_view const *message_a = (s_online_message_view const *)a;
	s_online_message_view const *message_b = (s_online_message_view const *)b;
	bool result = false;

	if (TEST_FIELD_BIT(message_b->flag_bits.is_game_invite) && !TEST_FIELD_BIT(message_a->flag_bits.is_game_invite))
	{
		result = true;
	}
	else if (TEST_FIELD_BIT(message_a->flag_bits.is_game_invite) && !TEST_FIELD_BIT(message_b->flag_bits.is_game_invite))
	{
		result = false;
	}
	else if (message_a->times.sent_time.dwHighDateTime < message_b->times.sent_time.dwHighDateTime ||
		(message_a->times.sent_time.dwHighDateTime == message_b->times.sent_time.dwHighDateTime &&
		message_a->times.sent_time.dwLowDateTime < message_b->times.sent_time.dwLowDateTime))
	{
		result = true;
	}
	return result;
}

void __stdcall online_messages_enumerate(DWORD controller_index, s_entry *entries, long *count);
typedef bool (__stdcall *t_compare_function)(const void *, const void *, const void *);
void array_quicksort(void *elements, unsigned long count, unsigned long element_size, t_compare_function compare, const void *context);
long voice_get_port_mode(long port);

// @retail 0x2c7346
void c_xbox_live_message_display_screen::v19()
{
	online_messages_enumerate(get_controller_index(), (s_entry *)messages, &message_count);
	array_quicksort(messages, message_count, sizeof(s_online_message_view), message_compare, 0);
	show_next_message();
	c_ui_screen::v19();
	voice_port_mode = voice_get_port_mode(get_controller_index());
	voice_set_port_mode(get_controller_index(), 3);
}

// Skipping a message leaves it alone. Declining a game invitation or deleting a message also advances.
// @retail 0x2c6ecf
void c_xbox_live_message_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE)
	{
		switch (((s_list_item_datum *)data->data)[*item & 0xffff].item)
		{
		case 0:
			message_list_accept_friend_request(controller, this);
			break;
		case 1:
			message_list_decline_friend_request(this, controller);
			break;
		case 2:
			message_list_ask_block_friend(this, controller);
			break;
		case 3:
			message_list_accept_clan_invite(this, controller);
			break;
		case 4:
			message_list_decline_clan_invite(this, controller);
			break;
		case 5:
			message_list_ask_block_clan(this, controller);
			break;
		case 6:
			message_list_accept_game_invite(this, controller);
			break;
		case 8:
			message_list_accept_game_invite(this, controller);
			break;
		case 10:
			message_list_show_next(this);
			break;
		case 7:
			message_list_dismiss_message(this, controller);
			break;
		case 9:
			message_list_dismiss_message(this, controller);
			break;
		case 12:
			message_list_dismiss_message(this, controller);
			break;
		case 13:
			live_feedback_open_for_message((*controller)->controller_index);
			break;
		case 11:
			message_list_reply(this, controller);
			break;
		}
	}
}

/* the screen of c_variant_category_options_list; the load procedures set its screen id */
class c_variant_category_options_screen : public c_screen_with_menu
{
public:
	c_variant_category_options_screen(long a, long b, word user_flags);

	virtual bool v10(s_widget_event *event);
	virtual screen_load_proc get_load_proc();

	c_variant_category_options_list list;
};

// Creates the screen that lists the settings of a category of the variant being edited.
// @retail 0x2c7dc3
c_ui_screen *__stdcall variant_category_screen_load(s_screen_parameters *parameters)
{
	c_variant_category_options_screen *screen = new c_variant_category_options_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_id = 0xdd;
	screen->list.alternate = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen that lists the settings of a category for the variant of the session.
// @retail 0x2c7e0f
c_ui_screen *__stdcall variant_category_screen_load_session(s_screen_parameters *parameters)
{
	c_variant_category_options_screen *screen = new c_variant_category_options_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_id = 0xde;
	screen->list.alternate = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2c7e5b
c_variant_category_options_screen::c_variant_category_options_screen(long a, long b, word user_flags) :
	c_screen_with_menu(NONE, a, b, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2c7e8d deleting c_variant_category_options_screen
// @retail 0x2c7eab destructor c_variant_category_options_screen

// Leaving the settings of the session's variant with B or back opens the squad settings.
// @retail 0x2c7ec0
bool c_variant_category_options_screen::v10(s_widget_event *event)
{
	if (event->type == 5)
	{
		switch (event->param)
		{
		case 1:
		case 13:
			if (list.alternate)
			{
				s_screen_parameters parameters;

				parameters.field_c = 0;
				screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << event->controller_index, 3, 4, (long)squad_settings_screen_load);
				parameters.load(&parameters);
			}
			break;
		}
	}
	return c_ui_screen::v10(event);
}

// @retail 0x2c7a9f
screen_load_proc c_variant_category_options_screen::get_load_proc()
{
	return list.alternate ? variant_category_screen_load_session : variant_category_screen_load;
}

/* ---- the values that one setting of a variant can take ---- */

void localized_text_copy(long tag_index, long string_handle, word *buffer);
struct s_game_variant_setting_definition;
s_game_variant_setting_definition *game_variant_settings_find_setting(long setting_index);
struct s_game_variant_setting_option;
s_game_variant_setting_option *game_variant_setting_find_option(s_game_variant_setting_definition *setting, long value);
long game_variant_read_menu_option(void *base, long index);
void game_variant_set_setting(long index, void *base, long value);
bool __stdcall session_lobby_set_variant(s_game_variant *variant);
byte *network_session_interface_get_data_4db0(void);

struct s_list_item_iterator
{
	byte *item;
	s_record_pool_iterator iterator;
};

bool list_item_iterator_next(s_list_item_iterator *iterator);

/* a value that a setting can take, with the name it is shown by */
struct s_variant_setting_option
{
	byte unknown00[4];
	long value;
	long string_handle;
};

/* the tag of a setting: the index of the field it edits, its strings and its values */
struct s_variant_setting_definition
{
	long field_index;
	byte unknown04[8];
	long string_list_index;
	long name_string_id;
	long title_string_id;
	long description_string_id;
	long option_count;
	s_variant_setting_option *options;
};

/* the item's datum: the value it stands for */
struct s_variant_setting_datum
{
	byte unknown00[4];
	s_variant_setting_option *option;
};

/* Gets the variant being edited or, with alternate, a copy of the session's in buffer (null without one). */
static __forceinline s_game_variant *variant_settings_get_variant(bool alternate, s_game_variant *buffer)
{
	s_game_variant *variant = alternate ? buffer : &g_window_manager.edited_variant;

	if (alternate)
	{
		byte *data = network_session_interface_get_data_4db0();

		if (data)
		{
			memcpy(variant, data, sizeof(s_game_variant));
		}
		else
		{
			variant = 0;
		}
	}
	return variant;
}

/* the values of one setting; alternate is set for the variant of the session */
class c_variant_parameter_setting_list : public c_ui_item_list
{
public:
	c_variant_parameter_setting_list(word user_flags);

	/* builds the items from the setting's values */
	virtual void v17();
	/* the original shares this code with c_legalese_acceptance_list's */
	virtual void *get_item_data() { return items; }
	/* the original shares this code with c_profile_select_list's */
	virtual long get_item_count() { return 6; }
	virtual void v20(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);
	/* focuses the item of the setting's current value */
	void select_current_value();

	c_ui_list_entry items[6];
	c_list_item_handler handler;
	long setting_index;
	s_variant_setting_definition *definition;
	bool alternate;
};

/* The deleting destructor of c_variant_parameter_setting_screen shares code with that of
   c_variant_editing_screen in the original. */
class c_variant_parameter_setting_screen : public c_screen_with_menu
{
public:
	c_variant_parameter_setting_screen(long a, long b, word user_flags);

	/* shows the setting's title and description */
	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_variant_parameter_setting_list list;
};

// Shows the setting's name and the name of its present value.
// @retail 0x2c7c56
void c_variant_category_options_list::v20(c_ui_widget *item, long unused)
{
	long datum_index = widget_item(item)->datum_index;

	if (datum_index != NONE)
	{
		s_variant_category_option_datum *datum = (s_variant_category_option_datum *)record_pool_lookup(data, datum_index);
		c_ui_widget *name_text = item->find_child(6, 0, false);
		c_ui_widget *value_text = item->find_child(6, 1, false);

		if (datum && datum->value && ((s_variant_setting_definition *)datum->value)->string_list_index != NONE)
		{
			if (name_text)
			{
				s_variant_setting_definition *definition = (s_variant_setting_definition *)datum->value;
				word name[0x100];

				name[0] = 0;
				localized_text_copy(definition->string_list_index, definition->name_string_id, name);
				name_text->widget_get_text_buffer()->set_text(name);
			}
			if (value_text)
			{
				s_game_variant buffer;
				s_game_variant *variant = variant_settings_get_variant(alternate, &buffer);
				long value = game_variant_read_menu_option(variant, *datum->value);
				s_variant_setting_definition *definition = (s_variant_setting_definition *)datum->value;
				s_variant_setting_option *option = (s_variant_setting_option *)game_variant_setting_find_option((s_game_variant_setting_definition *)definition, value);
				word text[0x100];

				text[0] = 0;
				if (option)
				{
					localized_text_copy(definition->string_list_index, option->string_handle, text);
				}
				value_text->widget_get_text_buffer()->set_text(text);
			}
		}
	}
}

// @retail 0x2c7f1d
c_variant_parameter_setting_list::c_variant_parameter_setting_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_variant_parameter_setting_list::handle_item)
{
	setting_index = NONE;
	definition = 0;
	alternate = false;
}

// @retail 0x2c7f7f
void c_variant_parameter_setting_list::v17()
{
	definition = (s_variant_setting_definition *)game_variant_settings_find_setting(setting_index);
	if (definition && definition->option_count > 0)
	{
		data = user_interface_data_new("variant parameter setting list", definition->option_count, 8);
		record_pool_activate(data);
		for (long i = 0; i < data->maximum_count; i++)
		{
			s_variant_setting_option *option = &definition->options[i];

			((s_variant_setting_datum *)data->data)[record_pool_allocate(data) & 0xffff].option = option;
		}
		delegate_register(&item_handlers, &handler);
	}
	else
	{
		data = user_interface_data_new("EMPTY variant parameter setting list", 1, 8);
		record_pool_activate(data);
		((s_variant_setting_datum *)data->data)[record_pool_allocate(data) & 0xffff].option = 0;
	}
	((c_widget *)this)->c_widget::v1();
}

// Each option takes its label from the string list of the setting it belongs to.
// @retail 0x2c803b
void c_variant_parameter_setting_list::v20(c_ui_widget *item, long unused)
{
	long datum_index = widget_item(item)->datum_index;

	if (datum_index != NONE)
	{
		s_variant_setting_datum *datum = (s_variant_setting_datum *)record_pool_lookup(data, datum_index);
		c_ui_widget *text = item->find_child(6, 0, false);

		if (definition && definition->string_list_index != NONE && datum && text && datum->option)
		{
			word buffer[0x100];

			buffer[0] = 0;
			localized_text_copy(definition->string_list_index, datum->option->string_handle, buffer);
			text->widget_get_text_buffer()->set_text(buffer);
		}
	}
}

// @retail 0x2c80c6
void c_variant_parameter_setting_list::select_current_value()
{
	s_game_variant buffer;
	s_game_variant *variant = variant_settings_get_variant(alternate, &buffer);

	if (variant)
	{
		long value = game_variant_read_menu_option(variant, setting_index);
		s_list_item_iterator iterator;

		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.iterator.data = data;
		while (list_item_iterator_next(&iterator))
		{
			s_variant_setting_option *option = ((s_variant_setting_datum *)iterator.item)->option;

			if (option && option->value == value)
			{
				select_datum(iterator.iterator.datum_index);
				break;
			}
		}
	}
}

/* Opens the category with the rules of the session variant's game type, as squad_settings_open_variant_rules
   does. */
static __forceinline void open_game_engine_settings(long variant_engine, s_controller_reference **controller)
{
	long type;

	switch (variant_engine)
	{
	case 1:
		type = 0x16;
		break;
	case 2:
		type = 0x17;
		break;
	case 3:
		type = 0x18;
		break;
	case 4:
		type = 0x19;
		break;
	case 7:
		type = 0x1c;
		break;
	case 8:
		type = 0x1d;
		break;
	case 9:
		type = 0x1e;
		break;
	default:
		return;
	}
	variant_category_screen_open(type, 3, 4, 1 << (*controller)->controller_index);
}

// Gives the setting the chosen value. A change to the session's variant is sent to the session, and the
// category with the rules of its game type opens again.
// @retail 0x2c8159
void c_variant_parameter_setting_list::handle_item(s_controller_reference **controller, long *item)
{
	s_variant_setting_datum *datum = (s_variant_setting_datum *)record_pool_lookup(data, *item);

	if (datum && datum->option)
	{
		s_game_variant buffer;
		s_game_variant *variant = variant_settings_get_variant(alternate, &buffer);

		if (variant)
		{
			game_variant_set_setting(setting_index, variant, datum->option->value);
			if (alternate)
			{
				session_lobby_set_variant(variant);
				open_game_engine_settings(variant->engine_type, controller);
			}
		}
	}
	get_screen()->start_animation(3);
}

// @retail 0x2c8252
c_variant_parameter_setting_screen::c_variant_parameter_setting_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0xdf, a, b, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2c8287
void c_variant_parameter_setting_screen::v19()
{
	word buffer[0x100];
	c_ui_widget *title = find_child(6, 0, false);
	c_ui_widget *description = find_child(6, 2, false);
	long setting_index = list.setting_index;
	s_variant_setting_definition *definition = (s_variant_setting_definition *)game_variant_settings_find_setting(setting_index);

	if (definition)
	{
		long string_list = definition->string_list_index;
		if (string_list != NONE)
		{
			if (title)
			{
				buffer[0] = 0;
				localized_text_copy(string_list, definition->title_string_id, buffer);
				title->widget_get_text_buffer()->set_text(buffer);
			}
			if (description)
			{
				buffer[0] = 0;
				localized_text_copy(definition->string_list_index, definition->description_string_id, buffer);
				description->widget_get_text_buffer()->set_text(buffer);
			}
		}
	}
	list.select_current_value();
	c_ui_screen::v19();
}

// Sets whose variant a new setting screen edits and starts the screen with its parameters.
// @retail 0x2c8349
void variant_setting_screen_setup(c_variant_parameter_setting_screen *screen, bool m6c, s_screen_parameters *parameters, bool alternate)
{
	screen->is_heap_allocated = m6c;
	screen->list.alternate = alternate;
	screen->screen_queue_in_window(parameters);
}

// Creates the screen that chooses the value of a setting of the variant being edited.
// @retail 0x2c8362
c_ui_screen *__stdcall variant_setting_screen_load(s_screen_parameters *parameters)
{
	c_variant_parameter_setting_screen *screen = new c_variant_parameter_setting_screen(parameters->a, parameters->b, parameters->user_flags);

	variant_setting_screen_setup(screen, true, parameters, false);
	return screen;
}

// Creates the screen that chooses the value of a setting for the variant of the session.
// @retail 0x2c83a4
c_ui_screen *__stdcall variant_setting_screen_load_session(s_screen_parameters *parameters)
{
	c_variant_parameter_setting_screen *screen = new c_variant_parameter_setting_screen(parameters->a, parameters->b, parameters->user_flags);

	variant_setting_screen_setup(screen, true, parameters, true);
	return screen;
}

// @retail 0x2c7ab3
screen_load_proc c_variant_parameter_setting_screen::get_load_proc()
{
	return list.alternate ? variant_setting_screen_load_session : variant_setting_screen_load;
}

bool player_model_is_valid(byte *model);

/* ---- the player's appearance ---- */

/* A screen that changes the profile being edited while the user moves through its list. It keeps a copy of
   the settings from before, and B or back puts them back. */
class c_profile_setting_screen : public c_screen_with_menu
{
public:
	c_profile_setting_screen(long screen_id, long a, long b, word user_flags, void *list);

	virtual bool v10(s_widget_event *event);
	virtual screen_load_proc get_load_proc() = 0;

	bool changed;
	byte unknown615[3];
	dword settings[0x78];
};

// @retail 0x2c87be abstract
c_profile_setting_screen::c_profile_setting_screen(long screen_id, long a, long b, word user_flags, void *list) :
	c_screen_with_menu(screen_id, a, b, user_flags, list),
	changed(true)
{
	memcpy(settings, &g_window_manager.profile_edit.settings, sizeof(settings));
}

// @retail 0x2c87fe
bool c_profile_setting_screen::v10(s_widget_event *event)
{
    if (event->type == 5)
    {
        switch (event->param)
        {
        case 1:
        case 13:
            if (changed)
                memcpy(&g_window_manager.profile_edit.settings, settings, sizeof(g_window_manager.profile_edit.settings));
            break;
        }
    }

    // Written this way to match the original's code.
    bool result = c_ui_screen::v10(event);
    bool const &handled = result;

    return handled;
}

/* the choice of the emblem's foreground (mode 0) or background (mode 1) */
class c_player_emblem_screen : public c_profile_setting_screen
{
public:
	c_player_emblem_screen(long a, long b, word user_flags, long mode);

	/* keeps the focused emblem and shows it */
	virtual void v3();
	virtual bool v10(s_widget_event *event);
	/* focuses the emblem the profile has */
	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_choose_emblem_list list;
	long mode;
};

// Creates the screen that chooses the foreground of the player's emblem.
// @retail 0x2c8858
c_ui_screen *__stdcall emblem_foreground_screen_load(s_screen_parameters *parameters)
{
	c_player_emblem_screen *screen = new c_player_emblem_screen(parameters->a, parameters->b, parameters->user_flags, 0);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen that chooses the background of the player's emblem.
// @retail 0x2c8896
c_ui_screen *__stdcall emblem_background_screen_load(s_screen_parameters *parameters)
{
	c_player_emblem_screen *screen = new c_player_emblem_screen(parameters->a, parameters->b, parameters->user_flags, 1);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

/* the screen id of each kind of emblem */
static __forceinline long emblem_screen_id(long mode)
{
	long screen_id;

	switch (mode)
	{
	case 0:
		screen_id = 0x31;
		break;
	case 1:
		screen_id = 0xe9;
		break;
	default:
		__assume(0);
	}
	return screen_id;
}

// @retail 0x2c88d5
c_player_emblem_screen::c_player_emblem_screen(long a, long b, word user_flags, long mode) :
	c_profile_setting_screen(emblem_screen_id(mode), a, b, user_flags, &list),
	list(user_flags, mode),
	mode(mode)
{
}

// X toggles the emblem flag only on the foreground screen.
// @retail 0x2cb1d4
bool c_player_emblem_screen::v10(s_widget_event *event)
{
    bool result;
	switch (event->type)
	{
	case 5:
		switch (event->param)
		{
		case 2:
			if (mode == 0)
			{
				g_window_manager.profile_edit.settings.flag ^= true;
                result = true;
                goto done;
			}
			break;
		}
		break;
	}
	result = c_profile_setting_screen::v10(event);
done:
    return result;
}

// @retail 0x2c8920
screen_load_proc c_player_emblem_screen::get_load_proc()
{
	screen_load_proc result;

	switch (mode)
	{
	case 0:
		result = emblem_foreground_screen_load;
		break;
	case 1:
		result = emblem_background_screen_load;
		break;
	default:
		__assume(0);
	}
	return result;
}

// @retail 0x2c8936 deleting c_player_emblem_screen
// @retail 0x2c8a7a destructor c_player_emblem_screen

struct s_picture_widget_view;
void emblem_widget_set_appearance(s_picture_widget_view *widget, short b, short a, void const *bounds);

// @retail 0x2cb174
void c_player_emblem_screen::v3()
{
	if (!ANIMATION_FLAG(animation, 1))
	{
		long datum = list.get_focused_datum();
		s_picture_widget_view *emblem;

		if (datum != NONE)
		{
			switch (mode)
			{
			case 0:
				g_window_manager.profile_edit.settings.emblems[0] = (byte)datum;
				break;
			case 1:
				g_window_manager.profile_edit.settings.emblems[1] = (byte)datum;
				break;
			default:
				__assume(0);
			}
		}
		emblem = (s_picture_widget_view *)find_child(9, 0, false);
		if (emblem)
		{
			emblem_widget_set_appearance(emblem, NONE, NONE, g_window_manager.profile_edit.settings.colors);
		}
	}
	c_ui_widget::v3();
}

// @retail 0x2cb144
void c_player_emblem_screen::v19()
{
	byte emblem;

	switch (mode)
	{
	case 0:
		emblem = g_window_manager.profile_edit.settings.emblems[0];
		break;
	case 1:
		emblem = g_window_manager.profile_edit.settings.emblems[1];
		break;
	default:
		__assume(0);
	}
	list.select_item(emblem);
	c_ui_screen::v19();
}

// Returns the load procedure of the screen for one of the four player colors, or null.
// @retail 0x2c89db
screen_load_proc player_color_screen_get_loader(long index)
{
	screen_load_proc result = 0;

	switch (index)
	{
	case 0:
		result = player_color_screen_load_first;
		break;
	case 1:
		result = player_color_screen_load_second;
		break;
	case 2:
		result = player_color_screen_load_third;
		break;
	case 3:
		result = player_color_screen_load_fourth;
		break;
	}
	return result;
}

/* the choice of one of the four player colors; index tells which */
class c_player_color_screen : public c_profile_setting_screen
{
public:
	c_player_color_screen(long a, long b, word user_flags);
	virtual void v3();

	/* focuses the color the profile has */
	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_choose_player_color_list list;
	long index;
};

// Creates the screen that chooses one of the four player colors, given by its index.
// @retail 0x2c8954
c_ui_screen *player_color_screen_create(s_screen_parameters *parameters, long index)
{
	c_player_color_screen *screen = new c_player_color_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->index = index;
	screen->list.color_slot_index = index;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen that chooses the first of the four player colors.
// @retail 0x2c8998
c_ui_screen *__stdcall player_color_screen_load_first(s_screen_parameters *parameters)
{
	return player_color_screen_create(parameters, 0);
}

// Creates the screen that chooses the second of the four player colors.
// @retail 0x2c89a8
c_ui_screen *__stdcall player_color_screen_load_second(s_screen_parameters *parameters)
{
	return player_color_screen_create(parameters, 1);
}

// Creates the screen that chooses the third of the four player colors.
// @retail 0x2c89b9
c_ui_screen *__stdcall player_color_screen_load_third(s_screen_parameters *parameters)
{
	return player_color_screen_create(parameters, 2);
}

// Creates the screen that chooses the fourth of the four player colors.
// @retail 0x2c89ca
c_ui_screen *__stdcall player_color_screen_load_fourth(s_screen_parameters *parameters)
{
	return player_color_screen_create(parameters, 3);
}

// Lets a player pick one of the four colors of the profile and shows it on the models.
// @retail 0x2c8a02
c_player_color_screen::c_player_color_screen(long a, long b, word user_flags) :
	c_profile_setting_screen(0x32, a, b, user_flags, &list),
	list(user_flags)
{
	list.color_slot_index = 0;
}

// @retail 0x2c8a6f
screen_load_proc c_player_color_screen::get_load_proc()
{
	return player_color_screen_get_loader(index);
}

// The original checks the first color here, whichever of the four the screen is for.
// @retail 0x2c8a3d
void c_player_color_screen::v19()
{
	char color = (char)g_window_manager.profile_edit.settings.colors[0];

	if (color >= -1 && color < 18)
	{
		list.select_item((char)g_window_manager.profile_edit.settings.colors[index]);
	}
	c_ui_screen::v19();
}

/* the choice of the player's model */
class c_player_model_screen : public c_profile_setting_screen
{
public:
	c_player_model_screen(long a, long b, word user_flags);

	/* keeps the focused model */
	virtual void v3();
	/* focuses the model the profile has */
	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_choose_model_list list;
};

// Creates the screen that chooses the player's model.
// @retail 0x2c8a8f
c_ui_screen *__stdcall player_model_screen_load(s_screen_parameters *parameters)
{
	c_player_model_screen *screen = new c_player_model_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2c8acb
c_player_model_screen::c_player_model_screen(long a, long b, word user_flags) :
	c_profile_setting_screen(0x34, a, b, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2c8aff
screen_load_proc c_player_model_screen::get_load_proc()
{
	return player_model_screen_load;
}

// @retail 0x2c8b32 deleting c_player_model_screen
// @retail 0x2c8b50 destructor c_player_model_screen

// @retail 0x2cb4e2
void c_player_model_screen::v3()
{
	if (!ANIMATION_FLAG(animation, 1))
	{
		g_window_manager.profile_edit.settings.model = (byte)list.get_focused_datum();
	}
	c_ui_widget::v3();
}

// @retail 0x2c8b05
void c_player_model_screen::v19()
{
	if (player_model_is_valid(&g_window_manager.profile_edit.settings.model))
	{
		list.select_item((char)g_window_manager.profile_edit.settings.model);
	}
	c_ui_screen::v19();
}

/* ---- the settings menus ---- */

/* a player's profile, as player_slot_get_profile copies it */
struct s_player_profile
{
	dword data[0x78];
};

void player_slot_get_profile(long index, s_player_profile *profile, long *profile_index);

/* the screens of the controller settings */
c_ui_screen *__stdcall thumbstick_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall look_sensitivity_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall invert_look_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall button_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall auto_level_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall vibration_settings_screen_load(s_screen_parameters *parameters);

/* opens a screen for these controllers in channel 3 */
c_ui_screen *window_manager_open_channel_3_screen(word user_flags, long load);

// @retail 0x2c5b35
c_xbox_live_appear_offline_list::c_xbox_live_appear_offline_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_xbox_live_appear_offline_list::handle_item)
{
	data = user_interface_data_new("xbox live appear offline list", 2, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Item 0 stands for appearing offline, item 1 for appearing online. The setting comes from the profile being
// edited or, without one, from the controller's own profile.
// @retail 0x2c5bc5
void c_xbox_live_appear_offline_list::v1()
{
	((c_widget *)this)->c_widget::v9();
	if (g_window_manager.profile_edit.profile_index == NONE)
	{
		s_player_profile profile;
		long profile_index;

		player_slot_get_profile(get_controller_index(), &profile, &profile_index);
		select_item(((s_player_profile_settings *)&profile)->appear_offline == 0);
	}
	else
	{
		select_item(g_window_manager.profile_edit.settings.appear_offline == 0);
	}
}

// @retail 0x2c5c23
void c_xbox_live_appear_offline_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->datum_index))
		{
		case 0:
			string_handle = 0x7000183;
			break;
		case 1:
			string_handle = 0x8000184;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// Changes the setting and saves the profile. If the controller's profile was being edited, the edit goes on
// with the saved settings. If another profile is being edited, only that edit changes and nothing is saved.
// @retail 0x2c5c63
void c_xbox_live_appear_offline_list::handle_item(s_controller_reference **controller, long *item)
{
	short index = *(short *)item;
	long controller_index = (*controller)->controller_index;
	c_xbox_live_appear_offline_list *list = this;
	bool end_edit = true;
	bool begin_edit = true;
	s_player_profile profile;
	long profile_index;

	player_slot_get_profile(controller_index, &profile, &profile_index);
	if (g_window_manager.profile_edit.profile_index == NONE)
	{
		profile_edit_begin(controller_index, (s_player_profile_settings *)&profile, profile_index);
		begin_edit = false;
	}
	else if (g_window_manager.profile_edit.profile_index != profile_index)
	{
		end_edit = false;
	}
	switch (index)
	{
	case 0:
		g_window_manager.profile_edit.settings.appear_offline = true;
		break;
	case 1:
		g_window_manager.profile_edit.settings.appear_offline = false;
		break;
	}
	if (end_edit)
	{
		profile_edit_end();
		if (begin_edit)
		{
			controller_index = (*controller)->controller_index;
			player_slot_get_profile(controller_index, &profile, &profile_index);
			profile_edit_begin(controller_index, (s_player_profile_settings *)&profile, profile_index);
		}
	}
	window_manager_go_back(list->v11(), list->v12());
}

// @retail 0x230573 deleting c_xbox_live_appear_offline_list
// @retail 0x1474b2 destructor c_xbox_live_appear_offline_list

// @retail 0x2c84b8
c_controller_settings_edit_list::c_controller_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_controller_settings_edit_list::handle_item)
{
	data = user_interface_data_new("controller settings edit list", 6, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Opens the screen of the chosen setting. The reference to the controller mask is there to match the
// original's code.
// @retail 0x2c8719
void c_controller_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	byte *found = record_pool_lookup(data, *item);
	byte *const &kept = found;

	if (kept)
	{
		short index = *(short *)item;
		s_screen_parameters parameters;

		parameters.field_c = 0;
		long const &controller_mask = 1 << (*controller)->controller_index;
		screen_parameters_initialize((s_message *)&parameters, 0, 0, controller_mask, 5, 4, 0);
		switch (index)
		{
		case 0:
			parameters.load = thumbstick_settings_screen_load;
			break;
		case 1:
			parameters.load = button_settings_screen_load;
			break;
		case 2:
			parameters.a = 3;
			parameters.load = look_sensitivity_settings_screen_load;
			break;
		case 3:
			parameters.a = 3;
			parameters.load = invert_look_settings_screen_load;
			break;
		case 4:
			parameters.a = 3;
			parameters.load = auto_level_settings_screen_load;
			break;
		default:
			parameters.a = 3;
			parameters.load = vibration_settings_screen_load;
			break;
		}
		if (parameters.load)
		{
			parameters.load(&parameters);
		}
	}
}

// @retail 0x2c8b65
c_multiplayer_settings_edit_list::c_multiplayer_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_multiplayer_settings_edit_list::handle_item)
{
	data = user_interface_data_new("multiplayer settings edit list", 7, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Opens the model picker, one of four color pickers or the foreground or background emblem picker.
// @retail 0x2c8cfc
void c_multiplayer_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	if (record_pool_lookup(data, *item))
	{
		switch (*(short *)item)
		{
		case 0:
			window_manager_open_channel_3_screen(1 << (*controller)->controller_index, (long)player_model_screen_load);
			break;
		case 1:
			window_manager_open_channel_3_screen(1 << (*controller)->controller_index, (long)player_color_screen_load_first);
			break;
		case 2:
			window_manager_open_channel_3_screen(1 << (*controller)->controller_index, (long)player_color_screen_load_second);
			break;
		case 3:
			window_manager_open_channel_3_screen(1 << (*controller)->controller_index, (long)player_color_screen_load_third);
			break;
		case 4:
			window_manager_open_channel_3_screen(1 << (*controller)->controller_index, (long)player_color_screen_load_fourth);
			break;
		case 5:
			window_manager_open_channel_3_screen(1 << (*controller)->controller_index, (long)emblem_foreground_screen_load);
			break;
		default:
			window_manager_open_channel_3_screen(1 << (*controller)->controller_index, (long)emblem_background_screen_load);
			break;
		}
	}
}

// @retail 0x2bb731 deleting c_multiplayer_settings_edit_list
// @retail 0x2b783c destructor c_multiplayer_settings_edit_list

/* ---- the settings edit lists: each item sets one of the edited profile's settings, then the list's window
   goes back; with saves_on_selection the profile is saved at once ---- */

void voice_apply_player_voice_mask(long voice_mask, long controller_index);
void voice_set_port_state(long controller_index, long voice_through_tv);
bool player_model_is_valid(byte *model);

// @retail 0x2c5dca deleting c_voice_mask_list

// @retail 0x2c5d34
c_voice_mask_list::c_voice_mask_list(word user_flags) :
	c_ui_item_list(user_flags),
	saves_on_selection(false),
	handler(this, (list_item_method)&c_voice_mask_list::handle_item)
{
	data = user_interface_data_new("voice mask list", 2, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c5de8
void c_voice_mask_list::v1()
{
	((c_widget *)this)->c_widget::v9();
	select_item((short)g_window_manager.profile_edit.settings.voice_mask);
}

// @retail 0x2c5e02
void c_voice_mask_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->datum_index))
		{
		case 0:
			string_handle = 0x400021c;
			break;
		case 1:
			string_handle = 0x9000303;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// Item 0 is no voice mask, item 1 the anonymous one.
// @retail 0x2c5e42
void c_voice_mask_list::handle_item(s_controller_reference **controller, long *item)
{
	switch (*(short *)item)
	{
	case 0:
		g_window_manager.profile_edit.settings.voice_mask = 0;
		break;
	case 1:
		g_window_manager.profile_edit.settings.voice_mask = 1;
		break;
	}
	if (saves_on_selection)
	{
		profile_edit_save();
	}
	voice_apply_player_voice_mask(g_window_manager.profile_edit.settings.voice_mask, (*controller)->controller_index);
	window_manager_go_back(v11(), v12());
}

// @retail 0x2b8cb1 deleting c_voice_through_tv_list

// @retail 0x2c5ea7
c_voice_through_tv_list::c_voice_through_tv_list(word user_flags) :
	c_ui_item_list(user_flags),
	saves_on_selection(false),
	handler(this, (list_item_method)&c_voice_through_tv_list::handle_item)
{
	data = user_interface_data_new("voice through tv list", 4, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c5f3c
void c_voice_through_tv_list::v1()
{
	((c_widget *)this)->c_widget::v9();
	select_item((short)g_window_manager.profile_edit.settings.voice_through_tv);
}

// @retail 0x2c5f56
void c_voice_through_tv_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->datum_index))
		{
		case 0:
			string_handle = 0xd000304;
			break;
		case 1:
			string_handle = 0x25000305;
			break;
		case 2:
			string_handle = 0x21000306;
			break;
		case 3:
			string_handle = 0xe000307;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// The items are 0 headset or speakers as available, 1 speakers, 2 headset and 3 off (see
// voice_set_port_state).
// @retail 0x2c5fab
void c_voice_through_tv_list::handle_item(s_controller_reference **controller, long *item)
{
	switch (*(short *)item)
	{
	case 0:
		g_window_manager.profile_edit.settings.voice_through_tv = 0;
		break;
	case 1:
		g_window_manager.profile_edit.settings.voice_through_tv = 1;
		break;
	case 2:
		g_window_manager.profile_edit.settings.voice_through_tv = 2;
		break;
	case 3:
		g_window_manager.profile_edit.settings.voice_through_tv = 3;
		break;
	}
	if (saves_on_selection)
	{
		profile_edit_save();
	}
	voice_set_port_state((*controller)->controller_index, g_window_manager.profile_edit.settings.voice_through_tv);
	window_manager_go_back(v11(), v12());
}

// @retail 0x2c602e
c_thumbstick_settings_edit_list::c_thumbstick_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	saves_on_selection(false),
	handler(this, (list_item_method)&c_thumbstick_settings_edit_list::handle_item)
{
	data = user_interface_data_new("thumbstick settings edit list", 4, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c60c3
void c_thumbstick_settings_edit_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->datum_index))
		{
		case 0:
			string_handle = 0x7000001;
			break;
		case 1:
			string_handle = 0x80002f5;
			break;
		case 2:
			string_handle = 0x60002f6;
			break;
		case 3:
			string_handle = 0xf0002f7;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// An unknown thumbstick layout falls back to the first layout.
// @retail 0x2c6118
void c_thumbstick_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	byte layout;

	switch (*(short *)item)
	{
	case 0:
		layout = 0;
		break;
	case 1:
		layout = 1;
		break;
	case 2:
		layout = 2;
		break;
	case 3:
		layout = 3;
		break;
	default:
		layout = 0;
		break;
	}
	g_window_manager.profile_edit.settings.thumbstick_layout = layout;
	if (saves_on_selection)
	{
		profile_edit_save();
	}
	window_manager_go_back(v11(), v12());
}

// @retail 0x2c61ce
c_look_sensitivity_settings_edit_list::c_look_sensitivity_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	saves_on_selection(false),
	handler(this, (list_item_method)&c_look_sensitivity_settings_edit_list::handle_item)
{
	data = user_interface_data_new("look sensitivity settings edit list", 10, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c6264
void c_look_sensitivity_settings_edit_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)(widget_item(widget)->datum_index + 1))
		{
		case 1:
			string_handle = 0x120003cf;
			break;
		case 2:
			string_handle = 0x120003d0;
			break;
		case 3:
			string_handle = 0x120003d1;
			break;
		case 4:
			string_handle = 0x120003d2;
			break;
		case 5:
			string_handle = 0x120003d3;
			break;
		case 6:
			string_handle = 0x120003d4;
			break;
		case 7:
			string_handle = 0x120003d5;
			break;
		case 8:
			string_handle = 0x120003d6;
			break;
		case 9:
			string_handle = 0x120003d7;
			break;
		case 10:
			string_handle = 0x130003d8;
			break;
		default:
			string_handle = 0;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// The sensitivity runs from 1 to 10, one more than the index of the item.
// @retail 0x2c630e
void c_look_sensitivity_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	long sensitivity = *(short *)item + 1;
	byte value;

	if (sensitivity < 1)
	{
		value = 1;
	}
	else if (sensitivity > 10)
	{
		value = 10;
	}
	else
	{
		value = (byte)sensitivity;
	}
	g_window_manager.profile_edit.settings.look_sensitivity = value;
	if (saves_on_selection)
	{
		profile_edit_save();
	}
	window_manager_go_back(v11(), v12());
}

// @retail 0x2c635b
c_invert_look_settings_edit_list::c_invert_look_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	saves_on_selection(false),
	handler(this, (list_item_method)&c_invert_look_settings_edit_list::handle_item)
{
	data = user_interface_data_new("invert look settings edit list", 2, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c63f1
void c_invert_look_settings_edit_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->datum_index))
		{
		case 0:
			string_handle = 0x6000308;
			break;
		case 1:
			string_handle = 0x7000309;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// Item 0 inverts the look, item 1 does not.
// @retail 0x2c6431
void c_invert_look_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	bool invert;
	switch (*(short *)item)
	{
	case 0:
		invert = true;
		break;
	case 1:
		invert = false;
		break;
	default:
		__assume(0);
	}
	if (invert)
		g_window_manager.profile_edit.settings.controller_flags.invert_look = true;
	else
		g_window_manager.profile_edit.settings.controller_flags.invert_look = false;
	if (saves_on_selection)
	{
		profile_edit_save();
	}
	window_manager_go_back(v11(), v12());
}

// @retail 0x2c647d
c_button_settings_edit_list::c_button_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	saves_on_selection(false),
	handler(this, (list_item_method)&c_button_settings_edit_list::handle_item)
{
	data = user_interface_data_new("button settings edit list", 4, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c6512
void c_button_settings_edit_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->datum_index))
		{
		case 0:
			string_handle = 0x7000001;
			break;
		case 1:
			string_handle = 0x90003e4;
			break;
		case 2:
			string_handle = 0x50003e5;
			break;
		case 3:
			string_handle = 0xb0003e6;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// An unknown button layout falls back to the first layout.
// @retail 0x2c6567
void c_button_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	byte layout;

	switch (*(short *)item)
	{
	case 0:
		layout = 0;
		break;
	case 1:
		layout = 1;
		break;
	case 2:
		layout = 2;
		break;
	case 3:
		layout = 3;
		break;
	default:
		layout = 0;
		break;
	}
	g_window_manager.profile_edit.settings.button_layout = layout;
	if (saves_on_selection)
	{
		profile_edit_save();
	}
	window_manager_go_back(v11(), v12());
}

// @retail 0x2c661f
c_auto_level_settings_edit_list::c_auto_level_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	saves_on_selection(false),
	handler(this, (list_item_method)&c_auto_level_settings_edit_list::handle_item)
{
	data = user_interface_data_new("auto level settings edit list", 2, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

/* the original shares this code with c_invert_look_settings_edit_list's */
void c_auto_level_settings_edit_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->datum_index))
		{
		case 0:
			string_handle = 0x6000308;
			break;
		case 1:
			string_handle = 0x7000309;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// Item 0 turns the automatic levelling on, item 1 off.
// @retail 0x2c66b5
void c_auto_level_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	bool auto_level;
	switch (*(short *)item)
	{
	case 0:
		auto_level = true;
		break;
	case 1:
		auto_level = false;
		break;
	default:
		__assume(0);
	}
	if (auto_level)
		g_window_manager.profile_edit.settings.controller_flags.auto_level = true;
	else
		g_window_manager.profile_edit.settings.controller_flags.auto_level = false;
	if (saves_on_selection)
	{
		profile_edit_save();
	}
	window_manager_go_back(v11(), v12());
}

// @retail 0x2c6701
c_vibration_settings_edit_list::c_vibration_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	saves_on_selection(false),
	handler(this, (list_item_method)&c_vibration_settings_edit_list::handle_item)
{
	data = user_interface_data_new("vibration settings edit list", 2, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c6797
void c_vibration_settings_edit_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->datum_index))
		{
		case 0:
			string_handle = 0x2000181;
			break;
		case 1:
			string_handle = 0x3000182;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// Item 0 enables vibration and item 1 disables it. The input code reads the vibration bit as
// vibration_disabled for signed-in players.
// @retail 0x2c67d7
void c_vibration_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	bool vibration;
	switch (*(short *)item)
	{
	case 0:
		vibration = false;
		break;
	case 1:
		vibration = true;
		break;
	default:
		vibration = true;
		break;
	}
	if (vibration)
		g_window_manager.profile_edit.settings.controller_flags.vibration = true;
	else
		g_window_manager.profile_edit.settings.controller_flags.vibration = false;
	if (saves_on_selection)
	{
		profile_edit_save();
	}
	window_manager_go_back(v11(), v12());
}

// @retail 0x2b52b7 deleting c_subtitle_setting_list

// @retail 0x2c8ded
c_subtitle_setting_list::c_subtitle_setting_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_subtitle_setting_list::handle_item)
{
	data = user_interface_data_new("subtitle setting list", 3, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// An unknown subtitle setting selects the default language rule.
// @retail 0x2c8e7d
void c_subtitle_setting_list::v1()
{
	short item;

	((c_widget *)this)->c_widget::v9();
	item = 0;
	switch (g_window_manager.profile_edit.settings.subtitles)
	{
	case 0:
		item = 0;
		break;
	case 1:
		item = 1;
		break;
	case 2:
		item = 2;
		break;
	}
	select_item(item);
}

// @retail 0x2c8eaa
void c_subtitle_setting_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->datum_index))
		{
		case 0:
			string_handle = 0x7000001;
			break;
		case 1:
			string_handle = 0x2000181;
			break;
		case 2:
			string_handle = 0x3000182;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// For cutscenes, 0 requests subtitles when the map and game languages differ, 1 always requests them
// and 2 never requests them. Any signed-in player's request is enough.
// @retail 0x2c8ef5
void c_subtitle_setting_list::handle_item(s_controller_reference **controller, long *item)
{
	byte subtitles = 0;

	switch (*(short *)item)
	{
	case 0:
		subtitles = 0;
		break;
	case 1:
		subtitles = 1;
		break;
	case 2:
		subtitles = 2;
		break;
	}
	g_window_manager.profile_edit.settings.subtitles = subtitles;
	window_manager_go_back(v11(), v12());
}

// @retail 0x2b4bd2 deleting c_choose_player_color_list

bool bit_vector_has_bit(const dword *flags, long bit);

// Lists the emblems that can be chosen, each with its own number as its index.
// @retail 0x2cb018
c_choose_emblem_list::c_choose_emblem_list(word user_flags, long mode) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_choose_emblem_list::handle_item),
	mode(mode)
{
	dword available[2];

	data = user_interface_data_new("choose emblem list", 64, 4);
	record_pool_activate(data);
	player_emblem_get_available_mask(available, this->mode);
	for (long i = 0; i < data->maximum_count; i++)
	{
		if (bit_vector_has_bit(available, i))
		{
			record_pool_allocate_at_index(data, i);
		}
	}
	delegate_register(&item_handlers, &handler);
}

// The same item number selects a foreground in mode 0 and a background in mode 1.
// @retail 0x2cb102
void c_choose_emblem_list::handle_item(s_controller_reference **controller, long *item)
{
	short emblem = *(short *)item;

	switch (mode)
	{
	case 0:
		g_window_manager.profile_edit.settings.emblems[0] = (byte)emblem;
		break;
	case 1:
		g_window_manager.profile_edit.settings.emblems[1] = (byte)emblem;
		break;
	default:
		__assume(0);
	}
	window_manager_go_back(v11(), v12());
}

/* ---- the custom game maps list ---- */

s_record_pool *level_get_multiplayer_list();
long level_last_campaign_map(long key0);
long player_slots_get_furthest_level();
struct s_entry_c;
s_entry_c *level_find_multiplayer_map(long key);
struct s_localized_short_name;
wchar_t *localized_short_name_get(s_localized_short_name *definition);
void ui_preload_bitmap_group(long tag_index);
bool session_lobby_set_map(long campaign_id, long map_id);
bool data_datum_iterator_next(s_data_datum_iterator *iterator);

/* an entry of the level catalog's lists: a map's id and whether it is downloaded content */
struct s_map_entry
{
	short salt;
	bool downloaded;
	byte unknown03;
	long map_id;
};

/* the start of a multiplayer map's definition */
struct s_map_definition
{
	long map_id;
	byte unknown04[4];
	long bitmap_tag_index;
};


// Preloads pictures for listed maps. Downloaded maps appear if a signed-in player has
// reached the last map of campaign 1 or if the campaign has no maps.
// @retail 0x2c9928
c_custom_game_maps_list::c_custom_game_maps_list(word user_flags) :
	c_ui_item_list(user_flags),
	coop(false),
	handler(this, (list_item_method)&c_custom_game_maps_list::handle_item)
{
	s_record_pool *maps = level_get_multiplayer_list();
	bool all_maps;
	s_list_item_iterator iterator;

	data = user_interface_data_new("custom game maps", maps->high_water_index, 8);
	record_pool_activate(data);
	all_maps = false;
	if (player_slots_get_furthest_level() >= level_last_campaign_map(1))
	{
		all_maps = true;
	}
	iterator.iterator.index = NONE;
	iterator.iterator.datum_index = NONE;
	iterator.iterator.data = maps;
	while (list_item_iterator_next(&iterator))
	{
		s_map_entry *entry = (s_map_entry *)iterator.item;

		if (!entry->downloaded || all_maps)
		{
			s_map_entry *item = &((s_map_entry *)data->data)[record_pool_allocate(data) & 0xffff];
			s_map_definition *map = (s_map_definition *)level_find_multiplayer_map(entry->map_id);

			item->downloaded = entry->downloaded;
			item->map_id = entry->map_id;
			if (map && map->bitmap_tag_index != NONE)
			{
				ui_preload_bitmap_group(map->bitmap_tag_index);
			}
		}
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c9a3a deleting c_custom_game_maps_list
// @retail 0x2bb3a2 destructor c_custom_game_maps_list

/* Focuses the map chosen last. The preference is read twice to match the original's code. */
// @retail 0x2c9a73
void c_custom_game_maps_list::select_last_map()
{
	long map_id = global_preferences_globals.current.last_map_id;

	if (global_preferences_globals.current.last_map_id != NONE)
	{
		s_data_datum_iterator iterator;

		iterator.index = NONE;
		iterator.datum_index = NONE;
		iterator.data = data;
		while (data_datum_iterator_next(&iterator))
		{
			if (((s_map_definition *)level_find_multiplayer_map(((s_map_entry *)iterator.datum)->map_id))->map_id == map_id)
			{
				select_datum(iterator.datum_index);
				break;
			}
		}
	}
}

// @retail 0x2c9a58
void c_custom_game_maps_list::v1()
{
	((c_widget *)this)->c_widget::v9();
	if (!coop)
	{
		select_last_map();
	}
}

/* shows the map's name */
// @retail 0x2c9ac4
void c_custom_game_maps_list::v20(c_ui_widget *widget, long index)
{
	long datum = widget_item(widget)->datum_index;

	if (datum != NONE)
	{
		s_entry_c *map = level_find_multiplayer_map(((s_map_entry *)data->data)[datum & 0xffff].map_id);
		c_ui_widget *text = widget->find_child(6, 0, false);

		if (text)
		{
			wchar_t *name = localized_short_name_get((s_localized_short_name *)map);

			text->widget_get_text_buffer()->set_text(name);
		}
	}
}

// Makes the map the squad's or, in the coop list, goes back to screen 0xb4 without a change to the squad.
// @retail 0x2c9b17
void c_custom_game_maps_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE)
	{
		s_map_entry *map = &((s_map_entry *)data->data)[*item & 0xffff];

		if (coop)
		{
			window_manager_return_to_screen(v11(), v12(), 0xb4);
		}
		else
		{
			session_lobby_set_map(NONE, map->map_id);
			get_screen()->start_animation(3);
		}
	}
}

// @retail 0x2c9c12
c_difficulty_list::c_difficulty_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_difficulty_list::handle_item),
	alternate(false),
	value2a1(false)
{
	data = user_interface_data_new("difficulty list", 4, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

void global_preferences_get_lobby_difficulty(long *value);
void global_preferences_get_solo_difficulty(long *value);
void list_move_selection(c_widget *widget, char direction);

/* Focuses the difficulty chosen last, in the squad's lobby (alternate) or for the solo campaign, by moving
   down from the first item. */
// @retail 0x2c9cad
void c_difficulty_list::v1()
{
	long difficulty;
	long i;

	((c_widget *)this)->c_widget::v9();
	if (alternate)
	{
		global_preferences_get_lobby_difficulty(&difficulty);
	}
	else
	{
		global_preferences_get_solo_difficulty(&difficulty);
	}
	for (i = difficulty; i > 0; i--)
	{
		list_move_selection((c_widget *)this, 1);
	}
}

// @retail 0x2c9ce7
void c_difficulty_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);
	long string_handle;

	switch (((short)widget_item(widget)->datum_index))
	{
	case 0:
		string_handle = 0x400028e;
		break;
	case 1:
		string_handle = 0x60000b8;
		break;
	case 2:
		string_handle = 0x600028f;
		break;
	case 3:
		string_handle = 0x9000290;
		break;
	default:
		string_handle = NONE;
		break;
	}
	text->widget_text_set_from_screen(string_handle);
}

void window_manager_set_campaign_difficulty(long value);
bool session_lobby_set_difficulty(short index);
void global_preferences_set_lobby_difficulty(long value);
void global_preferences_set_solo_difficulty(long value);
c_ui_screen *__stdcall campaign_loading_screen_load(s_screen_parameters *parameters);
bool network_session_manager_is_leader(void);

/* the campaign loading screen, whose mode the list below sets */
struct s_campaign_load_screen_view
{
	byte unknown000[0x610];
	long loading_mode;
};

/* Choosing a difficulty cancels the resume request. Only the leader updates the session difficulty.
   The lobby list closes, while the solo list opens the loading screen. */
// @retail 0x2c9d38
void c_difficulty_list::handle_item(s_controller_reference **controller, long *item)
{
	long index = *item & 0xffff;
	long difficulty = index < 0 ? 0 : (index > 3 ? 3 : index);

	window_manager_set_campaign_difficulty(difficulty);
	g_window_manager.is_campaign_resume_requested = false;
	if (network_session_manager_is_leader())
	{
		session_lobby_set_difficulty((short)difficulty);
	}
	if (alternate)
	{
		global_preferences_set_lobby_difficulty(difficulty);
		get_screen()->start_animation(3);
	}
	else
	{
		s_screen_parameters parameters;
		s_campaign_load_screen_view *screen;

		global_preferences_set_solo_difficulty(difficulty);
		parameters.field_c = 0;
		screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 5, 4, (long)campaign_loading_screen_load);
		screen = (s_campaign_load_screen_view *)parameters.load(&parameters);
		screen->loading_mode = 0;
	}
}

// @retail 0x2cb23f
c_choose_player_color_list::c_choose_player_color_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_choose_player_color_list::handle_item)
{
	color_slot_index = 0;
	data = user_interface_data_new("choose player color list", 18, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2cb30a
void c_choose_player_color_list::handle_item(s_controller_reference **controller, long *item)
{
	short color = *(short *)item;
	long value = 0;

	if (color >= -1 && color < 18)
	{
		value = color;
	}
	g_window_manager.profile_edit.settings.colors[color_slot_index] = (byte)value;
	window_manager_go_back(v11(), v12());
}

// @retail 0x2cb3e0
c_choose_model_list::c_choose_model_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_choose_model_list::handle_item)
{
	data = user_interface_data_new("choose model list", 2, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2cb4a2
void c_choose_model_list::handle_item(s_controller_reference **controller, long *item)
{
	g_window_manager.profile_edit.settings.model = *(byte *)item;
	if (!player_model_is_valid(&g_window_manager.profile_edit.settings.model))
	{
		g_window_manager.profile_edit.settings.model = 0;
	}
	window_manager_go_back(v11(), v12());
}

/* ---- the campaign level select screen and its list ---- */

struct s_entry_b;
struct s_entry_a;
s_entry_b *level_find_campaign_definition(long key);
s_record_pool *level_get_campaign_list();
s_entry_a *level_find_campaign_scenario(long key0, long key1);
long player_slots_get_campaign_level(void);
long player_slot_get_single_profile_index(void);
bool game_state_profile_reserve_file(long profile_index);
bool network_session_manager_is_leader(void);
void player_slots_set_campaign_level(long value);
bool __stdcall map_request_and_wait(char const *field_8_5, long a);
c_ui_screen *__stdcall difficulty_screen_load_campaign(s_screen_parameters *parameters);
struct s_localized_name;
struct s_localized_description;
wchar_t *localized_name_get(s_localized_name *definition);
wchar_t *localized_description_get(s_localized_description *definition);
struct s_bitmap_element;
s_bitmap_element *bitmap_tag_get_bitmap(long group_index, short bitmap_index);
struct s_picture_widget_view;
void bitmap_widget_set_bitmap(s_picture_widget_view *widget, s_bitmap_element *bitmap);


/* The start of a campaign level's records. map_name is the start of the name in the record of
   level_find_campaign_scenario, bitmap_tag_index is the picture in that of level_find_campaign_definition. */
struct s_campaign_level
{
	long campaign_id;
	long map_id;
	char map_name[4];
	long bitmap_tag_index;
};

/* Includes the first level beyond the furthest progress of any signed-in player. The squad list skips
   map IDs below 0x69 but includes the first eligible map even if nobody has reached it.
   The reference to alternate is there to match the original's code. */
// @retail 0x2c4ea0 standard
c_campaign_level_handles_list::c_campaign_level_handles_list(word user_flags, bool alternate) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_campaign_level_handles_list::handle_item)
{
	this->alternate = alternate;
	unlocked = false;
	s_data_datum_iterator iterator;

	s_record_pool *levels = level_get_campaign_list();
	long last_level = player_slots_get_furthest_level();

	bool const *alternate_reference = &alternate;
	if (*alternate_reference && last_level <= 0x68)
	{
		last_level = 0x68;
	}
	g_window_manager.campaign_id = 1;
	data = user_interface_data_new("campaign level handles", levels->high_water_index, 8);
	record_pool_activate(data);
	iterator.index = NONE;
	iterator.datum_index = NONE;
	iterator.data = levels;
	while (data_datum_iterator_next(&iterator))
	{
		s_map_entry *level = (s_map_entry *)iterator.datum;

		if (!this->alternate || level->map_id >= 0x69)
		{
			s_map_entry *item = &((s_map_entry *)data->data)[record_pool_allocate(data) & 0xffff];
			s_campaign_level *definition = (s_campaign_level *)level_find_campaign_definition(level->map_id);

			item->downloaded = level->downloaded;
			item->map_id = level->map_id;
			last_map_id = level->map_id;
			if (definition && definition->bitmap_tag_index != NONE)
			{
				ui_preload_bitmap_group(definition->bitmap_tag_index);
			}
			if (level->map_id > last_level)
			{
				break;
			}
		}
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c4fd7 deleting c_campaign_level_handles_list

// Focuses the level chosen last, if the list goes that far.
// @retail 0x2c4ff5
void c_campaign_level_handles_list::v1()
{
	long map_id = player_slots_get_campaign_level();

	((c_widget *)this)->c_widget::v9();
	if (map_id <= last_map_id)
	{
		s_data_datum_iterator iterator;

		iterator.index = NONE;
		iterator.datum_index = NONE;
		iterator.data = data;
		while (data_datum_iterator_next(&iterator))
		{
			if (map_id == ((s_map_entry *)iterator.datum)->map_id)
			{
				select_datum(iterator.datum_index);
				break;
			}
		}
	}
}

/* shows the level's name */
// @retail 0x2c5049
void c_campaign_level_handles_list::v20(c_ui_widget *widget, long index)
{
	long datum = widget_item(widget)->datum_index;

	if (datum != NONE)
	{
		s_entry_b *level = level_find_campaign_definition(((s_map_entry *)data->data)[datum & 0xffff].map_id);

		if (level)
		{
			c_ui_widget *text = widget->find_child(6, 0, false);
			wchar_t *name = localized_name_get((s_localized_name *)level);

			text->widget_get_text_buffer()->set_text((word *)name);
		}
	}
}

/* Solo play requires a saved game reservation. The squad can proceed even if the reservation fails.
   Both request the map without waiting for a copy. The squad list closes and solo play continues to
   the difficulty screen. */
// @retail 0x2c509c
void c_campaign_level_handles_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE)
	{
		long profile_index = player_slot_get_single_profile_index();

		if (profile_index != NONE)
		{
			if (game_state_profile_reserve_file(profile_index))
			{
				unlocked = true;
			}
			else
			{
				dialog_ok_show(1, 0x80, 4, 1 << (*controller)->controller_index, 0, 0);
			}
		}
		if (unlocked || alternate)
		{
			s_campaign_level *level = (s_campaign_level *)level_find_campaign_scenario(1, ((s_map_entry *)data->data)[*item & 0xffff].map_id);

			char const *name = level->map_name;
			g_window_manager.campaign_map_id = level->map_id;
			if (network_session_manager_is_leader())
			{
				session_lobby_set_map(1, level->map_id);
			}
			player_slots_set_campaign_level(level->map_id);
			map_request_and_wait(name, 0);
			if (alternate)
			{
				get_screen()->start_animation(3);
			}
			else
			{
				s_screen_parameters parameters;

				parameters.field_c = 0;
				screen_parameters_initialize((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 5, 4, (long)difficulty_screen_load_campaign);
				parameters.load(&parameters);
			}
		}
	}
}

// Shows the focused level's picture and description.
// @retail 0x2c51a2
void c_level_select_screen::v3()
{
	s_map_entry *datum = (s_map_entry *)record_pool_lookup(list.data, list.get_focused_datum());

	if (datum)
	{
		s_campaign_level *level = (s_campaign_level *)level_find_campaign_definition(datum->map_id);

		if (level)
		{
			c_ui_widget *bitmap = find_child(8, 0, false);
			c_ui_widget *text = find_child(6, 2, false);

			if (bitmap)
			{
				bitmap_widget_set_bitmap((s_picture_widget_view *)bitmap, bitmap_tag_get_bitmap(level->bitmap_tag_index, 0));
			}
			word *description = (word *)localized_description_get((s_localized_description *)level);
			text->widget_get_text_buffer()->set_text(description);
		}
	}
	c_ui_widget::v3();
}

/* ---- the game engine variant category list ---- */

long __stdcall global_preferences_get_game_variant(byte *buffer);
bool __stdcall saved_game_find_free_name(long game_type, byte *buffer);
long game_variant_create_saved_file(long game_type, long controller_index, byte *buffer);
bool game_variant_load(long file_index, s_game_variant *variant);
void dialog_show_variant_storage_error(long error, word controller_flags);
void virtual_keyboard_open(long controller, long type, word *name, long maximum_count);
c_ui_screen *__stdcall variant_slayer_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_slayer_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_slayer_screen_load_maps(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_hill_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_hill_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_hill_screen_load_maps(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_oddball_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_oddball_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_oddball_screen_load_maps(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_juggernaut_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_juggernaut_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_juggernaut_screen_load_maps(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_ctf_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_ctf_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_ctf_screen_load_maps(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_assault_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_assault_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_assault_screen_load_maps(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_territories_screen_load_edit(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_territories_screen_load_squad(s_screen_parameters *parameters);
c_ui_screen *__stdcall variant_territories_screen_load_maps(s_screen_parameters *parameters);

// Lists the game types: 0 slayer, 1 king of the hill, 3 oddball, 4 juggernaut, 6 capture the flag, 7 assault
// and 8 territories. Juggernaut and territories are left out when online play is required.
// @retail 0x2c55f8
c_game_engine_variant_category_list::c_game_engine_variant_category_list(word user_flags) :
	c_ui_item_list(user_flags),
	edit_settings(false),
	create(false),
	edit_alternate(false),
	handler(this, (list_item_method)&c_game_engine_variant_category_list::handle_item)
{
	data = user_interface_data_new("game engine variant category list", 9, 4);
	record_pool_activate(data);
	list_item_add(this, 0);
	list_item_add(this, 1);
	list_item_add(this, 3);
	if (!g_window_manager.requires_online_play)
	{
		list_item_add(this, 4);
	}
	list_item_add(this, 6);
	list_item_add(this, 7);
	if (!g_window_manager.requires_online_play)
	{
		list_item_add(this, 8);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c573b deleting c_game_engine_variant_category_list

// @retail 0x2c5759
void c_game_engine_variant_category_list::v1()
{
	((c_widget *)this)->c_widget::v9();
	if (!edit_settings && !create && !edit_alternate)
	{
		select_variant_engine();
	}
}

/* whether an item stands for this game type, given by the number that a variant's engine_type holds */
static __forceinline bool variant_category_is_game_engine(short item, long game_type)
{
	bool result;

	switch (item)
	{
	case 0:
		result = game_type == 2;
		break;
	case 1:
		result = game_type == 4;
		break;
	case 3:
		result = game_type == 3;
		break;
	case 4:
		result = game_type == 7;
		break;
	case 6:
		result = game_type == 1;
		break;
	case 7:
		result = game_type == 9;
		break;
	default:
		result = game_type == 8;
		break;
	}
	return result;
}

// Focuses the game type of the variant that the preferences remember.
// @retail 0x2c5782
void c_game_engine_variant_category_list::select_variant_engine()
{
	s_game_variant variant;

	if (global_preferences_get_game_variant((byte *)&variant) != NONE)
	{
		s_list_item_iterator iterator;

		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.iterator.data = data;
		while (list_item_iterator_next(&iterator))
		{
			if (variant_category_is_game_engine(((s_list_item_datum *)iterator.item)->item, variant.engine_type))
			{
				select_datum(iterator.iterator.datum_index);
				break;
			}
		}
	}
}

// Uses the game type stored in the row so that hiding game types does not shift the labels.
// @retail 0x2c5823
void c_game_engine_variant_category_list::v20(c_ui_widget *widget, long index)
{
	s_list_item_text table[7];

	table[0].item = 0;
	table[0].string_handle = 0x600010f;
	table[1].item = 1;
	table[1].string_handle = 0x4000237;
	table[2].item = 3;
	table[2].string_handle = 0x7000110;
	table[3].item = 4;
	table[3].string_handle = 0xa000113;
	table[4].item = 6;
	table[4].string_handle = 0x3000439;
	table[5].item = 7;
	table[5].string_handle = 0x700010e;
	table[6].item = 8;
	table[6].string_handle = 0xb000115;
	list_item_set_table_text(this, widget, table, 0, 7);
}

// To create a variant, makes a saved file of the chosen type (the file types differ from the engine types)
// and opens the keyboard for its name. Otherwise opens the list of variants of the chosen game type.
// @retail 0x2c5897
void c_game_engine_variant_category_list::handle_item(s_controller_reference **controller, long *item)
{
	s_list_item_datum *datum = (s_list_item_datum *)record_pool_lookup(data, *item);

	if (datum)
	{
		short type = datum->item;

		if (create)
		{
			long game_type;
			byte buffer[0x100];
			s_game_variant variant;
			long file_index;

			switch (type)
			{
			case 0:
				game_type = 1;
				break;
			case 1:
				game_type = 2;
				break;
			case 3:
				game_type = 4;
				break;
			case 4:
				game_type = 5;
				break;
			case 6:
				game_type = 7;
				break;
			case 7:
				game_type = 8;
				break;
			default:
				game_type = 9;
				break;
			}
			g_saved_game_storage_globals.last_error = 0;
			if (saved_game_find_free_name(game_type, buffer) &&
				(file_index = game_variant_create_saved_file(game_type, (*controller)->controller_index, buffer)) != NONE &&
				game_variant_load(file_index, &variant))
			{
				g_window_manager.edited_variant_file_index = file_index;
				memcpy(&g_window_manager.edited_variant, &variant, sizeof(g_window_manager.edited_variant));
				virtual_keyboard_open((*controller)->controller_index, 5, g_window_manager.edited_variant.name, 0x20);
			}
			else
			{
				dialog_show_variant_storage_error(g_saved_game_storage_globals.last_error, user_flags);
			}
		}
		else
		{
			s_screen_parameters parameters;

			parameters.field_c = 0;
			long const &controller_mask = 1 << (*controller)->controller_index;
			screen_parameters_initialize((s_message *)&parameters, 0, 0, controller_mask, 5, 4, 0);
			switch (type)
			{
			case 0:
				if (edit_settings)
					parameters.load = variant_slayer_screen_load_edit;
				else if (edit_alternate)
					parameters.load = variant_slayer_screen_load_maps;
				else
				{
					parameters.load = variant_slayer_screen_load_squad;
					parameters.a = 3;
				}
				break;
			case 1:
				if (edit_settings)
					parameters.load = variant_hill_screen_load_edit;
				else if (edit_alternate)
					parameters.load = variant_hill_screen_load_maps;
				else
				{
					parameters.load = variant_hill_screen_load_squad;
					parameters.a = 3;
				}
				break;
			case 3:
				if (edit_settings)
					parameters.load = variant_oddball_screen_load_edit;
				else if (edit_alternate)
					parameters.load = variant_oddball_screen_load_maps;
				else
				{
					parameters.load = variant_oddball_screen_load_squad;
					parameters.a = 3;
				}
				break;
			case 4:
				if (edit_settings)
					parameters.load = variant_juggernaut_screen_load_edit;
				else if (edit_alternate)
					parameters.load = variant_juggernaut_screen_load_maps;
				else
				{
					parameters.load = variant_juggernaut_screen_load_squad;
					parameters.a = 3;
				}
				break;
			case 6:
				if (edit_settings)
					parameters.load = variant_ctf_screen_load_edit;
				else if (edit_alternate)
					parameters.load = variant_ctf_screen_load_maps;
				else
				{
					parameters.load = variant_ctf_screen_load_squad;
					parameters.a = 3;
				}
				break;
			case 7:
				if (edit_settings)
					parameters.load = variant_assault_screen_load_edit;
				else if (edit_alternate)
					parameters.load = variant_assault_screen_load_maps;
				else
				{
					parameters.load = variant_assault_screen_load_squad;
					parameters.a = 3;
				}
				break;
			default:
				if (edit_settings)
					parameters.load = variant_territories_screen_load_edit;
				else if (edit_alternate)
					parameters.load = variant_territories_screen_load_maps;
				else
				{
					parameters.load = variant_territories_screen_load_squad;
					parameters.a = 3;
				}
				break;
			}
			parameters.load(&parameters);
		}
	}
}

/* ---- the clan member privileges list ---- */

struct s_window_manager_754;
struct s_window_manager_df6;
void window_manager_get_target_clan(s_window_manager_754 *a, s_window_manager_df6 *b);
void __stdcall clan_member_change_rank(long controller, long privilege);

/* the list whose question a dialog is asking, or null once the list is gone */
c_clan_member_privileges_list *g_clan_member_privileges_list;

// @retail 0x2c6824
c_clan_member_privileges_list::c_clan_member_privileges_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_clan_member_privileges_list::handle_item)
{
	privilege = 1;
	data = user_interface_data_new("clan member privileges", 4, 4);
	record_pool_activate(data);
	list_item_add(this, 0);
	list_item_add(this, 1);
	list_item_add(this, 2);
	list_item_add(this, 3);
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2b53a7
c_clan_member_privileges_list::~c_clan_member_privileges_list()
{
	g_clan_member_privileges_list = 0;
}

/* The window manager stores the selected member on a two-byte boundary. This local copy uses
   four-byte packing. */
#pragma pack(push, 4)
struct s_clan_member
{
	unsigned __int64 xuid;
	byte unknown08[0x1c - 0x08];
	long privilege;
	byte unknown20[0x94 - 0x20];
};
#pragma pack(pop)

// @retail 0x2c6905
void c_clan_member_privileges_list::v1()
{
	((c_widget *)this)->c_widget::v9();
	select_current_privilege();
}

// @retail 0x2c6915
void c_clan_member_privileges_list::select_current_privilege()
{
	byte clan[0x6a4];
	s_clan_member member;

	window_manager_get_target_clan((s_window_manager_754 *)clan, (s_window_manager_df6 *)&member);
	if (member.xuid)
	{
		switch (member.privilege)
		{
		case 0:
			select_item(0);
			break;
		case 1:
			select_item(1);
			break;
		case 2:
			select_item(2);
			break;
		case 3:
			select_item(3);
			break;
		}
	}
}

// @retail 0x2c6966
void c_clan_member_privileges_list::v20(c_ui_widget *widget, long index)
{
	s_list_item_text table[4];

	table[0].item = 0;
	table[0].string_handle = 0x40002c6;
	table[1].item = 1;
	table[1].string_handle = 0x60002c7;
	table[2].item = 2;
	table[2].string_handle = 0xd0002c8;
	table[3].item = 3;
	table[3].string_handle = 0x90002c9;
	list_item_set_table_text(this, widget, table, 0, 4);
}

/* gives the member the rank, once the user has confirmed it */
// @retail 0x2c69b3
bool __stdcall clan_member_privilege_confirmed(long controller)
{
	if (g_clan_member_privileges_list)
	{
		clan_member_change_rank(controller, g_clan_member_privileges_list->privilege);
		g_clan_member_privileges_list->get_screen()->start_animation(3);
	}
	return true;
}

// Asks the user to confirm the new rank, 0 to 3, before the member gets it.
// @retail 0x2c69e4
void c_clan_member_privileges_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE)
	{
		s_list_item_datum *datum = (s_list_item_datum *)record_pool_lookup(data, *item);

		if (datum)
		{
			privilege = datum->item;
			g_clan_member_privileges_list = this;
			dialog_choice_show(1, 0xa6, 4, 1 << (*controller)->controller_index, clan_member_privilege_confirmed, 0, 0);
		}
	}
}

/* a player color, passed by value */
struct s_player_color
{
	char index;
};

long player_color_get_string_id(s_player_color color);

/* shows the color's name */
// @retail 0x2cb2d5
void c_choose_player_color_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);

	if (text)
	{
		s_player_color color;

		color.index = (char)widget_item(widget)->datum_index;
		text->widget_text_set_from_screen(player_color_get_string_id(color));
	}
}

long player_emblem_list_get_string_id(byte index);
long player_model_get_string_id(long model);

// @retail 0x2cb0d3
void c_choose_emblem_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);

	if (text)
	{
		text->widget_text_set_from_screen(player_emblem_list_get_string_id((byte)widget_item(widget)->datum_index));
	}
}

// @retail 0x2cb470
void c_choose_model_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(6, 0, false);

	if (text)
	{
		text->widget_text_set_from_screen(player_model_get_string_id(widget_item(widget)->datum_index & 0xffff));
	}
}

/* shows the setting's name and the edited profile's value of it */
// @retail 0x2c8548
void c_controller_settings_edit_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *name = (c_label_widget_base *)widget->find_child(6, 0, false);
	c_label_widget_base *value = (c_label_widget_base *)widget->find_child(6, 1, false);
	long name_handle;
	long value_handle;

	switch ((short)widget_item(widget)->datum_index)
	{
	case 0:
		name_handle = 0x130003dd;
		switch (g_window_manager.profile_edit.settings.thumbstick_layout)
		{
		case 0:
			value_handle = 0x7000001;
			break;
		case 1:
			value_handle = 0x80002f5;
			break;
		case 2:
			value_handle = 0x60002f6;
			break;
		case 3:
			value_handle = 0xf0002f7;
			break;
		default:
			value_handle = 0;
			break;
		}
		break;
	case 1:
		name_handle = 0xf0003de;
		switch (g_window_manager.profile_edit.settings.button_layout)
		{
		case 0:
			value_handle = 0x7000001;
			break;
		case 1:
			value_handle = 0x90003e4;
			break;
		case 2:
			value_handle = 0x50003e5;
			break;
		case 3:
			value_handle = 0xb0003e6;
			break;
		default:
			value_handle = 0;
			break;
		}
		break;
	case 2:
	{
		byte sensitivity = g_window_manager.profile_edit.settings.look_sensitivity;

		name_handle = 0x100003df;
		switch (sensitivity < 1 ? (short)1 : (sensitivity > 10 ? (short)10 : (short)sensitivity))
		{
		case 1:
			value_handle = 0x120003cf;
			break;
		case 2:
			value_handle = 0x120003d0;
			break;
		case 3:
			value_handle = 0x120003d1;
			break;
		case 4:
			value_handle = 0x120003d2;
			break;
		case 5:
			value_handle = 0x120003d3;
			break;
		case 6:
			value_handle = 0x120003d4;
			break;
		case 7:
			value_handle = 0x120003d5;
			break;
		case 8:
			value_handle = 0x120003d6;
			break;
		case 9:
			value_handle = 0x120003d7;
			break;
		case 10:
			value_handle = 0x130003d8;
			break;
		default:
			value_handle = 0;
			break;
		}
		break;
	}
	case 3:
		name_handle = 0xb0003e0;
		value_handle = TEST_FIELD_BIT(g_window_manager.profile_edit.settings.controller_flags.invert_look) ? 0x6000308 : 0x7000309;
		break;
	case 4:
		name_handle = 0xb0003e1;
		value_handle = TEST_FIELD_BIT(g_window_manager.profile_edit.settings.controller_flags.auto_level) ? 0x6000308 : 0x7000309;
		break;
	case 5:
		name_handle = 0x90003e2;
		value_handle = TEST_FIELD_BIT(g_window_manager.profile_edit.settings.controller_flags.vibration) ? 0x3000182 : 0x2000181;
		break;
	default:
		name_handle = NONE;
		value_handle = 0;
		break;
	}
	if (name)
	{
		name->widget_text_set_from_screen(name_handle);
	}
	if (value)
	{
		value->widget_text_set_from_screen(value_handle);
	}
}

long player_emblem_foreground_get_string_id(byte index);
long player_emblem_background_get_string_id(byte index);

/* shows the setting's name and the edited profile's value of it */
// @retail 0x2c8bf5
void c_multiplayer_settings_edit_list::v20(c_ui_widget *widget, long index)
{
	c_label_widget_base *name = (c_label_widget_base *)widget->find_child(6, 0, false);
	c_label_widget_base *value = (c_label_widget_base *)widget->find_child(6, 1, false);

	if (name && value)
	{
		switch ((short)widget_item(widget)->datum_index)
		{
		case 0:
			name->widget_text_set_from_screen(0xc0002f8);
			value->widget_text_set_from_screen(player_model_get_string_id((char)g_window_manager.profile_edit.settings.model));
			break;
		case 4:
			name->widget_text_set_from_screen(0x120002fc);
			value->widget_text_set_from_screen(player_color_get_string_id(*(s_player_color *)&g_window_manager.profile_edit.settings.colors[3]));
			break;
		case 3:
			name->widget_text_set_from_screen(0x120002fb);
			value->widget_text_set_from_screen(player_color_get_string_id(*(s_player_color *)&g_window_manager.profile_edit.settings.colors[2]));
			break;
		case 2:
			name->widget_text_set_from_screen(0x120002fa);
			value->widget_text_set_from_screen(player_color_get_string_id(*(s_player_color *)&g_window_manager.profile_edit.settings.colors[1]));
			break;
		case 1:
			name->widget_text_set_from_screen(0x120002f9);
			value->widget_text_set_from_screen(player_color_get_string_id(*(s_player_color *)&g_window_manager.profile_edit.settings.colors[0]));
			break;
		case 5:
			name->widget_text_set_from_screen(0x110002fd);
			value->widget_text_set_from_screen(player_emblem_foreground_get_string_id(g_window_manager.profile_edit.settings.emblems[0]));
			break;
		case 6:
			name->widget_text_set_from_screen(0x110002fe);
			value->widget_text_set_from_screen(player_emblem_background_get_string_id(g_window_manager.profile_edit.settings.emblems[1]));
			break;
		}
	}
}

char *window_manager_campaign_map_name();
long map_location_progress_get(char const *map_name);
void screen_transition_reset();

// In loading mode 0, a queued or active map copy gets another request without a wait.
// All modes reset the screen transition on exit.
// @retail 0x2c52af
void c_campaign_options_screen::v2()
{
    if (*(long *)((byte *)this + 0x610) == 0)
    {
        char *map_name = window_manager_campaign_map_name();
        if (map_name && map_location_progress_get(map_name) == 1)
            map_request_and_wait(map_name, 0);
    }
    c_ui_widget::v2();
    screen_transition_reset();
}

void network_session_manager_leave_session_a(bool close);
void network_session_manager_leave_session_b(bool close);
void player_slots_sign_out_all();
void __stdcall main_menu_request(long reason);

// Leaves both sessions after a load failure. If the menu cannot be reached through the window history,
// signs out all players and requests the main menu.
// @retail 0x2c55c4
bool __stdcall campaign_load_failed_acknowledged(long unused)
{
    network_session_manager_leave_session_a(true);
    network_session_manager_leave_session_b(true);
    if (!window_manager_return_to_screen(5, 4, 0xb))
    {
        player_slots_sign_out_all();
        main_menu_request(0);
    }
    return true;
}

void model_widget_show_player(dword const *appearance, c_ui_model_view *widget, long type);
