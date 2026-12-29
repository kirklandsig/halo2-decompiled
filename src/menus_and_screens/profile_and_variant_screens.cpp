// @flags /O1 /Oi /Gr
/* Menus for profiles, game variants, games, levels, Xbox Live messages and clan ranks.
   A variant is a set of multiplayer rules. The session variant is the one the lobby has chosen. The edited variant is
   the one open in the rules editor. The file holds, in this order:
   - the rules editor. Start at variant_category_screen_open. After its first functions stand two bit vector functions
     that serve the emblem list, and the row counts of three later lists.
   - the Xbox Live messages, in the middle of the rules editor. Start at c_xbox_live_message_display_screen::on_loaded.
   - the screens for a player's emblem, colors and model. Their lists come later.
   - the lists of profile settings, with the emblem list at the end.
   - the lists of maps, difficulties, player colors, player models, campaign levels, game types and clan ranks.
   - the text of the rows of some of these lists, and the end of the campaign loading screen.
   The classes that are not declared here are in user_interface_lists.h.

   Most lists build records in the constructor or attach_items. initialize sets up the rows and may focus the current choice.
   bind_item_row fills one row widget. Its label 0 has the name and its label 1, if there is one, the value.
   In handle_item, item points to the selected record's index. A row keeps that index as its datum_index.
   A row without a record has index NONE. An empty choice can have a record with a null pointer.
   The low 16 bits identify the pool slot. The high 16 bits let lookup detect a reused slot.
   A list of fixed choices allocates its records in order. The slot number can differ from the setting's value.
   Calls such as ((c_widget *)this)->c_widget::initialize() run what all lists have in common (ui_widget_base.h). */

#include "saved_game_variant_types.h"
#include "string_handles.h"
#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include <xtl.h>
#include <xonline.h>
#include "local_clan_info.h"
#include "screen_widgets.h"
#include "dialog_screens.h"
#include "user_interface_lists.h"
#include "ui_widget_base.h"
#include "window_channels.h"
#include "saved_preferences.h"
#include "saved_game_storage.h"

#include "profile_and_variant_screens.h"
#include "settings_and_options_screens.h"
#include "squad_settings_screen.h"
#include "window_manager.h"
#include "screen_parameters.h"
#include "record_pool.h"
#include "game_variant_settings.h"
#include "list_widget_navigation.h"
#include "network_voice.h"
#include "online_tasks.h"
#include "session_lobby.h"
#include "online_presence.h"
#include "online_messages.h"
#include "online_message_entries.h"
#include "online_player_actions.h"
#include "player_slot_state.h"
#include "user_interface_text_parser.h"
#include "widget_buttons_and_text.h"
#include "screen_widget_core.h"
#include "ui_drawing_and_resources.h"
#include "online_y_menu_selected_player.h"
#include "session_local_users.h"
#include "array_sort.h"
#include "localized_string_tables.h"
#include "game_variant_fields.h"
#include "player_configuration_checks.h"
#include "bit_vector.h"
#include "level_catalog.h"
#include "level_definitions.h"
#include "localized_definition_text.h"
#include "data_array.h"
#include "network_session_leader_query.h"
#include "game_state_profile_file.h"
#include "loading.h"
#include "bitmap_tag_lookups.h"
#include "saved_game_file_names.h"
#include "game_variant_creation.h"
#include "saved_game_catalog.h"
#include "settings_menu_rows.h"
#include "gamepad_preferences.h"
#include "xbox_live_message_send_screen.h"
#include "online_player_status_texts.h"
#include "game_loop.h"
#include "screen_text_entry.h"
#include "variant_selection_screens.h"
#include "player_appearance_names.h"
#include "player_team_colors.h"
#include "player_model_names.h"
#include "render_lights_shadows_sky.h"
#include "party_and_match_sessions.h"
#include "main_map_resources.h"
#include "screen_ids.h"
#include "player_slot_online_status.h"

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

/* ---- opening screens ---- */

/* the settings of one category, for the variant of the session or the one being edited */
class c_variant_category_options_list : public c_ui_item_list
{
public:
	c_variant_category_options_list(word user_flags);

	virtual void attach_items();
	/* Returns the row widgets for the settings in this category.
	   The original shares this code with c_legalese_acceptance_list's. */
	virtual void *get_item_data();
	virtual long get_item_count();
	/* Shows the setting's name and current value. Unmatched values leave the label blank. */
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	enum { k_visible_row_count = 12 };

	c_ui_list_entry items[k_visible_row_count];
	long category_id;
	s_game_variant_setting_category *category;
	c_list_item_handler handler;
	bool uses_session_variant;
};

/* The screen that lists one category's settings. The loader sets its screen ID for the local editor or the lobby. */
class c_variant_category_options_screen : public c_screen_with_menu
{
public:
	c_variant_category_options_screen(long channel, long window_slot, word user_flags);

	virtual bool on_event(s_widget_event *event);
	virtual screen_load_proc get_load_proc();

	c_variant_category_options_list list;
};
CHECK_OFFSET(c_variant_category_options_screen, list.category_id, 0xc9c);

enum
{
	k_visible_setting_value_count = 6,
	_variant_setting_title_label = 0,
	_variant_setting_description_label = 2
};

/* the values of one setting, for the variant of the session or the one being edited */
class c_variant_parameter_setting_list : public c_ui_item_list
{
public:
	c_variant_parameter_setting_list(word user_flags);

	/* Makes one row per value, or one empty row if there are no values. */
	virtual void attach_items();
	/* Returns the row widgets for the setting's possible values.
	   The original shares this code with c_legalese_acceptance_list's. */
	virtual void *get_item_data();
	/* Returns the number of available row widgets, including unused rows.
	   The original shares this code with c_profile_select_list's. */
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *widget, long unused);

	void handle_item(s_widget_event_header **controller, long *item);
	/* Requests focus for the first option that matches the current value, if any. */
	void select_current_value();

	c_ui_list_entry items[k_visible_setting_value_count];
	c_list_item_handler handler;
	long setting_index;
	s_game_variant_setting_definition *definition;
	bool uses_session_variant;
};

/* This screen lets the player choose a value for one game variant setting.
   Its deleting destructor shares code with that of c_variant_editing_screen in the original. */
class c_variant_parameter_setting_screen : public c_screen_with_menu
{
public:
	c_variant_parameter_setting_screen(long channel, long window_slot, word user_flags);

	/* Shows the available title and description and tries to select the current value. */
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_variant_parameter_setting_list list;
};
CHECK_OFFSET(c_variant_parameter_setting_screen, list.setting_index, 0x9b4);

// The lobby includes two page numbers that no named game type uses.
enum { _variant_page_type_skipped_4 = 4, _variant_page_type_skipped_5 = 5 };

// Opens one category's settings. Lobby categories, including skipped page numbers, use the
// session variant. Others use the edited variant. Pass a valid channel and window slot,
// since rejection frees the screen before the category ID is set.
// The reference to category_id keeps it on the stack, as in the original.
// @retail 0x2c83e6 standard
void __stdcall variant_category_screen_open(long category_id, long channel, long window_slot, word user_flags)
{
	long lobby_categories[k_variant_page_type_count] =
	{
		k_first_variant_lobby_page + _variant_page_type_capture_the_flag,
		k_first_variant_lobby_page + _variant_page_type_slayer,
		k_first_variant_lobby_page + _variant_page_type_oddball,
		k_first_variant_lobby_page + _variant_page_type_king_of_the_hill,
		k_first_variant_lobby_page + _variant_page_type_skipped_4,
		k_first_variant_lobby_page + _variant_page_type_skipped_5,
		k_first_variant_lobby_page + _variant_page_type_juggernaut,
		k_first_variant_lobby_page + _variant_page_type_territories,
		k_first_variant_lobby_page + _variant_page_type_assault
	};
	s_screen_parameters parameters;
	screen_load_proc load;
	c_variant_category_options_screen *screen;
	long const *category_reference = &category_id;

	parameters.unused0c = 0;
	load = variant_category_screen_load;
	for (dword i = 0; i < k_variant_page_type_count; i++)
	{
		if (*category_reference == lobby_categories[i])
		{
			load = variant_category_screen_load_session;
			break;
		}
	}
	screen_parameters_initialize(&parameters, 0, 0, user_flags, channel, window_slot,
		(long)load);
	screen = (c_variant_category_options_screen *)parameters.load(&parameters);
	screen->list.category_id = *category_reference;
}

// Opens one setting's values for the session or edited variant. Pass a valid channel and
// window slot, since rejection frees the screen before the setting index is set.
// @retail 0x2c8474
void variant_setting_screen_open(long setting_index, long channel, long window_slot, word user_flags,
	bool uses_session_variant)
{
	s_screen_parameters parameters;
	c_variant_parameter_setting_screen *screen;
	screen_load_proc load = uses_session_variant ? variant_setting_screen_load_session : variant_setting_screen_load;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, 0, user_flags, channel, window_slot,
		(long)load);
	screen = (c_variant_parameter_setting_screen *)parameters.load(&parameters);
	screen->list.setting_index = setting_index;
}

/* ---- bit vectors ---- */

enum
{
	k_bit_vector_fill_byte = 0xff,
	k_emblem_mask_bytes = k_player_emblem_foreground_count / k_bit_vector_dword_bits * (long)sizeof(dword)
};

// Sets every bit in the 32-bit words needed to hold count bits.
// @retail 0x2cb220
void bit_vector_fill_ones(long count, dword *bits)
{
	memset(bits, k_bit_vector_fill_byte,
		((count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift) * (long)sizeof(dword));
}

// Marks all emblem images available. Provide 64 bits for either part.
// _emblem_foreground sets all 64 bits. _emblem_background sets only the low 32.
// @retail 0x2cb200
void player_emblem_get_available_mask(dword *bits, long emblem_part)
{
	long count;

	memset(bits, 0, k_emblem_mask_bytes);
	switch (emblem_part)
	{
	case _emblem_foreground:
		count = k_player_emblem_foreground_count;
		break;
	case _emblem_background:
		count = k_player_emblem_background_count;
		break;
	default:
		__assume(0);
	}
	bit_vector_fill_ones(count, bits);
}

// Returns the number of row widgets the list can show at once, including unused rows.
// The next two lists report their capacity the same way.
// @retail 0x2c4e9c
long c_campaign_level_handles_list::get_item_count()
{
	return NUMBEROF(items);
}

// Returns the number of row widgets available for game types.
// @retail 0x2c55f4
long c_game_engine_variant_category_list::get_item_count()
{
	return NUMBEROF(items);
}

// Returns the number of row widgets available for message actions.
// @retail 0x2c6a7d
long c_xbox_live_message_list::get_item_count()
{
	return NUMBEROF(items);
}

/* ---- the settings of a variant's category ---- */

inline void *c_variant_category_options_list::get_item_data() { return items; }

// Creates the list of one category's settings. The caller sets the category before attach_items makes the rows.
// @retail 0x2c7ac7
c_variant_category_options_list::c_variant_category_options_list(word user_flags) :
	c_ui_item_list(user_flags),
	category_id(NONE),
	category(0),
	handler(this, (list_item_method)&c_variant_category_options_list::handle_item)
{
	uses_session_variant = false;
}

/* Each row points to a setting or holds a null pointer. The pool assigns a salt each time
   it allocates a row. Lookup rejects a different salt, but salts can repeat after a reset or wrap. */
struct s_variant_category_option_datum
{
	short salt;
	byte padding_after_salt[2];
	s_game_variant_setting_definition *definition;
};
CHECK_OFFSET(s_variant_category_option_datum, definition, 4);

// Opens the possible values of the chosen setting. Ignores a failed lookup or a row without a setting.
// @retail 0x2c7d86
void c_variant_category_options_list::handle_item(s_widget_event_header **controller, long *item)
{
	s_variant_category_option_datum *datum = (s_variant_category_option_datum *)record_pool_lookup(data, *item);

	if (datum && datum->definition)
	{
		variant_setting_screen_open(datum->definition->setting_index, _window_channel_submenu,
			k_window_channel_shared_window,
			user_flags,
			uses_session_variant);
	}
}

/* Makes one row per setting reference. A tag index of NONE leaves the row empty.
   A missing or empty category gets one empty row and no selection handler. */
// @retail 0x2c7b7d
void c_variant_category_options_list::attach_items()
{
	category = game_variant_settings_find_category(category_id);
	if (category && category->setting_count > 0)
	{
		data = user_interface_data_new("variant category options list", category->setting_count,
			sizeof(s_variant_category_option_datum));
		record_pool_activate(data);
		for (long i = 0; i < data->maximum_count; i++)
		{
			s_tag_reference_8 *reference = &category->settings[i];
			s_game_variant_setting_definition *definition = 0;
			s_variant_category_option_datum *datum =
				&((s_variant_category_option_datum *)data->data)[record_pool_allocate(data) & k_record_pool_index_mask];

			if (reference->tag_index != NONE)
			{
				definition =
					(s_game_variant_setting_definition *)g_tag_instances[reference->tag_index & k_tag_index_mask].bytes;
			}
			datum->definition = definition;
		}
		delegate_register(&item_handlers, &handler);
	}
	else
	{
		data = user_interface_data_new("EMPTY variant category options list", 1,
			sizeof(s_variant_category_option_datum));
		record_pool_activate(data);
		((s_variant_category_option_datum *)data->data)[record_pool_allocate(data) & k_record_pool_index_mask].definition = 0;
	}
	((c_widget *)this)->c_widget::attach_items();
}

// @retail 0x2c7b29 deleting c_variant_category_options_list
// @retail 0x2c7b47 destructor c_variant_category_options_list

// Returns the number of rows available for the settings of one category.
// @retail 0x2c7a9b
long c_variant_category_options_list::get_item_count()
{
	return NUMBEROF(items);
}

/* ---- the received messages ---- */

/* The display screen reads the sender's Xbox Live user ID as an XUID and the time the message was sent
   as a FILETIME. Both come from the same bytes as in s_online_message_entry. */
#pragma pack(push, 4)
struct s_online_message_view
{
	XUID sender;
	char name[k_online_message_gamertag_length];
	union
	{
		dword flags;
		s_online_message_flag_bits flag_bits;
	};
	dword message_id;
	dword title_id;
	union
	{
		/* Only the context holds the clan ID. Copying the XUID also copies the low four bytes
		   of sent_time as flags, as in the original. */
		XUID clan;
		struct
		{
			byte context[8];
			FILETIME sent_time;
		} times;
	};
	byte unknown38[0x40 - 0x38];
};
#pragma pack(pop)

/* The voice meter fills at 15 seconds, the recording limit. The display holds 1024 wide characters and the
   composer holds 256, including its terminating zero. The labels and the meter are widgets of the message screen. */
enum
{
	k_message_text_capacity = 0x400,
	k_message_noon_hour = 12,
	_message_title_label = 0,
	_message_time_label = 2,
	_message_body_label = 3,
	_message_voice_label = 5,
	_message_voice_meter = 6
};

/* Shows the selected account's messages one at a time, ignoring guest numbers.
   menu_mode gives the source menu and selects the message filters and return menu. */
class c_xbox_live_message_display_screen : public c_screen_with_menu
{
public:
	c_xbox_live_message_display_screen(long channel, long window_slot, word user_flags);

	/* Requests a stop for nonempty voice mail, closes message tasks and requests the saved port mode. */
	virtual void dispose();
	/* Updates the message and voice meter. On return, waits for the window to clear
	   on lower channels before opening the player's action menu. */
	virtual void update_tree();
	/* Sorts the inbox and shows the first message matching the selected account and menu.
	   If none matches, marks the screen to return. Saves the voice mode and requests voice mail mode. */
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	/* Updates the playback prompt and shows standard text until the message supplies its own. */
	void update_details();
	void read_details();
	/* Requests playback for a complete voice download. A complete download of zero bytes gives the error sound.
	   Incomplete or unreadable results clear the length, format and duration.
	   A reported task failure leaves them unchanged. */
	void update_attachment();
	void play_voice_mail(long controller_index);
	/* Shows the selected account's next eligible message or marks the screen to return.
	   Only Friends shows friend requests. Only Clan shows clan invitations. */
	void show_next_message();

	c_xbox_live_message_list list;
	long menu_mode; /* an e_selected_player_source */
	byte unknowndbc[4];
	s_online_message_view messages[k_maximum_messages];
	long message_count;
	long next_message_index;
	long details_task_index;
	long attachment_task_index;
	word message_text[k_message_text_capacity];
	long text_language;
	byte attachment[k_voice_mail_capacity];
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

/* the list whose question a dialog is asking, or null once the list is gone */
c_xbox_live_message_list *g_online_message_confirmation_list;

/* What can be done with a message. An invitation to a game of another title (another game on Xbox Live) has rows
   of its own. */
enum e_message_action
{
	_message_action_accept_friend_request = 0,
	_message_action_decline_friend_request,
	_message_action_block_friend_request,
	_message_action_accept_clan_invite,
	_message_action_decline_clan_invite,
	_message_action_block_clan_invite,
	_message_action_accept_other_game_invite,
	_message_action_decline_other_game_invite,
	_message_action_accept_game_invite,
	_message_action_decline_game_invite,
	_message_action_show_next,
	_message_action_reply,
	_message_action_delete,
	_message_action_send_feedback,
	k_message_action_count
};

// Creates the list of actions for a message. set_message chooses which rows to offer.
// @retail 0x2c6aa5
c_xbox_live_message_list::c_xbox_live_message_list(word user_flags) :
	c_ui_item_list(user_flags),
	message(0),
	handler(this, (list_item_method)&c_xbox_live_message_list::handle_item)
{
	data = user_interface_data_new("xbox live message list", k_message_action_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	delegate_register(&item_handlers, &handler);
}

// Forgets the list, so that a dialog answered later finds none to act on.
// @retail 0x2c6a3a
c_xbox_live_message_list::~c_xbox_live_message_list()
{
	g_online_message_confirmation_list = 0;
}

// @retail 0x2c6a81 deleting c_xbox_live_message_list

enum
{
	_text_message_block_friend_request = 0x200002b7,
	_text_message_accept_clan_invite = 0x130002bb,
	_text_message_decline_clan_invite = 0x140002bc,
	_text_message_block_clan_invite = 0x1e0002bd,
	_text_message_accept_other_game_invite = 0x120002b0,
	_text_message_decline_other_game_invite = 0x130002b1,
	_text_message_accept_game_invite = 0x130002b2,
	_text_message_decline_game_invite = 0x140002b3,
	_text_message_show_next = 0xc0002e4,
	_text_message_reply = 0x100002ad,
	_text_message_delete = 0xe0002e5
};

// Labels the row by its action number, since the available actions can vary from message to message.
// @retail 0x2c6dd8
void c_xbox_live_message_list::bind_item_row(c_ui_widget *widget, long unused)
{
	s_list_item_text table[k_message_action_count];

	table[0].item = _message_action_accept_friend_request;
	table[0].string_handle = _text_accept_friend_request;
	table[1].item = _message_action_decline_friend_request;
	table[1].string_handle = _text_decline_friend_request;
	table[2].item = _message_action_block_friend_request;
	table[2].string_handle = _text_message_block_friend_request;
	table[3].item = _message_action_accept_clan_invite;
	table[3].string_handle = _text_message_accept_clan_invite;
	table[4].item = _message_action_decline_clan_invite;
	table[4].string_handle = _text_message_decline_clan_invite;
	table[5].item = _message_action_block_clan_invite;
	table[5].string_handle = _text_message_block_clan_invite;
	table[6].item = _message_action_accept_other_game_invite;
	table[6].string_handle = _text_message_accept_other_game_invite;
	table[7].item = _message_action_decline_other_game_invite;
	table[7].string_handle = _text_message_decline_other_game_invite;
	table[8].item = _message_action_accept_game_invite;
	table[8].string_handle = _text_message_accept_game_invite;
	table[9].item = _message_action_decline_game_invite;
	table[9].string_handle = _text_message_decline_game_invite;
	table[10].item = _message_action_show_next;
	table[10].string_handle = _text_message_show_next;
	table[11].item = _message_action_delete;
	table[11].string_handle = _text_message_delete;
	table[12].item = _message_action_send_feedback;
	table[12].string_handle = _text_send_feedback;
	table[13].item = _message_action_reply;
	table[13].string_handle = _text_message_reply;
	list_item_set_table_text(this, widget, table, 0, k_message_action_count);
}

// Lists the message's actions and requests focus for the first row. A null message clears the list.
// @retail 0x2c6b65
void c_xbox_live_message_list::set_message(s_online_message_view *message)
{
	bool can_accept_friend = false;
	bool can_decline_friend = false;
	bool can_block_friend = false;
	bool can_accept_clan = false;
	bool can_decline_clan = false;
	bool can_block_clan = false;
	bool can_accept_game = false;
	bool can_decline_game = false;
	bool can_reply = false;
	bool can_delete;

	this->message = message;
	record_pool_release_all(data);
	if (this->message)
	{
		bool sender_not_in_party = !session_party_has_xuid(&message->sender);
		bool other_title;

		if (TEST_FIELD_BIT(this->message->flag_bits.is_friend_request))
		{
			can_block_friend = true;
			can_decline_friend = true;
			can_accept_friend = true;
		}
		else if (TEST_FIELD_BIT(this->message->flag_bits.is_game_invite))
		{
			// Hide Accept only if the party lookup matches the sender and guest number.
			can_accept_game = sender_not_in_party;
			can_decline_game = true;
		}
		else if (TEST_FIELD_BIT(this->message->flag_bits.is_clan_invite))
		{
			can_block_clan = true;
			can_decline_clan = true;
			can_accept_clan = true;
		}
		else
		{
			// Only a personal message can be answered. The flags for types 5, 6 and 7 are Xbox Live's message types
			// whose meaning is unknown. Such messages have titles of their own and no Reply.
			if (!TEST_FIELD_BIT(this->message->flag_bits.is_type_5) &&
				!TEST_FIELD_BIT(this->message->flag_bits.is_type_6) &&
				!TEST_FIELD_BIT(this->message->flag_bits.is_type_7) &&
				TEST_FIELD_BIT(this->message->flag_bits.is_personal_message))
			{
				can_reply = true;
			}
		}
		// Requests and invitations offer Decline in place of Delete.
		can_delete = !can_accept_friend && !can_decline_game && !can_accept_clan;
		other_title = !online_title_is_this_title(this->message->title_id);
		if (can_accept_friend)
			list_item_add(this, _message_action_accept_friend_request);
		if (can_decline_friend)
			list_item_add(this, _message_action_decline_friend_request);
		if (can_block_friend)
			list_item_add(this, _message_action_block_friend_request);
		if (can_accept_clan)
			list_item_add(this, _message_action_accept_clan_invite);
		if (can_decline_clan)
			list_item_add(this, _message_action_decline_clan_invite);
		if (can_block_clan)
			list_item_add(this, _message_action_block_clan_invite);
		// Invitations to another game have their own menu entries.
		if (can_accept_game)
			list_item_add(this, other_title ? _message_action_accept_other_game_invite :
				_message_action_accept_game_invite);
		if (can_decline_game)
			list_item_add(this, other_title ? _message_action_decline_other_game_invite :
				_message_action_decline_game_invite);
		list_item_add(this, _message_action_show_next);
		if (can_reply)
			list_item_add(this, _message_action_reply);
		if (can_delete)
			list_item_add(this, _message_action_delete);
		list_item_add(this, _message_action_send_feedback);
	}
	list_assign_initial_records((c_widget *)this);
	focus_first_child(child);
}

/* Tries to open the reply composer. If connected, immediately requests deletion of the
   original message even if the composer fails to open. */
// @retail 0x2c6ea7
void __stdcall message_list_reply(c_xbox_live_message_list *list, s_widget_event_header **controller)
{
	online_message_open_composer((*controller)->controller_index, _online_message_kind_plain);
	online_message_delete((*controller)->controller_index, list->message->message_id, false);
}

// Declines the friend request if connected and starts closing the screen either way.
// @retail 0x2c6fe5
void message_list_decline_friend_request(c_xbox_live_message_list *list, s_widget_event_header **controller)
{
	c_ui_screen *screen = list->get_screen();

	online_friend_request_decline((*controller)->controller_index);
	screen->start_animation(_widget_animation_close);
}

/* Handles confirmation of a friend block and always returns true to close the dialog.
   If connected, asks Xbox Live to decline the request and block further ones from the sender.
   Starts closing the message screen if the list still exists. */
// @retail 0x2c7008
bool __stdcall message_list_block_friend_confirmed(long controller_index)
{
	online_friend_request_block(controller_index);
	if (g_online_message_confirmation_list)
	{
		g_online_message_confirmation_list->get_screen()->start_animation(_widget_animation_close);
	}
	return true;
}

// Asks the user to confirm that the sender of the friend request is to be blocked.
// @retail 0x2c702e
void message_list_ask_block_friend(c_xbox_live_message_list *list, s_widget_event_header **controller)
{
	g_online_message_confirmation_list = list;
	dialog_choice_show(_window_channel_dialog, _dialog_block_sender, k_window_channel_shared_window,
		1 << (*controller)->controller_index, message_list_block_friend_confirmed, 0, 0);
}

/* The invitation's context identifies the clan. The window manager keeps its ID for the answer. */
#define g_inviting_clan g_window_manager.inviting_clan

// Saves the clan ID, tries to decline the invitation and starts closing the message screen.
// @retail 0x2c7089
void message_list_decline_clan_invite(c_xbox_live_message_list *list, s_widget_event_header **controller)
{
	c_ui_screen *screen = list->get_screen();
	s_online_message_view *message = list->message;

	g_inviting_clan = message->clan;
	clan_invite_decline((*controller)->controller_index);
	screen->start_animation(_widget_animation_close);
}

// Tries to decline the invitation and block further ones from the saved clan.
// Starts closing the message screen if the list is present, even if the request fails.
// Always returns true to close the dialog.
// @retail 0x2c70c1
bool __stdcall message_list_block_clan_confirmed(long controller_index)
{
	clan_invite_block(controller_index);
	if (g_online_message_confirmation_list)
	{
		g_online_message_confirmation_list->get_screen()->start_animation(_widget_animation_close);
	}
	return true;
}

/* asks the user to confirm that further invitations of the clan are to be blocked */
// @retail 0x2c70e7
void message_list_ask_block_clan(c_xbox_live_message_list *list, s_widget_event_header **controller)
{
	g_online_message_confirmation_list = list;
	s_online_message_view *message = list->message;

	g_inviting_clan = message->clan;
	dialog_choice_show(_window_channel_dialog, _dialog_block_sender, k_window_channel_shared_window,
		1 << (*controller)->controller_index, message_list_block_clan_confirmed, 0, 0);
}

// Queues and returns the message screen, or NULL if allocation fails.
// Supply a valid channel and window slot. Some channels use the slot without checking its bounds.
// A rejected request leaves the caller with a dangling pointer.
// @retail 0x2b54b2
c_ui_screen *__stdcall message_display_screen_load(s_screen_parameters *parameters)
{
	c_xbox_live_message_display_screen *screen = new c_xbox_live_message_display_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

// Prepares the message screen with no pending downloads or voice mail. message_count starts as the number of
// messages there is room for. on_loaded replaces it with the number received.
// @retail 0x2c7224
c_xbox_live_message_display_screen::c_xbox_live_message_display_screen(long channel, long window_slot,
	word user_flags) :
	c_screen_with_menu(_screen_message_display, channel, window_slot, user_flags, &list),
	list(user_flags)
{
	details_task_index = NONE;
	attachment_task_index = NONE;
	menu_mode = _selected_player_any;
	next_message_index = 0;
	text_language = 0;
	voice_mail_length = 0;
	shows_voice_status = false;
	voice_format = 0;
	voice_mail_duration = 0;
	session_id = 0;
	voice_port_mode = _voice_port_off;
	is_return_pending = false;
	message_text[0] = 0;
	message_count = k_maximum_messages;
}

// @retail 0x2c72bd deleting c_xbox_live_message_display_screen
// @retail 0x2c72db destructor c_xbox_live_message_display_screen

// Requests a stop for voice mail if the recording length is positive, requests the saved voice mode
// and closes outstanding message tasks.
// @retail 0x2c73ac
void c_xbox_live_message_display_screen::dispose()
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
	c_ui_widget::dispose();
}

// Returns the loader that reopens the message screen.
// @retail 0x2c6a9f
screen_load_proc c_xbox_live_message_display_screen::get_load_proc()
{
	return message_display_screen_load;
}

bool online_message_download_get_results(long task_index, DWORD *received_size, BYTE **data, DWORD *total_size);

/* This holds the displayed message's local send time. The text parser writes the hour, minute and date from it
   into the time label (user_interface_text_parser.cpp). See config/globals.csv for its address. */
#define g_online_message_local_time g_window_manager.message_local_time

/* Message screen labels. Service types 5 through 7 have unknown meanings, distinct titles
   and no reply. All three use the general substitute for empty text. */
enum
{
	_text_message_title_friend_request = 0x1d0002cc,
	_text_message_title_other_game_invite = 0x1a0002cd,
	_text_message_title_game_invite = 0x1b0002ce,
	_text_message_title_clan_invite = 0x1b0002d1,
	_text_message_title_type_5 = 0x220002d2,
	_text_message_title_type_6 = 0x180002d3,
	_text_message_title_type_7 = 0x150002d4,
	_text_message_title_personal = 0x140002d5,
	_text_message_title_unknown = 0x160002d8,

	_text_message_default_game_invite = 0x120002da,
	_text_message_default_other_game_invite = 0x110002db,
	_text_message_default_friend_request = 0x130002dc,
	_text_message_default_clan_invite = 0x110002dd,
	_text_message_default = 0x140002de,

	_text_message_sent_before_noon = 0x70002df,
	_text_message_sent_at_or_after_noon = 0x70002e0,
	_text_message_has_voice_mail = 0x120002e1,
	_text_message_no_voice_mail = 0x110002e2,
	_text_message_play_voice_mail = 0xb0002e3
};

// Updates the message text, send time, voice mail status and playback prompt.
// Empty text gets the standard substitute even while details are pending.
// Voice mail status stays hidden until shows_voice_status is set.
// @retail 0x2c74f9
void c_xbox_live_message_display_screen::update_details()
{
	c_label_widget_base *text = (c_label_widget_base *)find_child(_ui_widget_label, _message_body_label, false);
	c_label_widget_base *time_text = (c_label_widget_base *)find_child(_ui_widget_label, _message_time_label, false);
	c_label_widget_base *voice_text = (c_label_widget_base *)find_child(_ui_widget_label, _message_voice_label, false);

	read_details();
	// the text
	if (text)
	{
		if (message_text[0] == 0)
		{
			s_online_message_view *message = list.message;

			if (TEST_FIELD_BIT(message->flag_bits.is_game_invite))
			{
				if (!online_title_is_this_title(message->title_id))
				{
					text->widget_text_set_from_screen(_text_message_default_other_game_invite);
				}
				else
				{
					text->widget_text_set_from_screen(_text_message_default_game_invite);
				}
			}
			else if (TEST_FIELD_BIT(message->flag_bits.is_friend_request))
			{
				text->widget_text_set_from_screen(_text_message_default_friend_request);
			}
			else if (TEST_FIELD_BIT(message->flag_bits.is_clan_invite))
			{
				text->widget_text_set_from_screen(_text_message_default_clan_invite);
			}
			else
			{
				text->widget_text_set_from_screen(_text_message_default);
			}
		}
		else
		{
			text->widget_get_text()->set_text(message_text);
		}
	}
	// the time it was sent
	if (time_text)
	{
		s_online_message_view *message = list.message;
		FILETIME local_time;
		SYSTEMTIME system_time;

		if (FileTimeToLocalFileTime(&message->times.sent_time, &local_time) &&
			FileTimeToSystemTime(&local_time, &system_time))
		{
			g_online_message_local_time = system_time;
			if (system_time.wHour < k_message_noon_hour)
			{
				time_text->widget_text_set_from_screen(_text_message_sent_before_noon);
			}
			else
			{
				time_text->widget_text_set_from_screen(_text_message_sent_at_or_after_noon);
			}
		}
	}
	// the voice mail, and the prompt of the button that plays it
	if (voice_text)
	{
		if (shows_voice_status)
		{
			voice_text->is_visible = true;
			if (voice_mail_duration > 0)
			{
				voice_text->widget_text_set_from_screen(_text_message_has_voice_mail);
			}
			else
			{
				voice_text->widget_text_set_from_screen(_text_message_no_voice_mail);
			}
		}
		else
		{
			voice_text->is_visible = false;
		}
	}
	if (shows_voice_status && voice_mail_duration > 0)
	{
		subtitle.widget_text_set_from_screen(_text_message_play_voice_mail);
	}
	else
	{
		widget_text_set_subtitle(&subtitle, _ui_subtitle_message);
	}
}

// Reads the message details when the service finishes sending them. Only a user who may use voice gets
// text and voice mail. If the voice recording is stored apart from the message, the screen requests
// a separate download. Only that download supplies the byte count needed for playback.
__forceinline void c_xbox_live_message_display_screen::read_details()
{
	if (details_task_index != NONE)
	{
		switch (online_task_poll(details_task_index))
		{
		case _online_task_started:
			return;
		case _online_task_has_first_results:
			return;
		case _online_task_finished:
		{
			bool stored_apart = false;
			DWORD stored_size;

			if (player_slot_can_use_voice(get_controller_index()) &&
				online_message_details_get_property(details_task_index, _message_property_text, message_text,
					sizeof(message_text), &stored_apart, &stored_size))
			{
				parse_replace_private_use_characters(message_text, k_message_text_capacity);
				if (online_message_details_get_property(details_task_index, _message_property_text_language,
					&text_language, sizeof(text_language), &stored_apart, &stored_size))
				{
					// The original queries the console language and discards the answer.
					XGetLanguage();
				}
			}

			// The meter uses the duration in milliseconds. Only update_attachment gets the byte count for playback.
			voice_mail_length = 0;
			voice_format = 0;
			voice_mail_duration = 0;
			if (!player_slot_can_use_voice(get_controller_index()))
			{
				shows_voice_status = true;
			}
			else if (online_message_details_get_property(details_task_index, _message_property_voice_format,
				&voice_format, sizeof(voice_format), &stored_apart, &stored_size) &&
				voice_format == k_voice_mail_format &&
				online_message_details_get_property(details_task_index, _message_property_voice_duration,
					&voice_mail_duration, sizeof(voice_mail_duration), &stored_apart, &stored_size))
			{
				if (online_message_details_get_property(details_task_index, _message_property_voice_mail, attachment,
					sizeof(attachment), &stored_apart, &stored_size) || stored_apart)
				{
					shows_voice_status = true;
					if (stored_apart)
					{
						attachment_task_index = online_message_download_attachment(details_task_index,
							_message_property_voice_mail, attachment, sizeof(attachment));
					}
				}
			}
			session_id = 0;
			online_message_details_get_property(details_task_index, _message_property_session_id, &session_id,
				sizeof(session_id), &stored_apart, &stored_size);
		}
		}
		online_task_close(details_task_index);
		details_task_index = NONE;
	}
}

// Requests playback of a complete download. A finished task with no result or mismatched
// byte counts clears the length, format and meter duration. A failed task leaves them alone.
// @retail 0x2c77fe
void c_xbox_live_message_display_screen::update_attachment()
{
	if (attachment_task_index != NONE)
	{
		switch (online_task_poll(attachment_task_index))
		{
		case _online_task_started:
			return;
		case _online_task_has_first_results:
			return;
		case _online_task_finished:
		{
			BYTE *data;
			DWORD total_size;
			bool success = online_message_download_get_results(attachment_task_index, &voice_mail_length, &data,
				&total_size);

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

// Requests a stop and then playback from the start. Only a zero byte count sounds an error.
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
		ui_play_sound(_ui_sound_error);
	}
}

// Shows the next message from the selected account and requests its details, or requests
// a return if none matches. Guest numbers do not matter. Friend requests count only in
// friends mode and clan invitations only in clan mode.
// @retail 0x2c788a
void c_xbox_live_message_display_screen::show_next_message()
{
	s_target_player_selection selection;

	window_manager_get_target_player(&selection);
	/* The selection must be a user or friend. Both records start with the XUID. */
	XUID const *selected_player_id;
	switch (selection.type)
	{
	case _target_player_user:
		selected_player_id = &selection.xuid;
		break;
	case _target_player_friend:
		selected_player_id = &selection.xuid;
		break;
	default:
		__assume(0);
	}
	// The next message starts with no text or voice recording.
	message_text[0] = 0;
	text_language = 0;
	voice_mail_length = 0;
	voice_format = 0;
	voice_mail_duration = 0;
	shows_voice_status = false;
	if (next_message_index < message_count) do
	{
		c_label_widget_base *title_text = (c_label_widget_base *)find_child(_ui_widget_label, _message_title_label, false);
		long controller_index = get_controller_index();
		s_online_message_view *message = &messages[next_message_index];
		XUID const *xuid = NULL;
		byte other_title;

		if (message)
			xuid = &message->sender;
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
		if (xuid_equal(xuid, selected_player_id, false) &&
			(!TEST_FIELD_BIT(message->flag_bits.is_friend_request) || menu_mode == _selected_player_friend) &&
			(!TEST_FIELD_BIT(message->flag_bits.is_clan_invite) || menu_mode == _selected_player_clan_member))
		{
			// shows its kind, asks for its parts and offers what can be done with it
			if (title_text)
			{
				long string_handle;

				if (TEST_FIELD_BIT(message->flag_bits.is_friend_request))
					string_handle = _text_message_title_friend_request;
				else if (TEST_FIELD_BIT(message->flag_bits.is_game_invite))
				{
					string_handle = _text_message_title_game_invite;
					if (other_title)
						string_handle = _text_message_title_other_game_invite;
				}
				else if (TEST_FIELD_BIT(message->flag_bits.is_clan_invite))
					string_handle = _text_message_title_clan_invite;
				else if (TEST_FIELD_BIT(message->flag_bits.is_type_5))
					string_handle = _text_message_title_type_5;
				else if (TEST_FIELD_BIT(message->flag_bits.is_type_6))
					string_handle = _text_message_title_type_6;
				else if (TEST_FIELD_BIT(message->flag_bits.is_type_7))
					string_handle = _text_message_title_type_7;
				else
					string_handle = TEST_FIELD_BIT(message->flag_bits.is_personal_message) ?
						_text_message_title_personal : _text_message_title_unknown;
				title_text->widget_text_set_from_screen(string_handle);
			}
			details_task_index = online_message_details(controller_index, (const s_online_message_entry *)message);
			list.set_message(message);
			next_message_index++;
			return;
		}
		next_message_index++;
	} while (next_message_index < message_count);
	is_return_pending = true;
}

// Shows the next matching message or requests a return if none remains.
// @retail 0x2c7215
void message_list_show_next(c_xbox_live_message_list *list)
{
	((c_xbox_live_message_display_screen *)list->get_screen())->show_next_message();
}

// Accepts the friend request if connected and advances even if disconnected.
// @retail 0x2c6fcf
void message_list_accept_friend_request(s_widget_event_header **controller, c_xbox_live_message_list *list)
{
	online_friend_request_accept((*controller)->controller_index);
	message_list_show_next(list);
}

// Starts the clan invitation checks and shows the next message without waiting for approval or confirmation.
// @retail 0x2c705c
void message_list_accept_clan_invite(c_xbox_live_message_list *list, s_widget_event_header **controller)
{
	s_online_message_view *message = list->message;

	g_inviting_clan = message->clan;
	clan_invite_begin_acceptance((*controller)->controller_index);
	message_list_show_next(list);
}

// Tries to join the game in the displayed invitation. Without a session ID, the selection needs a friend record.
// @retail 0x2c7142
void message_list_join_game(c_xbox_live_message_list *list, long controller_index)
{
	c_xbox_live_message_display_screen *screen = (c_xbox_live_message_display_screen *)list->get_screen();

	online_message_join_invited_game(controller_index, list->message, screen->session_id);
}

// Handles confirmation of leaving the campaign and always returns true to close the dialog.
// Tries to join the invited game if the message list still exists.
// @retail 0x2c712a
bool __stdcall message_list_join_game_confirmed(long controller_index)
{
	if (g_online_message_confirmation_list)
	{
		message_list_join_game(g_online_message_confirmation_list, controller_index);
	}
	return true;
}

/* Tries to join the invited game. During a campaign the player must first confirm leaving it. */
// @retail 0x2c7165
void message_list_accept_game_invite(c_xbox_live_message_list *list, s_widget_event_header **controller)
{
	if (g_current_game->game_mode == _game_mode_campaign_level)
	{
		g_online_message_confirmation_list = list;
		dialog_choice_show(_window_channel_dialog, _dialog_leave_game_to_join, k_window_channel_shared_window,
			1 << (*controller)->controller_index, message_list_join_game_confirmed, 0, 0);
	}
	else
	{
		message_list_join_game(list, (*controller)->controller_index);
	}
}

/* Tries to decline an invitation or friend request, or delete any other message, then
   advances regardless of success. The menu calls this only to decline a game invitation or to delete.
   The clan branch would use the ID already in g_inviting_clan, because nothing here sets it from the message. */
// @retail 0x2c71a0
void message_list_dismiss_message(c_xbox_live_message_list *list, s_widget_event_header **controller)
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

/* Requests voice mail playback again or gives the error sound if the byte count is zero. */
// @retail 0x2c6fbc
void message_list_play_voice(c_xbox_live_message_list *list, s_widget_event_header **controller)
{
	((c_xbox_live_message_display_screen *)list->get_screen())->play_voice_mail((*controller)->controller_index);
}

// Handles message buttons and returns true if the list or its base widget handles the event.
// B requests the selected player's actions. X requests voice mail playback.
// The event serves as a controller reference because both store the controller index at the same offset.
// @retail 0x2c6b20
bool c_xbox_live_message_list::on_event(s_widget_event *event)
{
	c_xbox_live_message_display_screen *screen = (c_xbox_live_message_display_screen *)get_screen();
	bool handled = false;

	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
			if (screen)
			{
				handled = true;
				screen->is_return_pending = handled;
			}
			break;
		case _gamepad_button_x:
			message_list_play_voice(this, (s_widget_event_header **)&event);
			handled = true;
			break;
		}
	}
	if (!handled)
	{
		handled = ((c_widget *)this)->c_widget::on_event(event);
	}
	return handled;
}

#define k_longest_voice_mail_milliseconds 15000.0f

// Updates the message and voice mail display or returns to the menu of actions for the selected player (the Y menu).
// Before it opens that menu, the screen waits for the same window to be free on every lower channel.
// The mode for any player opens the actions for a recent one. Only an unknown mode gets the default actions.
// @retail 0x2c7410
void c_xbox_live_message_display_screen::update_tree()
{
	c_ui_image *meter = (c_ui_image *)find_child(_ui_widget_image, _message_voice_meter, false);

	if (meter)
	{
		meter->fill_fraction = (real)voice_mail_duration * (1.0f / k_longest_voice_mail_milliseconds);
	}
	if (!is_return_pending && list.message)
	{
		update_details();
		update_attachment();
	}
	else if (!screen_lower_channel_window_in_use(this))
	{
		s_screen_parameters parameters;

		parameters.unused0c = 0;
		screen_parameters_initialize(&parameters, 0, 0, (word)(1 << get_controller_index()),
			_window_channel_submenu, k_window_channel_shared_window, (long)y_menu_load_default_actions);
		switch (menu_mode)
		{
		case _selected_player_any:
			parameters.load = y_menu_load_recent_actions;
			break;
		case _selected_player_friend:
			parameters.load = y_menu_load_friend_actions;
			break;
		case _selected_player_clan_member:
			parameters.load = y_menu_load_clan_actions;
			break;
		case _selected_player_recent:
			parameters.load = y_menu_load_recent_actions;
			break;
		case _selected_player_postgame:
			parameters.load = y_menu_load_postgame_actions;
			break;
		}
		parameters.load(&parameters);
		start_animation(_widget_animation_close);
		is_return_pending = false;
	}
	c_ui_widget::update_tree();
}

/* Returns true if the first message belongs after the second.
   Game invitations come first. Within each group, newer messages come first. */
// @retail 0x2c72f0
bool __stdcall message_compare(const void *first, const void *second, const void *context)
{
	s_online_message_view const *first_message = (s_online_message_view const *)first;
	s_online_message_view const *second_message = (s_online_message_view const *)second;
	bool result = false;

	if (TEST_FIELD_BIT(second_message->flag_bits.is_game_invite) &&
		!TEST_FIELD_BIT(first_message->flag_bits.is_game_invite))
	{
		result = true;
	}
	else if (TEST_FIELD_BIT(first_message->flag_bits.is_game_invite) &&
		!TEST_FIELD_BIT(second_message->flag_bits.is_game_invite))
	{
		result = false;
	}
	else if (first_message->times.sent_time.dwHighDateTime < second_message->times.sent_time.dwHighDateTime ||
		(first_message->times.sent_time.dwHighDateTime == second_message->times.sent_time.dwHighDateTime &&
		first_message->times.sent_time.dwLowDateTime < second_message->times.sent_time.dwLowDateTime))
	{
		result = true;
	}
	return result;
}

// Sorts the inbox and shows the first match or requests a return.
// Either way, saves the voice mode and requests voice mail mode.
// @retail 0x2c7346
void c_xbox_live_message_display_screen::on_loaded()
{
	online_messages_enumerate(get_controller_index(), (s_online_message_entry *)messages, &message_count);
	array_quicksort(messages, message_count, sizeof(s_online_message_view), message_compare, 0);
	show_next_message();
	c_ui_screen::on_loaded();
	voice_port_mode = voice_get_port_mode(get_controller_index());
	voice_set_port_mode(get_controller_index(), _voice_port_voice_mail);
}

// Acts on the displayed message. Accepting a friend request or clan invitation, declining
// a game invitation and deleting a message advance without waiting for success or confirmation.
// Show Next (_message_action_show_next) advances without changing the message.
// @retail 0x2c6ecf
void c_xbox_live_message_list::handle_item(s_widget_event_header **controller, long *item)
{
	if (*item != NONE)
	{
		switch (((s_list_item_record *)data->data)[*item & k_record_pool_index_mask].item)
		{
		case _message_action_accept_friend_request:
			message_list_accept_friend_request(controller, this);
			break;
		case _message_action_decline_friend_request:
			message_list_decline_friend_request(this, controller);
			break;
		case _message_action_block_friend_request:
			message_list_ask_block_friend(this, controller);
			break;
		case _message_action_accept_clan_invite:
			message_list_accept_clan_invite(this, controller);
			break;
		case _message_action_decline_clan_invite:
			message_list_decline_clan_invite(this, controller);
			break;
		case _message_action_block_clan_invite:
			message_list_ask_block_clan(this, controller);
			break;
		case _message_action_accept_other_game_invite:
			message_list_accept_game_invite(this, controller);
			break;
		case _message_action_accept_game_invite:
			message_list_accept_game_invite(this, controller);
			break;
		case _message_action_show_next:
			message_list_show_next(this);
			break;
		case _message_action_decline_other_game_invite:
			message_list_dismiss_message(this, controller);
			break;
		case _message_action_decline_game_invite:
			message_list_dismiss_message(this, controller);
			break;
		case _message_action_delete:
			message_list_dismiss_message(this, controller);
			break;
		case _message_action_send_feedback:
			live_feedback_open_for_message((*controller)->controller_index);
			break;
		case _message_action_reply:
			message_list_reply(this, controller);
			break;
		}
	}
}

/* ---- the screen of one category's settings ---- */

// Queues and returns the category screen for the variant being edited.
// Supply a valid channel and window slot. Some channels use the slot without checking its bounds.
// A rejected request leaves the caller with a dangling pointer.
// @retail 0x2c7dc3
c_ui_screen *__stdcall variant_category_screen_load(s_screen_parameters *parameters)
{
	c_variant_category_options_screen *screen = new c_variant_category_options_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_id = _screen_variant_category;
	screen->list.uses_session_variant = false;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Queues and returns the category screen for the session variant.
// Supply a valid channel and window slot. Some channels use the slot without checking its bounds.
// A rejected request leaves the caller with a dangling pointer.
// @retail 0x2c7e0f
c_ui_screen *__stdcall variant_category_screen_load_session(s_screen_parameters *parameters)
{
	c_variant_category_options_screen *screen = new c_variant_category_options_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_id = _screen_variant_category_for_squad;
	screen->list.uses_session_variant = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates a category screen whose loader chooses the variant to edit.
// @retail 0x2c7e5b
c_variant_category_options_screen::c_variant_category_options_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(NONE, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2c7e8d deleting c_variant_category_options_screen
// @retail 0x2c7eab destructor c_variant_category_options_screen

// Passes the event to the base screen and returns true if it handles the event.
// For the session variant, B or Back first queues the squad settings.
// @retail 0x2c7ec0
bool c_variant_category_options_screen::on_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_back:
			if (list.uses_session_variant)
			{
				s_screen_parameters parameters;

				parameters.unused0c = 0;
				screen_parameters_initialize(&parameters, 0, 0, 1 << event->controller_index,
					_window_channel_submenu, k_window_channel_shared_window, (long)squad_settings_screen_load);
				parameters.load(&parameters);
			}
			break;
		}
	}
	return c_ui_screen::on_event(event);
}

// Returns the category loader for the session or the local editor.
// @retail 0x2c7a9f
screen_load_proc c_variant_category_options_screen::get_load_proc()
{
	return list.uses_session_variant ? variant_category_screen_load_session : variant_category_screen_load;
}

/* ---- the values that one setting of a variant can take ---- */

/* A row points to a possible value or null for an empty row.
   The salt identifies this use of the pool slot. */
struct s_variant_setting_datum
{
	short salt;
	byte padding_after_salt[2];
	s_game_variant_setting_option *option;
};
CHECK_OFFSET(s_variant_setting_datum, option, 4);

/* Returns the variant being edited, or a copy of the session's variant in buffer, or null if the session has none. */
static __forceinline s_game_variant *variant_settings_get_variant(bool uses_session_variant, s_game_variant *buffer)
{
	s_game_variant *variant = uses_session_variant ? buffer : &g_window_manager.edited_variant;

	if (uses_session_variant)
	{
		byte *data = network_session_interface_get_game_variant();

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

inline void *c_variant_parameter_setting_list::get_item_data() { return items; }

inline long c_variant_parameter_setting_list::get_item_count() { return NUMBEROF(items); }

// Shows the setting's name and its first matching option, or a blank if none matches.
// A missing variant or field counts as zero.
// @retail 0x2c7c56
void c_variant_category_options_list::bind_item_row(c_ui_widget *widget, long unused)
{
	long datum_index = widget_as_list_row(widget)->datum_index;

	if (datum_index != NONE)
	{
		s_variant_category_option_datum *datum = (s_variant_category_option_datum *)record_pool_lookup(data,
			datum_index);
		c_ui_widget *name_text = widget->find_child(_ui_widget_label, 0, false);
		c_ui_widget *value_text = widget->find_child(_ui_widget_label, 1, false);

		if (datum && datum->definition && datum->definition->string_list_index != NONE)
		{
			if (name_text)
			{
				s_game_variant_setting_definition *definition = datum->definition;
				word name[k_localized_text_capacity];

				name[0] = 0;
				localized_text_copy(definition->string_list_index, definition->name_string, name);
				name_text->widget_get_text()->set_text(name);
			}
			if (value_text)
			{
				s_game_variant buffer;
				s_game_variant *variant = variant_settings_get_variant(uses_session_variant, &buffer);
				long value = game_variant_read_menu_option(variant, datum->definition->setting_index);
				s_game_variant_setting_definition *definition = datum->definition;
				s_game_variant_setting_option *option = game_variant_setting_find_option(definition, value);
				word text[k_localized_text_capacity];

				text[0] = 0;
				if (option)
				{
					localized_text_copy(definition->string_list_index, option->name_string, text);
				}
				value_text->widget_get_text()->set_text(text);
			}
		}
	}
}

// Prepares the list of possible values before the caller supplies the setting index.
// @retail 0x2c7f1d
c_variant_parameter_setting_list::c_variant_parameter_setting_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_variant_parameter_setting_list::handle_item)
{
	setting_index = NONE;
	definition = 0;
	uses_session_variant = false;
}

/* Makes a row per value. A missing or empty definition gets one empty row and no selection handler. */
// @retail 0x2c7f7f
void c_variant_parameter_setting_list::attach_items()
{
	definition = game_variant_settings_find_setting(setting_index);
	if (definition && definition->option_count > 0)
	{
		data = user_interface_data_new("variant parameter setting list", definition->option_count,
			sizeof(s_variant_setting_datum));
		record_pool_activate(data);
		for (long i = 0; i < data->maximum_count; i++)
		{
			s_game_variant_setting_option *option = &definition->options[i];

			((s_variant_setting_datum *)data->data)[record_pool_allocate(data) & k_record_pool_index_mask].option = option;
		}
		delegate_register(&item_handlers, &handler);
	}
	else
	{
		data = user_interface_data_new("EMPTY variant parameter setting list", 1, sizeof(s_variant_setting_datum));
		record_pool_activate(data);
		((s_variant_setting_datum *)data->data)[record_pool_allocate(data) & k_record_pool_index_mask].option = 0;
	}
	((c_widget *)this)->c_widget::attach_items();
}

// Shows the name of the row's value, from the string list of the setting it belongs to.
// @retail 0x2c803b
void c_variant_parameter_setting_list::bind_item_row(c_ui_widget *widget, long unused)
{
	long datum_index = widget_as_list_row(widget)->datum_index;

	if (datum_index != NONE)
	{
		s_variant_setting_datum *datum = (s_variant_setting_datum *)record_pool_lookup(data, datum_index);
		c_ui_widget *text = widget->find_child(_ui_widget_label, 0, false);

		if (definition && definition->string_list_index != NONE && datum && text && datum->option)
		{
			word buffer[k_localized_text_capacity];

			buffer[0] = 0;
			localized_text_copy(definition->string_list_index, datum->option->name_string, buffer);
			text->widget_get_text()->set_text(buffer);
		}
	}
}

// Focuses the first option that matches the current value, if any.
// @retail 0x2c80c6
void c_variant_parameter_setting_list::select_current_value()
{
	s_game_variant buffer;
	s_game_variant *variant = variant_settings_get_variant(uses_session_variant, &buffer);

	if (variant)
	{
		long value = game_variant_read_menu_option(variant, setting_index);
		s_list_item_iterator iterator;

		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.iterator.data = data;
		while (list_item_iterator_next(&iterator))
		{
			s_game_variant_setting_option *option = ((s_variant_setting_datum *)iterator.item)->option;

			if (option && option->value == value)
			{
				select_datum(iterator.iterator.datum_index);
				break;
			}
		}
	}
}

/* Opens the lobby rules for the supplied game type if recognized. */
static __forceinline void open_game_engine_settings(long variant_engine, s_widget_event_header **controller)
{
	long category_id;

	switch (variant_engine)
	{
	case _match_engine_capture_the_flag:
		category_id = k_first_variant_lobby_page + _variant_page_type_capture_the_flag;
		break;
	case _match_engine_slayer:
		category_id = k_first_variant_lobby_page + _variant_page_type_slayer;
		break;
	case _match_engine_oddball:
		category_id = k_first_variant_lobby_page + _variant_page_type_oddball;
		break;
	case _match_engine_king_of_the_hill:
		category_id = k_first_variant_lobby_page + _variant_page_type_king_of_the_hill;
		break;
	case _match_engine_juggernaut:
		category_id = k_first_variant_lobby_page + _variant_page_type_juggernaut;
		break;
	case _match_engine_territories:
		category_id = k_first_variant_lobby_page + _variant_page_type_territories;
		break;
	case _match_engine_assault:
		category_id = k_first_variant_lobby_page + _variant_page_type_assault;
		break;
	default:
		return;
	}
	variant_category_screen_open(category_id, _window_channel_submenu, k_window_channel_shared_window,
		1 << (*controller)->controller_index);
}

// Tries to apply the chosen value and starts closing the picker.
// Only the lobby leader can request a session variant change. The host applies it.
// The picker reopens the game type's rules even if the session request fails.
// @retail 0x2c8159
void c_variant_parameter_setting_list::handle_item(s_widget_event_header **controller, long *item)
{
	s_variant_setting_datum *datum = (s_variant_setting_datum *)record_pool_lookup(data, *item);

	if (datum && datum->option)
	{
		s_game_variant buffer;
		s_game_variant *variant = variant_settings_get_variant(uses_session_variant, &buffer);

		if (variant)
		{
			game_variant_set_setting(setting_index, variant, datum->option->value);
			if (uses_session_variant)
			{
				session_lobby_set_variant(variant);
				open_game_engine_settings(variant->engine_type, controller);
			}
		}
	}
	get_screen()->start_animation(_widget_animation_close);
}

// Creates the screen for choosing a single setting's value.
// @retail 0x2c8252
c_variant_parameter_setting_screen::c_variant_parameter_setting_screen(long channel, long window_slot,
	word user_flags) :
	c_screen_with_menu(_screen_variant_parameter, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// Shows the setting's title and description when available and tries to focus its current value.
// @retail 0x2c8287
void c_variant_parameter_setting_screen::on_loaded()
{
	word buffer[k_localized_text_capacity];
	c_ui_widget *title = find_child(_ui_widget_label, _variant_setting_title_label, false);
	c_ui_widget *description = find_child(_ui_widget_label, _variant_setting_description_label, false);
	long setting_index = list.setting_index;
	s_game_variant_setting_definition *definition = game_variant_settings_find_setting(setting_index);

	if (definition)
	{
		long string_list = definition->string_list_index;
		if (string_list != NONE)
		{
			if (title)
			{
				buffer[0] = 0;
				localized_text_copy(string_list, definition->title_text, buffer);
				title->widget_get_text()->set_text(buffer);
			}
			if (description)
			{
				buffer[0] = 0;
				localized_text_copy(definition->string_list_index, definition->description_string, buffer);
				description->widget_get_text()->set_text(buffer);
			}
		}
	}
	list.select_current_value();
	c_ui_screen::on_loaded();
}

// Selects the variant and queues the screen. A rejected request frees the screen.
// Supply a valid slot because some channels use it without checking its bounds.
// The caller must set the setting index before the window loads the screen.
// @retail 0x2c8349
void variant_setting_screen_setup(c_variant_parameter_setting_screen *screen, bool is_heap_allocated,
	s_screen_parameters *parameters, bool uses_session_variant)
{
	screen->is_heap_allocated = is_heap_allocated;
	screen->list.uses_session_variant = uses_session_variant;
	screen->screen_queue_in_window(parameters);
}

// Creates the screen that chooses the value of a setting of the variant being edited.
// @retail 0x2c8362
c_ui_screen *__stdcall variant_setting_screen_load(s_screen_parameters *parameters)
{
	c_variant_parameter_setting_screen *screen = new c_variant_parameter_setting_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	variant_setting_screen_setup(screen, true, parameters, false);
	return screen;
}

// Creates the screen that chooses the value of a setting for the variant of the session.
// @retail 0x2c83a4
c_ui_screen *__stdcall variant_setting_screen_load_session(s_screen_parameters *parameters)
{
	c_variant_parameter_setting_screen *screen = new c_variant_parameter_setting_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	variant_setting_screen_setup(screen, true, parameters, true);
	return screen;
}

// Returns the setting loader for the session or the local editor.
// @retail 0x2c7ab3
screen_load_proc c_variant_parameter_setting_screen::get_load_proc()
{
	return list.uses_session_variant ? variant_setting_screen_load_session : variant_setting_screen_load;
}

/* ---- the player's appearance ---- */

// Keeps a copy of the edited profile's settings, so that leaving the screen with B can undo the choice.
// @retail 0x2c87be abstract
c_profile_setting_screen::c_profile_setting_screen(long screen_id, long channel, long window_slot, word user_flags,
	void *list) :
	c_screen_with_menu(screen_id, channel, window_slot, user_flags, list),
	restore_on_back(true)
{
	memcpy(settings, &g_window_manager.profile_edit.settings, sizeof(settings));
}

// Passes the event to the base screen and returns true if that screen handles it.
// When restore_on_back is set, B or Back first restores the settings saved by the constructor.
// @retail 0x2c87fe
bool c_profile_setting_screen::on_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_back:
			if (restore_on_back)
				memcpy(&g_window_manager.profile_edit.settings, settings,
					sizeof(g_window_manager.profile_edit.settings));
			break;
		}
	}

	// The original keeps this answer on the stack.
	bool result = c_ui_screen::on_event(event);
	bool const &handled = result;

	return handled;
}

/* the choice of one part of the emblem, its foreground or its background */
class c_player_emblem_screen : public c_profile_setting_screen
{
public:
	c_player_emblem_screen(long channel, long window_slot, word user_flags, long emblem_part);

	/* Applies the focused image, if any, and previews the emblem until closing starts. */
	virtual void update_tree();
	virtual bool on_event(s_widget_event *event);
	/* focuses the emblem the profile has */
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_choose_emblem_list list;
	long emblem_part;
};

// Creates the screen that chooses the foreground of the player's emblem.
// @retail 0x2c8858
c_ui_screen *__stdcall emblem_foreground_screen_load(s_screen_parameters *parameters)
{
	c_player_emblem_screen *screen = new c_player_emblem_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags, _emblem_foreground);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen that chooses the background of the player's emblem.
// @retail 0x2c8896
c_ui_screen *__stdcall emblem_background_screen_load(s_screen_parameters *parameters)
{
	c_player_emblem_screen *screen = new c_player_emblem_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags, _emblem_background);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

/* Returns the screen ID for choosing the foreground or background of the emblem. */
static __forceinline long emblem_screen_id(long emblem_part)
{
	long screen_id;

	switch (emblem_part)
	{
	case _emblem_foreground:
		screen_id = _screen_emblem_foreground;
		break;
	case _emblem_background:
		screen_id = _screen_emblem_background;
		break;
	default:
		__assume(0);
	}
	return screen_id;
}

// Creates the picker for the foreground or background of the emblem.
// @retail 0x2c88d5
c_player_emblem_screen::c_player_emblem_screen(long channel, long window_slot, word user_flags, long emblem_part) :
	c_profile_setting_screen(emblem_screen_id(emblem_part), channel, window_slot, user_flags, &list),
	list(user_flags, emblem_part),
	emblem_part(emblem_part)
{
}

// Handles emblem controls and returns true if this screen or the profile settings screen handles the event.
// X toggles how the emblem is drawn on the foreground screen. All other events go to the profile settings screen.
// @retail 0x2cb1d4
bool c_player_emblem_screen::on_event(s_widget_event *event)
{
	bool result;
	switch (event->type)
	{
	case _widget_event_button:
		switch (event->param)
		{
		case _gamepad_button_x:
			if (emblem_part == _emblem_foreground)
			{
				g_window_manager.profile_edit.settings.emblem_toggle ^= true;
				result = true;
				goto done;
			}
			break;
		}
		break;
	}
	result = c_profile_setting_screen::on_event(event);
done:
	return result;
}

// Returns the loader for the part of the emblem being edited.
// @retail 0x2c8920
screen_load_proc c_player_emblem_screen::get_load_proc()
{
	screen_load_proc result;

	switch (emblem_part)
	{
	case _emblem_foreground:
		result = emblem_foreground_screen_load;
		break;
	case _emblem_background:
		result = emblem_background_screen_load;
		break;
	default:
		__assume(0);
	}
	return result;
}

// @retail 0x2c8936 deleting c_player_emblem_screen
// @retail 0x2c8a7a destructor c_player_emblem_screen

// Applies the focused image and previews the emblem until closing starts. The low byte of the image's record index is
// the emblem number.
// The widget copies the entire appearance record starting at the colors array.
// @retail 0x2cb174
void c_player_emblem_screen::update_tree()
{
	if (!ANIMATION_FLAG(animation, _animation_closing_bit))
	{
		long datum = list.get_focused_datum();
		c_emblem_widget *emblem;

		if (datum != NONE)
		{
			switch (emblem_part)
			{
			case _emblem_foreground:
				g_window_manager.profile_edit.settings.emblems[_emblem_foreground] = (byte)datum;
				break;
			case _emblem_background:
				g_window_manager.profile_edit.settings.emblems[_emblem_background] = (byte)datum;
				break;
			default:
				__assume(0);
			}
		}
		emblem = (c_emblem_widget *)find_child(_ui_widget_emblem, 0, false);
		if (emblem)
		{
			emblem_widget_set_appearance(emblem, NONE, NONE, g_window_manager.profile_edit.settings.colors);
		}
	}
	c_ui_widget::update_tree();
}

// Focuses the image the profile uses for this part of the emblem.
// @retail 0x2cb144
void c_player_emblem_screen::on_loaded()
{
	byte emblem;

	switch (emblem_part)
	{
	case _emblem_foreground:
		emblem = g_window_manager.profile_edit.settings.emblems[_emblem_foreground];
		break;
	case _emblem_background:
		emblem = g_window_manager.profile_edit.settings.emblems[_emblem_background];
		break;
	default:
		__assume(0);
	}
	list.select_item(emblem);
	c_ui_screen::on_loaded();
}

/* Slots in s_player_profile_settings::colors hold a palette index or NONE for no color. */
enum e_player_color_slot
{
	_player_color_first = 0,
	_player_color_second,
	_player_color_third,
	_player_color_fourth
};

// Returns the load procedure of the screen for one of the four player colors, or null.
// @retail 0x2c89db
screen_load_proc player_color_screen_get_loader(long index)
{
	screen_load_proc result = 0;

	switch (index)
	{
	case _player_color_first:
		result = player_color_screen_load_first;
		break;
	case _player_color_second:
		result = player_color_screen_load_second;
		break;
	case _player_color_third:
		result = player_color_screen_load_third;
		break;
	case _player_color_fourth:
		result = player_color_screen_load_fourth;
		break;
	}
	return result;
}

// Creates the screen that chooses one of the four player colors, given by its index.
// @retail 0x2c8954
c_ui_screen *player_color_screen_create(s_screen_parameters *parameters, long index)
{
	c_player_color_screen *screen = new c_player_color_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->color_slot_index = index;
	screen->list.color_slot_index = index;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the screen that chooses the first of the four player colors.
// @retail 0x2c8998
c_ui_screen *__stdcall player_color_screen_load_first(s_screen_parameters *parameters)
{
	return player_color_screen_create(parameters, _player_color_first);
}

// Creates the screen that chooses the second of the four player colors.
// @retail 0x2c89a8
c_ui_screen *__stdcall player_color_screen_load_second(s_screen_parameters *parameters)
{
	return player_color_screen_create(parameters, _player_color_second);
}

// Creates the screen that chooses the third of the four player colors.
// @retail 0x2c89b9
c_ui_screen *__stdcall player_color_screen_load_third(s_screen_parameters *parameters)
{
	return player_color_screen_create(parameters, _player_color_third);
}

// Creates the screen that chooses the fourth of the four player colors.
// @retail 0x2c89ca
c_ui_screen *__stdcall player_color_screen_load_fourth(s_screen_parameters *parameters)
{
	return player_color_screen_create(parameters, _player_color_fourth);
}

// Creates the color picker. Its list defaults to the first color slot.
// @retail 0x2c8a02
c_player_color_screen::c_player_color_screen(long channel, long window_slot, word user_flags) :
	c_profile_setting_screen(_screen_player_color, channel, window_slot, user_flags, &list),
	list(user_flags)
{
	list.color_slot_index = _player_color_first;
}

// Returns the loader for the color slot being edited.
// @retail 0x2c8a6f
screen_load_proc c_player_color_screen::get_load_proc()
{
	return player_color_screen_get_loader(color_slot_index);
}

// Tries to focus the profile's color for this slot. NONE has no row.
// The range check always tests the first slot and accepts NONE.
// @retail 0x2c8a3d
void c_player_color_screen::on_loaded()
{
	char color = (char)g_window_manager.profile_edit.settings.colors[_player_color_first];

	if (color >= NONE && color < k_player_palette_count)
	{
		list.select_item((char)g_window_manager.profile_edit.settings.colors[color_slot_index]);
	}
	c_ui_screen::on_loaded();
}

/* the choice of the player's model */
class c_player_model_screen : public c_profile_setting_screen
{
public:
	c_player_model_screen(long channel, long window_slot, word user_flags);

	/* Writes the focused model or NONE to the profile until the screen starts closing. */
	virtual void update_tree();
	/* Tries to focus the profile's model. Only models 0 and 1 have rows. */
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_choose_model_list list;
};

// Creates the screen that chooses the player's model.
// @retail 0x2c8a8f
c_ui_screen *__stdcall player_model_screen_load(s_screen_parameters *parameters)
{
	c_player_model_screen *screen = new c_player_model_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the model picker with a copy of the settings for cancellation.
// @retail 0x2c8acb
c_player_model_screen::c_player_model_screen(long channel, long window_slot, word user_flags) :
	c_profile_setting_screen(_screen_player_model, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// Returns the loader for the model picker.
// @retail 0x2c8aff
screen_load_proc c_player_model_screen::get_load_proc()
{
	return player_model_screen_load;
}

// @retail 0x2c8b32 deleting c_player_model_screen
// @retail 0x2c8b50 destructor c_player_model_screen

// Writes the focused model or NONE to the profile until closing starts.
// @retail 0x2cb4e2
void c_player_model_screen::update_tree()
{
	if (!ANIMATION_FLAG(animation, _animation_closing_bit))
	{
		g_window_manager.profile_edit.settings.model = (byte)list.get_focused_datum();
	}
	c_ui_widget::update_tree();
}

// Tries to focus the profile's model. The validity check accepts NONE and models 0 through 3.
// Only models 0 and 1 have rows in this list.
// @retail 0x2c8b05
void c_player_model_screen::on_loaded()
{
	if (player_model_is_valid(&g_window_manager.profile_edit.settings.model))
	{
		list.select_item((char)g_window_manager.profile_edit.settings.model);
	}
	c_ui_screen::on_loaded();
}

/* ---- the settings menus ---- */

/* a player's profile, as player_slot_get_profile copies it */
#include "player_profile_storage.h"

void player_slot_get_profile(long index, s_player_profile *profile, long *profile_index);

/* the screens of the controller settings */
c_ui_screen *__stdcall thumbstick_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall look_sensitivity_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall invert_look_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall button_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall auto_level_settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall vibration_settings_screen_load(s_screen_parameters *parameters);

/* Opens a submenu for these controllers in the shared window and returns the screen loader's result. */
c_ui_screen *window_manager_open_submenu_screen(word user_flags, long load);

// Creates one row for each way the player can appear to other users online.
// @retail 0x2c5b35
c_xbox_live_appear_offline_list::c_xbox_live_appear_offline_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_xbox_live_appear_offline_list::handle_item)
{
	data = user_interface_data_new("xbox live appear offline list", k_visibility_row_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Focuses the edited profile's Appear Offline setting. A file index of NONE selects
// the first listed controller's setting, or Online for a missing or signed-out slot.
// @retail 0x2c5bc5
void c_xbox_live_appear_offline_list::initialize()
{
	((c_widget *)this)->c_widget::initialize();
	if (g_window_manager.profile_edit.profile_index == NONE)
	{
		s_player_profile profile;
		long profile_index;

		player_slot_get_profile(get_controller_index(), &profile, &profile_index);
		// This reads profile.appear_offline. The two records describe the same bytes.
		// The read through the cast stands to match the original's code.
		// Without Appear Offline the comparison gives 1, the online row.
		select_item(((s_player_profile_settings *)&profile)->appear_offline == 0);
	}
	else
	{
		select_item(g_window_manager.profile_edit.settings.appear_offline == 0);
	}
}

// Labels the offline row Enabled and the online row Disabled.
// @retail 0x2c5c23
void c_xbox_live_appear_offline_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)widget_as_list_row(widget)->datum_index)
		{
		case _visibility_row_offline:
			string_handle = _text_enabled;
			break;
		case _visibility_row_online:
			string_handle = _text_disabled;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// Changes whether the player appears offline and requests a return to the previous menu.
// For the controller's profile, tries to save changed or unsaved settings if the profile has a file index.
// An existing edit of that profile resumes even if no save is needed. The save can run synchronously if the
// background write cannot start.
// With no file index, uses a temporary edit. Another profile's edit stays open and unsaved.
// @retail 0x2c5c63
void c_xbox_live_appear_offline_list::handle_item(s_widget_event_header **controller, long *item)
{
	short index = (short)*item;
	long controller_index = (*controller)->controller_index;
	c_xbox_live_appear_offline_list *list = this;
	bool end_edit = true;
	bool resume_edit_after_save_request = true;
	// Both edits use the menu view of the slot's profile, including unsaved changes.
	s_player_profile profile;
	long profile_index;

	player_slot_get_profile(controller_index, &profile, &profile_index);
	if (g_window_manager.profile_edit.profile_index == NONE)
	{
		profile_edit_begin(controller_index, (s_player_profile_settings *)&profile, profile_index);
		resume_edit_after_save_request = false;
	}
	else if (g_window_manager.profile_edit.profile_index != profile_index)
	{
		end_edit = false;
	}
	switch (index)
	{
	case _visibility_row_offline:
		g_window_manager.profile_edit.settings.appear_offline = true;
		break;
	case _visibility_row_online:
		g_window_manager.profile_edit.settings.appear_offline = false;
		break;
	}
	if (end_edit)
	{
		profile_edit_end();
		if (resume_edit_after_save_request)
		{
			controller_index = (*controller)->controller_index;
			player_slot_get_profile(controller_index, &profile, &profile_index);
			profile_edit_begin(controller_index, (s_player_profile_settings *)&profile, profile_index);
		}
	}
	window_manager_go_back(list->get_screen_channel(), list->get_screen_window_slot());
}

// @retail 0x230573 deleting c_xbox_live_appear_offline_list
// @retail 0x1474b2 destructor c_xbox_live_appear_offline_list

// Creates the list of controller settings.
// @retail 0x2c84b8
c_controller_settings_edit_list::c_controller_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_controller_settings_edit_list::handle_item)
{
	data = user_interface_data_new("controller settings edit list", k_controller_setting_count,
		sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Opens the screen of the chosen setting. The references to the record and controller mask are there to match the
// original's code.
// @retail 0x2c8719
void c_controller_settings_edit_list::handle_item(s_widget_event_header **controller, long *item)
{
	byte *record = record_pool_lookup(data, *item);
	byte *const &record_reference = record;

	if (record_reference)
	{
		short index = (short)*item;
		s_screen_parameters parameters;

		parameters.unused0c = 0;
		long const &controller_mask = 1 << (*controller)->controller_index;
		screen_parameters_initialize(&parameters, 0, 0, controller_mask, _window_channel_menu,
			k_window_channel_shared_window, 0);
		switch (index)
		{
		case _controller_setting_thumbsticks:
			parameters.load = thumbstick_settings_screen_load;
			break;
		case _controller_setting_buttons:
			parameters.load = button_settings_screen_load;
			break;
		case _controller_setting_look_sensitivity:
			parameters.channel = _window_channel_submenu;
			parameters.load = look_sensitivity_settings_screen_load;
			break;
		case _controller_setting_invert_look:
			parameters.channel = _window_channel_submenu;
			parameters.load = invert_look_settings_screen_load;
			break;
		case _controller_setting_auto_level:
			parameters.channel = _window_channel_submenu;
			parameters.load = auto_level_settings_screen_load;
			break;
		default:
			parameters.channel = _window_channel_submenu;
			parameters.load = vibration_settings_screen_load;
			break;
		}
		if (parameters.load)
		{
			parameters.load(&parameters);
		}
	}
}

/* The rows of the multiplayer settings: how the player looks. */
enum e_appearance_setting
{
	_appearance_setting_model = 0,
	_appearance_setting_first_color,
	_appearance_setting_second_color,
	_appearance_setting_third_color,
	_appearance_setting_fourth_color,
	_appearance_setting_emblem_foreground,
	_appearance_setting_emblem_background,
	k_appearance_setting_count
};

// Creates one row for the model, each color and each part of the emblem.
// @retail 0x2c8b65
c_multiplayer_settings_edit_list::c_multiplayer_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_multiplayer_settings_edit_list::handle_item)
{
	data = user_interface_data_new("multiplayer settings edit list", k_appearance_setting_count,
		sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

enum
{
	_text_appearance_model = 0xc0002f8,
	_text_appearance_first_color = 0x120002f9,
	_text_appearance_second_color = 0x120002fa,
	_text_appearance_third_color = 0x120002fb,
	_text_appearance_fourth_color = 0x120002fc,
	_text_appearance_emblem_foreground = 0x110002fd,
	_text_appearance_emblem_background = 0x110002fe
};

// Opens the picker for the chosen model, color, emblem foreground or emblem background.
// @retail 0x2c8cfc
void c_multiplayer_settings_edit_list::handle_item(s_widget_event_header **controller, long *item)
{
	if (record_pool_lookup(data, *item))
	{
		switch ((short)*item)
		{
		case _appearance_setting_model:
			window_manager_open_submenu_screen(1 << (*controller)->controller_index, (long)player_model_screen_load);
			break;
		case _appearance_setting_first_color:
			window_manager_open_submenu_screen(1 << (*controller)->controller_index,
				(long)player_color_screen_load_first);
			break;
		case _appearance_setting_second_color:
			window_manager_open_submenu_screen(1 << (*controller)->controller_index,
				(long)player_color_screen_load_second);
			break;
		case _appearance_setting_third_color:
			window_manager_open_submenu_screen(1 << (*controller)->controller_index,
				(long)player_color_screen_load_third);
			break;
		case _appearance_setting_fourth_color:
			window_manager_open_submenu_screen(1 << (*controller)->controller_index,
				(long)player_color_screen_load_fourth);
			break;
		case _appearance_setting_emblem_foreground:
			window_manager_open_submenu_screen(1 << (*controller)->controller_index,
				(long)emblem_foreground_screen_load);
			break;
		default:
			window_manager_open_submenu_screen(1 << (*controller)->controller_index,
				(long)emblem_background_screen_load);
			break;
		}
	}
}

// @retail 0x2bb731 deleting c_multiplayer_settings_edit_list
// @retail 0x2b783c destructor c_multiplayer_settings_edit_list

/* ---- the settings edit lists ----
   Each choice changes the profile and asks to go back. If the list has saves_on_selection and it is set, the choice
   also requests a save. The last two lists, subtitles and emblems, do not have it.
   A voice mask or voice output also applies to the choosing controller when voice is available. The voice engine
   can reject a mask. */

// @retail 0x2c5dca deleting c_voice_mask_list

// Creates the voice mask choices, which let the player disguise their voice.
// @retail 0x2c5d34
c_voice_mask_list::c_voice_mask_list(word user_flags) :
	c_ui_item_list(user_flags),
	saves_on_selection(false),
	handler(this, (list_item_method)&c_voice_mask_list::handle_item)
{
	data = user_interface_data_new("voice mask list", k_voice_mask_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Focuses the voice mask in the edited profile.
// @retail 0x2c5de8
void c_voice_mask_list::initialize()
{
	((c_widget *)this)->c_widget::initialize();
	select_item((short)g_window_manager.profile_edit.settings.voice_mask);
}

// Labels the voice mask as None or Anonymous.
// @retail 0x2c5e02
void c_voice_mask_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)widget_as_list_row(widget)->datum_index)
		{
		case _voice_mask_none:
			string_handle = _text_none;
			break;
		case _voice_mask_anonymous:
			string_handle = _text_voice_mask_anonymous;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// Sets the profile's voice mask and tries to apply it to the controller if voice is available.
// Then requests a return to the previous menu.
// @retail 0x2c5e42
void c_voice_mask_list::handle_item(s_widget_event_header **controller, long *item)
{
	switch ((short)*item)
	{
	case _voice_mask_none:
		g_window_manager.profile_edit.settings.voice_mask = _voice_mask_none;
		break;
	case _voice_mask_anonymous:
		g_window_manager.profile_edit.settings.voice_mask = _voice_mask_anonymous;
		break;
	}
	if (saves_on_selection)
	{
		profile_edit_save();
	}
	voice_apply_player_voice_mask(g_window_manager.profile_edit.settings.voice_mask, (*controller)->controller_index);
	window_manager_go_back(get_screen_channel(), get_screen_window_slot());
}

// @retail 0x2b8cb1 deleting c_voice_through_tv_list

// Creates the choices for where the player hears voice chat.
// @retail 0x2c5ea7
c_voice_through_tv_list::c_voice_through_tv_list(word user_flags) :
	c_ui_item_list(user_flags),
	saves_on_selection(false),
	handler(this, (list_item_method)&c_voice_through_tv_list::handle_item)
{
	data = user_interface_data_new("voice through tv list", k_voice_output_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Focuses the voice output in the edited profile.
// @retail 0x2c5f3c
void c_voice_through_tv_list::initialize()
{
	((c_widget *)this)->c_widget::initialize();
	select_item((short)g_window_manager.profile_edit.settings.voice_output);
}

// Labels the automatic, speaker, headset and silent choices.
// @retail 0x2c5f56
void c_voice_through_tv_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)widget_as_list_row(widget)->datum_index)
		{
		case _voice_output_automatic:
			string_handle = _text_voice_output_automatic;
			break;
		case _voice_output_speakers:
			string_handle = _text_voice_output_speakers;
			break;
		case _voice_output_headset:
			string_handle = _text_voice_output_headset;
			break;
		case _voice_output_off:
			string_handle = _text_voice_output_off;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// Sets the profile's voice output and applies it to the controller if voice is available.
// Then requests a return to the previous menu.
// @retail 0x2c5fab
void c_voice_through_tv_list::handle_item(s_widget_event_header **controller, long *item)
{
	switch ((short)*item)
	{
	case _voice_output_automatic:
		g_window_manager.profile_edit.settings.voice_output = _voice_output_automatic;
		break;
	case _voice_output_speakers:
		g_window_manager.profile_edit.settings.voice_output = _voice_output_speakers;
		break;
	case _voice_output_headset:
		g_window_manager.profile_edit.settings.voice_output = _voice_output_headset;
		break;
	case _voice_output_off:
		g_window_manager.profile_edit.settings.voice_output = _voice_output_off;
		break;
	}
	if (saves_on_selection)
	{
		profile_edit_save();
	}
	voice_set_port_output((*controller)->controller_index, g_window_manager.profile_edit.settings.voice_output);
	window_manager_go_back(get_screen_channel(), get_screen_window_slot());
}

// Creates the list of thumbstick layouts.
// @retail 0x2c602e
c_thumbstick_settings_edit_list::c_thumbstick_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	saves_on_selection(false),
	handler(this, (list_item_method)&c_thumbstick_settings_edit_list::handle_item)
{
	data = user_interface_data_new("thumbstick settings edit list", k_stick_layout_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Shows the name of the thumbstick layout in this row.
// @retail 0x2c60c3
void c_thumbstick_settings_edit_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)widget_as_list_row(widget)->datum_index)
		{
		case _stick_layout_default:
			string_handle = _string_id_default;
			break;
		case _stick_layout_swapped:
			string_handle = _text_stick_layout_swapped;
			break;
		case _stick_layout_look_sideways_on_left:
			string_handle = _text_stick_layout_look_sideways_on_left;
			break;
		case _stick_layout_look_sideways_on_right:
			string_handle = _text_stick_layout_look_sideways_on_right;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// Sets the profile's thumbstick layout and requests a return to the previous menu. An unknown row selects the
// default layout.
// @retail 0x2c6118
void c_thumbstick_settings_edit_list::handle_item(s_widget_event_header **controller, long *item)
{
	byte layout;

	switch ((short)*item)
	{
	case _stick_layout_default:
		layout = _stick_layout_default;
		break;
	case _stick_layout_swapped:
		layout = _stick_layout_swapped;
		break;
	case _stick_layout_look_sideways_on_left:
		layout = _stick_layout_look_sideways_on_left;
		break;
	case _stick_layout_look_sideways_on_right:
		layout = _stick_layout_look_sideways_on_right;
		break;
	default:
		layout = _stick_layout_default;
		break;
	}
	g_window_manager.profile_edit.settings.thumbstick_layout = layout;
	if (saves_on_selection)
	{
		profile_edit_save();
	}
	window_manager_go_back(get_screen_channel(), get_screen_window_slot());
}

// Creates one row for each look sensitivity from one to ten.
// @retail 0x2c61ce
c_look_sensitivity_settings_edit_list::c_look_sensitivity_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	saves_on_selection(false),
	handler(this, (list_item_method)&c_look_sensitivity_settings_edit_list::handle_item)
{
	data = user_interface_data_new("look sensitivity settings edit list", k_highest_look_sensitivity,
		sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Shows the sensitivity one higher than the zero-based row number.
// @retail 0x2c6264
void c_look_sensitivity_settings_edit_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)(widget_as_list_row(widget)->datum_index + 1))
		{
		case 1:
			string_handle = _text_look_sensitivity_1;
			break;
		case 2:
			string_handle = _text_look_sensitivity_2;
			break;
		case 3:
			string_handle = _text_look_sensitivity_3;
			break;
		case 4:
			string_handle = _text_look_sensitivity_4;
			break;
		case 5:
			string_handle = _text_look_sensitivity_5;
			break;
		case 6:
			string_handle = _text_look_sensitivity_6;
			break;
		case 7:
			string_handle = _text_look_sensitivity_7;
			break;
		case 8:
			string_handle = _text_look_sensitivity_8;
			break;
		case 9:
			string_handle = _text_look_sensitivity_9;
			break;
		case 10:
			string_handle = _text_look_sensitivity_10;
			break;
		default:
			string_handle = _string_id_none;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// Sets the profile's look sensitivity to the chosen value, within the allowed range, and requests a return to
// the previous menu.
// @retail 0x2c630e
void c_look_sensitivity_settings_edit_list::handle_item(s_widget_event_header **controller, long *item)
{
	long sensitivity = (short)*item + 1;
	byte value;

	if (sensitivity < k_lowest_look_sensitivity)
	{
		value = k_lowest_look_sensitivity;
	}
	else if (sensitivity > k_highest_look_sensitivity)
	{
		value = k_highest_look_sensitivity;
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
	window_manager_go_back(get_screen_channel(), get_screen_window_slot());
}

// Creates the two choices for inverted look.
// @retail 0x2c635b
c_invert_look_settings_edit_list::c_invert_look_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	saves_on_selection(false),
	handler(this, (list_item_method)&c_invert_look_settings_edit_list::handle_item)
{
	data = user_interface_data_new("invert look settings edit list", k_setting_row_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Labels the inverted look row On or Off.
// @retail 0x2c63f1
void c_invert_look_settings_edit_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)widget_as_list_row(widget)->datum_index)
		{
		case _setting_row_on:
			string_handle = _text_look_setting_on;
			break;
		case _setting_row_off:
			string_handle = _text_look_setting_off;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// Turns inverted look on or off for the profile and requests a return to the previous menu.
// The caller must supply either the On row or the Off row.
// @retail 0x2c6431
void c_invert_look_settings_edit_list::handle_item(s_widget_event_header **controller, long *item)
{
	bool invert;
	switch ((short)*item)
	{
	case _setting_row_on:
		invert = true;
		break;
	case _setting_row_off:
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
	window_manager_go_back(get_screen_channel(), get_screen_window_slot());
}

// Creates one row for each button layout.
// @retail 0x2c647d
c_button_settings_edit_list::c_button_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	saves_on_selection(false),
	handler(this, (list_item_method)&c_button_settings_edit_list::handle_item)
{
	data = user_interface_data_new("button settings edit list", k_button_layout_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Shows the name of the button layout in this row.
// @retail 0x2c6512
void c_button_settings_edit_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)widget_as_list_row(widget)->datum_index)
		{
		case _button_layout_default:
			string_handle = _string_id_default;
			break;
		case _button_layout_swapped_triggers:
			string_handle = _text_button_layout_swapped_triggers;
			break;
		case _button_layout_melee_on_left_trigger:
			string_handle = _text_button_layout_melee_on_left_trigger;
			break;
		case _button_layout_melee_on_right_stick:
			string_handle = _text_button_layout_melee_on_right_stick;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// Sets the profile's button layout and requests a return to the previous menu. An unknown row selects the
// default layout.
// @retail 0x2c6567
void c_button_settings_edit_list::handle_item(s_widget_event_header **controller, long *item)
{
	byte layout;

	switch ((short)*item)
	{
	case _button_layout_default:
		layout = _button_layout_default;
		break;
	case _button_layout_swapped_triggers:
		layout = _button_layout_swapped_triggers;
		break;
	case _button_layout_melee_on_left_trigger:
		layout = _button_layout_melee_on_left_trigger;
		break;
	case _button_layout_melee_on_right_stick:
		layout = _button_layout_melee_on_right_stick;
		break;
	default:
		layout = _button_layout_default;
		break;
	}
	g_window_manager.profile_edit.settings.button_layout = layout;
	if (saves_on_selection)
	{
		profile_edit_save();
	}
	window_manager_go_back(get_screen_channel(), get_screen_window_slot());
}

// Creates the two choices for automatic leveling. This setting lets the view return toward level
// as the player moves.
// @retail 0x2c661f
c_auto_level_settings_edit_list::c_auto_level_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	saves_on_selection(false),
	handler(this, (list_item_method)&c_auto_level_settings_edit_list::handle_item)
{
	data = user_interface_data_new("auto level settings edit list", k_setting_row_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

/* Labels the automatic leveling row On or Off.
   The original shares this code with c_invert_look_settings_edit_list's. */
void c_auto_level_settings_edit_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)widget_as_list_row(widget)->datum_index)
		{
		case _setting_row_on:
			string_handle = _text_look_setting_on;
			break;
		case _setting_row_off:
			string_handle = _text_look_setting_off;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// Turns automatic leveling on or off for the profile and requests a return to the previous menu.
// @retail 0x2c66b5
void c_auto_level_settings_edit_list::handle_item(s_widget_event_header **controller, long *item)
{
	bool auto_level;
	switch ((short)*item)
	{
	case _setting_row_on:
		auto_level = true;
		break;
	case _setting_row_off:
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
	window_manager_go_back(get_screen_channel(), get_screen_window_slot());
}

// Creates the two choices for controller vibration.
// @retail 0x2c6701
c_vibration_settings_edit_list::c_vibration_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	saves_on_selection(false),
	handler(this, (list_item_method)&c_vibration_settings_edit_list::handle_item)
{
	data = user_interface_data_new("vibration settings edit list", k_setting_row_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Labels the vibration row On or Off.
// @retail 0x2c6797
void c_vibration_settings_edit_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)widget_as_list_row(widget)->datum_index)
		{
		case _setting_row_on:
			string_handle = _text_setting_on;
			break;
		case _setting_row_off:
			string_handle = _text_setting_off;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// Turns controller vibration on or off for the profile and requests a return to the previous menu.
// @retail 0x2c67d7
void c_vibration_settings_edit_list::handle_item(s_widget_event_header **controller, long *item)
{
	bool vibration_disabled;
	switch ((short)*item)
	{
	case _setting_row_on:
		vibration_disabled = false;
		break;
	case _setting_row_off:
		vibration_disabled = true;
		break;
	default:
		vibration_disabled = true;
		break;
	}
	if (vibration_disabled)
		g_window_manager.profile_edit.settings.controller_flags.vibration_disabled = true;
	else
		g_window_manager.profile_edit.settings.controller_flags.vibration_disabled = false;
	if (saves_on_selection)
	{
		profile_edit_save();
	}
	window_manager_go_back(get_screen_channel(), get_screen_window_slot());
}

// @retail 0x2b52b7 deleting c_subtitle_setting_list

// Creates the default, on and off choices for subtitles.
// @retail 0x2c8ded
c_subtitle_setting_list::c_subtitle_setting_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_subtitle_setting_list::handle_item)
{
	data = user_interface_data_new("subtitle setting list", k_subtitle_setting_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Focuses the profile's current subtitle setting or the default if the setting is unknown.
// @retail 0x2c8e7d
void c_subtitle_setting_list::initialize()
{
	short item;

	((c_widget *)this)->c_widget::initialize();
	item = _subtitle_setting_default;
	switch (g_window_manager.profile_edit.settings.subtitles)
	{
	case _subtitle_setting_default:
		item = _subtitle_setting_default;
		break;
	case _subtitle_setting_on:
		item = _subtitle_setting_on;
		break;
	case _subtitle_setting_off:
		item = _subtitle_setting_off;
		break;
	}
	select_item(item);
}

// Shows the subtitle setting represented by this row.
// @retail 0x2c8eaa
void c_subtitle_setting_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)widget_as_list_row(widget)->datum_index)
		{
		case _subtitle_setting_default:
			string_handle = _string_id_default;
			break;
		case _subtitle_setting_on:
			string_handle = _text_setting_on;
			break;
		case _subtitle_setting_off:
			string_handle = _text_setting_off;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

// Sets the profile's subtitle choice and requests a return to the previous menu.
// Cutscenes check all signed-in profiles and, for the default, the map's language.
// @retail 0x2c8ef5
void c_subtitle_setting_list::handle_item(s_widget_event_header **controller, long *item)
{
	byte subtitles = _subtitle_setting_default;

	switch ((short)*item)
	{
	case _subtitle_setting_default:
		subtitles = _subtitle_setting_default;
		break;
	case _subtitle_setting_on:
		subtitles = _subtitle_setting_on;
		break;
	case _subtitle_setting_off:
		subtitles = _subtitle_setting_off;
		break;
	}
	g_window_manager.profile_edit.settings.subtitles = subtitles;
	window_manager_go_back(get_screen_channel(), get_screen_window_slot());
}

// @retail 0x2b4bd2 deleting c_choose_player_color_list

// Lists foreground or background images by emblem number, which doubles as the pool index.
// @retail 0x2cb018
c_choose_emblem_list::c_choose_emblem_list(word user_flags, long emblem_part) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_choose_emblem_list::handle_item),
	emblem_part(emblem_part)
{
	dword available[k_player_emblem_foreground_count / k_bit_vector_dword_bits];

	data = user_interface_data_new("choose emblem list", k_player_emblem_foreground_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	player_emblem_get_available_mask(available, this->emblem_part);
	for (long i = 0; i < data->maximum_count; i++)
	{
		if (bit_vector_has_bit(available, i))
		{
			record_pool_allocate_at_index(data, i);
		}
	}
	delegate_register(&item_handlers, &handler);
}

// Sets the emblem's foreground or background and requests a return to the previous menu.
// @retail 0x2cb102
void c_choose_emblem_list::handle_item(s_widget_event_header **controller, long *item)
{
	short emblem = (short)*item;

	switch (emblem_part)
	{
	case _emblem_foreground:
		g_window_manager.profile_edit.settings.emblems[_emblem_foreground] = (byte)emblem;
		break;
	case _emblem_background:
		g_window_manager.profile_edit.settings.emblems[_emblem_background] = (byte)emblem;
		break;
	default:
		__assume(0);
	}
	window_manager_go_back(get_screen_channel(), get_screen_window_slot());
}

/* ---- the custom game maps list ---- */

// Lists multiplayer maps and preloads their pictures. Downloaded maps require a signed-in
// profile file with a finished level whose known map ID reaches or exceeds the last main
// campaign map ID. An empty campaign also unlocks them.
// @retail 0x2c9928
c_custom_game_maps_list::c_custom_game_maps_list(word user_flags) :
	c_ui_item_list(user_flags),
	follows_variant_choice(false),
	handler(this, (list_item_method)&c_custom_game_maps_list::handle_item)
{
	s_record_pool *maps = level_get_multiplayer_list();
	bool all_maps;
	s_list_item_iterator iterator;

	data = user_interface_data_new("custom game maps", maps->high_water_index, sizeof(s_level_datum));
	record_pool_activate(data);
	all_maps = false;
	if (player_slots_get_furthest_level() >= level_last_campaign_map(k_main_campaign_id))
	{
		all_maps = true;
	}
	iterator.iterator.index = NONE;
	iterator.iterator.datum_index = NONE;
	iterator.iterator.data = maps;
	while (list_item_iterator_next(&iterator))
	{
		s_level_datum *entry = (s_level_datum *)iterator.item;

		if (!entry->is_downloaded || all_maps)
		{
			s_level_datum *item = &((s_level_datum *)data->data)[record_pool_allocate(data) & k_record_pool_index_mask];
			s_multiplayer_level_entry *map = level_find_multiplayer_map(entry->map_id);

			item->is_downloaded = entry->is_downloaded;
			item->map_id = entry->map_id;
			if (map && map->picture.tag_index != NONE)
			{
				ui_preload_bitmap_group(map->picture.tag_index);
			}
		}
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c9a3a deleting c_custom_game_maps_list
// @retail 0x2bb3a2 destructor c_custom_game_maps_list

/* Focuses the saved map if listed. Campaign play shares this preference. The original reads it twice. */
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
			if (level_find_multiplayer_map(((s_level_datum *)iterator.datum)->map_id)->map_id == map_id)
			{
				select_datum(iterator.datum_index);
				break;
			}
		}
	}
}

// Initializes the map list and tries to restore the last selection.
// @retail 0x2c9a58
void c_custom_game_maps_list::initialize()
{
	((c_widget *)this)->c_widget::initialize();
	// The flag is still false here, because the screen sets follows_variant_choice later in on_loaded.
	// So the list tries the last map even when it follows a variant choice.
	if (!follows_variant_choice)
	{
		select_last_map();
	}
}

/* shows the map's name */
// @retail 0x2c9ac4
void c_custom_game_maps_list::bind_item_row(c_ui_widget *widget, long unused)
{
	long datum = widget_as_list_row(widget)->datum_index;

	if (datum != NONE)
	{
		s_multiplayer_level_entry *map =
			level_find_multiplayer_map(((s_level_datum *)data->data)[datum & k_record_pool_index_mask].map_id);
		c_ui_widget *text = widget->find_child(_ui_widget_label, 0, false);

		if (text)
		{
			wchar_t *name = level_get_multiplayer_name(map);

			text->widget_get_text()->set_text(name);
		}
	}
}

enum { _screen_after_variant_map_choice = 0xb4 };

// Requests a change to the squad's map and starts closing even if the request fails. NONE does nothing.
// After a variant choice, the menu instead searches its history for the nonexistent screen 0xb4.
// The list then stays open and the map stays unchanged.
// @retail 0x2c9b17
void c_custom_game_maps_list::handle_item(s_widget_event_header **controller, long *item)
{
	if (*item != NONE)
	{
		s_level_datum *map = &((s_level_datum *)data->data)[*item & k_record_pool_index_mask];

		if (follows_variant_choice)
		{
			window_manager_return_to_screen(get_screen_channel(), get_screen_window_slot(), _screen_after_variant_map_choice);
		}
		else
		{
			session_lobby_set_map(NONE, map->map_id);
			get_screen()->start_animation(_widget_animation_close);
		}
	}
}

/* ---- the difficulty, color and model lists ---- */

// Creates one row per difficulty for the solo or squad campaign.
// @retail 0x2c9c12
c_difficulty_list::c_difficulty_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_difficulty_list::handle_item),
	is_for_squad(false),
	unused_2a1(false)
{
	data = user_interface_data_new("difficulty list", k_game_difficulty_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

/* Focuses the saved squad or solo difficulty, defaulting to Normal. */
// @retail 0x2c9cad
void c_difficulty_list::initialize()
{
	long difficulty;
	long i;

	((c_widget *)this)->c_widget::initialize();
	if (is_for_squad)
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

// Shows the name of the campaign difficulty in this row.
// @retail 0x2c9ce7
void c_difficulty_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);
	long string_handle;

	switch ((short)widget_as_list_row(widget)->datum_index)
	{
	case _game_difficulty_easy:
		string_handle = _text_difficulty_easy;
		break;
	case _game_difficulty_normal:
		string_handle = _text_difficulty_normal;
		break;
	case _game_difficulty_heroic:
		string_handle = _text_difficulty_heroic;
		break;
	case _game_difficulty_legendary:
		string_handle = _text_difficulty_legendary;
		break;
	default:
		string_handle = NONE;
		break;
	}
	text->widget_text_set_from_screen(string_handle);
}

c_ui_screen *__stdcall campaign_loading_screen_load(s_screen_parameters *parameters);

/* Sets the campaign difficulty and cancels a request to resume a saved game. Only the leader requests
   a change to the session's difficulty. A remote host still has to apply it.
   The lobby list closes, while the solo list opens the loading screen. */
// @retail 0x2c9d38
void c_difficulty_list::handle_item(s_widget_event_header **controller, long *item)
{
	long index = *item & k_record_pool_index_mask;
	long difficulty = index < _game_difficulty_easy ? _game_difficulty_easy :
		(index > _game_difficulty_legendary ? _game_difficulty_legendary : index);

	window_manager_set_campaign_difficulty(difficulty);
	g_window_manager.is_campaign_resume_requested = false;
	if (network_session_manager_is_leader())
	{
		session_lobby_set_difficulty((short)difficulty);
	}
	if (is_for_squad)
	{
		global_preferences_set_lobby_difficulty(difficulty);
		get_screen()->start_animation(_widget_animation_close);
	}
	else
	{
		s_screen_parameters parameters;
		c_campaign_loading_screen *screen;

		global_preferences_set_solo_difficulty(difficulty);
		parameters.unused0c = 0;
		screen_parameters_initialize(&parameters, 0, 0, 1 << (*controller)->controller_index,
			_window_channel_menu, k_window_channel_shared_window, (long)campaign_loading_screen_load);
		screen = (c_campaign_loading_screen *)parameters.load(&parameters);
		screen->loading_mode = _campaign_loading_chosen_map;
	}
}

// Creates one row per palette color, initially for the first color slot.
// @retail 0x2cb23f
c_choose_player_color_list::c_choose_player_color_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_choose_player_color_list::handle_item)
{
	color_slot_index = _player_color_first;
	data = user_interface_data_new("choose player color list", k_player_palette_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Sets the profile's color at color_slot_index and requests a return to the previous menu.
// NONE means no color. Values below NONE or beyond the palette select the first color.
// @retail 0x2cb30a
void c_choose_player_color_list::handle_item(s_widget_event_header **controller, long *item)
{
	short chosen_color = (short)*item;
	long color = 0;

	if (chosen_color >= NONE && chosen_color < k_player_palette_count)
	{
		color = chosen_color;
	}
	g_window_manager.profile_edit.settings.colors[color_slot_index] = (byte)color;
	window_manager_go_back(get_screen_channel(), get_screen_window_slot());
}

/* The player chooses between two models. */
enum { k_model_choice_count = 2 };

// Creates the two model choices for the player's profile.
// @retail 0x2cb3e0
c_choose_model_list::c_choose_model_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_choose_model_list::handle_item)
{
	data = user_interface_data_new("choose model list", k_model_choice_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Sets the profile's model and requests a return to the previous menu.
// An invalid model code selects the first model. The check accepts NONE and models 0 through 3.
// @retail 0x2cb4a2
void c_choose_model_list::handle_item(s_widget_event_header **controller, long *item)
{
	g_window_manager.profile_edit.settings.model = (byte)*item;
	if (!player_model_is_valid(&g_window_manager.profile_edit.settings.model))
	{
		g_window_manager.profile_edit.settings.model = _profile_model_first;
	}
	window_manager_go_back(get_screen_channel(), get_screen_window_slot());
}

/* ---- the campaign level select screen and its list ---- */

long player_slot_get_single_profile_index(void);
c_ui_screen *__stdcall difficulty_screen_load_campaign(s_screen_parameters *parameters);

/* The numbers of the picture and the description text that the level screen fills in for the focused level. */
enum { _campaign_map_picture = 0, _campaign_map_description_label = 2 };

/* Lists levels through the one after the furthest known level finished on a signed-in profile file.
   Squad play starts at k_first_campaign_map_id_for_party or above. The first eligible level is always available.
   The reference to is_for_squad keeps it on the stack, as in the original. */
// @retail 0x2c4ea0 standard
c_campaign_level_handles_list::c_campaign_level_handles_list(word user_flags, bool is_for_squad) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_campaign_level_handles_list::handle_item)
{
	this->is_for_squad = is_for_squad;
	has_save_file_reservation = false;
	s_data_datum_iterator iterator;

	s_record_pool *levels = level_get_campaign_list();
	long last_level = player_slots_get_furthest_level();

	bool const *is_for_squad_reference = &is_for_squad;
	if (*is_for_squad_reference && last_level <= k_first_campaign_map_id_for_party - 1)
	{
		last_level = k_first_campaign_map_id_for_party - 1;
	}
	g_window_manager.campaign_id = k_main_campaign_id;
	data = user_interface_data_new("campaign level handles", levels->high_water_index, sizeof(s_level_datum));
	record_pool_activate(data);
	iterator.index = NONE;
	iterator.datum_index = NONE;
	iterator.data = levels;
	while (data_datum_iterator_next(&iterator))
	{
		s_level_datum *level = (s_level_datum *)iterator.datum;

		if (!this->is_for_squad || level->map_id >= k_first_campaign_map_id_for_party)
		{
			s_level_datum *item = &((s_level_datum *)data->data)[record_pool_allocate(data) & k_record_pool_index_mask];
			s_campaign_level_entry *definition = level_find_campaign_definition(level->map_id);

			item->is_downloaded = level->is_downloaded;
			item->map_id = level->map_id;
			last_map_id = level->map_id;
			if (definition && definition->picture.tag_index != NONE)
			{
				ui_preload_bitmap_group(definition->picture.tag_index);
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

// Focuses the first signed-in slot's campaign level if listed. A missing profile file
// gives the default level. With no signed-in slot or a level of NONE, uses the global
// preference or its default.
// @retail 0x2c4ff5
void c_campaign_level_handles_list::initialize()
{
	long map_id = player_slots_get_campaign_level();

	((c_widget *)this)->c_widget::initialize();
	if (map_id <= last_map_id)
	{
		s_data_datum_iterator iterator;

		iterator.index = NONE;
		iterator.datum_index = NONE;
		iterator.data = data;
		while (data_datum_iterator_next(&iterator))
		{
			if (map_id == ((s_level_datum *)iterator.datum)->map_id)
			{
				select_datum(iterator.datum_index);
				break;
			}
		}
	}
}

/* shows the level's name */
// @retail 0x2c5049
void c_campaign_level_handles_list::bind_item_row(c_ui_widget *widget, long unused)
{
	long datum = widget_as_list_row(widget)->datum_index;

	if (datum != NONE)
	{
		s_campaign_level_entry *level =
			level_find_campaign_definition(((s_level_datum *)data->data)[datum & k_record_pool_index_mask].map_id);

		if (level)
		{
			c_ui_widget *text = widget->find_child(_ui_widget_label, 0, false);
			wchar_t *name = level_get_campaign_name(level);

			text->widget_get_text()->set_text((word *)name);
		}
	}
}

/* Sets the campaign level and requests its map without waiting for the disk copy. Then the squad's list closes,
   and solo play goes on to the choice of difficulty.
   Before that, both try to reserve a save file for a lone signed-in player with a profile file. A failure shows
   a dialog and preserves any earlier reservation. Without a reservation, solo play stops before it sets the level.
   The squad goes on without one. */
// @retail 0x2c509c
void c_campaign_level_handles_list::handle_item(s_widget_event_header **controller, long *item)
{
	if (*item != NONE)
	{
		long profile_index = player_slot_get_single_profile_index();

		if (profile_index != NONE)
		{
			if (game_state_profile_reserve_file(profile_index))
			{
				has_save_file_reservation = true;
			}
			else
			{
				dialog_ok_show(_window_channel_dialog, _dialog_no_space_for_campaign, k_window_channel_shared_window,
					1 << (*controller)->controller_index, 0, 0);
			}
		}
		if (has_save_file_reservation || is_for_squad)
		{
			s_campaign_path_entry *level = level_find_campaign_scenario(k_main_campaign_id,
				((s_level_datum *)data->data)[*item & k_record_pool_index_mask].map_id);

			char const *map_path = level->map_path;
			g_window_manager.campaign_map_id = level->map_id;
			if (network_session_manager_is_leader())
			{
				session_lobby_set_map(k_main_campaign_id, level->map_id);
			}
			player_slots_set_campaign_level(level->map_id);
			map_copy_request_by_mode(map_path, _map_request_in_background);
			if (is_for_squad)
			{
				get_screen()->start_animation(_widget_animation_close);
			}
			else
			{
				s_screen_parameters parameters;

				parameters.unused0c = 0;
				screen_parameters_initialize(&parameters, 0, 0,
					1 << (*controller)->controller_index, _window_channel_menu, k_window_channel_shared_window,
					(long)difficulty_screen_load_campaign);
				parameters.load(&parameters);
			}
		}
	}
}

// Shows the focused level's description and picture if defined. A null bitmap restores the default image.
// @retail 0x2c51a2
void c_level_select_screen::update_tree()
{
	s_level_datum *datum = (s_level_datum *)record_pool_lookup(list.data, list.get_focused_datum());

	if (datum)
	{
		s_campaign_level_entry *level = level_find_campaign_definition(datum->map_id);

		if (level)
		{
			c_ui_widget *bitmap = find_child(_ui_widget_image, _campaign_map_picture, false);
			c_ui_widget *text = find_child(_ui_widget_label, _campaign_map_description_label, false);

			if (bitmap)
			{
				bitmap_widget_set_bitmap((c_ui_image *)bitmap,
					bitmap_tag_get_bitmap(level->picture.tag_index, 0));
			}
			word *description = (word *)level_get_campaign_description(level);
			text->widget_get_text()->set_text(description);
		}
	}
	c_ui_widget::update_tree();
}

/* ---- the game engine variant category list ---- */

/* Each row stores a game type code that also selects its icon frame (settings_menu_rows.h).
   The seven codes run from 0 to 8 and skip 2 and 5. Hiding a choice changes the positions
   of later rows but leaves their codes unchanged. */
enum { k_game_type_row_limit = 9 };

// Lists the game types. Juggernaut and territories are left out when online play is required.
// @retail 0x2c55f8
c_game_engine_variant_category_list::c_game_engine_variant_category_list(word user_flags) :
	c_ui_item_list(user_flags),
	edit_settings(false),
	create(false),
	chooses_map_next(false),
	handler(this, (list_item_method)&c_game_engine_variant_category_list::handle_item)
{
	data = user_interface_data_new("game engine variant category list", k_game_type_row_limit, sizeof(s_list_item_record));
	record_pool_activate(data);
	list_item_add(this, _game_type_row_slayer);
	list_item_add(this, _game_type_row_king_of_the_hill);
	list_item_add(this, _game_type_row_oddball);
	if (!g_window_manager.requires_online_play)
	{
		list_item_add(this, _game_type_row_juggernaut);
	}
	list_item_add(this, _game_type_row_capture_the_flag);
	list_item_add(this, _game_type_row_assault);
	if (!g_window_manager.requires_online_play)
	{
		list_item_add(this, _game_type_row_territories);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c573b deleting c_game_engine_variant_category_list

// Initializes the list and tries to restore the last game type for squad setup.
// @retail 0x2c5759
void c_game_engine_variant_category_list::initialize()
{
	((c_widget *)this)->c_widget::initialize();
	if (!edit_settings && !create && !chooses_map_next)
	{
		select_variant_engine();
	}
}

/* Returns true if the game type code stored in the row represents the given game engine.
   The default branch treats the code as Territories. Each saved file type is one greater
   than the corresponding game type code. The engines have a different order. */
static __forceinline bool variant_category_is_game_engine(short game_type_code, long engine_type)
{
	bool result;

	switch (game_type_code)
	{
	case _game_type_row_slayer:
		result = engine_type == _match_engine_slayer;
		break;
	case _game_type_row_king_of_the_hill:
		result = engine_type == _match_engine_king_of_the_hill;
		break;
	case _game_type_row_oddball:
		result = engine_type == _match_engine_oddball;
		break;
	case _game_type_row_juggernaut:
		result = engine_type == _match_engine_juggernaut;
		break;
	case _game_type_row_capture_the_flag:
		result = engine_type == _match_engine_capture_the_flag;
		break;
	case _game_type_row_assault:
		result = engine_type == _match_engine_assault;
		break;
	default:
		result = engine_type == _match_engine_territories;
		break;
	}
	return result;
}

// Focuses the saved variant's game type if listed. If no saved variant is found, the lookup gives NONE along with
// default Slayer settings, and the focus stays where it is.
// @retail 0x2c5782
void c_game_engine_variant_category_list::select_variant_engine()
{
	s_game_variant variant;

	if (global_preferences_get_game_variant(&variant) != NONE)
	{
		s_list_item_iterator iterator;

		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.iterator.data = data;
		while (list_item_iterator_next(&iterator))
		{
			if (variant_category_is_game_engine(((s_list_item_record *)iterator.item)->item, variant.engine_type))
			{
				select_datum(iterator.iterator.datum_index);
				break;
			}
		}
	}
}

/* Every game type has a label, also Juggernaut and Territories where the list leaves them out. */
enum { k_game_type_label_count = 7 };

// Shows the name of the game type stored in the row, so that hiding game types does not shift the names.
// @retail 0x2c5823
void c_game_engine_variant_category_list::bind_item_row(c_ui_widget *widget, long unused)
{
	s_list_item_text table[k_game_type_label_count];

	table[0].item = _game_type_row_slayer;
	table[0].string_handle = _match_engine_label_slayer;
	table[1].item = _game_type_row_king_of_the_hill;
	table[1].string_handle = _match_engine_label_king_short;
	table[2].item = _game_type_row_oddball;
	table[2].string_handle = _match_engine_label_oddball;
	table[3].item = _game_type_row_juggernaut;
	table[3].string_handle = _match_engine_label_juggernaut;
	table[4].item = _game_type_row_capture_the_flag;
	table[4].string_handle = _match_engine_label_ctf_short;
	table[5].item = _game_type_row_assault;
	table[5].string_handle = _match_engine_label_assault;
	table[6].item = _game_type_row_territories;
	table[6].string_handle = _match_engine_label_territories;
	list_item_set_table_text(this, widget, table, 0, k_game_type_label_count);
}

// Creates a variant or lists those of the chosen game type. Creation uses the file type,
// which differs from the engine type. The keyboard opens after the new file loads.
// @retail 0x2c5897
void c_game_engine_variant_category_list::handle_item(s_widget_event_header **controller, long *item)
{
	s_list_item_record *datum = (s_list_item_record *)record_pool_lookup(data, *item);

	if (datum)
	{
		short game_type_code = datum->item;

		if (create)
		{
			// makes a saved variant with a free name, and asks for the name that the player wants
			long file_type;
			byte name[k_saved_game_full_name_capacity * sizeof(word)];
			s_game_variant variant;
			long file_index;

			// The menu and saved files number game types differently.
			switch (game_type_code)
			{
			case _game_type_row_slayer:
				file_type = _saved_game_type_slayer;
				break;
			case _game_type_row_king_of_the_hill:
				file_type = _saved_game_type_king_of_the_hill;
				break;
			case _game_type_row_oddball:
				file_type = _saved_game_type_oddball;
				break;
			case _game_type_row_juggernaut:
				file_type = _saved_game_type_juggernaut;
				break;
			case _game_type_row_capture_the_flag:
				file_type = _saved_game_type_capture_the_flag;
				break;
			case _game_type_row_assault:
				file_type = _saved_game_type_assault;
				break;
			default:
				file_type = _saved_game_type_territories;
				break;
			}
			// The editor starts with the defaults read back from disk.
			g_saved_game_storage_globals.last_error = _saved_game_error_none;
			if (saved_game_find_free_name(file_type, name) &&
				(file_index = game_variant_create_saved_file(file_type, (*controller)->controller_index,
					name)) != NONE &&
				game_variant_load(file_index, &variant))
			{
				g_window_manager.edited_variant_file_index = file_index;
				memcpy(&g_window_manager.edited_variant, &variant, sizeof(g_window_manager.edited_variant));
				// As in the original, this call does not tell the keyboard the type of the file. The keyboard's
				// save_type, the type whose saved names can conflict, stays NONE, so a changed name is checked without
				// it.
				virtual_keyboard_open((*controller)->controller_index, _virtual_keyboard_new_variant_name,
					g_window_manager.edited_variant.name, k_variant_name_capacity);
			}
			else
			{
				dialog_show_variant_storage_error(g_saved_game_storage_globals.last_error, user_flags);
			}
		}
		else
		{
			// opens the variants of the type: to edit one, to choose one and then a map, or to choose one for the squad
			s_screen_parameters parameters;

			parameters.unused0c = 0;
			// The reference to the controller mask is there to match the original's code.
			long const &controller_mask = 1 << (*controller)->controller_index;
			screen_parameters_initialize(&parameters, 0, 0, controller_mask,
				_window_channel_menu, k_window_channel_shared_window, 0);
			// Only the squad's variant list opens as a submenu.
			switch (game_type_code)
			{
			case _game_type_row_slayer:
				if (edit_settings)
					parameters.load = variant_slayer_screen_load_edit;
				else if (chooses_map_next)
					parameters.load = variant_slayer_screen_load_maps;
				else
				{
					parameters.load = variant_slayer_screen_load_squad;
					parameters.channel = _window_channel_submenu;
				}
				break;
			case _game_type_row_king_of_the_hill:
				if (edit_settings)
					parameters.load = variant_hill_screen_load_edit;
				else if (chooses_map_next)
					parameters.load = variant_hill_screen_load_maps;
				else
				{
					parameters.load = variant_hill_screen_load_squad;
					parameters.channel = _window_channel_submenu;
				}
				break;
			case _game_type_row_oddball:
				if (edit_settings)
					parameters.load = variant_oddball_screen_load_edit;
				else if (chooses_map_next)
					parameters.load = variant_oddball_screen_load_maps;
				else
				{
					parameters.load = variant_oddball_screen_load_squad;
					parameters.channel = _window_channel_submenu;
				}
				break;
			case _game_type_row_juggernaut:
				if (edit_settings)
					parameters.load = variant_juggernaut_screen_load_edit;
				else if (chooses_map_next)
					parameters.load = variant_juggernaut_screen_load_maps;
				else
				{
					parameters.load = variant_juggernaut_screen_load_squad;
					parameters.channel = _window_channel_submenu;
				}
				break;
			case _game_type_row_capture_the_flag:
				if (edit_settings)
					parameters.load = variant_ctf_screen_load_edit;
				else if (chooses_map_next)
					parameters.load = variant_ctf_screen_load_maps;
				else
				{
					parameters.load = variant_ctf_screen_load_squad;
					parameters.channel = _window_channel_submenu;
				}
				break;
			case _game_type_row_assault:
				if (edit_settings)
					parameters.load = variant_assault_screen_load_edit;
				else if (chooses_map_next)
					parameters.load = variant_assault_screen_load_maps;
				else
				{
					parameters.load = variant_assault_screen_load_squad;
					parameters.channel = _window_channel_submenu;
				}
				break;
			default:
				if (edit_settings)
					parameters.load = variant_territories_screen_load_edit;
				else if (chooses_map_next)
					parameters.load = variant_territories_screen_load_maps;
				else
				{
					parameters.load = variant_territories_screen_load_squad;
					parameters.channel = _window_channel_submenu;
				}
				break;
			}
			parameters.load(&parameters);
		}
	}
}

/* ---- the clan member privileges list ---- */

/* the list whose question a dialog is asking, or null once the list is gone */
c_clan_member_privileges_list *g_clan_member_privileges_list;

// Lists the four clan ranks in order of increasing privilege.
// @retail 0x2c6824
c_clan_member_privileges_list::c_clan_member_privileges_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_clan_member_privileges_list::handle_item)
{
	privilege = _clan_rank_may_invite;
	data = user_interface_data_new("clan member privileges", k_clan_rank_count, sizeof(s_list_item_record));
	record_pool_activate(data);
	list_item_add(this, _clan_rank_lowest);
	list_item_add(this, _clan_rank_may_invite);
	list_item_add(this, _clan_rank_may_change_members);
	list_item_add(this, _clan_rank_leader);
	delegate_register(&item_handlers, &handler);
}

// Forgets the list, so that a dialog answered later finds none to act on.
// @retail 0x2b53a7
c_clan_member_privileges_list::~c_clan_member_privileges_list()
{
	g_clan_member_privileges_list = 0;
}

// Initializes the list and tries to focus the selected member's cached rank.
// @retail 0x2c6905
void c_clan_member_privileges_list::initialize()
{
	((c_widget *)this)->c_widget::initialize();
	select_current_privilege();
}

// Focuses the selected member's cached rank if the ID is nonzero and the rank is known.
// @retail 0x2c6915
void c_clan_member_privileges_list::select_current_privilege()
{
	byte clan[k_local_clan_buffer_size];
	s_clan_membership member;

	// The window manager copies whole words into the clan buffer and the membership record.
	window_manager_get_target_clan((s_target_clan_words *)clan, (s_target_clan_member_words *)&member);
	if (member.member_id)
	{
		switch (member.rank)
		{
		case _clan_rank_lowest:
			select_item(_clan_rank_lowest);
			break;
		case _clan_rank_may_invite:
			select_item(_clan_rank_may_invite);
			break;
		case _clan_rank_may_change_members:
			select_item(_clan_rank_may_change_members);
			break;
		case _clan_rank_leader:
			select_item(_clan_rank_leader);
			break;
		}
	}
}

// Shows the name of the clan rank in this row.
// @retail 0x2c6966
void c_clan_member_privileges_list::bind_item_row(c_ui_widget *widget, long unused)
{
	s_list_item_text table[k_clan_rank_count];

	table[0].item = _clan_rank_lowest;
	table[0].string_handle = _text_clan_rank_lowest;
	table[1].item = _clan_rank_may_invite;
	table[1].string_handle = _text_clan_rank_may_invite;
	table[2].item = _clan_rank_may_change_members;
	table[2].string_handle = _text_clan_rank_may_change_members;
	table[3].item = _clan_rank_leader;
	table[3].string_handle = _text_clan_rank_leader;
	list_item_set_table_text(this, widget, table, 0, k_clan_rank_count);
}

/* Confirms a rank change and always returns true to close the dialog.
   If the list exists, requests the change and starts closing its screen even on refusal.
   Transferring leadership requires a second confirmation. */
// @retail 0x2c69b3
bool __stdcall clan_member_privilege_confirmed(long controller)
{
	if (g_clan_member_privileges_list)
	{
		clan_member_change_rank(controller, g_clan_member_privileges_list->privilege);
		g_clan_member_privileges_list->get_screen()->start_animation(_widget_animation_close);
	}
	return true;
}

// Asks the user to confirm the new rank before the member gets it.
// @retail 0x2c69e4
void c_clan_member_privileges_list::handle_item(s_widget_event_header **controller, long *item)
{
	if (*item != NONE)
	{
		s_list_item_record *datum = (s_list_item_record *)record_pool_lookup(data, *item);

		if (datum)
		{
			privilege = datum->item;
			g_clan_member_privileges_list = this;
			dialog_choice_show(_window_channel_dialog, _dialog_change_clan_rank, k_window_channel_shared_window,
				1 << (*controller)->controller_index, clan_member_privilege_confirmed, 0, 0);
		}
	}
}

/* ---- the rows of the color, emblem, model and profile settings lists ---- */

/* shows the color's name */
// @retail 0x2cb2d5
void c_choose_player_color_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		s_player_color color;

		color.index = (char)widget_as_list_row(widget)->datum_index;
		text->widget_text_set_from_screen(player_color_get_string_id(color));
	}
}

// Shows the emblem's name using the low byte of the record index as the emblem number.
// @retail 0x2cb0d3
void c_choose_emblem_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		text->widget_text_set_from_screen(player_emblem_list_get_string_id((byte)widget_as_list_row(widget)->datum_index));
	}
}

// Shows the name of the player model in this row.
// @retail 0x2cb470
void c_choose_model_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		text->widget_text_set_from_screen(
			player_model_get_string_id(widget_as_list_row(widget)->datum_index & k_record_pool_index_mask));
	}
}

/* shows the setting's name and the edited profile's value of it */
// @retail 0x2c8548
void c_controller_settings_edit_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *name = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);
	c_label_widget_base *value = (c_label_widget_base *)widget->find_child(_ui_widget_label, 1, false);
	long name_handle;
	long value_handle;

	switch ((short)widget_as_list_row(widget)->datum_index)
	{
	case _controller_setting_thumbsticks:
		name_handle = _text_thumbstick_settings;
		switch (g_window_manager.profile_edit.settings.thumbstick_layout)
		{
		case _stick_layout_default:
			value_handle = _string_id_default;
			break;
		case _stick_layout_swapped:
			value_handle = _text_stick_layout_swapped;
			break;
		case _stick_layout_look_sideways_on_left:
			value_handle = _text_stick_layout_look_sideways_on_left;
			break;
		case _stick_layout_look_sideways_on_right:
			value_handle = _text_stick_layout_look_sideways_on_right;
			break;
		default:
			value_handle = _string_id_none;
			break;
		}
		break;
	case _controller_setting_buttons:
		name_handle = _text_button_settings;
		switch (g_window_manager.profile_edit.settings.button_layout)
		{
		case _button_layout_default:
			value_handle = _string_id_default;
			break;
		case _button_layout_swapped_triggers:
			value_handle = _text_button_layout_swapped_triggers;
			break;
		case _button_layout_melee_on_left_trigger:
			value_handle = _text_button_layout_melee_on_left_trigger;
			break;
		case _button_layout_melee_on_right_stick:
			value_handle = _text_button_layout_melee_on_right_stick;
			break;
		default:
			value_handle = _string_id_none;
			break;
		}
		break;
	// The displayed sensitivity stays between one and ten.
	case _controller_setting_look_sensitivity:
	{
		byte sensitivity = g_window_manager.profile_edit.settings.look_sensitivity;

		name_handle = _text_look_sensitivity;
		switch (sensitivity < k_lowest_look_sensitivity ? (short)k_lowest_look_sensitivity :
			(sensitivity > k_highest_look_sensitivity ? (short)k_highest_look_sensitivity : (short)sensitivity))
		{
		case 1:
			value_handle = _text_look_sensitivity_1;
			break;
		case 2:
			value_handle = _text_look_sensitivity_2;
			break;
		case 3:
			value_handle = _text_look_sensitivity_3;
			break;
		case 4:
			value_handle = _text_look_sensitivity_4;
			break;
		case 5:
			value_handle = _text_look_sensitivity_5;
			break;
		case 6:
			value_handle = _text_look_sensitivity_6;
			break;
		case 7:
			value_handle = _text_look_sensitivity_7;
			break;
		case 8:
			value_handle = _text_look_sensitivity_8;
			break;
		case 9:
			value_handle = _text_look_sensitivity_9;
			break;
		case 10:
			value_handle = _text_look_sensitivity_10;
			break;
		default:
			value_handle = _string_id_none;
			break;
		}
		break;
	}
	case _controller_setting_invert_look:
		name_handle = _text_invert_look;
		value_handle = TEST_FIELD_BIT(g_window_manager.profile_edit.settings.controller_flags.invert_look) ?
			_text_look_setting_on : _text_look_setting_off;
		break;
	case _controller_setting_auto_level:
		name_handle = _text_auto_level;
		value_handle = TEST_FIELD_BIT(g_window_manager.profile_edit.settings.controller_flags.auto_level) ?
			_text_look_setting_on : _text_look_setting_off;
		break;
	// The profile records whether vibration is off.
	case _controller_setting_vibration:
		name_handle = _text_vibration;
		value_handle = TEST_FIELD_BIT(g_window_manager.profile_edit.settings.controller_flags.vibration_disabled) ?
			_text_setting_off : _text_setting_on;
		break;
	default:
		name_handle = NONE;
		value_handle = _string_id_none;
		break;
	}
	// Either label can appear on its own.
	if (name)
	{
		name->widget_text_set_from_screen(name_handle);
	}
	if (value)
	{
		value->widget_text_set_from_screen(value_handle);
	}
}

/* Shows the appearance setting's name and profile value if both labels exist. */
// @retail 0x2c8bf5
void c_multiplayer_settings_edit_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *name = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);
	c_label_widget_base *value = (c_label_widget_base *)widget->find_child(_ui_widget_label, 1, false);

	if (name && value)
	{
		switch ((short)widget_as_list_row(widget)->datum_index)
		{
		case _appearance_setting_model:
			name->widget_text_set_from_screen(_text_appearance_model);
			value->widget_text_set_from_screen(player_model_get_string_id((char)g_window_manager.profile_edit.settings.model));
			break;
		// The color lookup takes each palette byte as a signed s_player_color, including NONE.
		case _appearance_setting_fourth_color:
			name->widget_text_set_from_screen(_text_appearance_fourth_color);
			value->widget_text_set_from_screen(player_color_get_string_id(
				*(s_player_color *)&g_window_manager.profile_edit.settings.colors[_player_color_fourth]));
			break;
		case _appearance_setting_third_color:
			name->widget_text_set_from_screen(_text_appearance_third_color);
			value->widget_text_set_from_screen(player_color_get_string_id(
				*(s_player_color *)&g_window_manager.profile_edit.settings.colors[_player_color_third]));
			break;
		case _appearance_setting_second_color:
			name->widget_text_set_from_screen(_text_appearance_second_color);
			value->widget_text_set_from_screen(player_color_get_string_id(
				*(s_player_color *)&g_window_manager.profile_edit.settings.colors[_player_color_second]));
			break;
		case _appearance_setting_first_color:
			name->widget_text_set_from_screen(_text_appearance_first_color);
			value->widget_text_set_from_screen(player_color_get_string_id(
				*(s_player_color *)&g_window_manager.profile_edit.settings.colors[_player_color_first]));
			break;
		case _appearance_setting_emblem_foreground:
			name->widget_text_set_from_screen(_text_appearance_emblem_foreground);
			value->widget_text_set_from_screen(player_emblem_foreground_get_string_id(
				g_window_manager.profile_edit.settings.emblems[_emblem_foreground]));
			break;
		case _appearance_setting_emblem_background:
			name->widget_text_set_from_screen(_text_appearance_emblem_background);
			value->widget_text_set_from_screen(player_emblem_background_get_string_id(
				g_window_manager.profile_edit.settings.emblems[_emblem_background]));
			break;
		}
	}
}

/* ---- the end of the campaign loading screen ---- */

// Resets the transition when the campaign loading screen closes. Requests the chosen map
// again if its copy is queued or underway. This neither waits nor raises the copy's priority.
// @retail 0x2c52af
void c_campaign_loading_screen::dispose()
{
	if (loading_mode == _campaign_loading_chosen_map)
	{
		char *map_path = window_manager_campaign_map_path();
		if (map_path && map_copy_state_get(map_path) == _map_copy_pending)
			map_copy_request_by_mode(map_path, _map_request_in_background);
	}
	c_ui_widget::dispose();
	screen_transition_reset();
}

// Leaves both sessions after a load failure and always returns true to close the dialog.
// If the window history cannot return to level selection, signs out all players and requests the main menu.
// @retail 0x2c55c4
bool __stdcall campaign_load_failed_acknowledged(long unused)
{
	network_session_manager_leave_party(true);
	network_session_manager_leave_match(true);
	if (!window_manager_return_to_screen(_window_channel_menu, k_window_channel_shared_window, _screen_level_select))
	{
		player_slots_sign_out_all();
		main_menu_request(_menu_open_reason_none);
	}
	return true;
}
