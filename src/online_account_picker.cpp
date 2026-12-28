// @flags /O1 /arch:SSE /Gr
/* The gamertag select screen and its list let a player sign in with a stored account, join as a guest,
   play offline or create an account. A gamertag is the name on an online account.
   Start at online_open_account_picker, near the end. */

#include "base_definitions.h"
#include "window_channels.h"
#include <string.h>
#include "player_slot_sign_in.h"
#include "dialog_screens.h"
#include "ui_widget_base.h"
#include "settings_and_options_screens.h"
#include "online_account_picker.h"
#include "online_logon.h"
#include "online_stored_users.h"
#include "player_profile_storage.h"
#include "xbox_image_launch.h"
#include "window_manager.h"
#include "language.h"
#include "ui_drawing_and_resources.h"
#include "record_pool.h"
#include "data_array.h"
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

bool __stdcall dialog_callback_dashboard_account_signup(long controller_index);
word online_user_find_guest_number(XONLINE_USER const *user, XONLINE_USER const *users);

#pragma intrinsic(memset, memcpy)

enum
{
	k_gamertag_list_capacity = 0x22, /* more than k_maximum_stored_users accounts and the two commands need */
	k_visible_gamertag_count = 4,
	k_gamertag_text_length = 0x40,
	k_guests_per_account = 3
};

enum
{
	_gamertag_label_name = 0,
	_gamertag_label_region = 2
};

/* The values of s_gamertag_datum::type. Only the two menu commands have one of their own.
   An account row keeps the zero that record_pool_allocate leaves in a new record. */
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

/* An account row takes its name and sign-in details from user. */
struct s_gamertag_datum
{
	word salt;
	word type;
	XONLINE_USER user;
};

/* The list stores a name for every row and reuses four widgets as the player scrolls. */
class c_gamertag_select_list : public c_ui_item_list
{
public:
	c_gamertag_select_list(word user_flags);

	virtual void initialize();
	virtual void *get_item_data()
	{
		return items;
	}
	virtual long get_item_count()
	{
		return NUMBEROF(items);
	}
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item_index);
	void reload_if_changed();
	void focus_signed_in_gamertag();

	c_ui_list_entry items[k_visible_gamertag_count];
	word gamertags[k_gamertag_list_capacity][k_gamertag_text_length];
	c_list_item_handler handler;
	long memory_unit_change_time;	/* as it was when the list was filled */
};

// Creates the account list and registers the handler for a controller selection.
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

/* Acts on the entry that a controller chooses. Choosing an account starts sign-in for the player slot.
   If the account requires a passcode, the player must enter it first. The offline entry signs in without
   an account if the slot is not already signed in, or only makes a sound when online play is required.
   The new account entry asks first because it leaves the game for the console's own menu. */
// @retail 0x24b2ea
void c_gamertag_select_list::handle_item(s_controller_reference **controller, long *item_index)
{
	if (*item_index != NONE)
	{
		s_gamertag_datum *datum = &((s_gamertag_datum *)data->data)[*item_index & k_record_pool_index_mask];

		if (datum->type == _gamertag_entry_new_account)
		{
			// The player confirms before leaving for the console menu.
			dialog_choice_show(_window_channel_submenu, _dialog_create_account, k_window_channel_shared_window,
				1 << (*controller)->controller_index, dialog_callback_dashboard_account_signup, 0, 0);
		}
		else if (datum->type == _gamertag_entry_play_offline)
		{
			// When online play is required, the picker stays open.
			if (g_window_manager.requires_online_play)
			{
				ui_play_sound(_ui_sound_error);
			}
			else
			{
				long player = (*controller)->controller_index;

				if (!TEST_FIELD_BIT(g_player_slots[player].signed_in))
				{
					player_slot_profile_get(player)->sign_in(0);
				}
				get_screen()->start_animation(_widget_animation_close);
			}
		}
		else
		{
			s_player_slot_profile *profile = player_slot_profile_get((*controller)->controller_index);

			// The slot keeps the chosen account through the passcode check.
			profile->user = datum->user;
			if (online_user_requires_passcode(&datum->user))
			{
				s_screen_parameters parameters;

				parameters.unused0c = 0;
				screen_parameters_initialize(&parameters,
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

// The low two bits of the Xbox user ID flags hold the guest number. Zero belongs to the account holder.
struct s_xuid_flags_view
{
	dword guest_number : 2;
	dword : 30;
};

// Returns the account name or an empty string for a null user.
inline char const *online_user_get_gamertag(XONLINE_USER const *user)
{
	char const *gamertag = "";

	if (user)
	{
		gamertag = user->szGamertag;
	}
	return gamertag;
}

// Builds the list of sign-in choices. Offers offline play when no player slot has an online user.
// Each stored account gets one row, in storage order. If the account is in use and has a free guest
// number, its row offers to join as that guest. Otherwise the row offers the account itself.
// The last entry offers to create an account.
// @retail 0x24af1a
void c_gamertag_select_list::initialize()
{
	c_ui_screen *screen = get_screen();
	word play_offline[k_ui_text_capacity];
	word create_account[k_ui_text_capacity];
	word guest_format[k_ui_text_capacity];
	XONLINE_USER users[k_maximum_stored_users];
	XONLINE_USER signed_in_users[XONLINE_MAX_LOGON_USERS];
	long row_count;
	long datum_index;
	s_gamertag_datum *datum;
	long index;
	long account_index;
	long user_count;

	// Offer offline play only while no controller has an online account.
	play_offline[0] = 0;
	create_account[0] = 0;
	((c_widget *)screen)->screen_get_string(_text_create_account, create_account);
	((c_widget *)screen)->screen_get_string(_text_play_offline, play_offline);
	list_detach_children(this);
	row_count = 0;
	if (!player_slots_has_online_user())
	{
		unicode_string_copy(gamertags[0], play_offline, k_gamertag_text_length);
		datum_index = record_pool_allocate(data);
		datum = &((s_gamertag_datum *)data->data)[datum_index & k_record_pool_index_mask];
		datum->type = _gamertag_entry_play_offline;
		memset(&datum->user, 0, sizeof(datum->user));
		add_child(&items[0]);
		row_count = 1;
	}

	// Check each controller so an account already in use can offer a guest slot.
	guest_format[0] = 0;
	ui_definition_get_string(_text_guest_of_account, guest_format);
	user_count = online_get_users(users);
	for (index = 0; index != NONE; index = next_controller_index(index))
	{
		if (TEST_FIELD_BIT(g_player_slots[index].live))
		{
			// The slot getter takes a dword pointer and copies one XONLINE_USER.
			player_slot_get_online_user(index, (dword *)&signed_in_users[index]);
		}
		else
		{
			memset(&signed_in_users[index], 0, sizeof(signed_in_users[index]));
		}
	}

	// Only the guest copy gets the guest number. The stored account stays intact.
	for (account_index = 0; account_index < (word)user_count; account_index++)
	{
		XONLINE_USER *user = &users[account_index];
		char const *gamertag = online_user_get_gamertag(user);
		word guest_number = online_user_find_guest_number(user, signed_in_users);

		if (guest_number)
		{
			datum_index = record_pool_allocate(data);
			datum = &((s_gamertag_datum *)data->data)[datum_index & k_record_pool_index_mask];
			memcpy(&datum->user, user, sizeof(datum->user));
			XONLINE_USER *guest = &datum->user;
			if (guest_number <= k_guests_per_account)
			{
				((s_xuid_flags_view *)&guest->xuid.dwUserFlags)->guest_number = guest_number;
			}
			unicode_string_snprintf(gamertags[row_count], k_gamertag_text_length, guest_format,
				guest_number, gamertag);
		}
		else
		{
			datum_index = record_pool_allocate(data);
			datum = &((s_gamertag_datum *)data->data)[datum_index & k_record_pool_index_mask];
			datum->user = *user;
			unicode_string_snprintf(gamertags[row_count], k_gamertag_text_length, L"%hs", gamertag);
		}
		if ((unsigned long)row_count < k_visible_gamertag_count)
		{
			add_child(&items[row_count]);
		}
		row_count++;
	}

	// The list offers account creation even when no accounts are stored.
	unicode_string_copy(gamertags[row_count], create_account, k_gamertag_text_length);
	datum_index = record_pool_allocate(data);
	datum = &((s_gamertag_datum *)data->data)[datum_index & k_record_pool_index_mask];
	memset(&datum->user, 0, sizeof(datum->user));
	datum->type = _gamertag_entry_new_account;
	if ((unsigned long)row_count < k_visible_gamertag_count)
	{
		add_child(&items[row_count]);
	}

	// Watch for later memory unit changes and restore the profile selection.
	memory_unit_change_time = g_input_globals.memory_unit_change_time;
	((c_widget *)this)->c_widget::initialize();
	focus_signed_in_gamertag();
}

/* Sets the row's label to the text stored for its entry in the gamertag list. */
// @retail 0x24b2ac
void c_gamertag_select_list::bind_item_row(c_ui_widget *widget, long index)
{
	c_ui_widget *text = widget->find_child(_ui_widget_label, _gamertag_label_name, false);

	if (text)
	{
		short row_index = (short)widget_item(widget)->datum_index;

		text->widget_get_text_buffer()->set_text(gamertags[row_index]);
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
					// Keep the gamertag lookup inline here for the original compiler.
					char const *listed_gamertag = "";

					if (user)
					{
						listed_gamertag = user->szGamertag;
					}
					if (gamertag_is_equal(gamertag, listed_gamertag))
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
		screen_parameters_initialize(&parameters,
			k_screen_skips_history_flag | k_screen_clears_history_flag, 0, (short)user_flags, _window_channel_submenu,
			k_window_channel_shared_window, (long)online_open_account_picker);
		parameters.load(&parameters);
	}
}

/* The gamertag select screen, which holds the list above. It opens anew when a memory unit was put in or
   taken out. Back or B closes it and ends any profile editing under way. */
class c_gamertag_select_screen : public c_screen_with_menu
{
public:
	c_gamertag_select_screen(long channel, long window_slot, word user_flags);

	virtual void update_tree();
	virtual bool handle_event(s_widget_event *event);
	virtual screen_load_proc get_load_proc();

	c_gamertag_select_list list;
};

// Queues the gamertag select screen for the given controllers. Without a suitable window it returns a freed screen.
// @retail 0x24b4a9
c_ui_screen *__stdcall online_open_account_picker(s_screen_parameters *parameters)
{
	c_gamertag_select_screen *screen = new c_gamertag_select_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Pairs the account selection screen with its list for the chosen controllers.
// @retail 0x24b4e7
c_gamertag_select_screen::c_gamertag_select_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_choose_account, channel, window_slot, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x24b537 destructor c_gamertag_select_screen
// @retail 0x24b519 deleting c_gamertag_select_screen

/* Handles controller events and returns true when this screen or its base screen handles the event.
   Back or B closes the screen and saves and ends any profile editing under way.
   The base screen handles other events. */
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

// Refreshes the gamertag screen after a memory unit change and shows the region label only for North America.
// The console defaults to North America when it cannot identify the region.
// @retail 0x24b584
void c_gamertag_select_screen::update_tree()
{
	long region;
	c_ui_widget *text;

	list.reload_if_changed();
	region = console_get_region();
	text = find_child(_ui_widget_label, _gamertag_label_region, false);
	if (text)
	{
		text->is_visible = region == _console_region_north_america;
	}
	c_ui_widget::update_tree();
}

// Returns the function that reopens this screen.
// @retail 0x24ae45
screen_load_proc c_gamertag_select_screen::get_load_proc()
{
	return online_open_account_picker;
}

/* Leaves the game for the page of the console's menu where a new account is made. Never returns. */
// @retail 0x24b407
bool __stdcall dialog_callback_dashboard_account_signup(long controller_index)
{
	xbox_open_system_menu(_dashboard_page_new_account_signup, 0, 0, 0);
	return true;
}

// Returns a pointer to the account's Xbox user ID (XUID), or NULL for a null account.
// This overload takes const accounts. The logon code uses a writable XUID.
inline XUID const *online_user_get_xuid(XONLINE_USER const *user)
{
	XUID const *xuid = NULL;

	if (user)
	{
		xuid = &user->xuid;
	}
	return xuid;
}

// Gets the lowest unused guest number, 1 to 3, for this account. Gives zero if no controller has the account signed in
// or all three numbers are taken. users has one entry for each controller.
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
