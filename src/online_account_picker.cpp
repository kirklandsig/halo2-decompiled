// @flags /O1 /arch:SSE /Gr
/* The gamertag select screen and its list: a player picks the online account to sign in with, a guest of an
   account that is signed in already, to stay offline, or to make a new account. */

#include "base_definitions.h"
#include "window_channels.h"
#include <string.h>
#include "player_slot_sign_in.h"
#include "dialog_screens.h"
#include "ui_widget_base.h"
#include "settings_and_options_screens.h"

#include "online_account_picker.h"
#include "window_manager.h"
#include "quaternion_and_segment_math.h"
#include "ui_drawing_and_resources.h"
#include "record_pool.h"
#include "list_widget_navigation.h"
#include "player_slot_online_status.h"
#include "unicode_characters.h"
#include "unicode_strings.h"
#include "player_slot_state.h"
#include "string_length_limited.h"
#include "session_local_users.h"
#include "input_gamepads.h"
#include "dialog_callbacks.h"
#include "settings_menu_rows.h"
#include "screen_ids.h"

bool online_user_requires_passcode(const XONLINE_USER *user);
bool __stdcall dialog_callback_dashboard_account_signup(long controller_index);
/* starts the console's system menu, so it never returns */
void xbox_open_system_menu(long page, dword context, dword parameter1, dword parameter2);
DWORD online_get_users(XONLINE_USER *users);
word online_user_find_guest_number(XONLINE_USER const *user, XONLINE_USER const *users);
bool player_profile_load(long file_index, s_player_profile_settings *settings);

#pragma intrinsic(memset, memcpy)

enum
{
	k_gamertag_list_capacity = 0x22,
	k_visible_gamertag_count = 4,
	k_gamertag_text_length = 0x40,
	k_maximum_accounts = 0x10,	/* on the console and its memory units */
	k_guests_per_account = 3
};

/* The types of the entries that are not an account. */
enum
{
	_gamertag_entry_play_offline = 0x1023,
	_gamertag_entry_new_account = 0x1971
};

enum
{
	_text_create_account = 0x1200022f,
	_text_play_offline = 0xd000230
};

/* An entry of the list. Its type is one of the two above, or any other value for an account, held in user. */
struct s_gamertag_datum
{
	word salt;
	word type;
	XONLINE_USER user;
};

/* ---- the list ---- */

/* The gamertag select list. Up to 34 entries are kept, with their texts in gamertags; four are visible. */
class c_gamertag_select_list : public c_ui_item_list
{
public:
	c_gamertag_select_list(word user_flags);

	/* fills the list with the gamertags to choose from */
	virtual void initialize();
	virtual void *get_item_data() { return items; }
	virtual long get_item_count() { return NUMBEROF(items); }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);
	void reload_if_changed();
	void focus_signed_in_gamertag();

	c_ui_list_entry items[k_visible_gamertag_count];
	word gamertags[k_gamertag_list_capacity][k_gamertag_text_length];
	c_list_item_handler handler;
	long memory_unit_change_time;	/* as it was when the list was filled */
};

// @retail 0x24ae4b
c_gamertag_select_list::c_gamertag_select_list(word user_flags) :
	c_ui_item_list(user_flags),
	handler(this, (list_item_method)&c_gamertag_select_list::handle_item)
{
	memory_unit_change_time = 0;
	data = user_interface_data_new("gamertag list", k_gamertag_list_capacity, sizeof(s_gamertag_datum));
	record_pool_activate(data);
	delegate_register(&item_handlers, &handler);
}

// @retail 0x24aee4 destructor c_gamertag_select_list
// @retail 0x24aec6 deleting c_gamertag_select_list

/* Acts on the entry that a controller chose. An account signs the player slot in, after its passcode if it
   needs one. The offline entry signs in without an account, or only makes a sound when online play is
   required. The new account entry asks first, since it leaves the game for the console's own menu. */
// @retail 0x24b2ea
void c_gamertag_select_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE)
	{
		s_gamertag_datum *datum = &((s_gamertag_datum *)data->data)[*item & 0xffff];

		if (datum->type == _gamertag_entry_new_account)
		{
			dialog_choice_show(_window_channel_submenu, _dialog_create_account, k_window_channel_shared_window,
				1 << (*controller)->controller_index, dialog_callback_dashboard_account_signup, 0, 0);
		}
		else if (datum->type == _gamertag_entry_play_offline)
		{
			if (g_window_manager.requires_online_play)
			{
				ui_play_sound(_ui_sound_error);
			}
			else
			{
				long player = (*controller)->controller_index;

				if (!TEST_FIELD_BIT(((s_player_slot_sign_in_view *)g_player_slots)[player].signed_in))
				{
					player_slot_profile_get(player)->sign_in(0);
				}
				get_screen()->start_animation(_widget_animation_close);
			}
		}
		else
		{
			s_player_slot_profile *profile = player_slot_profile_get((*controller)->controller_index);

			profile->user = datum->user;
			if (online_user_requires_passcode(&datum->user))
			{
				s_screen_parameters parameters;

				parameters.unused0c = 0;
				screen_parameters_initialize((s_screen_parameters *)&parameters,
					k_screen_skips_history_flag | k_screen_clears_history_flag, 0, 1 << (*controller)->controller_index,
					_window_channel_submenu, k_window_channel_shared_window, (long)passcode_screen_load);
				parameters.load(&parameters);
			}
			else
			{
				profile->sign_in(0);
				get_screen()->start_animation(_widget_animation_close);
			}
		}
	}
}

/* an account's flags: the guest number (0 for the account itself) in the low bits */
struct s_xuid_flags_view
{
	dword guest_number : 2;
	dword : 30;
};

/* an account's gamertag ("" for no account) */
inline char const *online_user_get_gamertag(XONLINE_USER const *user)
{
	char const *gamertag = "";

	if (user)
	{
		gamertag = user->szGamertag;
	}
	return gamertag;
}

/* Offers offline play when no slot has an online user. Lists each available account, using a guest entry
   if the account is in use and has a free guest number. The last entry offers to create an account. */
// @retail 0x24af1a
void c_gamertag_select_list::initialize()
{
	c_ui_screen *screen = get_screen();
	word play_offline[0x100];
	word create_account[0x100];
	word guest_format[0x100];
	XONLINE_USER users[k_maximum_accounts];
	XONLINE_USER signed_in_users[4];
	long count;
	long datum_index;
	s_gamertag_datum *datum;
	long index;
	long i;
	long user_count;

	/* the texts of the two entries that are not an account */
	play_offline[0] = 0;
	create_account[0] = 0;
	((c_widget *)screen)->screen_get_string(_text_create_account, create_account);
	((c_widget *)screen)->screen_get_string(_text_play_offline, play_offline);
	list_detach_children(this);
	count = 0;
	if (!player_slots_has_online_user())
	{
		unicode_string_copy(gamertags[0], play_offline, k_gamertag_text_length);
		datum_index = record_pool_allocate(data);
		datum = &((s_gamertag_datum *)data->data)[datum_index & 0xffff];
		datum->type = _gamertag_entry_play_offline;
		memset(&datum->user, 0, sizeof(datum->user));
		add_child(&items[0]);
		count = 1;
	}
	/* the accounts that are signed in already */
	guest_format[0] = 0;
	ui_definition_get_string(_text_guest_of_account, guest_format);
	user_count = online_get_users(users);
	for (index = 0; index != NONE; index = next_controller_index(index))
	{
		if (TEST_FIELD_BIT(((s_player_slot_sign_in_view *)g_player_slots)[index].live))
		{
			player_slot_get_online_user(index, (dword *)&signed_in_users[index]);
		}
		else
		{
			memset(&signed_in_users[index], 0, sizeof(signed_in_users[index]));
		}
	}
	/* an entry for each account, or for its next guest */
	for (i = 0; i < (word)user_count; i++)
	{
		XONLINE_USER *user = &users[i];
		char const *gamertag = online_user_get_gamertag(user);
		word guest_number = online_user_find_guest_number(user, signed_in_users);

		if (guest_number)
		{
			datum_index = record_pool_allocate(data);
			datum = &((s_gamertag_datum *)data->data)[datum_index & 0xffff];
			memcpy(&datum->user, user, sizeof(datum->user));
			XONLINE_USER *guest = &datum->user;
			if (guest_number <= k_guests_per_account)
			{
				((s_xuid_flags_view *)&guest->xuid.dwUserFlags)->guest_number = guest_number;
			}
			unicode_string_snprintf(gamertags[count], k_gamertag_text_length, guest_format, guest_number, gamertag);
		}
		else
		{
			datum_index = record_pool_allocate(data);
			datum = &((s_gamertag_datum *)data->data)[datum_index & 0xffff];
			datum->user = *user;
			unicode_string_snprintf(gamertags[count], k_gamertag_text_length, L"%hs", gamertag);
		}
		if ((unsigned long)count < k_visible_gamertag_count)
		{
			add_child(&items[count]);
		}
		count++;
	}
	/* the entry to make a new account */
	unicode_string_copy(gamertags[count], create_account, k_gamertag_text_length);
	datum_index = record_pool_allocate(data);
	datum = &((s_gamertag_datum *)data->data)[datum_index & 0xffff];
	memset(&datum->user, 0, sizeof(datum->user));
	datum->type = _gamertag_entry_new_account;
	if ((unsigned long)count < k_visible_gamertag_count)
	{
		add_child(&items[count]);
	}
	memory_unit_change_time = g_input_globals.memory_unit_change_time;
	((c_widget *)this)->c_widget::initialize();
	focus_signed_in_gamertag();
}

/* Sets the text of a row to the gamertag of its entry. */
// @retail 0x24b2ac
void c_gamertag_select_list::bind_item_row(c_ui_widget *widget, long index)
{
	c_ui_widget *text = widget->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		short gamertag = (short)widget_item(widget)->datum_index;

		text->widget_get_text_buffer()->set_text(gamertags[gamertag]);
	}
}

/* Moves the focus to the gamertag that the controller's profile last signed in with. */
// @retail 0x24b1fb
void c_gamertag_select_list::focus_signed_in_gamertag()
{
	s_player_profile_settings settings;
	long controller_index = get_controller_index();

	long profile_index = player_slot_profile_get(controller_index)->profile_index;

	if (player_profile_load(profile_index, &settings))
	{
		char gamertag[XONLINE_GAMERTAG_SIZE];

		strncpy(gamertag, (char const *)settings.gamertag, XONLINE_GAMERTAG_SIZE);
		gamertag[XONLINE_GAMERTAG_SIZE - 1] = 0;
		if ((long)string_length_limited(gamertag, XONLINE_GAMERTAG_SIZE - 1) > 0)
		{
			s_list_item_iterator iterator;

			iterator.iterator.data = data;
			iterator.iterator.index = NONE;
			iterator.iterator.datum_index = NONE;
			while (list_item_iterator_next(&iterator))
			{
				s_gamertag_datum *datum = (s_gamertag_datum *)iterator.item;

				if (datum->type != _gamertag_entry_play_offline && datum->type != _gamertag_entry_new_account)
				{
					XONLINE_USER *user = &datum->user;
					char const *name = "";

					if (user)
					{
						name = user->szGamertag;
					}
					if (gamertag_is_equal(gamertag, name))
					{
						select_datum(iterator.iterator.datum_index);
						break;
					}
				}
			}
		}
	}
}

/* Opens the screen anew when a memory unit was put in or taken out, since accounts can be stored on one. */
// @retail 0x24b1bf
void c_gamertag_select_list::reload_if_changed()
{
	if (g_input_globals.memory_unit_change_time != memory_unit_change_time)
	{
		s_screen_parameters parameters;

		parameters.unused0c = 0;
		screen_parameters_initialize((s_screen_parameters *)&parameters,
			k_screen_skips_history_flag | k_screen_clears_history_flag, 0, (short)user_flags, _window_channel_submenu,
			k_window_channel_shared_window, (long)online_open_account_picker);
		parameters.load(&parameters);
	}
}

/* The screen checks for memory unit changes and lets the player back out of profile editing. */
class c_gamertag_select_screen : public c_screen_with_menu
{
public:
	c_gamertag_select_screen(long channel, long window_slot, word user_flags);

	virtual void update_tree();
	virtual bool handle_event(s_widget_event *event);
	virtual screen_load_proc get_load_proc();

	c_gamertag_select_list list;
};

// Creates the gamertag select screen for the given controllers and puts it into its window.
// @retail 0x24b4a9
c_ui_screen *__stdcall online_open_account_picker(s_screen_parameters *parameters)
{
	c_gamertag_select_screen *screen = new c_gamertag_select_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x24b4e7
c_gamertag_select_screen::c_gamertag_select_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_choose_account, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x24b537 destructor c_gamertag_select_screen
// @retail 0x24b519 deleting c_gamertag_select_screen

/* Closes the screen on the back buttons, and ends the editing of a profile if one was under way. */
// @retail 0x24b54c
bool c_gamertag_select_screen::handle_event(s_widget_event *event)
{
	bool result;

	if (event->type == _widget_event_button && (event->param == _gamepad_button_back ||
		event->param == _gamepad_button_b))
	{
		start_animation(_widget_animation_close);
		if (g_window_manager.profile_edit.profile_index != NONE)
		{
			profile_edit_end();
		}
		result = true;
	}
	else
	{
		result = c_ui_screen::handle_event(event);
	}
	return result;
}

/* Shows the third text widget only for region 0, which includes North America and unknown regions. */
// @retail 0x24b584
void c_gamertag_select_screen::update_tree()
{
	long region;
	c_ui_widget *text;

	list.reload_if_changed();
	region = console_get_region();
	text = find_child(_ui_widget_label, 2, false);
	if (text)
	{
		text->is_visible = region == 0;
	}
	c_ui_widget::update_tree();
}

// @retail 0x24ae45
screen_load_proc c_gamertag_select_screen::get_load_proc()
{
	return online_open_account_picker;
}

/* Leaves the game for the page of the console's menu where a new account is made. */
// @retail 0x24b407
bool __stdcall dialog_callback_dashboard_account_signup(long controller_index)
{
	xbox_open_system_menu(_dashboard_page_new_account_signup, 0, 0, 0);
	return true;
}

/* an account's identifier (NULL for no account) */
inline XUID const *online_user_get_xuid(XONLINE_USER const *user)
{
	XUID const *xuid = NULL;

	if (user)
	{
		xuid = &user->xuid;
	}
	return xuid;
}

// Returns the number (1 to 3) that a new guest of an account takes: the lowest that no signed in guest of the
// account has. It is 0 when the account is not signed in or has three guests already.
// @retail 0x24b416
word online_user_find_guest_number(XONLINE_USER const *user, XONLINE_USER const *users)
{
	word guest_number = 0;
	bool signed_in = false;

	for (long candidate = 1; candidate <= k_guests_per_account && guest_number == 0; candidate++)
	{
		guest_number = (word)candidate;
		for (long index = 0; index != NONE && guest_number != 0; index = next_controller_index(index))
		{
			if (xuid_equal(online_user_get_xuid(&users[index]), online_user_get_xuid(user), false))
			{
				signed_in = true;
				if (XOnlineUserGuestNumber(users[index].xuid.dwUserFlags) == candidate)
				{
					guest_number = 0;
				}
			}
		}
	}
	return signed_in ? (word)guest_number : 0;
}
