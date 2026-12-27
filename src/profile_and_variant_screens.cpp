// @flags /O1 /Oi /Gr
/* Lists and screens of the menus. In a list, attach_items or the constructor makes the rows, initialize focuses
   the present choice, bind_item_row fills in a row and handle_item acts on the chosen one.
   In bind_item_row, item is the widget. In handle_item it points to the row record's index in the list pool.
   A game variant is a set of rules for a multiplayer game. Where to start for each subject:
   - emblem availability and bit vectors: player_emblem_get_available_mask
   - rules of a variant: variant_category_screen_open, then c_variant_category_options_list for the settings of
     one category and c_variant_parameter_setting_list for the values of one setting
   - choosing or creating a variant: c_game_engine_variant_category_list
   - messages from Xbox Live: c_xbox_live_message_display_screen and its list, c_xbox_live_message_list
   - controls in a profile: c_controller_settings_edit_list and the lists that it opens
   - appearance in a profile: c_multiplayer_settings_edit_list, c_profile_setting_screen for the pickers
   - voice, subtitles, online status: c_voice_mask_list, c_voice_through_tv_list, c_subtitle_setting_list,
     c_xbox_live_appear_offline_list
   - campaign: c_campaign_level_handles_list, c_difficulty_list, c_campaign_loading_screen::dispose
   - multiplayer maps: c_custom_game_maps_list
   - ranks in a clan: c_clan_member_privileges_list */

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
	/* shows the setting's name and its current value */
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	enum { k_visible_row_count = 12 };

	c_ui_list_entry items[k_visible_row_count];
	long category_id;
	s_game_variant_setting_category *category;
	c_list_item_handler handler;
	bool uses_session_variant;
};

/* The loader sets the screen ID for the local editor or the lobby. */
class c_variant_category_options_screen : public c_screen_with_menu
{
public:
	c_variant_category_options_screen(long channel, long window_slot, word user_flags);

	virtual bool handle_event(s_widget_event *event);
	virtual screen_load_proc get_load_proc();

	c_variant_category_options_list list;
};
CHECK_OFFSET(c_variant_category_options_screen, list.category_id, 0xc9c);

enum { k_visible_setting_value_count = 6, _variant_setting_description_label = 2 };

/* the values of one setting, for the variant of the session or the one being edited */
class c_variant_parameter_setting_list : public c_ui_item_list
{
public:
	c_variant_parameter_setting_list(word user_flags);

	/* builds the items from the setting's values */
	virtual void attach_items();
	/* Returns the row widgets for the setting's possible values.
	   The original shares this code with c_legalese_acceptance_list's. */
	virtual void *get_item_data();
	/* Returns the number of available row widgets, including unused rows.
	   The original shares this code with c_profile_select_list's. */
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);
	/* focuses the item of the setting's current value */
	void select_current_value();

	c_ui_list_entry items[k_visible_setting_value_count];
	c_list_item_handler handler;
	long setting_index;
	s_game_variant_setting_definition *definition;
	bool uses_session_variant;
};

/* The deleting destructor of c_variant_parameter_setting_screen shares code with that of
   c_variant_editing_screen in the original. */
class c_variant_parameter_setting_screen : public c_screen_with_menu
{
public:
	c_variant_parameter_setting_screen(long channel, long window_slot, word user_flags);

	/* shows the setting's title and description */
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_variant_parameter_setting_list list;
};
CHECK_OFFSET(c_variant_parameter_setting_screen, list.setting_index, 0x9b4);

// The lobby includes two page numbers that no named game type uses.
enum { _variant_page_type_skipped_4 = 4, _variant_page_type_skipped_5 = 5 };

// Opens the settings for one category. Lobby categories show the session variant, including the categories
// that e_variant_settings_page_type skips. All other categories show the variant being edited.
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

// Opens the screen with the values of one setting, of the variant being edited or that of the session.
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

// Sets every bit in the words that hold the given number of bits.
// @retail 0x2cb220
void bit_vector_fill_ones(long count, dword *bits)
{
	memset(bits, k_bit_vector_fill_byte,
		((count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift) * (long)sizeof(dword));
}

// Sets the bits of the images that can be chosen for one part of the emblem: all of them.
// Both parts need room for 64 bits.
// @retail 0x2cb200
void player_emblem_get_available_mask(dword *bits, long part)
{
	long count;

	memset(bits, 0, k_emblem_mask_bytes);
	switch (part)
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

// Lists the settings of one category of a game variant with their current values.
// @retail 0x2c7ac7
c_variant_category_options_list::c_variant_category_options_list(word user_flags) :
	c_ui_item_list(user_flags),
	category_id(NONE),
	category(0),
	handler(this, (list_item_method)&c_variant_category_options_list::handle_item)
{
	uses_session_variant = false;
}

/* Each row points to a setting. The pool changes the salt when it reuses a row.
   A selection with a different salt fails the lookup. */
struct s_variant_category_option_datum
{
	short salt;
	byte unknown02[2];
	s_game_variant_setting_definition *definition;
};
CHECK_OFFSET(s_variant_category_option_datum, definition, 4);

// Opens the screen with the values of the chosen setting.
// @retail 0x2c7d86
void c_variant_category_options_list::handle_item(s_controller_reference **controller, long *item)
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

/* Makes a row for each setting of the category. A category without settings gets one empty row. */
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

/* A voice mail lasts 15 seconds at most. The text of a message has room for more than its writer could enter. */
enum
{
	k_message_text_capacity = 0x400,
	k_message_noon_hour = 12,
	_message_time_label = 2,
	_message_body_label = 3,
	_message_voice_label = 5,
	_message_voice_meter = 6
};

/* Shows the messages of the selected player one after the other. menu_mode is the e_selected_player_source of the
   menu that the screen came from. */
class c_xbox_live_message_display_screen : public c_screen_with_menu
{
public:
	c_xbox_live_message_display_screen(long channel, long window_slot, word user_flags);

	/* Stops voice mail if the current message has a recording length, closes the message tasks
	   and restores the voice port mode. */
	virtual void dispose();
	/* Updates the message and voice meter or returns to the previous menu. */
	virtual void update_tree();
	/* Sorts the user's messages and finds the first one that matches the selected player and menu. */
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	/* Shows the standard message text until the message details supply text of their own. */
	void update_details();
	void read_details();
	/* Plays the voice recording when the download finishes with all its bytes.
	   Clears the recording length, format and duration if the finished download is incomplete or unreadable. */
	void update_attachment();
	void play_voice_mail(long controller_index);
	/* shows the next message the screen's mode lists, or marks the screen to
	   go back when none is left */
	void show_next_message();

	c_xbox_live_message_list list;
	long menu_mode;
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
	data = user_interface_data_new("xbox live message list", k_message_action_count, sizeof(s_list_item_datum));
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
void c_xbox_live_message_list::bind_item_row(c_ui_widget *item, long unused)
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
	list_item_set_table_text(this, item, table, 0, k_message_action_count);
}

// Fills the list with the actions that fit the message and gives the focus to the first.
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
			// The menu hides Accept when the sender is in the party.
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

/* Opens the composer for a reply and immediately requests deletion of the original message.
   If connected, the game sends the deletion request before the player writes the reply. */
// @retail 0x2c6ea7
void __stdcall message_list_reply(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	online_message_open_composer((*controller)->controller_index, _online_message_kind_plain);
	online_message_delete((*controller)->controller_index, list->message->message_id, false);
}

// Declines the friend request and closes the screen.
// @retail 0x2c6fe5
void message_list_decline_friend_request(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	c_ui_screen *screen = list->get_screen();

	online_friend_request_decline((*controller)->controller_index);
	screen->start_animation(_widget_animation_close);
}

/* Handles confirmation of a friend block and always returns true to close the dialog.
   When connected, the service is asked to decline the request and block further requests from the sender.
   The message screen also closes if its list still exists. */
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
void message_list_ask_block_friend(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	g_online_message_confirmation_list = list;
	dialog_choice_show(_window_channel_dialog, _dialog_block_sender, k_window_channel_shared_window,
		1 << (*controller)->controller_index, message_list_block_friend_confirmed, 0, 0);
}

/* The invitation's context identifies the clan. The window manager keeps its ID for the answer. */
#define g_inviting_clan g_window_manager.inviting_clan

// Declines the clan invitation and closes the screen.
// @retail 0x2c7089
void message_list_decline_clan_invite(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	c_ui_screen *screen = list->get_screen();
	s_online_message_view *message = list->message;

	g_inviting_clan = message->clan;
	clan_invite_decline((*controller)->controller_index);
	screen->start_animation(_widget_animation_close);
}

// Handles confirmation of a clan block and always returns true to close the dialog.
// Requests that the service decline this invitation and block further ones from the clan.
// The message screen also closes if its list still exists.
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
void message_list_ask_block_clan(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	g_online_message_confirmation_list = list;
	s_online_message_view *message = list->message;

	g_inviting_clan = message->clan;
	dialog_choice_show(_window_channel_dialog, _dialog_block_sender, k_window_channel_shared_window,
		1 << (*controller)->controller_index, message_list_block_clan_confirmed, 0, 0);
}

// Queues the message screen in the requested window and returns it, or NULL if allocation fails.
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

// Prepares the message screen with no pending downloads or voice mail.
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

// Stops playback, restores the voice mode and closes outstanding message tasks.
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

/* the local time at which the shown message was sent; config/globals.csv has its address under this name */
#define g_online_message_local_time g_window_manager.message_local_time

/* The message screen shows the message type, the text or a standard substitute, the time sent
   and whether there is voice mail. The meanings of service types 5 through 7 are unknown.
   Each has its own title. All three use the general substitute text and offer no reply. */
enum
{
	_text_message_title_friend_request = 0x1d0002cc,
	_text_message_title_other_game_invite = 0x1a0002cd,
	_text_message_title_game_invite = 0x1b0002ce,
	_text_message_title_clan_invite = 0x1b0002d1,
	_text_message_title_kind_5 = 0x220002d2,
	_text_message_title_kind_6 = 0x180002d3,
	_text_message_title_kind_7 = 0x150002d4,
	_text_message_title_personal = 0x140002d5,
	_text_message_title_unknown = 0x160002d8,

	_text_message_default_game_invite = 0x120002da,
	_text_message_default_other_game_invite = 0x110002db,
	_text_message_default_friend_request = 0x130002dc,
	_text_message_default_clan_invite = 0x110002dd,
	_text_message_default = 0x140002de,

	_text_message_sent_before_noon = 0x70002df,
	_text_message_sent_after_noon = 0x70002e0,
	_text_message_has_voice_mail = 0x120002e1,
	_text_message_no_voice_mail = 0x110002e2,
	_text_message_play_voice_mail = 0xb0002e3
};

// Shows the message's text, or a standard text for its kind when it has none, the time it was sent (with one
// of two texts for before and after noon) and whether there is a voice mail.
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
			text->widget_get_text_buffer()->set_text(message_text);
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
				time_text->widget_text_set_from_screen(_text_message_sent_after_noon);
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
// text and voice mail. If the service reports that the voice recording does not fit in the buffer,
// the screen requests a separate download. Only that download supplies the byte count needed for playback.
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
			bool too_small = false;
			DWORD required_size;

			if (player_slot_can_use_voice(get_controller_index()) &&
				online_message_details_get_property(details_task_index, _message_property_text, message_text,
					sizeof(message_text), &too_small, &required_size))
			{
				parse_replace_private_use_characters(message_text, k_message_text_capacity);
				if (online_message_details_get_property(details_task_index, _message_property_text_language,
					&text_language, sizeof(text_language), &too_small, &required_size))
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
				&voice_format, sizeof(voice_format), &too_small, &required_size) &&
				voice_format == k_voice_mail_format &&
				online_message_details_get_property(details_task_index, _message_property_voice_duration,
					&voice_mail_duration, sizeof(voice_mail_duration), &too_small, &required_size))
			{
				if (online_message_details_get_property(details_task_index, _message_property_voice_mail, attachment,
					sizeof(attachment), &too_small, &required_size) || too_small)
				{
					shows_voice_status = true;
					if (too_small)
					{
						attachment_task_index = online_message_download_attachment(details_task_index,
							_message_property_voice_mail, attachment, sizeof(attachment));
					}
				}
			}
			session_id = 0;
			online_message_details_get_property(details_task_index, _message_property_session_id, &session_id,
				sizeof(session_id), &too_small, &required_size);
		}
		}
		online_task_close(details_task_index);
		details_task_index = NONE;
	}
}

// Plays a complete download. If a finished task gives no result or a short one, clears the recording length
// and format and resets the duration used by the meter.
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

// Plays the voice mail from the start, or the error sound if no recording has been downloaded in full.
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

// Shows the next message from the selected player and starts reading its details. Friend requests count only
// when the screen came from the friends menu, clan invitations only from the clan menu.
// @retail 0x2c788a
void c_xbox_live_message_display_screen::show_next_message()
{
	s_target_player_selection selection;

	window_manager_get_target_player(&selection);
	/* both kinds of selection keep the player's user id in the same place */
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
		c_label_widget_base *title_text = (c_label_widget_base *)find_child(_ui_widget_label, 0, false);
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
					string_handle = _text_message_title_kind_5;
				else if (TEST_FIELD_BIT(message->flag_bits.is_type_6))
					string_handle = _text_message_title_kind_6;
				else if (TEST_FIELD_BIT(message->flag_bits.is_type_7))
					string_handle = _text_message_title_kind_7;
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

// Moves the list's screen on to the next message.
// @retail 0x2c7215
void message_list_show_next(c_xbox_live_message_list *list)
{
	((c_xbox_live_message_display_screen *)list->get_screen())->show_next_message();
}

// Accepts the friend request and shows the next message.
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

	g_inviting_clan = message->clan;
	clan_invite_begin_acceptance((*controller)->controller_index);
	message_list_show_next(list);
}

// Tries to join the game of the invitation that the screen shows.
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

/* accepts the game invitation; during the campaign the user has to confirm it first */
// @retail 0x2c7165
void message_list_accept_game_invite(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	if (g_current_game->game_type == _game_state_campaign)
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

/* declines the invitation or friend request, or deletes any other message, then shows the next one.
   A clan invitation uses the clan already selected. */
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

// Handles message buttons and returns true if the list or its base widget handles the event.
// B requests a return to the previous menu. X plays the voice mail.
// The event serves as the controller reference because both store the controller index in the same place.
// @retail 0x2c6b20
bool c_xbox_live_message_list::handle_event(s_widget_event *event)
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
			message_list_play_voice(this, (s_controller_reference **)&event);
			handled = true;
			break;
		}
	}
	if (!handled)
	{
		handled = ((c_widget *)this)->c_widget::handle_event(event);
	}
	return handled;
}

#define k_longest_voice_mail_milliseconds 15000.0f

// Updates the message and voice mail display or returns to the player actions. Before it opens the actions,
// the screen waits for the same window to be free on every lower channel. The default mode opens recent
// player actions.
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

typedef bool (__stdcall *t_compare_function)(const void *, const void *, const void *);

// Sorts the messages, shows the first match and switches the controller to voice mail.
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

// Carries out the action that the player chose for the shown message. Accepting a friend request or a clan
// invitation, declining a game invitation and deleting a message go on to the next message. Skipping does so too
// and leaves the message alone.
// @retail 0x2c6ecf
void c_xbox_live_message_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE)
	{
		switch (((s_list_item_datum *)data->data)[*item & k_record_pool_index_mask].item)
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

// Queues and returns the category screen for the variant being edited.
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

// Passes the event to the base screen and returns true if that screen handles it.
// For the session's variant, B or Back opens the squad settings before the base screen goes back.
// @retail 0x2c7ec0
bool c_variant_category_options_screen::handle_event(s_widget_event *event)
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
	return c_ui_screen::handle_event(event);
}

// Returns the category loader for the session or the local editor.
// @retail 0x2c7a9f
screen_load_proc c_variant_category_options_screen::get_load_proc()
{
	return list.uses_session_variant ? variant_category_screen_load_session : variant_category_screen_load;
}

/* ---- the values that one setting of a variant can take ---- */

/* Each row points to one possible value. The salt identifies this use of the pool slot. */
struct s_variant_setting_datum
{
	short salt;
	byte unknown02[2];
	s_game_variant_setting_option *option;
};
CHECK_OFFSET(s_variant_setting_datum, option, 4);

/* Gets the variant being edited or a copy of the session's in buffer, null without one. */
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

// Shows the setting's name and the name of its present value.
// @retail 0x2c7c56
void c_variant_category_options_list::bind_item_row(c_ui_widget *item, long unused)
{
	long datum_index = widget_item(item)->datum_index;

	if (datum_index != NONE)
	{
		s_variant_category_option_datum *datum = (s_variant_category_option_datum *)record_pool_lookup(data,
			datum_index);
		c_ui_widget *name_text = item->find_child(_ui_widget_label, 0, false);
		c_ui_widget *value_text = item->find_child(_ui_widget_label, 1, false);

		if (datum && datum->definition && datum->definition->string_list_index != NONE)
		{
			if (name_text)
			{
				s_game_variant_setting_definition *definition = datum->definition;
				word name[k_localized_text_capacity];

				name[0] = 0;
				localized_text_copy(definition->string_list_index, definition->name_string, name);
				name_text->widget_get_text_buffer()->set_text(name);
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
				value_text->widget_get_text_buffer()->set_text(text);
			}
		}
	}
}

// Prepares the list of possible values before the screen supplies its setting.
// @retail 0x2c7f1d
c_variant_parameter_setting_list::c_variant_parameter_setting_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_variant_parameter_setting_list::handle_item)
{
	setting_index = NONE;
	definition = 0;
	uses_session_variant = false;
}

/* Makes a row for each value of the setting. A setting without values gets one empty row. */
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
void c_variant_parameter_setting_list::bind_item_row(c_ui_widget *item, long unused)
{
	long datum_index = widget_item(item)->datum_index;

	if (datum_index != NONE)
	{
		s_variant_setting_datum *datum = (s_variant_setting_datum *)record_pool_lookup(data, datum_index);
		c_ui_widget *text = item->find_child(_ui_widget_label, 0, false);

		if (definition && definition->string_list_index != NONE && datum && text && datum->option)
		{
			word buffer[k_localized_text_capacity];

			buffer[0] = 0;
			localized_text_copy(definition->string_list_index, datum->option->name_string, buffer);
			text->widget_get_text_buffer()->set_text(buffer);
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

/* Opens the category with the rules of the session variant's game type, as squad_settings_open_variant_rules
   does. */
static __forceinline void open_game_engine_settings(long variant_engine, s_controller_reference **controller)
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

// Gives the setting the chosen value. Only the lobby leader can change the session's variant. The category
// with the rules of its game type opens again even if the change fails.
// @retail 0x2c8159
void c_variant_parameter_setting_list::handle_item(s_controller_reference **controller, long *item)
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

// Shows the setting's title and description, then focuses its current value.
// @retail 0x2c8287
void c_variant_parameter_setting_screen::on_loaded()
{
	word buffer[k_localized_text_capacity];
	c_ui_widget *title = find_child(_ui_widget_label, 0, false);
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
				title->widget_get_text_buffer()->set_text(buffer);
			}
			if (description)
			{
				buffer[0] = 0;
				localized_text_copy(definition->string_list_index, definition->description_string, buffer);
				description->widget_get_text_buffer()->set_text(buffer);
			}
		}
	}
	list.select_current_value();
	c_ui_screen::on_loaded();
}

// Sets whose variant a new setting screen edits and starts the screen with its parameters.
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
// When restore_on_back is set, B or Back first restores the settings saved when the screen opened.
// @retail 0x2c87fe
bool c_profile_setting_screen::handle_event(s_widget_event *event)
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
	bool result = c_ui_screen::handle_event(event);
	bool const &handled = result;

	return handled;
}

/* the choice of one part of the emblem; mode is the e_emblem_part */
class c_player_emblem_screen : public c_profile_setting_screen
{
public:
	c_player_emblem_screen(long channel, long window_slot, word user_flags, long mode);

	/* keeps the focused emblem and shows it */
	virtual void update_tree();
	virtual bool handle_event(s_widget_event *event);
	/* focuses the emblem the profile has */
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_choose_emblem_list list;
	long mode;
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
static __forceinline long emblem_screen_id(long mode)
{
	long screen_id;

	switch (mode)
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
c_player_emblem_screen::c_player_emblem_screen(long channel, long window_slot, word user_flags, long mode) :
	c_profile_setting_screen(emblem_screen_id(mode), channel, window_slot, user_flags, &list),
	list(user_flags, mode),
	mode(mode)
{
}

// Handles emblem controls and returns true if this screen or the profile settings screen handles the event.
// X toggles how the emblem is drawn on the foreground screen. All other events go to the profile settings screen.
// @retail 0x2cb1d4
bool c_player_emblem_screen::handle_event(s_widget_event *event)
{
	bool result;
	switch (event->type)
	{
	case _widget_event_button:
		switch (event->param)
		{
		case _gamepad_button_x:
			if (mode == _emblem_foreground)
			{
				g_window_manager.profile_edit.settings.emblem_toggle ^= true;
				result = true;
				goto done;
			}
			break;
		}
		break;
	}
	result = c_profile_setting_screen::handle_event(event);
done:
	return result;
}

// Returns the loader for the part of the emblem being edited.
// @retail 0x2c8920
screen_load_proc c_player_emblem_screen::get_load_proc()
{
	screen_load_proc result;

	switch (mode)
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

// Applies and previews the focused emblem until the screen starts closing.
// @retail 0x2cb174
void c_player_emblem_screen::update_tree()
{
	if (!ANIMATION_FLAG(animation, _animation_closing_bit))
	{
		long datum = list.get_focused_datum();
		c_emblem_widget *emblem;

		if (datum != NONE)
		{
			switch (mode)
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

	switch (mode)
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

/* The places of the player's four colors in s_player_profile_settings::colors. Each place holds an index into
   the palette of k_player_palette_count colors. */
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

// Lets a player pick one of the four colors of the profile and shows it on the models.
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

// Focuses the profile's current color for this screen. The range check always looks at the first color.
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

	/* keeps the focused model */
	virtual void update_tree();
	/* focuses the model the profile has */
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

// Copies the focused model into the profile until the screen starts closing.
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

/* opens a screen for these controllers in the shared window for submenus */
c_ui_screen *window_manager_open_submenu_screen(word user_flags, long load);

// Creates one row for each way the player can appear to other users online.
// @retail 0x2c5b35
c_xbox_live_appear_offline_list::c_xbox_live_appear_offline_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_xbox_live_appear_offline_list::handle_item)
{
	data = user_interface_data_new("xbox live appear offline list", k_visibility_row_count, sizeof(s_list_item_datum));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Focuses the row of the present setting, which comes from the profile being edited or, without one, from the
// controller's own profile.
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

		switch ((short)widget_item(widget)->datum_index)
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

// Changes whether the player appears offline. For the controller's own profile, requests a save
// immediately and resumes any edit from the controller's profile without waiting for the save to finish.
// An edit of another profile stays unsaved.
// @retail 0x2c5c63
void c_xbox_live_appear_offline_list::handle_item(s_controller_reference **controller, long *item)
{
	short index = (short)*item;
	long controller_index = (*controller)->controller_index;
	c_xbox_live_appear_offline_list *list = this;
	bool end_edit = true;
	bool resume_edit_after_save_request = true;
	// The slot supplies a saved profile. Both calls to profile_edit_begin use the menu view of those bytes.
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
		sizeof(s_list_item_datum));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Opens the screen of the chosen setting. The references to the row and controller mask are there to match the
// original's code.
// @retail 0x2c8719
void c_controller_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	byte *found = record_pool_lookup(data, *item);
	byte *const &kept = found;

	if (kept)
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
		sizeof(s_list_item_datum));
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
void c_multiplayer_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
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

/* ---- the settings edit lists: each item sets one of the edited profile's settings, then the list's window
   goes back. With saves_on_selection the save starts at once. Voice settings also apply to the choosing controller
   when voice is available
   ---- */

// @retail 0x2c5dca deleting c_voice_mask_list

// Creates the voice mask choices, which let the player disguise their voice.
// @retail 0x2c5d34
c_voice_mask_list::c_voice_mask_list(word user_flags) :
	c_ui_item_list(user_flags),
	saves_on_selection(false),
	handler(this, (list_item_method)&c_voice_mask_list::handle_item)
{
	data = user_interface_data_new("voice mask list", k_voice_mask_count, sizeof(s_list_item_datum));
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

		switch ((short)widget_item(widget)->datum_index)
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
void c_voice_mask_list::handle_item(s_controller_reference **controller, long *item)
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
	data = user_interface_data_new("voice through tv list", k_voice_output_count, sizeof(s_list_item_datum));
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

		switch ((short)widget_item(widget)->datum_index)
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
void c_voice_through_tv_list::handle_item(s_controller_reference **controller, long *item)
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
	voice_set_port_state((*controller)->controller_index, g_window_manager.profile_edit.settings.voice_output);
	window_manager_go_back(get_screen_channel(), get_screen_window_slot());
}

// Creates the list of thumbstick layouts.
// @retail 0x2c602e
c_thumbstick_settings_edit_list::c_thumbstick_settings_edit_list(word user_flags) :
	c_ui_item_list(user_flags),
	saves_on_selection(false),
	handler(this, (list_item_method)&c_thumbstick_settings_edit_list::handle_item)
{
	data = user_interface_data_new("thumbstick settings edit list", k_stick_layout_count, sizeof(s_list_item_datum));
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

		switch ((short)widget_item(widget)->datum_index)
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
void c_thumbstick_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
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
		sizeof(s_list_item_datum));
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

		switch ((short)(widget_item(widget)->datum_index + 1))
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

// Sets the profile's look sensitivity to the chosen value, within the allowed range.
// @retail 0x2c630e
void c_look_sensitivity_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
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
	data = user_interface_data_new("invert look settings edit list", k_setting_row_count, sizeof(s_list_item_datum));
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

		switch ((short)widget_item(widget)->datum_index)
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
// @retail 0x2c6431
void c_invert_look_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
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
	data = user_interface_data_new("button settings edit list", k_button_layout_count, sizeof(s_list_item_datum));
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

		switch ((short)widget_item(widget)->datum_index)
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
void c_button_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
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
	data = user_interface_data_new("auto level settings edit list", k_setting_row_count, sizeof(s_list_item_datum));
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

		switch ((short)widget_item(widget)->datum_index)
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
void c_auto_level_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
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
	data = user_interface_data_new("vibration settings edit list", k_setting_row_count, sizeof(s_list_item_datum));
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

		switch ((short)widget_item(widget)->datum_index)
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

// Turns controller vibration on or off for the profile and returns to the previous menu.
// @retail 0x2c67d7
void c_vibration_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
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
	data = user_interface_data_new("subtitle setting list", k_subtitle_setting_count, sizeof(s_list_item_datum));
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

		switch ((short)widget_item(widget)->datum_index)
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

// Records this profile's choice. Cutscenes check all signed-in profiles and, for the default, the map's language.
// @retail 0x2c8ef5
void c_subtitle_setting_list::handle_item(s_controller_reference **controller, long *item)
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

// Lists the emblems that can be chosen, each with its own number as its index.
// @retail 0x2cb018
c_choose_emblem_list::c_choose_emblem_list(word user_flags, long mode) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_choose_emblem_list::handle_item),
	mode(mode)
{
	dword available[k_player_emblem_foreground_count / k_bit_vector_dword_bits];

	data = user_interface_data_new("choose emblem list", k_player_emblem_foreground_count, sizeof(s_list_item_datum));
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

// Sets the foreground or background of the profile's emblem to the chosen image and returns to the previous menu.
// @retail 0x2cb102
void c_choose_emblem_list::handle_item(s_controller_reference **controller, long *item)
{
	short emblem = (short)*item;

	switch (mode)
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

// Lists the maps and requests their pictures in advance. Downloaded maps appear once the profile of a signed-in
// player records the last campaign level as finished, or if the campaign lists no levels.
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

/* Focuses the map chosen last. The original reads the preference twice. */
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
	// Both paths try the last map here. The screen sets follows_variant_choice later in on_loaded.
	if (!follows_variant_choice)
	{
		select_last_map();
	}
}

/* shows the map's name */
// @retail 0x2c9ac4
void c_custom_game_maps_list::bind_item_row(c_ui_widget *widget, long unused)
{
	long datum = widget_item(widget)->datum_index;

	if (datum != NONE)
	{
		s_multiplayer_level_entry *map =
			level_find_multiplayer_map(((s_level_datum *)data->data)[datum & k_record_pool_index_mask].map_id);
		c_ui_widget *text = widget->find_child(_ui_widget_label, 0, false);

		if (text)
		{
			wchar_t *name = level_get_multiplayer_name(map);

			text->widget_get_text_buffer()->set_text(name);
		}
	}
}

enum { _screen_after_variant_map_choice = 0xb4 };

// Requests a change to the squad's map and closes the list even if the request fails.
// After a variant choice the menu instead searches its history for screen 0xb4.
// No screen here has that ID, so the list stays open and the squad's map stays unchanged.
// @retail 0x2c9b17
void c_custom_game_maps_list::handle_item(s_controller_reference **controller, long *item)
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

// Creates one row per difficulty for the solo or squad campaign.
// @retail 0x2c9c12
c_difficulty_list::c_difficulty_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_difficulty_list::handle_item),
	is_for_squad(false),
	unused_2a1(false)
{
	data = user_interface_data_new("difficulty list", k_game_difficulty_count, sizeof(s_list_item_datum));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

/* Focuses the difficulty chosen last, in the squad's lobby (is_for_squad) or for the solo campaign, by moving
   down from the first item. */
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

	switch ((short)widget_item(widget)->datum_index)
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
void c_difficulty_list::handle_item(s_controller_reference **controller, long *item)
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
	data = user_interface_data_new("choose player color list", k_player_palette_count, sizeof(s_list_item_datum));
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
void c_choose_player_color_list::handle_item(s_controller_reference **controller, long *item)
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
	data = user_interface_data_new("choose model list", k_model_choice_count, sizeof(s_list_item_datum));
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
void c_choose_model_list::handle_item(s_controller_reference **controller, long *item)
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

/* The squad can start with this level even if nobody has reached it, and with none before it. */
enum { k_first_squad_level = 0x69, _campaign_map_description_label = 2 };

/* Lists the levels through the one after the furthest any signed-in player has finished.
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
	if (*is_for_squad_reference && last_level <= k_first_squad_level - 1)
	{
		last_level = k_first_squad_level - 1;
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

		if (!this->is_for_squad || level->map_id >= k_first_squad_level)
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

// Focuses the last level chosen or started, if the list goes that far.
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
	long datum = widget_item(widget)->datum_index;

	if (datum != NONE)
	{
		s_campaign_level_entry *level =
			level_find_campaign_definition(((s_level_datum *)data->data)[datum & k_record_pool_index_mask].map_id);

		if (level)
		{
			c_ui_widget *text = widget->find_child(_ui_widget_label, 0, false);
			wchar_t *name = level_get_campaign_name(level);

			text->widget_get_text_buffer()->set_text((word *)name);
		}
	}
}

/* Sets the chosen campaign level and requests its map without waiting for the copy to the hard disk. The squad's
   list then closes and solo play continues to the difficulty screen. Solo play first needs a file reserved for the
   saved game of the one signed-in profile. The squad can proceed even if the reservation fails. */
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
			map_request_and_wait(map_path, _map_request_in_background);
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

// Shows the focused level's picture and description.
// @retail 0x2c51a2
void c_level_select_screen::update_tree()
{
	s_level_datum *datum = (s_level_datum *)record_pool_lookup(list.data, list.get_focused_datum());

	if (datum)
	{
		s_campaign_level_entry *level = level_find_campaign_definition(datum->map_id);

		if (level)
		{
			c_ui_widget *bitmap = find_child(_ui_widget_image, 0, false);
			c_ui_widget *text = find_child(_ui_widget_label, _campaign_map_description_label, false);

			if (bitmap)
			{
				bitmap_widget_set_bitmap((c_ui_image *)bitmap,
					bitmap_tag_get_bitmap(level->picture.tag_index, 0));
			}
			word *description = (word *)level_get_campaign_description(level);
			text->widget_get_text_buffer()->set_text(description);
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
	data = user_interface_data_new("game engine variant category list", k_game_type_row_limit, sizeof(s_list_item_datum));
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

// Restores the last game type when choosing a variant for the squad.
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

// Focuses the game type of the variant that the preferences remember.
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
			if (variant_category_is_game_engine(((s_list_item_datum *)iterator.item)->item, variant.engine_type))
			{
				select_datum(iterator.iterator.datum_index);
				break;
			}
		}
	}
}

enum { k_offered_game_type_count = 7 };

// Shows the name of the game type stored in the row, so that hiding game types does not shift the names.
// @retail 0x2c5823
void c_game_engine_variant_category_list::bind_item_row(c_ui_widget *widget, long unused)
{
	s_list_item_text table[k_offered_game_type_count];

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
	list_item_set_table_text(this, widget, table, 0, k_offered_game_type_count);
}

// Creates a variant of the chosen game type or opens the list of its variants. To create one, makes a saved file of
// that type (the file types differ from the engine types) and opens the keyboard for its name.
// @retail 0x2c5897
void c_game_engine_variant_category_list::handle_item(s_controller_reference **controller, long *item)
{
	s_list_item_datum *datum = (s_list_item_datum *)record_pool_lookup(data, *item);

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
				// As in the original, a changed name is checked with save_type still set to NONE.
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

struct s_target_clan_words;

/* the list whose question a dialog is asking, or null once the list is gone */
c_clan_member_privileges_list *g_clan_member_privileges_list;

// Lists the four clan ranks in order of increasing privilege.
// @retail 0x2c6824
c_clan_member_privileges_list::c_clan_member_privileges_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_clan_member_privileges_list::handle_item)
{
	privilege = _clan_rank_may_invite;
	data = user_interface_data_new("clan member privileges", k_clan_rank_count, sizeof(s_list_item_datum));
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

// Initializes the list and focuses the selected member's rank.
// @retail 0x2c6905
void c_clan_member_privileges_list::initialize()
{
	((c_widget *)this)->c_widget::initialize();
	select_current_privilege();
}

// Focuses the rank that the chosen clan member has now.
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

/* Handles confirmation of a rank change and always returns true to close the dialog.
   If the list still exists, requests the change and closes its screen.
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
void c_clan_member_privileges_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE)
	{
		s_list_item_datum *datum = (s_list_item_datum *)record_pool_lookup(data, *item);

		if (datum)
		{
			privilege = datum->item;
			g_clan_member_privileges_list = this;
			dialog_choice_show(_window_channel_dialog, _dialog_change_clan_rank, k_window_channel_shared_window,
				1 << (*controller)->controller_index, clan_member_privilege_confirmed, 0, 0);
		}
	}
}

/* shows the color's name */
// @retail 0x2cb2d5
void c_choose_player_color_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		s_player_color color;

		color.index = (char)widget_item(widget)->datum_index;
		text->widget_text_set_from_screen(player_color_get_string_id(color));
	}
}

// Looks up the emblem's name by row number.
// @retail 0x2cb0d3
void c_choose_emblem_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		text->widget_text_set_from_screen(player_emblem_list_get_string_id((byte)widget_item(widget)->datum_index));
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
			player_model_get_string_id(widget_item(widget)->datum_index & k_record_pool_index_mask));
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

	switch ((short)widget_item(widget)->datum_index)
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

/* shows the setting's name and the edited profile's value of it */
// @retail 0x2c8bf5
void c_multiplayer_settings_edit_list::bind_item_row(c_ui_widget *widget, long unused)
{
	c_label_widget_base *name = (c_label_widget_base *)widget->find_child(_ui_widget_label, 0, false);
	c_label_widget_base *value = (c_label_widget_base *)widget->find_child(_ui_widget_label, 1, false);

	if (name && value)
	{
		switch ((short)widget_item(widget)->datum_index)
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

// Resets the screen transition when the campaign loading screen closes. If the chosen map is queued or
// being copied, checks its copy priority without waiting.
// @retail 0x2c52af
void c_campaign_loading_screen::dispose()
{
	if (loading_mode == _campaign_loading_chosen_map)
	{
		char *map_path = window_manager_campaign_map_path();
		if (map_path && map_location_progress_get(map_path) == _map_copy_pending)
			map_request_and_wait(map_path, _map_request_in_background);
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
