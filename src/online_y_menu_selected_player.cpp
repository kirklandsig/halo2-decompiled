// @flags /O1 /Oi /Gr
/* The online Y menu shows actions for the selected player. For online friends and clan members it can
   also show their current game, the players in it and the score. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "window_channels.h"
#include "online_y_menu_selected_player.h"

void player_slot_get_online_user(long player, dword *out);
void window_manager_set_menu_user(s_window_manager_e94 *value);
bool window_manager_channel_window_in_use(long channel, long index);
void friends_lists_create(long controller_index);
void window_manager_get_target_player(s_window_manager_target_player *settings);
void online_task_close(long task_index);
void qos_release(long handle);
void friends_list_reset(bool dispose);
bool online_messages_find_from(const XUID *sender, DWORD controller_index, long kind);

/* The window manager's selected player, a player (type 1) or a friend (type 2);
   window_manager_get_target_player copies it out. */
#pragma pack(push, 4)
struct s_name_request
{
	long type;
	union
	{
		XUID user_xuid;
		XONLINE_FRIEND selected_friend;
	};
	byte unknown5c[0x78 - 0x5c];
};
#pragma pack(pop)

/* Gets the id of the selected player, or NULL when none is selected. */
static inline XUID *selection_get_xuid(s_name_request *selection)
{
	XUID *result = NULL;

	switch (selection->type)
	{
	case 1:
		result = &selection->user_xuid;
		break;
	case 2:
		result = &selection->selected_friend.xuid;
		break;
	}
	return result;
}

void __stdcall window_manager_set_target_player(s_name_request *request, long mode);

/* friends_lists_get_user combines the friend flags from online_friend_state_get_flags with clan
   invitation flags in bits 10 and 11. */
struct s_friend_user_flags
{
	dword online : 1;
	dword bits1 : 3;
	dword has_incoming_friend_request : 1;
	dword has_outgoing_friend_request : 1;
	dword bits6 : 4;
	dword has_incoming_clan_invite : 1;
	dword has_outgoing_clan_invite : 1;
	dword bits12 : 20;
};

void friends_lists_get_user(XUID const *xuid, bool *on_friends_list, bool *is_player, dword *flags, DWORD *title_id, bool *in_session, XONLINE_FRIEND *friend_record);

struct s_friend_session_status;

/* friend_game_details holds the decoded session description (s_session_description). The mode records
   where the player was selected. Mode 0 is the default, 1 is friends, 2 is clan members, 3 is recent
   players and 4 is postgame statistics. */
class c_y_menu_player_selected_screen : public c_screen_with_menu
{
public:
	c_y_menu_player_selected_screen(long a, long b, word user_flags);
	virtual ~c_y_menu_player_selected_screen();
	virtual void v3();

	virtual screen_load_proc get_load_proc();

	void update_selection();
	void update_join_text();
	void update_friend_status(XONLINE_FRIEND const *friend_, s_friend_session_status *session);
	void update_friend_details(XONLINE_FRIEND const *friend_, s_friend_session_status *session);

	c_y_menu_player_selected_list list;
	long task_index;
	long qos_handle;
	byte friend_game_details[0x10d8 - 0x9c4];
	long first_player_index;
	long last_scroll_time;
	long session_refresh_time;
	bool has_session_details;
	bool can_show_presence;
	bool is_confirmed_contact;
	bool in_session;
	long mode;
};

c_ui_screen *__stdcall y_menu_load_default_actions(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_select_friend(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_select_clan_member(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_select_recent_player(s_screen_parameters *parameters);
c_ui_screen *__stdcall y_menu_select_postgame_player(s_screen_parameters *parameters);

/* The screen creates the friends and clan members lists itself, and disposes of them in its destructor,
   unless the window of channel 4 is in use. */
// @retail 0x2b6106
c_y_menu_player_selected_screen::c_y_menu_player_selected_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0x1f, a, b, user_flags, &list),
	list(user_flags),
	task_index(NONE),
	qos_handle(NONE),
	first_player_index(0),
	last_scroll_time(0),
	session_refresh_time(0),
	has_session_details(false),
	can_show_presence(false),
	is_confirmed_contact(false),
	in_session(false),
	mode(0)
{
	s_window_manager_e94 value;

	player_slot_get_online_user(get_controller_index(), value.data);
	window_manager_set_menu_user(&value);
	if (!window_manager_channel_window_in_use(4, 4))
	{
		friends_lists_create(get_controller_index());
	}
	update_selection();
}

// @retail 0x2b61b2 deleting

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
	if (!window_manager_channel_window_in_use(4, 4))
	{
		friends_list_reset(true);
	}
}

/* Either a friendship with no pending request or clan membership with no pending invitation confirms
   the contact. The screen can show the player's activity only if that contact is also online. */
// @retail 0x2b6208
void c_y_menu_player_selected_screen::update_selection()
{
	s_name_request selection;
	XONLINE_FRIEND friend_record;
	s_friend_user_flags flags;
	DWORD title_id;
	bool on_friends_list;
	bool is_player;
	XUID *xuid;

	can_show_presence = false;
	is_confirmed_contact = false;
	window_manager_get_target_player((s_window_manager_target_player *)&selection);
	xuid = selection_get_xuid(&selection);
	if (xuid && xuid->qwUserID != 0)
	{
		friends_lists_get_user(xuid, &on_friends_list, &is_player, (dword *)&flags, &title_id, &in_session, &friend_record);
		if (!in_session)
		{
			has_session_details = false;
		}
		if (on_friends_list || is_player)
		{
			bool bit10 = TEST_FIELD_BIT(flags.has_incoming_clan_invite);
			bool bit11 = TEST_FIELD_BIT(flags.has_outgoing_clan_invite);

			bool joinable = on_friends_list && !TEST_FIELD_BIT(flags.has_outgoing_friend_request) && !TEST_FIELD_BIT(flags.has_incoming_friend_request) ||
				is_player && !bit11 && !bit10;

			is_confirmed_contact = joinable;
			can_show_presence = joinable && TEST_FIELD_BIT(flags.online);
			selection.selected_friend = friend_record;
			selection.type = 2;
		}
		window_manager_set_target_player(&selection, 2);
	}
}

// @retail 0x2b7234
screen_load_proc c_y_menu_player_selected_screen::get_load_proc()
{
	screen_load_proc result = y_menu_load_default_actions;

	switch (mode)
	{
	case 1:
		result = y_menu_select_friend;
		break;
	case 2:
		result = y_menu_select_clan_member;
		break;
	case 3:
		result = y_menu_select_recent_player;
		break;
	case 4:
		result = y_menu_select_postgame_player;
		break;
	}
	return result;
}

/* Gets the first controller of a set of user flags. The result is not set when no flag is. */
static __forceinline long user_flags_get_controller(word user_flags)
{
	long controller_index;

	if (user_flags & 1)
	{
		controller_index = 0;
	}
	else if (user_flags & 2)
	{
		controller_index = 1;
	}
	else if (user_flags & 4)
	{
		controller_index = 2;
	}
	else if (user_flags & 8)
	{
		controller_index = 3;
	}
	return controller_index;
}

// @retail 0x2b71a6
c_ui_screen *y_menu_player_load_mode(s_screen_parameters *parameters, long mode)
{
	c_y_menu_player_selected_screen *screen = new c_y_menu_player_selected_screen(parameters->a, parameters->b, parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
		screen->mode = mode;
		screen->list.mode = mode;
	}
	return screen;
}

/* Creates the screen in a mode, unless the selected player has sent the user a message of the mode's kind:
   then the screen that shows the message opens instead. */
// @retail 0x2b70a3
c_ui_screen *y_menu_load_with_messages(s_screen_parameters *parameters, long mode)
{
	long controller_index = user_flags_get_controller(parameters->user_flags);
	s_name_request selection;
	c_y_menu_player_selected_screen *screen;

	XUID *xuid;

	window_manager_get_target_player((s_window_manager_target_player *)&selection);
	xuid = selection_get_xuid(&selection);
	if (xuid && xuid->qwUserID != 0 && online_messages_find_from(xuid, controller_index, mode))
	{
		screen = (c_y_menu_player_selected_screen *)xbox_live_message_display_screen_open((short)parameters->user_flags, mode);
	}
	else
	{
		screen = new c_y_menu_player_selected_screen(parameters->a, parameters->b, parameters->user_flags);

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
	return y_menu_player_load_mode(parameters, 0);
}

// Opens the player action screen directly in friends list mode.
// @retail 0x2b7162
c_ui_screen *__stdcall y_menu_load_friend_actions(s_screen_parameters *parameters)
{
	return y_menu_player_load_mode(parameters, 1);
}

// Opens the player action screen directly in clan member mode.
// @retail 0x2b7173
c_ui_screen *__stdcall y_menu_load_clan_actions(s_screen_parameters *parameters)
{
	return y_menu_player_load_mode(parameters, 2);
}

// Opens the player action screen directly in recent players mode.
// @retail 0x2b7184
c_ui_screen *__stdcall y_menu_load_recent_actions(s_screen_parameters *parameters)
{
	return y_menu_player_load_mode(parameters, 3);
}

// Opens the player action screen directly in postgame statistics mode.
// @retail 0x2b7195
c_ui_screen *__stdcall y_menu_load_postgame_actions(s_screen_parameters *parameters)
{
	return y_menu_player_load_mode(parameters, 4);
}

// Checks for a message from the chosen friend before opening the friend action screen.
// @retail 0x2b71f0
c_ui_screen *__stdcall y_menu_select_friend(s_screen_parameters *parameters)
{
	return y_menu_load_with_messages(parameters, 1);
}

// Checks for a message from the chosen clan member before opening the member action screen.
// @retail 0x2b7201
c_ui_screen *__stdcall y_menu_select_clan_member(s_screen_parameters *parameters)
{
	return y_menu_load_with_messages(parameters, 2);
}

// Checks for a message from the chosen recent player before opening the player action screen.
// @retail 0x2b7212
c_ui_screen *__stdcall y_menu_select_recent_player(s_screen_parameters *parameters)
{
	return y_menu_load_with_messages(parameters, 3);
}

// Checks for a message from the player chosen in postgame statistics before opening player actions.
// @retail 0x2b7223
c_ui_screen *__stdcall y_menu_select_postgame_player(s_screen_parameters *parameters)
{
	return y_menu_load_with_messages(parameters, 4);
}

/* When presence is unavailable, show the offline label for confirmed contacts and a separate
   message for everyone else. */
// @retail 0x2b6e21
void c_y_menu_player_selected_screen::update_join_text()
{
	c_label_widget_base *text = (c_label_widget_base *)find_child(6, 2, false);

	if (text)
	{
		text->is_visible = true;
		if (is_confirmed_contact)
		{
			text->widget_text_set_from_screen(0x700024e);
		}
		else
		{
			text->widget_text_set_from_screen(0x12000280);
		}
	}
}

/* These fields match the time fields in s_friend_session_status. Despite their names, both hold
   minutes. At most one is nonzero. */
struct s_time_left
{
	byte unknown00[0xc];
	short game_seconds;
	short session_seconds;
};

word *unicode_string_format(word *buffer, const word *format, ...);

/* Formats a positive duration as hours and minutes. The local minutes holds hours and seconds holds
   the remaining minutes. Returns false if neither duration is positive. */
// @retail 0x2b6db1
bool y_menu_format_time_left(s_time_left *time, c_widget *screen, word *result_string)
{
	bool result = false;
	struct s_string_buffer
	{
		word text[0x100];
		void load(c_widget *screen, long handle) { screen->screen_get_string(handle, text); }
	} format;
	long minutes;
	long seconds;

	format.text[0] = 0;
	if (time->game_seconds > 0)
	{
		seconds = time->game_seconds % 60;
		minutes = time->game_seconds / 60;
		format.load(screen, 0x13000264);
		unicode_string_format(result_string, format.text, minutes, seconds);
		result = true;
	}
	else if (time->session_seconds > 0)
	{
		seconds = time->session_seconds % 60;
		minutes = time->session_seconds / 60;
		format.load(screen, 0x15000265);
		unicode_string_format(result_string, format.text, minutes, seconds);
		result = true;
	}
	return result;
}

dword online_friend_get_flags(XONLINE_FRIEND const *friend_);
void online_friend_get_title_name(XONLINE_FRIEND const *friend_, wchar_t *name, short name_length);
dword unicode_string_length_bounded(word const *text);

// Shows the game title reported for a friend or a fallback status when no title is available.
// @retail 0x2b635f
void y_menu_show_friend_title(XONLINE_FRIEND const *friend_, c_widget *screen)
{
    word message[256], format[256], title[256];
    message[0] = 0;
    format[0] = 0;
    title[0] = 0;
    dword flags = online_friend_get_flags(friend_);
    c_ui_widget *text = ((c_ui_widget *)screen)->find_child(6, 2, false);
    online_friend_get_title_name(friend_, (wchar_t *)title, 256);
    if ((long)unicode_string_length_bounded(title) > 0)
    {
        if ((bool)((flags >> 2) & 1))
        {
            screen->screen_get_string(0x1500025d, format);
            unicode_string_format(message, format, title);
        }
        else
        {
            screen->screen_get_string(0x1400025c, format);
            unicode_string_format(message, format, title);
        }
    }
    else
        screen->screen_get_string(0x0e00024f, message);
    if (text)
    {
        text->is_visible = true;
        text->widget_get_text_buffer()->set_text(message);
    }
}

word *unicode_string_append(word *destination, word const *source, long maximum_count);

/* online_friend_get_presence_status fills this layout. The type identifies the activity, including
   1 for menus and 5 for campaign. The state holds the lobby privacy setting plus one, or zero when
   unavailable. Both time fields use minutes. */
struct s_friend_session_status
{
    long type;
    long state;
    long activity;
    short game_seconds;
    short session_seconds;
};

#include "network_qos.h"
struct s_match_result_data
{
    XNKEY key;
    XNKID id;
    XNADDR address;
    DWORD public_filled, public_open, private_filled, private_open;
    long properties[7];
};
struct s_qos_target { XNKID kid; XNKEY key; XNADDR xna; };
struct s_presence_name_cache;
extern s_presence_name_cache g_online_presence_name_cache; /* online_presence_cache.h */
#if !GAME_BUILD // a field of the window manager in the whole game (globals.h)
extern dword g_window_manager_time_ms;
#endif
bool __stdcall presence_name_cache_find_team(void *, long, unsigned __int64 *, void *, unsigned __int64 *);
void friends_lists_update();
struct s_window_manager_text;
const char *window_manager_get_target_gamertag(s_window_manager_text *);
void ascii_string_to_unicode(const char *, word *, long);
long online_task_poll(long);
bool online_match_get_found_session(long, s_match_result_data *);
long qos_lookup(long, long, long, s_qos_target *);
bool qos_is_complete(long);
bool session_description_decode_buffer(long, byte const *, void *);
struct s_friend_presence_status;
bool online_friend_get_presence_status(XONLINE_FRIEND const *, s_friend_presence_status *);
bool online_title_is_this_title(DWORD);

/* Shows the player's name, with the clan's name when it is known, and the detail rows. The details come in
   two steps: the task finds the friend's session, then a probe of its host (qos_handle) brings the
   session's description. */
// @retail 0x2b6e55
void c_y_menu_player_selected_screen::v3()
{
	c_y_menu_player_selected_screen *screen = this;
	word formatted[256];
	s_global_string_buffer format;
	word name[16], group_name[16];
	formatted[0] = 0;
	format.text[0] = 0;
	if (!window_manager_channel_window_in_use(4, 4)) friends_lists_update();
	screen->update_selection();
	s_name_request selection;
	window_manager_get_target_player((s_window_manager_target_player *)&selection);
	XUID *user = selection_get_xuid(&selection);
	ascii_string_to_unicode(window_manager_get_target_gamertag((s_window_manager_text *)&selection), name, 16);
	XUID group;
	if (presence_name_cache_find_team(&g_online_presence_name_cache, 0, (unsigned __int64 *)user, group_name, &group.qwUserID) && group.qwUserID)
	{
		format.load(0x220006bd);
		unicode_string_format(formatted, format.text, name, group_name);
		((c_ui_widget *)((byte *)screen + 0x80))->widget_get_text_buffer()->set_text(formatted);
	}
	else
		((c_ui_widget *)((byte *)screen + 0x80))->widget_get_text_buffer()->set_text(name);
	if (screen->task_index != NONE)
	{
		switch (online_task_poll(screen->task_index))
		{
		case 0:
			break;
		case 1:
			break;
		case 2:
		{
			/* The search is done: probe the host of the session it found. */
			s_match_result_data result;
			if (online_match_get_found_session(screen->task_index, &result))
			{
				s_qos_target target;
				target.kid = result.id;
				target.key = result.key;
				target.xna = result.address;
				screen->qos_handle = qos_lookup(1, 1, 0x10000, &target);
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
		s_qos_result information;
		if (qos_target_result(screen->qos_handle, 0, &information) &&
			session_description_decode_buffer(information.data_size, information.data, screen->friend_game_details))
		{
			screen->has_session_details = true;
			screen->session_refresh_time = g_window_manager_time_ms;
		}
		qos_release(screen->qos_handle);
		screen->qos_handle = NONE;
	}
	for (long i = 0; i < 8; ++i)
	{
		c_ui_widget *widget = screen->find_text(i + 2);
		if (widget) widget->is_visible = false;
	}
	if (screen->can_show_presence)
	{
		s_name_request friend_selection;
		window_manager_get_target_player((s_window_manager_target_player *)&friend_selection);
		s_friend_session_status session;
		bool present = online_friend_get_presence_status(&friend_selection.selected_friend, (s_friend_presence_status *)&session);
		if (online_title_is_this_title(friend_selection.selected_friend.dwTitleID))
			screen->update_friend_details(&friend_selection.selected_friend, &session);
		else if (present)
			screen->update_friend_status(&friend_selection.selected_friend, &session);
		else y_menu_show_friend_title(&friend_selection.selected_friend, (c_widget *)screen);
	}
	else screen->update_join_text();
	screen->c_ui_widget::v3();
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

    word text[0x100];
};

/* Fills the detail rows from the friend's presence alone: the title of the game, what the friend does in it
   with a note on whether the friend can be joined, and for how long. */
// @retail 0x2b642e
void c_y_menu_player_selected_screen::update_friend_status(XONLINE_FRIEND const *friend_, s_friend_session_status *session)
{
    c_ui_widget *status = find_text(3);
    c_ui_widget *time = find_text(4);
    s_friend_text message, suffix;
    bool joinable = (bool)((online_friend_get_flags(friend_) >> 3) & 1);
    y_menu_show_friend_title(friend_, (c_widget *)this);
    if (session->type == 1)
    {
        if (session->state)
        {
            message.load((c_widget *)this, 0x11000253);
            switch (session->state)
            {
            case 2:
                suffix.load((c_widget *)this, 0x12000255);
                unicode_string_append(message.text, suffix.text, 256);
                message.text[255] = 0;
                break;
            case 3:
                suffix.load((c_widget *)this, 0xd000254);
                unicode_string_append(message.text, suffix.text, 256);
                message.text[255] = 0;
                break;
            default:
                if (joinable)
                {
                    suffix.load((c_widget *)this, 0xf000256);
                    unicode_string_append(message.text, suffix.text, 256);
                    message.text[255] = 0;
                }
                else
                {
                    suffix.load((c_widget *)this, 0x13000257);
                    unicode_string_append(message.text, suffix.text, 256);
                    message.text[255] = 0;
                }
                break;
            }
        }
        else
        {
            message.load((c_widget *)this, 0xe000258);
            suffix.load((c_widget *)this, 0x13000257);
            unicode_string_append(message.text, suffix.text, 256);
            message.text[255] = 0;
        }
    }
    else if (session->type == 5)
    {
        message.load((c_widget *)this, 0x17000259);
        suffix.load((c_widget *)this, 0x13000257);
        unicode_string_append(message.text, suffix.text, 256);
        message.text[255] = 0;
    }
    else if (session->activity == 1)
    {
        message.load((c_widget *)this, 0x1900025a);
        switch (session->state)
        {
        case 2:
            suffix.load((c_widget *)this, 0x12000255);
            unicode_string_append(message.text, suffix.text, 256);
            message.text[255] = 0;
            break;
        case 3:
            suffix.load((c_widget *)this, 0xd000254);
            unicode_string_append(message.text, suffix.text, 256);
            message.text[255] = 0;
            break;
        default:
            if (joinable)
            {
                suffix.load((c_widget *)this, 0xf000256);
                unicode_string_append(message.text, suffix.text, 256);
                message.text[255] = 0;
            }
            else
            {
                suffix.load((c_widget *)this, 0x13000257);
                unicode_string_append(message.text, suffix.text, 256);
                message.text[255] = 0;
            }
            break;
        }
    }
    else if (session->activity == 2 || session->activity == 3)
    {
        message.load((c_widget *)this, 0x1500025b);
        suffix.load((c_widget *)this, 0x13000257);
        unicode_string_append(message.text, suffix.text, 256);
        message.text[255] = 0;
    }
    else
    {
        message.load((c_widget *)this, 0xe00024f);
    }
    if (status)
    {
        status->is_visible = true;
        status->widget_get_text_buffer()->set_text(message.text);
    }
    if (time && y_menu_format_time_left((s_time_left *)session, (c_widget *)this, message.text))
    {
        time->is_visible = true;
        time->widget_get_text_buffer()->set_text(message.text);
    }
}

#if !GAME_BUILD // a field of the window manager in the whole game (globals.h)
extern dword g_window_manager_time_ms;
#endif
bool network_session_interface_has_user(XUID const *xuid);
bool network_session_manager_session_unready();
bool session_party_has_xuid(XUID const *xuid);
long session_party_find_xuid(XUID const *xuid);
bool session_leader_has_player(long player_index);
long online_match_session_find(XNKID const *session_id);
bool xuid_equal(XUID const *a, XUID const *b, bool compare_guest_number);
struct s_entry_b;
struct s_entry_c;
struct s_localized_name;
struct s_localized_short_name;
s_entry_b *level_find_campaign_definition(long key);
s_entry_c *level_find_multiplayer_map(long key);
wchar_t *localized_name_get(s_localized_name *definition);
wchar_t *localized_short_name_get(s_localized_short_name *definition);

PRIVATE __forceinline void show_friend_detail(c_label_widget_base **widgets, unsigned &row, word *text)
{
    widgets[row]->is_visible = true;
    widgets[row++]->widget_get_text_buffer()->set_text(text);
}

/* Shows a single status for a player in the user's party or session. For others, fills up to eight
   rows from the session description or falls back to presence when the description or state is missing.
   A lookup can start when the friend has a session and the last refresh is over a minute old. */
// @retail 0x2b65b8
void c_y_menu_player_selected_screen::update_friend_details(XONLINE_FRIEND const *friend_, s_friend_session_status *session)
{
    s_friend_text message, format;
    unsigned row = 0;
    dword flags = online_friend_get_flags(friend_);
    bool local = network_session_interface_has_user(&friend_->xuid);
    bool active;
    long player;
    if (network_session_manager_session_unready() && session_party_has_xuid(&friend_->xuid))
    {
        active = true;
        player = session_party_find_xuid(&friend_->xuid);
    }
    else
    {
        active = false;
        player = NONE;
    }
    bool joinable = player != NONE && active && session_leader_has_player(player);
    bool flag7 = (bool)((flags >> 7) & 1);
    dword now = g_window_manager_time_ms;
    c_label_widget_base *text[8];
    for (unsigned i = 0; i < 8; i++)
    {
        text[i] = (c_label_widget_base *)find_text(i + 2);
        if (!text[i]) goto done;
    }
    if (task_index == NONE && qos_handle == NONE && g_window_manager_time_ms - session_refresh_time > 60000 && in_session == true)
        task_index = online_match_session_find((XNKID const *)((byte const *)friend_ + 0x28));
    /* Here joinable means the player is on the party leader's machine. */
    if (joinable)
    {
        text[0]->is_visible = true;
        text[0]->widget_text_set_from_screen(0x18000250);
    }
    else if (active)
    {
        text[0]->is_visible = true;
        text[0]->widget_text_set_from_screen(0x14000251);
    }
    else if (local)
    {
        text[0]->is_visible = true;
        text[0]->widget_text_set_from_screen(0x13000252);
    }
    else
    {
        /* The numbers are offsets in the screen; the session description starts at 0x9c4
           (friend_game_details). In its fields: 0x9d8 mode; 0xa58 and 0xa5a public_open and private_open;
           0xa5c and 0xa5e public_used and private_used; 0xa60 variant; 0xa62 state; 0xa64 game_type; 0xa68
           map; 0xa70 map_variant; 0xa74 teams; 0xa78 scoring_kind; 0xa7c score_limit; 0xa80 player_count;
           0xa82 player_id_list; 0xb42 player_names; 0xf44 player_scores; 0xf84 player_teams; 0x10a4
           team_mask; 0x10a8 team_scores. */
        byte *details = (byte *)this;
        if (!has_session_details || !*(short *)(details + 0xa62))
            update_friend_status(friend_, session);
        else
        {
            short state = *(short *)(details + 0xa62);
            bool campaign = *(long *)(details + 0xa68) != NONE && *(long *)(details + 0xa70) != NONE;
            long game_names[11] = {0x7000180, 0x3000439, 0x600010f, 0x7000110, 0x4000237,
                0x4000112, 0xa000114, 0xa000113, 0xb000115, 0x700010e, 0x7000180};
            /* When the players do not fit into the rows left over, their names move on by one each second. */
            short count = *(short *)(details + 0xa80);
            if (count > 0 && now - last_scroll_time > 1000)
            {
                last_scroll_time = now;
                first_player_index = (first_player_index + 1) % count;
            }
            /* States 1 through 4 and 9 show open slots for public sessions or private sessions with
               an invitation from the friend (flag7). Otherwise they count occupied slots. Campaign
               states 2 and 3 show a label instead of a count. */
            if (state == 1)
            {
                short total;
                short kind = *(short *)(details + 0x9d8);
                if (kind == 0 || (kind == 1 && flag7))
                {
                    total = *(short *)(details + 0xa58) + *(short *)(details + 0xa5a);
                    format.load((c_widget *)this, 0x1500026b);
                }
                else
                {
                    total = *(short *)(details + 0xa5c) + *(short *)(details + 0xa5e);
                    format.load((c_widget *)this, 0x1700026c);
                }
                unicode_string_format(message.text, format.text, (long)total);
                show_friend_detail(text, row, message.text);
            }
            else if (state == 2 || state == 3)
            {
                if (campaign)
                    message.load((c_widget *)this, 0x17000259);
                else
                {
                    short total;
                    short kind = *(short *)(details + 0x9d8);
                    if (kind == 0 || (kind == 1 && flag7))
                    {
                        total = *(short *)(details + 0xa58) + *(short *)(details + 0xa5a);
                        format.load((c_widget *)this, 0x1500026f);
                    }
                    else
                    {
                        total = *(short *)(details + 0xa5c) + *(short *)(details + 0xa5e);
                        format.load((c_widget *)this, 0x17000270);
                    }
                    unicode_string_format(message.text, format.text, (long)total);
                }
                show_friend_detail(text, row, message.text);
            }
            else if (state == 4 || state == 9)
            {
                short total;
                short kind = *(short *)(details + 0x9d8);
                if (kind == 0 || (kind == 1 && flag7))
                {
                    total = *(short *)(details + 0xa58) + *(short *)(details + 0xa5a);
                    format.load((c_widget *)this, 0x1600026d);
                }
                else
                {
                    total = *(short *)(details + 0xa5c) + *(short *)(details + 0xa5e);
                    format.load((c_widget *)this, 0x1800026e);
                }
                unicode_string_format(message.text, format.text, (long)total);
                show_friend_detail(text, row, message.text);
            }
            else if (state == 5)
            {
                message.load((c_widget *)this, 0xe000271);
                show_friend_detail(text, row, message.text);
            }
            else if (state == 6)
            {
                short total = *(short *)(details + 0xa5c) + *(short *)(details + 0xa5e);
                format.load((c_widget *)this, 0x1300043d);
                unicode_string_format(message.text, format.text, (long)total);
                show_friend_detail(text, row, message.text);
            }
            else if (state == 7 || state == 8)
            {
                short total = *(short *)(details + 0xa5c) + *(short *)(details + 0xa5e);
                format.load((c_widget *)this, 0x16000272);
                unicode_string_format(message.text, format.text, (long)total);
                show_friend_detail(text, row, message.text);
            }
            state = *(short *)(details + 0xa62);
            if (state != 8 && state != 3 && *(short *)(details + 0xa60))
            {
                if (campaign)
                    message.load((c_widget *)this, 0xe000276);
                else if (*(short *)(details + 0xa60) == 1)
                    message.load((c_widget *)this, 0x12000273);
                else if (*(short *)(details + 0xa60) == 3)
                    message.load((c_widget *)this, 0xe000274);
                else
                    message.load((c_widget *)this, 0xf000275);
                show_friend_detail(text, row, message.text);
            }
            if (*(short *)(details + 0xa62) == 8 || *(short *)(details + 0xa62) == 3 || *(short *)(details + 0xa60) == 1)
            {
                if (*(long *)(details + 0xa68) != NONE && *(long *)(details + 0xa70) != NONE)
                {
                    s_entry_b *entry = level_find_campaign_definition(*(long *)(details + 0xa70));
                    if (entry)
                    {
                        format.load((c_widget *)this, 0x30005f4);
                        unicode_string_format(message.text, format.text, localized_name_get((s_localized_name *)entry));
                        show_friend_detail(text, row, message.text);
                    }
                }
                else if (*(long *)(details + 0xa70) != NONE)
                {
                    s_entry_c *entry = level_find_multiplayer_map(*(long *)(details + 0xa70));
                    if (entry)
                    {
                        format.load((c_widget *)this, 0x30005f4);
                        unicode_string_format(message.text, format.text, localized_short_name_get((s_localized_short_name *)entry));
                        show_friend_detail(text, row, message.text);
                    }
                }
            }
            if (*(long *)(details + 0xa64))
            {
                s_friend_text game, teams;
                format.load((c_widget *)this, 0x9000277);
                game.load((c_widget *)this, game_names[*(long *)(details + 0xa64)]);
                if (details[0xa74])
                    teams.load((c_widget *)this, 0x4000278);
                else
                    teams.load((c_widget *)this, 0x3000279);
                unicode_string_format(message.text, format.text, teams.text, game.text);
                show_friend_detail(text, row, message.text);
            }
            if (!campaign && (*(short *)(details + 0xa62) == 3 || *(short *)(details + 0xa62) == 8))
            {
                /* The round clock counts seconds played in mode 1 and seconds left in mode 2. */
                long timer = *(long *)(details + 0xa78);
                if (timer == 2)
                {
                    long minutes = *(long *)(details + 0xa7c) / 60;
                    long seconds = *(long *)(details + 0xa7c) % 60;
                    format.load((c_widget *)this, 0x1400027c);
                    unicode_string_format(message.text, format.text, minutes, seconds);
                    show_friend_detail(text, row, message.text);
                }
                else if (timer == 1)
                {
                    long minutes = *(long *)(details + 0xa7c) / 60;
                    long seconds = *(long *)(details + 0xa7c) % 60;
                    format.load((c_widget *)this, 0x1200027d);
                    unicode_string_format(message.text, format.text, minutes, seconds);
                    show_friend_detail(text, row, message.text);
                }
                /* The original compares only the first player's ID on every pass. Only that player
                   gets a score comparison. The opposing player or team score starts at zero and
                   increases only for a higher score. */
                long selected = NONE;
                for (long i = 0; i < *(short *)(details + 0xa80); i++)
                {
                    if (xuid_equal((XUID const *)(details + 0xa82), &friend_->xuid, true))
                    {
                        selected = i;
                        break;
                    }
                }
                if (selected != NONE)
                {
                    if (!details[0xa74])
                    {
                        long best = 0;
                        long const *player_score = (long const *)(details + 0xf44);
                        for (long i = 0; i < *(short *)(details + 0xa80); i++, player_score++)
                        {
                            if (i != selected && *player_score > best)
                                best = *player_score;
                        }
                        format.load((c_widget *)this, 0xc00027a);
                        unicode_string_format(message.text, format.text, *(long *)(details + 0xf44 + selected * 4), best);
                    }
                    else
                    {
                        long team = *(short *)(details + 0xf84 + selected * 2);
                        long best = 0;
                        long const *team_score = (long const *)(details + 0x10a8);
                        for (long i = 0; i < 8; i++, team_score++)
                        {
                            if ((*(long *)(details + 0x10a4) & (1 << i)) && i != team && *team_score > best)
                                best = *team_score;
                        }
                        format.load((c_widget *)this, 0xa00027b);
                        unicode_string_format(message.text, format.text, *(long *)(details + 0x10a8 + team * 4), best);
                    }
                    show_friend_detail(text, row, message.text);
                }
            }
            if (8 - row >= (unsigned)*(short *)(details + 0xa80)) first_player_index = 0;
            for (long i = 0; row < 8 && i < *(short *)(details + 0xa80); i++)
            {
                long index = (first_player_index + i) % *(short *)(details + 0xa80);
                format.load((c_widget *)this, 0x1200027e);
                unicode_string_format(message.text, format.text, index + 1, details + 0xb42 + index * 64);
                show_friend_detail(text, row, message.text);
            }
        }
    }
done:
    return;
}
