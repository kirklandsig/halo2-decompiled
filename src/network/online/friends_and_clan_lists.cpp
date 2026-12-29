// @flags /O1 /Ob1 /Oi /arch:SSE /Gr
/* Shows the online wait screen and maintains the friends and clan lists.
   The wait screen comes first. online_task_screen_open in window_manager.cpp creates it and sets its task
   and callbacks. c_online_task_screen::update_tree calls the polling callback on every update, even without
   a task, until a callback such as online_task_screen_end_with_error finishes the screen.
   For the lists, start at friends_lists_create, which starts the online tasks that fill them. Then read
   friends_lists_update, at the end, which takes the results and updates presence (who is online and what
   they play).
   The clan list includes other members and players who sent or received a clan invitation. Each list ends
   in an empty row for a menu action. Only rows with an account ID go into the presence request. */

#include "transport_and_bandwidth.h"
#include "base_definitions.h"
#include "string_handles.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "data_array.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "dialog_screens.h"
#include "online_tasks.h"
#include "online_friends.h"
#include "settings_and_options_screens.h"
#include "player_slot_online_status.h"
#include "online_message_entries.h"
#include "online_y_menu.h"
#include "friends_and_clan_lists.h"
#include "recent_player_records.h"
#include "globals.h"

#include "online_task_screen.h"
#include "player_slot_sign_in.h"

#include "record_pool.h"
#include "record_pool_slot.h"
#include "player_slot_state.h"
#include "session_local_users.h"
#include "online_task_results.h"
#include "unicode_characters.h"
#include "window_manager.h"
#include "widget_buttons_and_text.h"
#include "online_presence.h"
#include "online_messages.h"
#include "online_message_entry.h"
#include "unicode_strings.h"
#include "player_slots.h"
#include "online_teams.h"
#include "recent_players_cache.h"
#include "array_sort.h"
#include "online_player_status_texts.h"
#include "settings_menu_rows.h"
#include "screen_ids.h"
#include "window_manager_variables.h"

/* The labels of the wait screen. */
enum
{
	_online_task_label_title = 0,
	_online_task_label_description = 2
};

enum
{
	/* the players who sent the user a clan invitation, whom the clan's list shows too */
	k_clan_invite_sender_limit = 20,
	k_clan_rows_with_one_player = 2, /* One player and the empty row. */

	/* Each list reserves its last row for an empty entry. */
	k_friends_list_capacity = MAX_FRIENDS + 1,
	k_clan_members_list_capacity = k_clan_maximum_members + k_clan_invite_sender_limit + 1,

	k_player_clan_map_capacity = 300,
	k_clan_display_name_capacity = 300,
	k_clan_display_name_length = 16
};

/* A friend takes these flags from a presence result. A user on both lists also takes them from the clan entry.
   Despite its name the mask excludes k_friend_presence_flags. It also excludes the received friend request and
   both received game invitation flags. Every other flag passes, such as a waiting message or a clan invitation. */
#define k_clan_presence_flags 0xffffff20

/* An entry of the clan members list: a member of the user's clan, or a player who sent or received a clan
   invitation. rank is an e_clan_rank, service_flags the flags of the online service. */
struct s_friend_player : s_friend
{
	long rank;
	dword service_flags;
};
CHECK_OFFSET(s_friend_player, rank, 0xa4);

/* s_online_player::service_flags */
enum { k_clan_member_has_incoming_invite_flag = 1 << 0 };

/* online_team_member_get_details replaces privileges with rank. The list reads the packed
   XONLINE_TEAM_MEMBER here. The menus use the aligned s_clan_membership in player_slot_online_status.h. */
#pragma pack(push, 1)
struct s_online_player
{
	XUID xuid; /* Online account ID and flags. */
	char gamertag[XONLINE_GAMERTAG_SIZE]; /* Online name. */
	long rank;
	word member_data_size; /* TeamMemberDataSize and the following data are unused by the list. */
	byte unused_member_data_before_flags[0x86 - 0x22];
	union
	{
		dword service_flags;
		struct
		{
			dword has_incoming_clan_invite : 1;
			dword : 31;
		};
		struct
		{
			dword : 2;
			dword has_outgoing_clan_invite : 1;
			dword : 29;
		};
	};
	byte unused_member_data_after_flags[0x92 - 0x8a];
};
#pragma pack(pop)
CHECK_SIZE(s_online_player, k_clan_roster_entry_size);
CHECK_OFFSET(s_online_player, member_data_size, offsetof(XONLINE_TEAM_MEMBER, TeamMemberProperties.TeamMemberDataSize));
CHECK_OFFSET(s_online_player, service_flags, 0x86);

/* An entry of player_clan_map: a user and the clan. Nothing fills this table or clan_display_names, so
   player_clan_map_find and clan_display_name_find always fail. Friends and invitation senders therefore show
   the gamertag alone. */
struct s_player_clan_map_entry
{
	ULONGLONG user_id;
	s_friend_clan_id clan_id;
};
CHECK_SIZE(s_player_clan_map_entry, 0x18);

/* An entry of clan_display_names. */
struct s_clan_display_name
{
	ULONGLONG clan_id;
	word name[k_clan_display_name_length];
};
CHECK_SIZE(s_clan_display_name, 0x28);

s_online_player_data_globals g_online_player_data =
{
	NONE, NULL, NULL, NULL, NULL, NULL, NONE, NONE, NONE, 0, { NONE, NONE, NONE }
};

void online_get_title_name(DWORD title_id, WCHAR *name, long name_length);
c_ui_screen *__stdcall online_task_screen_load(s_screen_parameters *parameters);
void clan_identity_cache_clear();

/* ---- the wait screen ---- */

// Closes the screen's task and clears its index. Does nothing if the index is NONE.
// First it continues the task once more and keeps that result for the error dialog, or E_FAIL if the task is gone.
// @retail 0x1a2f70
void online_task_screen_dispose_task(c_online_task_screen *screen)
{
	if (screen->task_index != NONE)
	{
		s_online_operation_record *task = online_task_from_index(screen->task_index);

		if (task)
			screen->result = online_task_continue(task);
		else
			screen->result = E_FAIL;
		online_task_close(screen->task_index);
		screen->task_index = NONE;
	}
}

// Closes the task and removes the polling callback. The next update starts the closing
// animation unless the screen is already closing.
// @retail 0x1a2fb4
void online_task_screen_finish(c_online_task_screen *screen)
{
	screen->poll_task = NULL;
	online_task_screen_dispose_task(screen);
}

// Ends the wait once the task stops running. NONE ends it without error.
// Missing or unstarted tasks count as failures. show_error enables the failure dialog.
// @retail 0x1a2d8a
void online_task_screen_end(c_online_task_screen *screen, bool show_error)
{
	bool failed = false;

	if (screen->task_index != NONE)
	{
		switch (online_task_poll(screen->task_index))
		{
		case _online_task_finished:
			break;
		case _online_task_failed:
		case _online_task_not_started:
		case _online_task_gone:
			failed = true;
			break;
		default:
			return;
		}
	}
	online_task_screen_finish(screen);
	if (failed && show_error)
		dialog_ok_show(_window_channel_dialog, online_result_get_error_dialog(screen->result),
			k_window_channel_shared_window, screen->user_flags, 0, 0);
}

// Ends the wait when the task stops running and shows a dialog on failure.
// @retail 0x1a2ca7
void __stdcall online_task_screen_end_with_error(c_online_task_screen *screen)
{
	online_task_screen_end(screen, true);
}

// Ends the wait after joining, creating or leaving a clan and refreshes the user's clan
// details even if the task fails.
// @retail 0x1a2cb7
void __stdcall online_task_screen_end_clan_change(c_online_task_screen *screen)
{
	bool failed = false;

	if (screen->task_index != NONE)
	{
		switch (online_task_poll(screen->task_index))
		{
		case _online_task_finished:
			break;
		case _online_task_failed:
		case _online_task_not_started:
		case _online_task_gone:
			failed = true;
			break;
		default:
			return;
		}
	}
	online_task_screen_finish(screen);
	if (failed)
		dialog_ok_show(_window_channel_dialog, online_result_get_error_dialog(screen->result),
			k_window_channel_shared_window, screen->user_flags, 0, 0);
	player_slot_refresh_clan(screen->get_controller_index());
	clan_identity_cache_clear();
	player_slot_send_session_record(screen->get_controller_index());
}

// Ends the wait for a clan edit and clears the cached clan record even if the task fails.
// The edit changes a rank, removes a member, cancels an invitation or declines or blocks one.
// A failure also opens an error dialog.
// @retail 0x1a2d2f
void __stdcall online_task_screen_end_clan_edit(c_online_task_screen *screen)
{
	bool failed = false;

	if (screen->task_index != NONE)
	{
		switch (online_task_poll(screen->task_index))
		{
		case _online_task_finished:
			break;
		case _online_task_failed:
		case _online_task_not_started:
		case _online_task_gone:
			failed = true;
			break;
		default:
			return;
		}
	}
	online_task_screen_finish(screen);
	if (failed)
		dialog_ok_show(_window_channel_dialog, online_result_get_error_dialog(screen->result),
			k_window_channel_shared_window, screen->user_flags, 0, 0);
	clan_identity_cache_clear();
}

/* Builds the screen. The original looks up the tag of its definition and does not use it. */
void c_online_task_screen::load(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 0, 0, 0, 0 }
		}
	};

	build(&layout);
	c_ui_widget::initialize();
}

// Returns the function that opens this screen.
// @retail 0x1a2de1
screen_load_proc c_online_task_screen::get_load_proc()
{
	return online_task_screen_load;
}

// Creates, queues and returns the wait screen.
// Select a valid window or queuing frees the screen and leaves a dangling pointer.
// @retail 0x1a2de7
c_ui_screen *__stdcall online_task_screen_load(s_screen_parameters *parameters)
{
	c_online_task_screen *screen = new c_online_task_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Initializes the wait screen without a task or callbacks. The caller sets them.
// @retail 0x1a2e23
c_online_task_screen::c_online_task_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(_screen_online_task, channel, window_slot, user_flags)
{
	task_index = NONE;
	poll_task = NULL;
	cancelled = NULL;
	result = S_OK;
}

// @retail 0x1a2e63 deleting c_online_task_screen

// Closes the task. For a change of users while logged on, the controller's slot
// counts a pending sign-in as failed and a pending sign-out as complete.
// @retail 0x1a2e7f
c_online_task_screen::~c_online_task_screen()
{
	if (online_is_logged_on() && task_index != NONE)
	{
		s_online_operation_record *task = online_task_from_index(task_index);

		if (task && task->type == _online_task_type_change_users)
		{
			long index = get_controller_index();

			if (index >= 0 && index <= k_player_slot_count - 1)
				player_slot_on_task_close(player_slot_profile_get(index));
		}
	}
	online_task_screen_dispose_task(this);
}

// Returns true when B or Back cancels the wait. Cancellation requires a callback.
// Calls it before finishing the screen.
// @retail 0x1a2edb
bool c_online_task_screen::on_event(s_widget_event *event)
{
	if (event->type == _widget_event_button && (event->param == _gamepad_button_b ||
		event->param == _gamepad_button_back) && cancelled)
	{
		cancelled(this);
		online_task_screen_finish(this);
		return true;
	}
	return false;
}

// Updates the task text and calls poll_task if set, even without a task index.
// The first update without a callback closes any remaining task and starts the closing
// animation unless the screen is already closing.
// @retail 0x1a2f12
void c_online_task_screen::update_tree()
{
	if (task_index != NONE)
	{
		set_title(online_task_get_title(task_index));
		set_description(online_task_get_description(task_index));
	}
	if (poll_task)
	{
		poll_task(this);
	}
	else if (!ANIMATION_FLAG(animation, _animation_closing_bit))
	{
		online_task_screen_dispose_task(this);
		widget_start_animation(_widget_animation_close);
	}
	((c_widget *)this)->widget_update_tree();
}

// Sets the title from the screen's strings. NONE leaves it unchanged.
// @retail 0x1a2fc5
void c_online_task_screen::set_title(long string_handle)
{
	c_label_widget_base *text = (c_label_widget_base *)find_child(_ui_widget_label, _online_task_label_title, false);

	if (text)
		text->widget_text_set_from_screen(string_handle);
}

// Sets the task description from the screen's strings. NONE leaves it unchanged.
// @retail 0x1a2fe4
void c_online_task_screen::set_description(long string_handle)
{
	c_label_widget_base *text = (c_label_widget_base *)find_child(_ui_widget_label, _online_task_label_description,
		false);

	if (text)
		text->widget_text_set_from_screen(string_handle);
}

// Sets the title from the selected string in a screen definition block.
// A missing block entry or a handle of NONE leaves it unchanged. A missing translation clears it.
// @retail 0x1a3003
void c_online_task_screen::set_title_from_block(long block_index, long string_index)
{
	c_label_widget_base *text = (c_label_widget_base *)find_child(_ui_widget_label, _online_task_label_title, false);

	if (text)
		widget_text_show_block_string(block_index, string_index, text);
}

// Sets the task description from the selected string in a screen definition block.
// A missing block entry or a handle of NONE leaves it unchanged. A missing translation clears it.
// @retail 0x1a301f
void c_online_task_screen::set_description_from_block(long block_index, long string_index)
{
	c_label_widget_base *text = (c_label_widget_base *)find_child(_ui_widget_label, _online_task_label_description,
		false);

	if (text)
		widget_text_show_block_string(block_index, string_index, text);
}

/* ---- the friends list ---- */

// Returns true if the friends list exists and its task has first results or finishes successfully.
// @retail 0x1a3230
bool friends_list_is_ready()
{
	bool result = false;

	if (g_online_player_data.friends_task_index != NONE && g_online_player_data.friends_list)
	{
		long status = online_task_poll(g_online_player_data.friends_task_index);

		if (status == _online_task_has_first_results || status == _online_task_finished)
			result = true;
	}
	return result;
}

// Returns true if the clan list is ready or there is no cached clan record.
// The first results can make the list ready with only invitation senders on it.
// @retail 0x1a325a
bool clan_members_list_is_ready()
{
	return g_online_player_data.local_clan.valid ? g_online_player_data.local_clan.is_clan_list_ready : true;
}

// Returns true and copies the cached clan record if it is valid.
// Otherwise it clears the output and returns false.
// @retail 0x1a3269
bool local_clan_get(s_local_clan_info *clan)
{
	if (g_online_player_data.local_clan.valid)
		*clan = g_online_player_data.local_clan.info;
	else
		memset(clan, 0, sizeof(s_local_clan_info));
	return g_online_player_data.local_clan.valid;
}

// Clears the clan details of the user that the friends and clan lists keep.
// @retail 0x1a3294
void clan_identity_cache_clear()
{
	g_online_player_data.local_clan.valid = false;
	memset(&g_online_player_data.local_clan.info, 0, sizeof(s_local_clan_info));
}

// Tells whether a user is on the friends list. False for a zero ID or a missing list.
// The false passed to xuid_equal, here and in the rest of the file, ignores guest numbers.
// @retail 0x1a32ae
bool friends_list_contains(XUID const *xuid)
{
	bool result = false;

	if (g_online_player_data.friends_list && xuid->qwUserID)
	{
		s_list_item_iterator iterator;
		s_record_pool_iterator &data_iterator = iterator.iterator;

		data_iterator.index = NONE;
		data_iterator.datum_index = NONE;
		data_iterator.data = g_online_player_data.friends_list;
		while (list_item_iterator_next(&iterator) && !result)
			result = xuid_equal(&((s_friend *)iterator.item)->xuid, xuid, false);
	}
	return result;
}

// Tells whether a user is on the clan members list, which holds the senders of clan invitations too.
// @retail 0x1a32fc
bool clan_members_list_contains(XUID const *xuid)
{
	bool result = false;

	if (g_online_player_data.clan_members_list && xuid->qwUserID)
	{
		s_list_item_iterator iterator;
		s_record_pool_iterator &data_iterator = iterator.iterator;

		data_iterator.index = NONE;
		data_iterator.datum_index = NONE;
		data_iterator.data = g_online_player_data.clan_members_list;
		while (list_item_iterator_next(&iterator) && !result)
			result = xuid_equal(&((s_friend *)iterator.item)->xuid, xuid, false);
	}
	return result;
}

// Returns true if the controller's user is a leader and the clan list exists but shows
// no other leader of the supplied clan. The list may still be incomplete.
// @retail 0x1a334a
bool clan_user_is_only_leader(long controller_index, XUID const *clan_xuid)
{
	// The roster stores the packed member as bytes. s_clan_membership locates the rank.
	s_player_clan_roster_entry membership;
	bool result = false;

	if (player_slot_get_clan_roster_entry(controller_index, &membership) &&
		((s_clan_membership *)&membership)->rank == _clan_rank_leader && g_online_player_data.clan_members_list)
	{
		s_list_item_iterator iterator;
		// The original sets the iterator through a reference here and in the two functions above, and directly elsewhere.
		s_record_pool_iterator &data_iterator = iterator.iterator;

		result = true;
		data_iterator.index = NONE;
		data_iterator.datum_index = NONE;
		data_iterator.data = g_online_player_data.clan_members_list;
		while (list_item_iterator_next(&iterator))
		{
			s_friend_player *player = (s_friend_player *)iterator.item;

			if (player->xuid.qwUserID && player->rank == _clan_rank_leader &&
				xuid_equal(&player->clan_xuid, clan_xuid, false))
			{
				result = false;
				break;
			}
		}
	}
	return result;
}

// Writes the localized game title or an empty string for ID zero.
// A failed lookup gives "?" if it fits. name_length counts wide characters and must be positive.
// @retail 0x1a353a
void title_name_get(WCHAR *name, long name_length, DWORD title_id)
{
	name[0] = 0;
	if (title_id)
		online_get_title_name(title_id, name, name_length);
}

// Closes all tasks of the lists and forgets the user. If dispose is true, it frees all five pools.
// Otherwise it empties the friends, clan members and sorted references. All three pools must exist
// in that case. The two clan lookup tables retain their contents.
// @retail 0x1a35c8
void friends_list_reset(bool dispose)
{
	g_online_player_data.controller_index = NONE;
	// A full reset also frees the clan lookup tables.
	if (dispose)
	{
		if (g_online_player_data.friends_list)
		{
			data_dispose(g_online_player_data.friends_list);
			g_online_player_data.friends_list = NULL;
		}
		if (g_online_player_data.clan_members_list)
		{
			data_dispose(g_online_player_data.clan_members_list);
			g_online_player_data.clan_members_list = NULL;
		}
		if (g_online_player_data.clan_member_reference_data)
		{
			data_dispose(g_online_player_data.clan_member_reference_data);
			g_online_player_data.clan_member_reference_data = NULL;
		}
		if (g_online_player_data.player_clan_map)
		{
			data_dispose(g_online_player_data.player_clan_map);
			g_online_player_data.player_clan_map = NULL;
		}
		if (g_online_player_data.clan_display_names)
		{
			data_dispose(g_online_player_data.clan_display_names);
			g_online_player_data.clan_display_names = NULL;
			g_online_player_data.local_clan.is_clan_list_ready = false;
		}
	}
	else
	{
		// Keep the storage for the next pair of lists.
		record_pool_release_all(g_online_player_data.friends_list);
		record_pool_release_all(g_online_player_data.clan_members_list);
		record_pool_release_all(g_online_player_data.clan_member_reference_data);
		g_online_player_data.local_clan.is_clan_list_ready = false;
	}
	// Stop updates for the previous user.
	if (g_online_player_data.presence_task_index != NONE)
	{
		online_task_close(g_online_player_data.presence_task_index);
		g_online_player_data.presence_task_index = NONE;
	}
	if (g_online_player_data.friends_task_index != NONE)
	{
		online_task_close(g_online_player_data.friends_task_index);
		g_online_player_data.friends_task_index = NONE;
	}
	if (g_online_player_data.clan_members_task_index != NONE)
	{
		online_task_close(g_online_player_data.clan_members_task_index);
		g_online_player_data.clan_members_task_index = NONE;
	}
	if (g_online_player_data.unused_task_indices[0] != NONE)
	{
		online_task_close(g_online_player_data.unused_task_indices[0]);
		g_online_player_data.unused_task_indices[0] = NONE;
	}
	if (g_online_player_data.unused_task_indices[1] != NONE)
	{
		online_task_close(g_online_player_data.unused_task_indices[1]);
		g_online_player_data.unused_task_indices[1] = NONE;
	}
	if (g_online_player_data.unused_task_indices[2] != NONE)
	{
		online_task_close(g_online_player_data.unused_task_indices[2]);
		g_online_player_data.unused_task_indices[2] = NONE;
	}
	// Clear the saved player IDs and clan details.
	memset(&g_online_player_data.first_friend_id, 0, sizeof(g_online_player_data.first_friend_id));
	memset(&g_online_player_data.first_clan_list_user_id, 0, sizeof(g_online_player_data.first_clan_list_user_id));
	memset(&g_online_player_data.recent_player_xuid, 0, sizeof(g_online_player_data.recent_player_xuid));
	memset(&g_online_player_data.local_clan.info, 0, sizeof(s_local_clan_info));
	g_online_player_data.start_time = 0;
	g_online_player_data.local_clan.valid = false;
}

// Adds the empty entry, with the id 0, that ends the clan members list.
// @retail 0x1a43eb
void clan_members_list_add_empty_entry()
{
	long player_index = record_pool_allocate(g_online_player_data.clan_members_list);
	long reference_index;
	s_friend_player *player =
		(s_friend_player *)(g_online_player_data.clan_members_list->data +
			(player_index & k_record_pool_index_mask) * sizeof(s_friend_player));

	reference_index = record_pool_allocate(g_online_player_data.clan_member_reference_data);
	s_friend_player_reference *reference =
		(s_friend_player_reference *)(g_online_player_data.clan_member_reference_data->data +
			(reference_index & k_record_pool_index_mask) * sizeof(s_friend_player_reference));

	player->user_id_low = 0;
	player->user_id_high = 0;
	player->gamertag_first_byte = false;
	player->name[0] = 0;
	reference->player_index = player_index;
}

// Returns true if it finds the user in player_clan_map and copies the clan ID to clan_id.
// Otherwise it leaves clan_id unchanged.
// @retail 0x1a460f
bool player_clan_map_find(XUID const *xuid, s_friend_clan_id *clan_id)
{
	bool result = false;

	if (xuid && xuid->qwUserID && clan_id && g_online_player_data.player_clan_map)
	{
		s_list_item_iterator iterator;

		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.iterator.data = g_online_player_data.player_clan_map;
		while (list_item_iterator_next(&iterator))
		{
			XUID entry_xuid;

			entry_xuid.qwUserID = ((s_player_clan_map_entry *)iterator.item)->user_id;
			entry_xuid.dwUserFlags = 0;
			if (xuid_equal(xuid, &entry_xuid, false))
			{
				*clan_id = ((s_player_clan_map_entry *)iterator.item)->clan_id;
				result = true;
				break;
			}
		}
	}
	return result;
}

// Returns true if it finds the clan in clan_display_names and copies its name to name.
// xuid identifies the clan. name must have room for k_clan_display_name_length characters.
// A failed lookup leaves name unchanged.
// @retail 0x1a4692
bool clan_display_name_find(XUID const *xuid, word *name)
{
	bool result = false;

	if (xuid && xuid->qwUserID && g_online_player_data.clan_display_names)
	{
		s_list_item_iterator iterator;

		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.iterator.data = g_online_player_data.clan_display_names;
		while (list_item_iterator_next(&iterator))
		{
			XUID entry_xuid;

			entry_xuid.qwUserID = ((s_clan_display_name *)iterator.item)->clan_id;
			entry_xuid.dwUserFlags = 0;
			if (xuid_equal(xuid, &entry_xuid, false))
			{
				unicode_string_copy(name, ((s_clan_display_name *)iterator.item)->name, k_clan_display_name_length);
				result = true;
				break;
			}
		}
	}
	return result;
}

/* Copies a string into destination and returns destination. The buffer must hold count bytes and count must
   be positive. strncpy writes count bytes, padding a short string with zeros. The last byte is then set to zero. */
static inline char *string_copy(char *destination, char const *source, long count)
{
	strncpy(destination, source, count);
	destination[count - 1] = 0;
	return destination;
}

// Fills a clan entry from the roster or an invitation sender's details. It keeps all service_flags.
// Only invitation bits enter status_flags until friends_lists_update_presence adds other flags.
// @retail 0x1a4336
void clan_list_entry_set(s_friend_player *player, s_online_player const *source, long list_index)
{
	player->list_index = list_index;
	player->xuid = source->xuid;
	string_copy(player->gamertag, source->gamertag, XONLINE_GAMERTAG_SIZE);
	player->status_flags = 0;
	player->name[0] = 0;
	if (TEST_FIELD_BIT(source->has_incoming_clan_invite))
		player->status_flags = k_friend_received_clan_invite_flag;
	else
		player->status_flags = 0;
	if (TEST_FIELD_BIT(source->has_outgoing_clan_invite))
		player->has_outgoing_clan_invite = true;
	else
		player->has_outgoing_clan_invite = false;
	player->service_flags = source->service_flags;
	memset(&player->session_id, 0, sizeof(player->session_id));
	player->title_id = 0;
	if (!player_clan_map_find(&player->xuid, &player->clan_id))
		memset(&player->clan_id, 0, sizeof(s_friend_clan_id));
	player->rank = source->rank;
	// The original repeats the flag copy after looking up the clan.
	player->service_flags = source->service_flags;
}

/* Writes the localized rank name or an empty string. */
// @retail 0x1a4714
void clan_rank_get_name(long rank, word *buffer)
{
	long string_handle = _string_id_none;

	switch (rank)
	{
	case _clan_rank_lowest:
		string_handle = _text_clan_rank_lowest;
		break;
	case _clan_rank_may_invite:
		string_handle = _text_clan_rank_may_invite;
		break;
	case _clan_rank_may_change_members:
		string_handle = _text_clan_rank_may_change_members;
		break;
	case _clan_rank_leader:
		string_handle = _text_clan_rank_leader;
		break;
	}
	ui_definition_get_string(string_handle, buffer);
}

/* Converts an entry from either list to XONLINE_FRIEND.
   A received clan invitation counts as a received friend request. */
// @retail 0x1a3555
void friend_get_online_friend(s_friend const *player, XONLINE_FRIEND *result)
{
	memset(result, 0, sizeof(XONLINE_FRIEND));
	result->xuid = player->xuid;
	string_copy(result->szGamertag, player->gamertag, XONLINE_GAMERTAG_SIZE);
	result->dwFriendState = online_friend_flags_get_state(player->status_flags);
	result->sessionID = player->session_id;
	result->dwTitleID = player->title_id;
	result->StateDataSize = player->state_data_size > sizeof(player->state_data) ? sizeof(player->state_data) :
		player->state_data_size;
	memcpy(result->StateData, player->state_data, sizeof(player->state_data));
}

/* Collects what the friends and clan members lists know about a user. If the user is on both lists, the friends
   list supplies the title, session and optional friend_record. The clan list's flags are then added only if a
   friend request is still open. in_session means the session ID is nonzero. */
// @retail 0x1a33c4
void friends_lists_get_user(XUID const *xuid, bool *on_friends_list, bool *on_clan_members_list, dword *flags,
	DWORD *title_id, bool *in_session, XONLINE_FRIEND *friend_record)
{
	XNKID no_session = {0};

	*on_friends_list = false;
	*on_clan_members_list = false;
	*flags = 0;
	*title_id = 0;
	*in_session = false;
	if (friend_record)
		memset(friend_record, 0, sizeof(XONLINE_FRIEND));

	// Prefer the friend's game, session and service record.
	if (g_online_player_data.friends_list && xuid->qwUserID)
	{
		s_list_item_iterator iterator;

		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.iterator.data = g_online_player_data.friends_list;
		while (list_item_iterator_next(&iterator) && !*on_friends_list)
		{
			s_friend *player = (s_friend *)iterator.item;

			*on_friends_list = xuid_equal(&player->xuid, xuid, false);
			if (*on_friends_list)
			{
				*flags |= player->status_flags;
				*title_id = player->title_id;
				*in_session = memcmp(&player->session_id, &no_session, sizeof(XNKID)) != 0;
				if (friend_record)
					friend_get_online_friend(player, friend_record);
			}
		}
	}

	// An open friend request lets the clan entry add flags.
	if (g_online_player_data.clan_members_list && xuid->qwUserID)
	{
		s_list_item_iterator iterator;
		bool keep_flags = *on_friends_list && !(*flags & k_friend_open_request_flags);

		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.iterator.data = g_online_player_data.clan_members_list;
		while (list_item_iterator_next(&iterator) && !*on_clan_members_list)
		{
			s_friend_player *player = (s_friend_player *)iterator.item;

			*on_clan_members_list = xuid_equal(&player->xuid, xuid, false);
			if (*on_clan_members_list)
			{
				if (!keep_flags)
					*flags |= player->status_flags;
				if (!*on_friends_list)
				{
					*title_id = player->title_id;
					*in_session = memcmp(&player->session_id, &no_session, sizeof(XNKID)) != 0;
					if (friend_record)
						friend_get_online_friend(player, friend_record);
				}
			}
		}
	}
}

/* The names of the two groups of users whose presence is asked for. */
enum
{
	k_friends_presence_group = 'frnd',
	k_clan_presence_group = 'clan'
};

/* Replaces the presence task and requests presence for nonzero user IDs on both lists. */
// @retail 0x1a4141
void friends_lists_request_presence()
{
	bool submit;

	if (g_online_player_data.presence_task_index != NONE)
		online_task_close(g_online_player_data.presence_task_index);
	g_online_player_data.presence_task_index = online_presence_task_new(g_online_player_data.controller_index);
	if (g_online_player_data.presence_task_index == NONE)
		return;

	submit = false;
	online_presence_task_clear(g_online_player_data.presence_task_index);

	/* Add the friends to the request. first_friend_id keeps the first nonzero friend ID until reset.
	   Nothing else uses it. */
	if (g_online_player_data.friends_list)
	{
		s_list_item_iterator iterator;

		{
			XUID users[MAX_FRIENDS];
			long user_count = 0;

			iterator.iterator.data = g_online_player_data.friends_list;
			iterator.iterator.index = NONE;
			iterator.iterator.datum_index = NONE;
			while (list_item_iterator_next(&iterator) && user_count < NUMBEROF(users))
			{
				s_friend *player = (s_friend *)iterator.item;

				if (player->xuid.qwUserID)
					users[user_count++] = player->xuid;
			}
			if (user_count > 0)
			{
				online_presence_add(g_online_player_data.presence_task_index, k_friends_presence_group, user_count,
					users);
				submit = true;
			}
		}
		if (!g_online_player_data.first_friend_id.qwUserID)
		{
			iterator.iterator.index = NONE;
			iterator.iterator.datum_index = NONE;
			iterator.iterator.data = g_online_player_data.friends_list;
			if (list_item_iterator_next(&iterator))
			{
				s_friend *player;

				do
				{
					player = (s_friend *)iterator.item;
					if (player->xuid.qwUserID)
						break;
				}
				while (list_item_iterator_next(&iterator));
				g_online_player_data.first_friend_id = player->xuid;
			}
		}
	}

	/* Add the players on the clan list to the request. first_clan_list_user_id keeps the first nonzero ID
	   until reset, which can belong to an invitation sender. Nothing else uses it. */
	if (g_online_player_data.clan_members_list)
	{
		s_list_item_iterator iterator;

		{
			XUID users[k_clan_maximum_members + k_clan_invite_sender_limit];
			long user_count = 0;

			iterator.iterator.data = g_online_player_data.clan_members_list;
			iterator.iterator.index = NONE;
			iterator.iterator.datum_index = NONE;
			while (list_item_iterator_next(&iterator) && user_count < NUMBEROF(users))
			{
				s_friend_player *player = (s_friend_player *)iterator.item;

				if (player->xuid.qwUserID)
					users[user_count++] = player->xuid;
			}
			if (user_count > 0)
			{
				online_presence_add(g_online_player_data.presence_task_index, k_clan_presence_group, user_count, users);
				submit = true;
			}
		}
		if (!g_online_player_data.first_clan_list_user_id.qwUserID)
		{
			iterator.iterator.index = NONE;
			iterator.iterator.datum_index = NONE;
			iterator.iterator.data = g_online_player_data.clan_members_list;
			if (list_item_iterator_next(&iterator))
			{
				s_friend_player *player;

				do
				{
					player = (s_friend_player *)iterator.item;
					if (player->xuid.qwUserID)
						break;
				}
				while (list_item_iterator_next(&iterator));
				g_online_player_data.first_clan_list_user_id = player->xuid;
			}
		}
	}
	if (submit)
		online_presence_submit(g_online_player_data.presence_task_index);
}

/* Returns the message's sender XUID by address, or NULL for a missing message.
   The inbox stores the ID as two halves followed by the flags. */
static inline XUID *message_entry_get_xuid(s_online_message_entry *entry)
{
	XUID *xuid = NULL;

	if (entry)
		xuid = (XUID *)&entry->sender;
	return xuid;
}

/* Adds the players who sent the user a clan invitation, up to the limit, to the clan members list, except the
   excluded ones and those already on it. Returns how many it added. */
// @retail 0x1a4441
long clan_members_list_add_invite_senders(XUID const *excluded, long excluded_count)
{
	s_online_message_entry messages[k_maximum_messages];
	long message_count = NUMBEROF(messages);
	long added_count = 0;
	long i;

	online_messages_enumerate(g_online_player_data.controller_index, messages, &message_count);
	for (i = 0; i < message_count && added_count < k_clan_invite_sender_limit; i++)
	{
		if (TEST_FIELD_BIT(messages[i].flag_bits.is_clan_invite))
		{
			s_online_message_entry *message = &messages[i];
			XUID *xuid = message_entry_get_xuid(message);
			bool is_excluded = false;

			// Skip senders who already have a roster entry.
			for (long j = 0; j < excluded_count; j++)
			{
				if (xuid_equal(xuid, &excluded[j], false))
					is_excluded = true;
			}
			if (!is_excluded && !clan_members_list_contains(xuid))
			{
				// Multiple invitations from one player share a row.
				long player_index = record_pool_allocate(g_online_player_data.clan_members_list);
				s_friend_player *player =
					(s_friend_player *)(g_online_player_data.clan_members_list->data +
						(player_index & k_record_pool_index_mask) * sizeof(s_friend_player));
				long reference_index = record_pool_allocate(g_online_player_data.clan_member_reference_data);
				s_online_player message_sender;
				word name[k_clan_display_name_length];

				((s_friend_player_reference *)(g_online_player_data.clan_member_reference_data->data +
					(reference_index & k_record_pool_index_mask) *
						sizeof(s_friend_player_reference)))->player_index = player_index;

				memset(&message_sender, 0, sizeof(message_sender));
				message_sender.xuid = *message_entry_get_xuid(message);
				string_copy(message_sender.gamertag, online_message_get_sender(message), XONLINE_GAMERTAG_SIZE);
				message_sender.service_flags = k_clan_member_has_incoming_invite_flag;
				clan_list_entry_set(player, &message_sender, added_count);
				// Show the gamertag alone when the clan name is missing.
				if (clan_display_name_find(&player->clan_xuid, name))
				{
					s_ui_string_buffer format;
					word gamertag[k_friend_name_length];

					format.text[0] = 0;
					ascii_string_to_unicode(player->gamertag, gamertag, NUMBEROF(gamertag));
					format.load(_player_text_name_and_clan);
					unicode_string_snprintf(player->name, NUMBEROF(player->name), format.text, gamertag, name);
				}
				else
				{
					ascii_string_to_unicode(player->gamertag, player->name, NUMBEROF(player->name));
				}
				player->has_incoming_clan_invite = true;
				added_count++;
			}
		}
	}
	return added_count;
}

/* Returns the friend record's XUID by address, or NULL for a missing friend. */
static inline XUID const *online_friend_get_xuid(XONLINE_FRIEND const *friend_record)
{
	XUID const *xuid = NULL;

	if (friend_record)
		xuid = &friend_record->xuid;
	return xuid;
}

/* Returns the online name, or an empty string for a missing friend. */
static inline char const *online_friend_get_gamertag(XONLINE_FRIEND const *friend_record)
{
	char const *gamertag = "";

	if (friend_record)
		gamertag = friend_record->szGamertag;
	return gamertag;
}

/* Rebuilds the friends list, with its empty last entry, from the latest results of the friends task. Asks for
   presence again only if the new count is nonzero and differs from the previous count. */
// @retail 0x1a3728
void friends_list_update()
{
	if (g_online_player_data.friends_task_index == NONE || !g_online_player_data.friends_list)
		return;

	long status = online_task_poll(g_online_player_data.friends_task_index);

	if (status == _online_task_has_first_results || status == _online_task_finished)
	{
		XONLINE_FRIEND online_friends[MAX_FRIENDS];
		long friend_count = (word)online_friends_get_latest(g_online_player_data.friends_task_index, online_friends);
		// Exclude the empty row when comparing friend counts.
		long previous_friend_count = g_online_player_data.friends_list->actual_count - 1;
		long i;

		// Keep friends in the order the service supplies.
		record_pool_release_all(g_online_player_data.friends_list);
		if (friend_count > 0)
		{
			for (i = 0; i < friend_count; i++)
			{
				XONLINE_FRIEND *friend_record = &online_friends[i];
				s_friend *friend_entry =
					(s_friend *)(g_online_player_data.friends_list->data +
						(record_pool_allocate(g_online_player_data.friends_list) & k_record_pool_index_mask) * sizeof(s_friend));
				s_online_friend copy;
				word name[k_clan_display_name_length];

				online_friend_copy(friend_record, &copy);
				friend_entry->list_index = (short)i;
				friend_entry->xuid = *online_friend_get_xuid(friend_record);
				string_copy(friend_entry->gamertag, online_friend_get_gamertag(friend_record), XONLINE_GAMERTAG_SIZE);
				ascii_string_to_unicode(friend_entry->gamertag, friend_entry->name, NUMBEROF(friend_entry->name));
				friend_entry->status_flags = copy.flags;
				friend_entry->session_id = copy.session_id;
				friend_entry->title_id = copy.title_id;
				friend_entry->state_data_size = friend_record->StateDataSize;
				memcpy(friend_entry->state_data, friend_record->StateData, sizeof(friend_entry->state_data));
				// A known clan name goes beside the gamertag.
				if (!player_clan_map_find(&friend_entry->xuid, &friend_entry->clan_id))
				{
					memset(&friend_entry->clan_id, 0, sizeof(friend_entry->clan_id));
				}
				else if (clan_display_name_find(&friend_entry->clan_xuid, name))
				{
					s_ui_string_buffer format;
					word gamertag[k_friend_name_length];

					format.text[0] = 0;
					ascii_string_to_unicode(friend_entry->gamertag, gamertag, NUMBEROF(gamertag));
					format.load(_player_text_name_and_clan);
					unicode_string_snprintf(friend_entry->name, NUMBEROF(friend_entry->name), format.text, gamertag, name);
				}
			}
			if (friend_count != previous_friend_count)
				friends_lists_request_presence();
		}

		/* the empty entry at the end */
		long last_index = record_pool_allocate(g_online_player_data.friends_list);
		s_friend *last =
			(s_friend *)(g_online_player_data.friends_list->data + (last_index & k_record_pool_index_mask) * sizeof(s_friend));

		last->user_id_low = 0;
		last->user_id_high = 0;
		last->gamertag_first_byte = false;
		last->name[0] = 0;
	}
	else if (status != _online_task_started)
	{
		online_task_close(g_online_player_data.friends_task_index);
		g_online_player_data.friends_task_index = NONE;
	}
}

long network_clock_now(void);

/* Creates the controller user's lists and starts the tasks that fill them.
   Also saves the XUID of the latest named online player met who is neither local nor a guest.
   Nothing reads that XUID. */
// @retail 0x1a303b
void friends_lists_create(long controller_index)
{
	s_recent_player player;
	long iterator;

	g_online_player_data.local_clan.valid = player_slot_get_clan(controller_index,
		&g_online_player_data.local_clan.info);
	g_online_player_data.controller_index = controller_index;
	if (!g_online_player_data.friends_list)
	{
		g_online_player_data.friends_list = user_interface_data_new("friends list", k_friends_list_capacity,
			sizeof(s_friend));
		if (g_online_player_data.friends_list)
			record_pool_activate(g_online_player_data.friends_list);
	}

	/* the friends list with its empty entry */
	long last_index = record_pool_allocate(g_online_player_data.friends_list);
	s_friend *last =
		(s_friend *)(g_online_player_data.friends_list->data + (last_index & k_record_pool_index_mask) * sizeof(s_friend));

	last->user_id_low = 0;
	last->user_id_high = 0;
	last->gamertag_first_byte = false;
	last->name[0] = 0;

	/* the clan's list and the names of the clans */
	if (!g_online_player_data.clan_members_list)
	{
		g_online_player_data.clan_members_list = user_interface_data_new("clan members list",
			k_clan_members_list_capacity, sizeof(s_friend_player));
		if (g_online_player_data.clan_members_list)
			record_pool_activate(g_online_player_data.clan_members_list);
	}
	if (!g_online_player_data.clan_member_reference_data)
	{
		g_online_player_data.clan_member_reference_data = user_interface_data_new("clan members list",
			k_clan_members_list_capacity, sizeof(s_friend_player_reference));
		if (g_online_player_data.clan_member_reference_data)
			record_pool_activate(g_online_player_data.clan_member_reference_data);
	}
	if (g_online_player_data.clan_members_list && g_online_player_data.clan_member_reference_data)
		clan_members_list_add_empty_entry();
	if (!g_online_player_data.player_clan_map)
	{
		g_online_player_data.player_clan_map = user_interface_data_new("player xuid - clan xuid mapping",
			k_player_clan_map_capacity, sizeof(s_player_clan_map_entry));
		if (g_online_player_data.player_clan_map)
			record_pool_activate(g_online_player_data.player_clan_map);
	}
	if (!g_online_player_data.clan_display_names)
	{
		g_online_player_data.clan_display_names = user_interface_data_new("clan display data",
			k_clan_display_name_capacity, sizeof(s_clan_display_name));
		if (g_online_player_data.clan_display_names)
			record_pool_activate(g_online_player_data.clan_display_names);
	}

	/* the tasks that fill them */
	g_online_player_data.presence_task_index = online_presence_task_new(controller_index);
	g_online_player_data.friends_task_index = online_friends_enumerate(controller_index);
	if (g_online_player_data.local_clan.valid)
	{
		g_online_player_data.clan_members_time = network_clock_now();
		g_online_player_data.clan_members_task_index = online_team_members_enumerate(controller_index,
			&g_online_player_data.local_clan.info.xuid);
	}
	else
	{
		g_online_player_data.clan_members_time = 0;
	}
	g_online_player_data.start_time = g_window_manager_time_ms;

	/* the most recent nonlocal online player with a name who is not a guest */
	iterator = g_recent_players_file.newest_met_index;
	while (player_configuration_cache_next_recent_player(&player, &iterator))
	{
		XUID const *xuid = (XUID const *)&player.identity; /* The list copies the ID and flags together. */

		/* A player with an account that exists only on their console does not count.
		   The list repeats the iterator's checks on the account and name. */
		if (player.xuid && !XOnlineIsUserGuest(player.xuid_flags) &&
			(player.xuid >> (int)k_offline_account_mark_shift) != k_offline_account_mark &&
			player.name[0])
		{
			g_online_player_data.recent_player_xuid = *xuid;
			break;
		}
	}
}

typedef bool (__stdcall *t_compare_function)(const void *, const void *, const void *);

/* Follows a reference in display order to its entry in the unsorted clan list. */
static inline s_friend_player *clan_member_reference_get_player(void const *reference)
{
	return (s_friend_player *)(g_online_player_data.clan_members_list->data +
		(((s_friend_player_reference const *)reference)->player_index & k_record_pool_index_mask) * sizeof(s_friend_player));
}

/* Returns true if the first clan reference sorts after the second.
   Players who sent the user a clan invitation come first. Players with a pending invitation from the
   user's clan come last, unless they also sent one.
   For the members in between, online status takes priority, then a game invitation from the player,
   then a waiting message. Gamertags break ties in all three groups. */
// @retail 0x1a391f
bool __stdcall clan_member_compare(void const *reference_a, void const *reference_b, void const *context)
{
	s_friend_player *player_a = clan_member_reference_get_player(reference_a);
	s_friend_player *player_b = clan_member_reference_get_player(reference_b);
	bool result = false;
	dword flags_a = player_a->status_flags;
	bool a_has_message = (bool)((flags_a >> _friend_flag_has_message_bit) & 1);
	dword flags_b = player_b->status_flags;
	bool b_has_message = (bool)((flags_b >> _friend_flag_has_message_bit) & 1);
	bool a_invites_to_game = false;
	bool b_invites_to_game;

	if (flags_a & k_friend_received_game_invite_flags)
		a_invites_to_game = true;
	b_invites_to_game = false;
	if (flags_b & k_friend_received_game_invite_flags)
		b_invites_to_game = true;

	bool a_has_outgoing_clan_invite = (bool)((flags_a >> _friend_flag_sent_clan_invite_bit) & 1);
	bool b_has_outgoing_clan_invite = (bool)((flags_b >> _friend_flag_sent_clan_invite_bit) & 1);
	bool a_invited_user = (bool)((flags_a >> _friend_flag_received_clan_invite_bit) & 1);
	bool b_invited_user = (bool)((flags_b >> _friend_flag_received_clan_invite_bit) & 1);
	bool a_online = (bool)(player_a->status_flags_low_byte & k_friend_is_online_flag);
	bool b_online = (bool)(player_b->status_flags_low_byte & k_friend_is_online_flag);

	/* the players who invited the user to their clan */
	if (a_invited_user || b_invited_user)
	{
		if (b_invited_user && !a_invited_user)
		{
			result = true;
			goto done;
		}
		if (a_invited_user && !b_invited_user)
		{
			result = false;
			goto done;
		}
	}
	/* players with a pending invitation from the clan */
	else if (a_has_outgoing_clan_invite || b_has_outgoing_clan_invite)
	{
		if (a_has_outgoing_clan_invite && !b_has_outgoing_clan_invite)
		{
			result = true;
			goto done;
		}
		if (b_has_outgoing_clan_invite && !a_has_outgoing_clan_invite)
		{
			result = false;
			goto done;
		}
	}
	/* the members */
	else
	{
		if (b_online && !a_online)
		{
			result = true;
			goto done;
		}
		if (a_online && !b_online)
		{
			result = false;
			goto done;
		}
		if (b_invites_to_game && !a_invites_to_game)
		{
			result = true;
			goto done;
		}
		if (a_invites_to_game && !b_invites_to_game)
		{
			result = false;
			goto done;
		}
		if (b_has_message && !a_has_message)
		{
			result = true;
			goto done;
		}
		if (a_has_message && !b_has_message)
		{
			result = false;
			goto done;
		}
	}
	if (strncmp(player_a->gamertag, player_b->gamertag, XONLINE_GAMERTAG_SIZE) > 0)
		result = true;
done:
	return result;
}

/* Sorts the references to the clan members, without the last one, which is the empty entry.
   The clan menu finds a reference by its datum index: the number of its slot in the low 16 bits and, above it, the
   salt, which the pool keeps in the first word of the slot and compares. The sort moves whole slots, so each slot
   gets its own salt back afterwards. An index then still finds its slot, whichever player that now refers to. */
// @retail 0x1a3a57
void clan_members_sort()
{
	word salts[k_clan_members_list_capacity];

	// Sorting takes at least two players plus the empty row.
	if (g_online_player_data.clan_members_list && g_online_player_data.clan_member_reference_data &&
		g_online_player_data.clan_members_list->high_water_index > k_clan_rows_with_one_player)
	{
		s_record_pool *references = g_online_player_data.clan_member_reference_data;
		long count = references->high_water_index - 1;
		long i;

		for (i = 0; i < count; i++)
		{
			s_record_pool_slot *slot = (s_record_pool_slot *)datum_get_absolute(references, i);

			if (slot)
				salts[i] = slot->salt_bits;
		}
		array_quicksort(references->data, references->high_water_index - 1, sizeof(s_friend_player_reference),
			clan_member_compare, NULL);
		for (i = 0; i < g_online_player_data.clan_member_reference_data->high_water_index - 1; i++)
		{
			s_record_pool_slot *slot = (s_record_pool_slot *)datum_get_absolute(
				g_online_player_data.clan_member_reference_data, i);

			if (slot)
				slot->salt_bits = salts[i];
		}
	}
}

long network_clock_elapsed(long time);
void online_team_member_get_details(long task_index, XUID const *user_id, XONLINE_TEAM_MEMBER *member);

/* Rebuilds the clan list from a member lookup that has results, or starts the next lookup.
   The list holds invitation senders, the other clan members and the empty row.
   A new lookup waits until the player slot has finished its own clan tasks, because the slot supplies the clan.
   Without a cached clan the function asks the slot on each update when neither the roster lookup nor
   the slot's clan tasks are pending. If the slot has no clan either, only invitation senders and the
   empty row remain. A cached clan delays the next lookup until more than
   clan_member_refresh_time seconds have passed since the last attempt. */
// @retail 0x1a3af1
void clan_members_update()
{
	if (!g_online_player_data.clan_members_list || !g_online_player_data.clan_member_reference_data)
		return;

	long previous_row_count = g_online_player_data.clan_members_list->actual_count;

	/* Rebuild on first results too. The member lookup returns zero members until the task finishes,
	   so this pass may list only invitation senders. */
	if (g_online_player_data.clan_members_task_index != NONE)
	{
		long status = online_task_poll(g_online_player_data.clan_members_task_index);

		if (status == _online_task_has_first_results || status == _online_task_finished)
		{
			XONLINE_USER user;
			XUID members[k_clan_maximum_members];
			DWORD member_count = NUMBEROF(members);
			long invite_sender_count;

			// The slot supplies a whole XONLINE_USER through a pointer to 32-bit words.
			player_slot_get_online_user(g_online_player_data.controller_index, (dword *)&user);
			online_team_members_enumerate_get_results(g_online_player_data.clan_members_task_index, &member_count,
				members);
			record_pool_release_all(g_online_player_data.clan_members_list);
			record_pool_release_all(g_online_player_data.clan_member_reference_data);
			g_online_player_data.local_clan.is_clan_list_ready = false;
			// Start with invitation senders missing from the roster.
			invite_sender_count = clan_members_list_add_invite_senders(members, member_count);
			if ((long)member_count > 0)
			{
				for (long i = 0; i < (long)member_count; i++)
				{
					s_local_clan_info clan;
					bool valid = local_clan_get(&clan);
					XONLINE_TEAM_MEMBER member;

					online_team_member_get_details(g_online_player_data.clan_members_task_index, &members[i], &member);
					// Skip the controller's account, including guests who share its ID.
					if (!xuid_equal(&member.xuidTeamMember, &user.xuid, false))
					{
						long player_index = record_pool_allocate(g_online_player_data.clan_members_list);
						s_friend_player *player =
							(s_friend_player *)(g_online_player_data.clan_members_list->data +
								(player_index & k_record_pool_index_mask) * sizeof(s_friend_player));
						long reference_index = record_pool_allocate(g_online_player_data.clan_member_reference_data);

						((s_friend_player_reference *)(g_online_player_data.clan_member_reference_data->data +
							(reference_index & k_record_pool_index_mask) *
								sizeof(s_friend_player_reference)))->player_index = player_index;

						clan_list_entry_set(player, (s_online_player const *)&member, i + invite_sender_count);
						// A missing clan or pending invitation hides the rank and clears the clan ID.
						if (valid && !(player->status_flags & k_friend_open_clan_invite_flags))
						{
							word rank[k_ui_text_capacity];
							s_ui_string_buffer format;
							word gamertag[k_friend_name_length];

							rank[0] = 0;
							format.text[0] = 0;
							player->clan_xuid = clan.xuid;
							ascii_string_to_unicode(player->gamertag, gamertag, NUMBEROF(gamertag));
							clan_rank_get_name(player->rank, rank);
							format.load(_player_text_name_and_clan_rank);
							unicode_string_snprintf(player->name, NUMBEROF(player->name), format.text, gamertag, rank);
						}
						else
						{
							ascii_string_to_unicode(player->gamertag, player->name, NUMBEROF(player->name));
							memset(&player->clan_id, 0, sizeof(player->clan_id));
						}
					}
				}
			}
			// Sort the references to the players and leave the empty row last.
			g_online_player_data.local_clan.is_clan_list_ready = true;
			clan_members_list_add_empty_entry();
			clan_members_sort();
			if (status == _online_task_finished)
			{
				online_task_close(g_online_player_data.clan_members_task_index);
				g_online_player_data.clan_members_task_index = NONE;
			}
		}
		else if (status != _online_task_started)
		{
			online_task_close(g_online_player_data.clan_members_task_index);
			g_online_player_data.clan_members_task_index = NONE;
		}
	}
	/* no clan so far: look whether the user has joined one */
	else if (!g_online_player_data.local_clan.valid)
	{
		if (!player_slot_live_tasks_pending(g_online_player_data.controller_index))
		{
			g_online_player_data.local_clan.valid = player_slot_get_clan(g_online_player_data.controller_index,
				&g_online_player_data.local_clan.info);
			if (g_online_player_data.local_clan.valid)
			{
				g_online_player_data.clan_members_time = network_clock_now();
				g_online_player_data.clan_members_task_index =
					online_team_members_enumerate(g_online_player_data.controller_index,
					&g_online_player_data.local_clan.info.xuid);
			}
			else
			{
				record_pool_release_all(g_online_player_data.clan_members_list);
				record_pool_release_all(g_online_player_data.clan_member_reference_data);
				g_online_player_data.local_clan.is_clan_list_ready = false;
				clan_members_list_add_invite_senders(NULL, 0);
				clan_members_list_add_empty_entry();
			}
		}
	}
	/* a clan: look for its members again after a while */
	else
	{
		// The configuration gives seconds and the network clock counts milliseconds.
		long refresh_interval_ms = g_network_configuration.clan_member_refresh_time * 1000;

		if (!player_slot_live_tasks_pending(g_online_player_data.controller_index) &&
			network_clock_elapsed(g_online_player_data.clan_members_time) > refresh_interval_ms)
		{
			g_online_player_data.local_clan.valid = player_slot_get_clan(g_online_player_data.controller_index,
				&g_online_player_data.local_clan.info);
			if (g_online_player_data.local_clan.valid)
			{
				g_online_player_data.clan_members_time = network_clock_now();
				g_online_player_data.clan_members_task_index =
					online_team_members_enumerate(g_online_player_data.controller_index,
					&g_online_player_data.local_clan.info.xuid);
			}
		}
	}
	// A change in list size restarts the presence task for both lists.
	if (g_online_player_data.clan_members_list->actual_count != previous_row_count)
		friends_lists_request_presence();
}

/* Updates presence on the friends and clan lists. Matching results share their state flags.
   The controller's account gets the online flag even without a result.
   Friends add only k_clan_presence_flags. Clan members add all flags and copy the session,
   title and state data. For accounts on just one list, a matching result hides online, voice,
   playing and joinable status if a friend request is pending on the friends list or a clan
   invitation is pending on the clan list.
   Accounts on both lists share the friend's flags plus the clan entry's k_clan_presence_flags
   and use the friend's session, title and state data, even without results. */
// @retail 0x1a3dfe
void friends_lists_update_presence()
{
	if (g_online_player_data.presence_task_index == NONE)
		return;

	long status = online_task_poll(g_online_player_data.presence_task_index);

	if (status == _online_task_has_first_results || status == _online_task_finished)
	{
		XONLINE_PRESENCE friend_presences[k_friends_list_capacity];
		XONLINE_PRESENCE clan_presences[k_clan_members_list_capacity];
		XONLINE_USER user;
		// The counts include the empty row even though the request skips its zero ID.
		long friend_row_count = g_online_player_data.friends_list ? g_online_player_data.friends_list->actual_count : 0;
		long clan_row_count = g_online_player_data.clan_members_list ?
			g_online_player_data.clan_members_list->actual_count : 0;
		long i;

		// The slot supplies a whole XONLINE_USER through a pointer to 32-bit words.
		player_slot_get_online_user(g_online_player_data.controller_index, (dword *)&user);
		if (friend_row_count > 0)
			online_presence_get_latest(g_online_player_data.presence_task_index, k_friends_presence_group, friend_row_count,
				friend_presences);
		if (clan_row_count > 0)
			online_presence_get_latest(g_online_player_data.presence_task_index, k_clan_presence_group, clan_row_count,
				clan_presences);

		/* a user in both groups of results has the state of both */
		for (i = 0; i < friend_row_count; i++)
		{
			for (long j = 0; j < clan_row_count; j++)
			{
				if (xuid_equal(&clan_presences[j].xuid, &friend_presences[i].xuid, false))
				{
					DWORD state = friend_presences[i].dwUserState | clan_presences[j].dwUserState;

					clan_presences[j].dwUserState = state;
					friend_presences[i].dwUserState = state;
				}
			}
		}

		/* Friends keep their session and game from the friends task. */
		if (g_online_player_data.friends_list)
		{
			s_list_item_iterator iterator;

			iterator.iterator.index = NONE;
			iterator.iterator.datum_index = NONE;
			iterator.iterator.data = g_online_player_data.friends_list;
			while (list_item_iterator_next(&iterator))
			{
				s_friend *friend_entry = (s_friend *)iterator.item;

				if (friend_entry->xuid.qwUserID)
				{
					if (xuid_equal(&user.xuid, &friend_entry->xuid, false))
						friend_entry->status_flags |= k_friend_is_online_flag;
					for (long j = 0; j < friend_row_count; j++)
					{
						if (xuid_equal(&friend_entry->xuid, &friend_presences[j].xuid, false))
						{
							friend_entry->status_flags |= friend_presences[j].dwUserState & k_clan_presence_flags;
							if ((friend_entry->status_flags & k_friend_open_request_flags) &&
								!clan_members_list_contains(&friend_entry->xuid))
								friend_entry->status_flags &= ~k_friend_presence_flags;
							break;
						}
					}
				}
			}
		}

		/* Clan members take matching friends' data even with pending requests or invitations. */
		if (g_online_player_data.clan_members_list)
		{
			s_list_item_iterator player_cursor;

			player_cursor.iterator.index = NONE;
			player_cursor.iterator.datum_index = NONE;
			player_cursor.iterator.data = g_online_player_data.clan_members_list;
			while (list_item_iterator_next(&player_cursor))
			{
				s_friend_player *player = (s_friend_player *)player_cursor.item;

				if (player->xuid.qwUserID)
				{
					if (xuid_equal(&user.xuid, &player->xuid, false))
						player->status_flags |= k_friend_is_online_flag;
					for (long j = 0; j < clan_row_count; j++)
					{
						if (xuid_equal(&player->xuid, &clan_presences[j].xuid, false))
						{
							player->status_flags |= clan_presences[j].dwUserState;
							player->session_id = clan_presences[j].SessionID;
							player->title_id = clan_presences[j].dwTitleID;
							player->state_data_size = clan_presences[j].StateDataSize > sizeof(player->state_data) ?
								sizeof(player->state_data) : clan_presences[j].StateDataSize;
							memcpy(player->state_data, clan_presences[j].StateData, player->state_data_size);
							if ((player->status_flags & k_friend_open_clan_invite_flags) &&
								!friends_list_contains(&player->xuid))
								player->status_flags &= ~k_friend_presence_flags;
							break;
						}
					}
					// Both entries use the friend's game and session.
					if (g_online_player_data.friends_list)
					{
						s_list_item_iterator iterator;

						iterator.iterator.index = NONE;
						iterator.iterator.datum_index = NONE;
						iterator.iterator.data = g_online_player_data.friends_list;
						while (list_item_iterator_next(&iterator))
						{
							s_friend *friend_entry = (s_friend *)iterator.item;

							if (xuid_equal(&player->xuid, &friend_entry->xuid, false))
							{
								player->status_flags =
									(player->status_flags & k_clan_presence_flags) | friend_entry->status_flags;
								friend_entry->status_flags = player->status_flags;
								player->session_id = friend_entry->session_id;
								player->title_id = friend_entry->title_id;
								player->state_data_size = friend_entry->state_data_size > sizeof(player->state_data) ?
									sizeof(player->state_data) : friend_entry->state_data_size;
								memcpy(player->state_data, friend_entry->state_data, player->state_data_size);
							}
						}
					}
				}
			}
			// Online players come first among members without pending invitations.
			clan_members_sort();
		}
	}
	else if (status != _online_task_started)
	{
		online_task_close(g_online_player_data.presence_task_index);
		g_online_player_data.presence_task_index = NONE;
	}
}

/* Updates the two lists while the user of the controller is signed in online. */
// @retail 0x1a31ff
void friends_lists_update()
{
	long controller_index = g_online_player_data.controller_index;

	if (controller_index >= 0 && controller_index < k_player_slot_count &&
		TEST_FIELD_BIT(g_player_slots[controller_index].live))
	{
		friends_list_update();
		clan_members_update();
		friends_lists_update_presence();
	}
}
