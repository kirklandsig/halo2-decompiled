// @flags /O1 /Oi /Gr
/* The online Y menu opens a message or actions for a player selected from friends, clan members,
   recent players or postgame statistics. For online friends and clan members it can
   also show their current game, the players in it and the score. A player's presence is the
   activity they report to Xbox Live. Start at y_menu_select_friend or
   y_menu_select_clan_member for the choice of screen and c_y_menu_player_selected_screen::update_tree
   for the details. The list of actions, c_y_menu_player_selected_list, is in
   settings_and_options_screens.cpp. */

#include "string_handles.h"
#include "network_session_description.h"
#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <stddef.h>
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "window_channels.h"
#include "online_y_menu_selected_player.h"
#include "online_player_status_texts.h"

#include "player_slot_online_status.h"
#include "window_manager.h"
#include "window_manager_events.h"
#include "friends_and_clan_lists.h"
#include "online_tasks.h"
#include "online_messages.h"
#include "record_pool.h"
#include "unicode_string_format.h"
#include "online_friends.h"
#include "saved_game_localized_names.h"
#include "unicode_strings.h"
#include "online_presence.h"
#include "online_session_search.h"
#include "session_local_users.h"
#include "party_and_match_sessions.h"
#include "session_lobby.h"
#include "level_catalog.h"
#include "localized_definition_text.h"
#include "screen_ids.h"
#include "game_time_conversion.h"
#include "window_manager_variables.h"

// Defined in network_qos.cpp. Its header follows further down, with the others that update_tree needs.
void qos_release(long handle);

/* The rows of the screen that hold the details, and the first of them among its labels. */
enum
{
	k_detail_row_count = 8,
	k_first_detail_label = 2
};

/* Look up the session more than a minute after the last successful decode.
   A failed lookup does not reset that time, so another can start at once.
   Scroll overflowing names one at a time when more than a second has passed. */
enum
{
	k_session_refresh_milliseconds = 60000,
	k_player_scroll_milliseconds = 1000
};

/* Returns the online account ID (XUID) of a user or friend selection, or NULL for any other type. */
static inline XUID *selection_get_xuid(s_target_player_selection *selection)
{
	XUID *result = NULL;

	switch (selection->type)
	{
	case _target_player_user:
		result = &selection->xuid;
		break;
	case _target_player_friend:
		result = &selection->friend_record.xuid;
		break;
	}
	return result;
}

/* The selected player's status, as friends_lists_get_user collects it from the friends and clan lists.
   The bits follow e_friend_flag_bit. Bit 9 marks a message. Bits 10 and 11 mark incoming and outgoing
   clan invitations. Presence updates both lists. Clan invitation flags come from the roster or inbox.
   Presence can also report an incoming clan invitation. */
struct s_friend_user_flags
{
	dword online : 1;
	dword voice_playing_and_joinable : 3;
	dword has_incoming_friend_request : 1;
	dword has_outgoing_friend_request : 1;
	dword game_invites_and_messages : 4;
	dword has_incoming_clan_invite : 1;
	dword has_outgoing_clan_invite : 1;
	dword remaining_flags : 20;     /* Bits 12 and 13 mark competition notices. This screen reads none of these. */
};

/* Shows the selected player and available actions. mode is an e_selected_player_source.
   friend_game_details holds the session description. It can retain the old host's description
   when the player moves directly from one session to another. */
class c_y_menu_player_selected_screen : public c_screen_with_menu
{
public:
	c_y_menu_player_selected_screen(long channel, long window_slot, word user_flags);
	virtual ~c_y_menu_player_selected_screen();
	virtual void update_tree();

	virtual screen_load_proc get_load_proc();

	void update_selection();
	void update_unavailable_text();
	void update_friend_status(XONLINE_FRIEND const *friend_, s_friend_presence_status *presence);
	void update_friend_details(XONLINE_FRIEND const *friend_, s_friend_presence_status *presence);

	c_y_menu_player_selected_list list;
	long task_index;
	long qos_handle;
	s_session_description friend_game_details;
	long first_player_index;    /* The player named first while the names scroll. */
	long last_scroll_time;      /* This time and the next are in milliseconds on the window manager's clock. */
	long session_refresh_time;  /* When the last description was decoded, zero before the first. */
	bool has_session_details;
	bool can_show_presence;
	bool is_confirmed_contact;
	bool has_session_id; /* The presence names a session, which need not be the user's own. */
	long mode;
};
CHECK_SIZE(c_y_menu_player_selected_screen, 0x10ec);
CHECK_OFFSET(c_y_menu_player_selected_screen, friend_game_details, 0x9c4);

/* Sets up the selected player's screen for the controller and reads the selection.
   The screen creates the friends and clan lists if the online menu has no current
   or queued screen. Its destructor checks the same condition before releasing them. */
// @retail 0x2b6106
c_y_menu_player_selected_screen::c_y_menu_player_selected_screen(long channel, long window_slot, word user_flags) :
	c_screen_with_menu(_screen_online_menu_selected_player, channel, window_slot, user_flags, &list),
	list(user_flags),
	task_index(NONE),
	qos_handle(NONE),
	first_player_index(0),
	last_scroll_time(0),
	session_refresh_time(0),
	has_session_details(false),
	can_show_presence(false),
	is_confirmed_contact(false),
	has_session_id(false),
	mode(_selected_player_any)
{
	s_menu_user_words user;

	player_slot_get_online_user(get_controller_index(), user.data);
	window_manager_set_menu_user(&user);
	if (!window_manager_channel_window_in_use(_window_channel_online_menu, k_window_channel_shared_window))
	{
		friends_lists_create(get_controller_index());
	}
	update_selection();
}

// @retail 0x2b61b2 deleting

// Closes the lookup and probe. Releases the lists if the online menu has no current or queued screen.
// @retail 0x2b6301
c_y_menu_player_selected_screen::~c_y_menu_player_selected_screen()
{
	if (task_index != NONE)
	{
		online_task_close(task_index);
		task_index = NONE;
	}
	if (qos_handle != NONE)
	{
		qos_release(qos_handle);
		qos_handle = NONE;
	}
	if (!window_manager_channel_window_in_use(_window_channel_online_menu, k_window_channel_shared_window))
	{
		friends_list_reset(true);
	}
}

/* Refreshes the selection from either list, even for a pending request or invitation.
   Shows activity only for an online player with a confirmed friendship or clan membership. */
// @retail 0x2b6208
void c_y_menu_player_selected_screen::update_selection()
{
	s_target_player_selection selection;
	XONLINE_FRIEND friend_record;
	s_friend_user_flags flags;
	DWORD title_id;
	bool on_friends_list;
	bool on_clan_members_list;
	XUID *xuid;

	can_show_presence = false;
	is_confirmed_contact = false;
	window_manager_get_target_player(&selection);
	xuid = selection_get_xuid(&selection);
	if (xuid && xuid->qwUserID != 0)
	{
		friends_lists_get_user(xuid, &on_friends_list, &on_clan_members_list, (dword *)&flags, &title_id,
			&has_session_id, &friend_record);
		if (!has_session_id)
		{
			has_session_details = false;
		}
		if (on_friends_list || on_clan_members_list)
		{
			bool has_incoming_clan_invite = TEST_FIELD_BIT(flags.has_incoming_clan_invite);
			bool has_outgoing_clan_invite = TEST_FIELD_BIT(flags.has_outgoing_clan_invite);

			bool is_contact = on_friends_list && !TEST_FIELD_BIT(flags.has_outgoing_friend_request) &&
				!TEST_FIELD_BIT(flags.has_incoming_friend_request) ||
				on_clan_members_list && !has_outgoing_clan_invite && !has_incoming_clan_invite;

			is_confirmed_contact = is_contact;
			can_show_presence = is_contact && TEST_FIELD_BIT(flags.online);
			selection.friend_record = friend_record;
			selection.type = _target_player_friend;
		}
		window_manager_set_target_player(&selection, _target_player_clan_keep);
	}
}

// Returns the function that reopens the screen for the same kind of player.
// That function may open a message from the player first.
// @retail 0x2b7234
screen_load_proc c_y_menu_player_selected_screen::get_load_proc()
{
	screen_load_proc result = y_menu_load_default_actions;

	switch (mode)
	{
	case _selected_player_friend:
		result = y_menu_select_friend;
		break;
	case _selected_player_clan_member:
		result = y_menu_select_clan_member;
		break;
	case _selected_player_recent:
		result = y_menu_select_recent_player;
		break;
	case _selected_player_postgame:
		result = y_menu_select_postgame_player;
		break;
	}
	return result;
}

/* Returns the index of the first controller whose bit is set. With none set the result is
   uninitialized, as in the original. */
static __forceinline long user_flags_get_controller(word user_flags)
{
	long controller_index;

	if (user_flags & (1 << 0))
	{
		controller_index = 0;
	}
	else if (user_flags & (1 << 1))
	{
		controller_index = 1;
	}
	else if (user_flags & (1 << 2))
	{
		controller_index = 2;
	}
	else if (user_flags & (1 << 3))
	{
		controller_index = 3;
	}
	return controller_index;
}

// Opens the player's actions without checking messages. mode is an e_selected_player_source and tells
// the screen and its list where the player was selected. Returns the queued screen or NULL on allocation
// failure. Supply a valid channel and window slot or the queue can free the screen before this function
// sets its mode.
// @retail 0x2b71a6
c_ui_screen *y_menu_player_load_mode(s_screen_parameters *parameters, long mode)
{
	c_y_menu_player_selected_screen *screen = new c_y_menu_player_selected_screen(parameters->channel,
		parameters->window_slot, parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
		screen->mode = mode;
		screen->list.mode = mode;
	}
	return screen;
}

/* Opens the selected player's messages or actions and returns the screen or NULL on allocation failure.
   Recent players and postgame require a game invitation to open messages from that player.
   Supply a valid channel and window slot. The first controller bit set in user_flags selects the user. */
// @retail 0x2b70a3
c_ui_screen *y_menu_load_with_messages(s_screen_parameters *parameters, long mode)
{
	long controller_index = user_flags_get_controller(parameters->user_flags);
	s_target_player_selection selection;
	c_y_menu_player_selected_screen *screen;

	XUID *xuid;

	window_manager_get_target_player(&selection);
	xuid = selection_get_xuid(&selection);
	if (xuid && xuid->qwUserID != 0 && online_messages_find_from(xuid, controller_index, mode))
	{
		// The original uses one pointer for both screens and returns their common base.
		screen = (c_y_menu_player_selected_screen *)xbox_live_message_display_screen_open((short)parameters->user_flags,
			mode);
	}
	else
	{
		screen = new c_y_menu_player_selected_screen(parameters->channel, parameters->window_slot,
			parameters->user_flags);

		if (screen)
		{
			screen->is_heap_allocated = true;
			screen->screen_queue_in_window(parameters);
			screen->mode = mode;
			screen->list.mode = mode;
		}
	}
	return screen;
}

// Opens the selected player screen in its default mode.
// @retail 0x2b7152
c_ui_screen *__stdcall y_menu_load_default_actions(s_screen_parameters *parameters)
{
	return y_menu_player_load_mode(parameters, _selected_player_any);
}

// Opens the player action screen directly in friends list mode.
// @retail 0x2b7162
c_ui_screen *__stdcall y_menu_load_friend_actions(s_screen_parameters *parameters)
{
	return y_menu_player_load_mode(parameters, _selected_player_friend);
}

// Opens the player action screen directly in clan member mode.
// @retail 0x2b7173
c_ui_screen *__stdcall y_menu_load_clan_actions(s_screen_parameters *parameters)
{
	return y_menu_player_load_mode(parameters, _selected_player_clan_member);
}

// Opens the player action screen directly in recent players mode.
// @retail 0x2b7184
c_ui_screen *__stdcall y_menu_load_recent_actions(s_screen_parameters *parameters)
{
	return y_menu_player_load_mode(parameters, _selected_player_recent);
}

// Opens the player action screen directly in postgame statistics mode.
// @retail 0x2b7195
c_ui_screen *__stdcall y_menu_load_postgame_actions(s_screen_parameters *parameters)
{
	return y_menu_player_load_mode(parameters, _selected_player_postgame);
}

// Opens a message from the chosen friend or, if none qualifies, the friend's actions.
// The friends list ignores clan invitations.
// @retail 0x2b71f0
c_ui_screen *__stdcall y_menu_select_friend(s_screen_parameters *parameters)
{
	return y_menu_load_with_messages(parameters, _selected_player_friend);
}

// Opens a message from the chosen clan member or, if none qualifies, the member's actions.
// The clan members list ignores friend requests.
// @retail 0x2b7201
c_ui_screen *__stdcall y_menu_select_clan_member(s_screen_parameters *parameters)
{
	return y_menu_load_with_messages(parameters, _selected_player_clan_member);
}

// Opens messages for a pending game invitation from the recent player, otherwise the player's actions.
// @retail 0x2b7212
c_ui_screen *__stdcall y_menu_select_recent_player(s_screen_parameters *parameters)
{
	return y_menu_load_with_messages(parameters, _selected_player_recent);
}

// Opens messages for a pending game invitation from the postgame selection, otherwise the player's actions.
// @retail 0x2b7223
c_ui_screen *__stdcall y_menu_select_postgame_player(s_screen_parameters *parameters)
{
	return y_menu_load_with_messages(parameters, _selected_player_postgame);
}

/* Shows the player's status when activity is unavailable. Confirmed contacts get the offline
   label. Everyone else gets the message that the player is not a contact. */
// @retail 0x2b6e21
void c_y_menu_player_selected_screen::update_unavailable_text()
{
	c_label_widget_base *label = (c_label_widget_base *)find_child(_ui_widget_label, k_first_detail_label, false);

	if (label)
	{
		label->is_visible = true;
		if (is_confirmed_contact)
		{
			label->widget_text_set_from_screen(_player_text_offline);
		}
		else
		{
			label->widget_text_set_from_screen(_player_text_not_a_contact);
		}
	}
}

enum { k_elapsed_minutes_per_hour = 60 };

/* Formats the friend's elapsed time in hours and minutes. Reads both minute counts as signed shorts.
   Uses positive activity time first, then positive session time. If neither is positive, returns false
   without changing result_string. Otherwise returns true even if the format string is missing. */
// @retail 0x2b6db1
bool y_menu_format_elapsed_time(s_friend_presence_status *presence, c_widget *screen, word *result_string)
{
	bool result = false;
	s_string_buffer format;
	long hours;
	long minutes;

	format.text[0] = 0;
	if ((short)presence->elapsed_minutes > 0)
	{
		minutes = (short)presence->elapsed_minutes % k_elapsed_minutes_per_hour;
		hours = (short)presence->elapsed_minutes / k_elapsed_minutes_per_hour;
		format.load(screen, _player_text_activity_time);
		unicode_string_format(result_string, format.text, hours, minutes);
		result = true;
	}
	else if ((short)presence->session_minutes > 0)
	{
		minutes = (short)presence->session_minutes % k_elapsed_minutes_per_hour;
		hours = (short)presence->session_minutes / k_elapsed_minutes_per_hour;
		format.load(screen, _player_text_session_time);
		unicode_string_format(result_string, format.text, hours, minutes);
		result = true;
	}
	return result;
}

// Shows the game title reported for a friend or a fallback status when no title is available.
// @retail 0x2b635f
void y_menu_show_friend_title(XONLINE_FRIEND const *friend_, c_widget *screen)
{
	word message[k_ui_text_capacity], format[k_ui_text_capacity], title[k_ui_text_capacity];
	message[0] = 0;
	format[0] = 0;
	title[0] = 0;
	dword flags = online_friend_get_flags(friend_);
	c_ui_widget *label = ((c_ui_widget *)screen)->find_child(_ui_widget_label, k_first_detail_label, false);
	online_friend_get_title_name(friend_, (wchar_t *)title, k_ui_text_capacity);
	if ((long)unicode_string_length_bounded(title) > 0)
	{
		if ((bool)((flags >> _friend_flag_playing_bit) & 1))
		{
			screen->screen_get_string(_player_text_playing_title, format);
			unicode_string_format(message, format, title);
		}
		else
		{
			screen->screen_get_string(_player_text_last_title, format);
			unicode_string_format(message, format, title);
		}
	}
	else
		screen->screen_get_string(_player_text_no_activity, message);
	if (label)
	{
		label->is_visible = true;
		label->widget_get_text()->set_text(message);
	}
}

// The definitions from here on need these headers.
#include "network_qos.h"
#include "session_search_results.h"
#include "online_clan_name_cache.h"

/* Updates the player's name, clan name and details. For an online contact in this game,
   a lookup by ID finds the session and a probe asks its host for the description, even when
   presence gives no readable activity. Other games get a title or fallback status, and the activity
   too if their presence is recognized. */
// @retail 0x2b6e55
void c_y_menu_player_selected_screen::update_tree()
{
	c_y_menu_player_selected_screen *screen = this;
	word formatted[k_ui_text_capacity];
	s_ui_string_buffer format;
	word name[XONLINE_GAMERTAG_SIZE], clan_name[k_clan_name_length];

	/* The selected player, and the title of the screen: the name and the clan. */
	formatted[0] = 0;
	format.text[0] = 0;
	if (!window_manager_channel_window_in_use(_window_channel_online_menu,
		k_window_channel_shared_window))
		friends_lists_update();
	screen->update_selection();
	s_target_player_selection selection;
	window_manager_get_target_player(&selection);
	XUID *user = selection_get_xuid(&selection);
	ascii_string_to_unicode(window_manager_get_target_gamertag(&selection), name,
		XONLINE_GAMERTAG_SIZE);
	XUID clan;
	// The zero stands for allow_stale. The cache then tries to queue a lookup for a missing or expired clan name.
	// Both title updates call through the base widget to preserve the original virtual call.
	if (clan_name_cache_find_team(&g_online_clan_name_cache, 0, user, clan_name, &clan) && clan.qwUserID)
	{
		format.load(_player_text_name_and_clan);
		unicode_string_format(formatted, format.text, name, clan_name);
		((c_ui_widget *)&screen->title)->widget_get_text()->set_text(formatted);
	}
	else
		((c_ui_widget *)&screen->title)->widget_get_text()->set_text(name);

	/* The lookup of the friend's session, and then the probe of its host. */
	if (screen->task_index != NONE)
	{
		switch (online_task_poll(screen->task_index))
		{
		case _online_task_started:
			break;
		case _online_task_has_first_results:
			break;
		case _online_task_finished:
		{
			/* The lookup is done: probe the host of the session it found. */
			s_online_match_session_info found_session;
			if (online_match_get_found_session(screen->task_index, &found_session))
			{
				s_qos_target target;
				target.session_id = found_session.session_id;
				target.key = found_session.key;
				target.address = found_session.address;
				screen->qos_handle = qos_lookup(_qos_lookup_default_probes, 1, k_session_probe_bits_per_second,
					&target);
			}
		}
			/* Fall through to close the completed task. */
		default:
			online_task_close(screen->task_index);
			screen->task_index = NONE;
			break;
		}
	}
	else if (screen->qos_handle != NONE && qos_is_complete(screen->qos_handle))
	{
		s_qos_result probe_result;
		if (qos_target_result(screen->qos_handle, 0, &probe_result) &&
			session_description_decode_buffer(probe_result.data_size, probe_result.data, &screen->friend_game_details))
		{
			screen->has_session_details = true;
			screen->session_refresh_time = g_window_manager_time_ms;
		}
		qos_release(screen->qos_handle);
		screen->qos_handle = NONE;
	}

	/* The detail rows, all hidden until one has something to show. */
	for (long i = 0; i < k_detail_row_count; ++i)
	{
		c_ui_widget *widget = screen->find_text(i + k_first_detail_label);
		if (widget)
			widget->is_visible = false;
	}
	if (screen->can_show_presence)
	{
		s_target_player_selection friend_selection;
		window_manager_get_target_player(&friend_selection);
		s_friend_presence_status presence;
		bool presence_recognized = online_friend_get_presence_status(&friend_selection.friend_record,
			&presence);
		if (online_title_is_this_title(friend_selection.friend_record.dwTitleID))
			screen->update_friend_details(&friend_selection.friend_record, &presence);
		// Recognized presence needs this game's publisher and signature, so another title could get here.
		else if (presence_recognized)
			screen->update_friend_status(&friend_selection.friend_record, &presence);
		else
			y_menu_show_friend_title(&friend_selection.friend_record, (c_widget *)screen);
	}
	else
		screen->update_unavailable_text();
	screen->c_ui_widget::update_tree();
}


/* A buffer for one of the screen's strings, empty at first. */
struct s_friend_text
{
	s_friend_text()
	{
		text[0] = 0;
	}

	void load(c_widget *screen, long handle)
	{
		screen->screen_get_string(handle, text);
	}

	word text[k_ui_text_capacity];
};

/* Shows the friend's current or last game, activity, joining status and elapsed time.
   The friend record supplies the title ID and joinable flag. Xbox Live supplies the game name.
   The decoded presence supplies the activity, lobby privacy, multiplayer mode and time. */
// @retail 0x2b642e
void c_y_menu_player_selected_screen::update_friend_status(XONLINE_FRIEND const *friend_,
	s_friend_presence_status *presence)
{
	c_ui_widget *status = find_text(k_first_detail_label + 1);
	c_ui_widget *time = find_text(k_first_detail_label + 2);
	s_friend_text message, suffix;
	bool joinable = (bool)((online_friend_get_flags(friend_) >> _friend_flag_joinable_bit) & 1);
	y_menu_show_friend_title(friend_, (c_widget *)this);

	/* Choose the activity and joining status. */
	if (presence->state == _friend_presence_in_menus)
	{
		// A privacy setting distinguishes a lobby from the menus.
		if (presence->lobby_privacy)
		{
			message.load((c_widget *)this, _player_text_in_lobby);
			switch (presence->lobby_privacy)
			{
			case _friend_lobby_invite_only:
				suffix.load((c_widget *)this, _player_text_invite_only);
				unicode_string_append(message.text, suffix.text, k_ui_text_capacity);
				message.text[k_ui_text_capacity - 1] = 0;
				break;
			case _friend_lobby_closed:
				suffix.load((c_widget *)this, _player_text_closed);
				unicode_string_append(message.text, suffix.text, k_ui_text_capacity);
				message.text[k_ui_text_capacity - 1] = 0;
				break;
			default:
				if (joinable)
				{
					suffix.load((c_widget *)this, _player_text_joinable);
					unicode_string_append(message.text, suffix.text, k_ui_text_capacity);
					message.text[k_ui_text_capacity - 1] = 0;
				}
				else
				{
					suffix.load((c_widget *)this, _player_text_not_joinable);
					unicode_string_append(message.text, suffix.text, k_ui_text_capacity);
					message.text[k_ui_text_capacity - 1] = 0;
				}
				break;
			}
		}
		else
		{
			message.load((c_widget *)this, _player_text_in_menus);
			suffix.load((c_widget *)this, _player_text_not_joinable);
			unicode_string_append(message.text, suffix.text, k_ui_text_capacity);
			message.text[k_ui_text_capacity - 1] = 0;
		}
	}
	else if (presence->state == _friend_presence_in_campaign)
	{
		message.load((c_widget *)this, _player_text_in_campaign);
		suffix.load((c_widget *)this, _player_text_not_joinable);
		unicode_string_append(message.text, suffix.text, k_ui_text_capacity);
		message.text[k_ui_text_capacity - 1] = 0;
	}
	else if (presence->multiplayer_mode == _friend_plays_without_hopper)
	{
		// Invite-only and closed lobbies override the joinable flag in custom games.
		message.load((c_widget *)this, _player_text_in_multiplayer_game);
		switch (presence->lobby_privacy)
		{
		case _friend_lobby_invite_only:
			suffix.load((c_widget *)this, _player_text_invite_only);
			unicode_string_append(message.text, suffix.text, k_ui_text_capacity);
			message.text[k_ui_text_capacity - 1] = 0;
			break;
		case _friend_lobby_closed:
			suffix.load((c_widget *)this, _player_text_closed);
			unicode_string_append(message.text, suffix.text, k_ui_text_capacity);
			message.text[k_ui_text_capacity - 1] = 0;
			break;
		default:
			if (joinable)
			{
				suffix.load((c_widget *)this, _player_text_joinable);
				unicode_string_append(message.text, suffix.text, k_ui_text_capacity);
				message.text[k_ui_text_capacity - 1] = 0;
			}
			else
			{
				suffix.load((c_widget *)this, _player_text_not_joinable);
				unicode_string_append(message.text, suffix.text, k_ui_text_capacity);
				message.text[k_ui_text_capacity - 1] = 0;
			}
			break;
		}
	}
	else if (presence->multiplayer_mode == _friend_plays_in_limited_hopper ||
		presence->multiplayer_mode == _friend_plays_in_open_hopper)
	{
		// Both matchmaking modes always show "not joinable".
		message.load((c_widget *)this, _player_text_in_hopper_game);
		suffix.load((c_widget *)this, _player_text_not_joinable);
		unicode_string_append(message.text, suffix.text, k_ui_text_capacity);
		message.text[k_ui_text_capacity - 1] = 0;
	}
	else
	{
		message.load((c_widget *)this, _player_text_no_activity);
	}

	/* The two rows. */
	if (status)
	{
		status->is_visible = true;
		status->widget_get_text()->set_text(message.text);
	}
	// A positive duration adds hours and minutes below the status.
	if (time && y_menu_format_elapsed_time(presence, (c_widget *)this, message.text))
	{
		time->is_visible = true;
		time->widget_get_text()->set_text(message.text);
	}
}

// Defined in online_session_search.cpp.
long online_match_session_find(XNKID const *session_id);

// Displays one detail and advances to the next free row.
PRIVATE __forceinline void show_friend_detail(c_label_widget_base **labels, unsigned &row, word *text)
{
	labels[row]->is_visible = true;
	labels[row++]->widget_get_text()->set_text(text);
}

/* Not an e_party_purpose, and no host sends it, but there is a text for it. */
enum { k_unused_party_purpose = 3 };

/* the names of the engine types that no game has */
enum
{
	_text_unknown_game_type = 0x7000180,
	_text_unused_game_type_5 = 0x4000112,
	_text_unused_game_type_6 = 0xa000114
};

/* The original reads slots, scores and names by their offsets from the start of the screen.
   Direct member reads change the code of update_friend_details. */
#define DETAIL_AT(type, field) (*(type *)(screen_base + offsetof(c_y_menu_player_selected_screen, friend_game_details.field)))

/* The same for one element of an array in friend_game_details. */
#define DETAIL_ELEMENT(type, field, index) \
	(*(type *)(screen_base + offsetof(c_y_menu_player_selected_screen, friend_game_details.field) + \
		(index) * sizeof(friend_game_details.field[0])))

/* Fills the detail rows for an online contact playing this game. Members of the user's party
   or session get one status. Others get session details or, without a session state, the game's title
   and activity. A missing title or an activity the screen cannot identify gets a fallback message.
   A lookup needs all labels, a session ID and over a minute since the last description. Before the first
   one, the minute counts from zero on the window manager's clock. */
// @retail 0x2b65b8
void c_y_menu_player_selected_screen::update_friend_details(XONLINE_FRIEND const *friend_,
	s_friend_presence_status *presence)
{
	s_friend_text message, format;
	unsigned row = 0;
	dword flags = online_friend_get_flags(friend_);
	bool in_active_session = network_session_interface_has_user(&friend_->xuid);
	bool in_active_party;
	long party_player_index;
	if (network_session_manager_has_active_party() && session_party_has_xuid(&friend_->xuid))
	{
		in_active_party = true;
		party_player_index = session_party_find_xuid(&friend_->xuid);
	}
	else
	{
		in_active_party = false;
		party_player_index = NONE;
	}
	bool is_on_leader_machine = party_player_index != NONE && in_active_party &&
		session_leader_has_player(party_player_index);
	bool has_game_invite = (bool)((flags >> _friend_flag_received_game_invite_bit) & 1);
	dword now = g_window_manager_time_ms;
	c_label_widget_base *labels[k_detail_row_count];
	for (unsigned i = 0; i < k_detail_row_count; i++)
	{
		labels[i] = (c_label_widget_base *)find_text(i + k_first_detail_label);
		if (!labels[i])
			goto done;
	}
	// A running lookup or probe delays the next lookup.
	if (task_index == NONE && qos_handle == NONE &&
		g_window_manager_time_ms - session_refresh_time > k_session_refresh_milliseconds && has_session_id == true)
		task_index = online_match_session_find(&friend_->sessionID);
	// Party membership takes precedence over a shared session.
	if (is_on_leader_machine)
	{
		labels[0]->is_visible = true;
		labels[0]->widget_text_set_from_screen(_player_text_same_leader_machine);
	}
	else if (in_active_party)
	{
		labels[0]->is_visible = true;
		labels[0]->widget_text_set_from_screen(_player_text_in_your_party);
	}
	else if (in_active_session)
	{
		labels[0]->is_visible = true;
		labels[0]->widget_text_set_from_screen(_player_text_in_your_session);
	}
	else
	{
		byte *screen_base = (byte *)this;
		// Fall back to the friend record and presence.
		if (!has_session_details || !friend_game_details.state)
			update_friend_status(friend_, presence);
		else
		{
			short state = friend_game_details.state;
			bool campaign = friend_game_details.campaign_id != NONE && friend_game_details.map_id != NONE;
			/* The names of the engine types. Types 5 and 6 have names here but no game uses them, and the first and the
			   last type have the name for a game that is not known. */
			long game_names[k_match_engine_table_size] =
			{
				_text_unknown_game_type,
				_match_engine_label_ctf_short,
				_match_engine_label_slayer,
				_match_engine_label_oddball,
				_match_engine_label_king_short,
				_text_unused_game_type_5,
				_text_unused_game_type_6,
				_match_engine_label_juggernaut,
				_match_engine_label_territories,
				_match_engine_label_assault,
				_text_unknown_game_type
			};
			/* Advance the first name after more than a second. Start over if all names fit. */
			short count = friend_game_details.player_count;
			if (count > 0 && now - last_scroll_time > k_player_scroll_milliseconds)
			{
				last_scroll_time = now;
				first_player_index = (first_player_index + 1) % count;
			}

			/* Matchmaking and matches count occupied slots. Other slot counts show openings
			   for public games and private games with an invitation from the friend. */
			if (state == _session_manager_state_pre_game)
			{
				short total;
				short privacy = friend_game_details.privacy;
				if (privacy == _network_session_privacy_public ||
					(privacy == _network_session_privacy_private && has_game_invite))
				{
					total = DETAIL_AT(short, public_open) + DETAIL_AT(short, private_open);
					format.load((c_widget *)this, _player_text_pre_game_open_slots);
				}
				else
				{
					total = DETAIL_AT(short, public_used) + DETAIL_AT(short, private_used);
					format.load((c_widget *)this, _player_text_pre_game_used_slots);
				}
				unicode_string_format(message.text, format.text, (long)total);
				show_friend_detail(labels, row, message.text);
			}
			else if (state == _session_manager_state_start_game || state == _session_manager_state_in_game)
			{
				// The slot count disappears during campaign play.
				if (campaign)
					message.load((c_widget *)this, _player_text_in_campaign);
				else
				{
					short total;
					short privacy = friend_game_details.privacy;
					if (privacy == _network_session_privacy_public ||
						(privacy == _network_session_privacy_private && has_game_invite))
					{
						total = DETAIL_AT(short, public_open) + DETAIL_AT(short, private_open);
						format.load((c_widget *)this, _player_text_in_game_open_slots);
					}
					else
					{
						total = DETAIL_AT(short, public_used) + DETAIL_AT(short, private_used);
						format.load((c_widget *)this, _player_text_in_game_used_slots);
					}
					unicode_string_format(message.text, format.text, (long)total);
				}
				show_friend_detail(labels, row, message.text);
			}
			else if (state == _session_manager_state_post_game || state == _session_manager_state_post_match)
			{
				// After a match, an invitation reveals openings in a private game.
				short total;
				short privacy = friend_game_details.privacy;
				if (privacy == _network_session_privacy_public ||
					(privacy == _network_session_privacy_private && has_game_invite))
				{
					total = DETAIL_AT(short, public_open) + DETAIL_AT(short, private_open);
					format.load((c_widget *)this, _player_text_post_game_open_slots);
				}
				else
				{
					total = DETAIL_AT(short, public_used) + DETAIL_AT(short, private_used);
					format.load((c_widget *)this, _player_text_post_game_used_slots);
				}
				unicode_string_format(message.text, format.text, (long)total);
				show_friend_detail(labels, row, message.text);
			}
			else if (state == _session_manager_state_joining)
			{
				message.load((c_widget *)this, _player_text_joining);
				show_friend_detail(labels, row, message.text);
			}
			else if (state == _session_manager_state_matchmaking)
			{
				short total = DETAIL_AT(short, public_used) + DETAIL_AT(short, private_used);
				format.load((c_widget *)this, _player_text_matchmaking_used_slots);
				unicode_string_format(message.text, format.text, (long)total);
				show_friend_detail(labels, row, message.text);
			}
			else if (state == _session_manager_state_start_match || state == _session_manager_state_in_match)
			{
				short total = DETAIL_AT(short, public_used) + DETAIL_AT(short, private_used);
				format.load((c_widget *)this, _player_text_in_match_used_slots);
				unicode_string_format(message.text, format.text, (long)total);
				show_friend_detail(labels, row, message.text);
			}

			/* Show the party's purpose outside active games and matches. */
			state = friend_game_details.state;
			if (state != _session_manager_state_in_match && state != _session_manager_state_in_game &&
				friend_game_details.party_purpose)
			{
				if (campaign)
					message.load((c_widget *)this, _player_text_campaign);
				else if (friend_game_details.party_purpose == _party_purpose_own_game)
					message.load((c_widget *)this, _player_text_custom_game);
				else if (friend_game_details.party_purpose == k_unused_party_purpose)
					message.load((c_widget *)this, _player_text_unused_party_purpose);
				else
					message.load((c_widget *)this, _player_text_other_party_purpose);
				show_friend_detail(labels, row, message.text);
			}

			/* The level. */
			if (friend_game_details.state == _session_manager_state_in_match ||
				friend_game_details.state == _session_manager_state_in_game ||
				friend_game_details.party_purpose == _party_purpose_own_game)
			{
				if (friend_game_details.campaign_id != NONE && friend_game_details.map_id != NONE)
				{
					s_campaign_level_entry *entry = level_find_campaign_definition(friend_game_details.map_id);
					if (entry)
					{
						format.load((c_widget *)this, _player_text_level);
						unicode_string_format(message.text, format.text, level_get_campaign_name(entry));
						show_friend_detail(labels, row, message.text);
					}
				}
				else if (friend_game_details.map_id != NONE)
				{
					s_multiplayer_level_entry *entry = level_find_multiplayer_map(friend_game_details.map_id);
					if (entry)
					{
						format.load((c_widget *)this, _player_text_level);
						unicode_string_format(message.text, format.text, level_get_multiplayer_name(entry));
						show_friend_detail(labels, row, message.text);
					}
				}
			}

			/* The kind of multiplayer game, with or without teams. */
			if (friend_game_details.engine_type)
			{
				s_friend_text game, teams;
				format.load((c_widget *)this, _player_text_teams_and_game);
				game.load((c_widget *)this, game_names[friend_game_details.engine_type]);
				if (friend_game_details.teams_byte)
					teams.load((c_widget *)this, _player_text_teams);
				else
					teams.load((c_widget *)this, _player_text_no_teams);
				unicode_string_format(message.text, format.text, teams.text, game.text);
				show_friend_detail(labels, row, message.text);
			}

			/* The clock and the scores of a multiplayer game. */
			if (!campaign && (friend_game_details.state == _session_manager_state_in_game ||
				friend_game_details.state == _session_manager_state_in_match))
			{
				long clock = friend_game_details.clock_kind;
				if (clock == _session_clock_time_left)
				{
					long minutes = friend_game_details.clock_seconds / k_seconds_per_minute;
					long seconds = friend_game_details.clock_seconds % k_seconds_per_minute;
					format.load((c_widget *)this, _player_text_time_left);
					unicode_string_format(message.text, format.text, minutes, seconds);
					show_friend_detail(labels, row, message.text);
				}
				else if (clock == _session_clock_time_played)
				{
					long minutes = friend_game_details.clock_seconds / k_seconds_per_minute;
					long seconds = friend_game_details.clock_seconds % k_seconds_per_minute;
					format.load((c_widget *)this, _player_text_time_played);
					unicode_string_format(message.text, format.text, minutes, seconds);
					show_friend_detail(labels, row, message.text);
				}
				/* The original compares only the first player's ID on every pass. Only that player
				   gets a score comparison. The opposing player or team score starts at zero and
				   increases only for a higher score. */
				long selected = NONE;
				for (long i = 0; i < friend_game_details.player_count; i++)
				{
					if (xuid_equal((XUID const *)friend_game_details.player_id_list, &friend_->xuid, true))
					{
						selected = i;
						break;
					}
				}
				if (selected != NONE)
				{
					if (!friend_game_details.teams_byte)
					{
						long best = 0;
						long const *player_score = &DETAIL_AT(long, player_scores);
						for (long i = 0; i < friend_game_details.player_count; i++, player_score++)
						{
							if (i != selected && *player_score > best)
								best = *player_score;
						}
						format.load((c_widget *)this, _player_text_player_scores);
						unicode_string_format(message.text, format.text, DETAIL_ELEMENT(long, player_scores, selected),
							best);
					}
					else
					{
						// Inactive teams in the mask score -1 and cannot beat zero.
						long team = friend_game_details.player_teams[selected];
						long best = 0;
						long const *team_score = &DETAIL_AT(long, team_scores);
						for (long i = 0; i < k_session_description_maximum_teams; i++, team_score++)
						{
							if ((friend_game_details.team_mask & (1 << i)) && i != team && *team_score > best)
								best = *team_score;
						}
						format.load((c_widget *)this, _player_text_team_scores);
						unicode_string_format(message.text, format.text, DETAIL_ELEMENT(long, team_scores, team), best);
					}
					show_friend_detail(labels, row, message.text);
				}
			}

			/* The names of the players, in the rows that are left. */
			if (k_detail_row_count - row >= (unsigned)friend_game_details.player_count)
				first_player_index = 0;
			for (long i = 0; row < k_detail_row_count && i < friend_game_details.player_count; i++)
			{
				long index = (first_player_index + i) % friend_game_details.player_count;
				format.load((c_widget *)this, _player_text_player_name);
				unicode_string_format(message.text, format.text, index + 1,
					&DETAIL_ELEMENT(wchar_t, player_names, index));
				show_friend_detail(labels, row, message.text);
			}
		}
	}
done:
	return;
}
