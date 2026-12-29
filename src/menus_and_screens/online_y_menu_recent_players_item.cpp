// @flags /O1 /Oi /arch:SSE /Gr
/* Shows a recent player's cached name and appearance alongside current session, voice and invitation
   information on the online Y menu. */

#include "base_definitions.h"
#include <string.h>
#include "data_array.h"
#include "screen_widgets.h"
#include "online_y_menu.h"
#include "online_player_status_texts.h"
#include "settings_and_options_screens.h"
#include "friends_and_clan_lists.h"
#include "online_friends.h"
#include "online_y_menu_lists.h"

#include <wchar.h>
#include "session_local_users.h"
#include "name_buffer.h"
#include "session_lobby.h"
#include "network_voice.h"
#include "player_configuration_appearance.h"
#include "widget_item_range.h"
#include "ui_widgets.h"
#include "record_pool.h"

/* Tells whether the recent players tab is the open one (settings_and_options_screens.cpp). */
inline __declspec(noinline) long y_menu_recent_players_list_is_current(c_online_y_menu_screen *screen);

/* Fills in a recent player's row, only while the tab shows. The session icon needs the player to be in the
   user's session. */
// @retail 0x2b3a9d
void c_y_menu_recent_players_list::bind_item_row(c_ui_widget *item, long unused)
{
	// The Y menu is three parents above this list, past the tab and the tab bar.
	if (!(byte)y_menu_recent_players_list_is_current((c_online_y_menu_screen *)parent->parent->parent) || !data)
		return;
	c_ui_widget *name = item->find_child(_ui_widget_label, _row_label_name, false);
	c_label_widget_base *status = (c_label_widget_base *)item->find_child(_ui_widget_label, _row_label_status, false);
	c_ui_widget *invite = item->find_child(_ui_widget_image, _row_image_messages, false);
	c_ui_widget *session = item->find_child(_ui_widget_image, _row_image_session, false);
	c_ui_widget *voice = item->find_child(_ui_widget_image, _row_image_voice, false);
	long datum_index = widget_as_list_row(item)->datum_index;
	if (datum_index != NONE)
	{
		/* Who the player is, and whether the player is in the user's session and can talk. */
		s_recent_player_datum *datum = &((s_recent_player_datum *)data->data)[datum_index & k_record_pool_index_mask];
		byte zero[sizeof(XUID)] = { 0 };
		word display_name[k_ui_text_capacity];
		display_name[0] = 0;
		bool has_identifier = memcmp(&datum->player.identity, zero, sizeof(zero)) != 0;
		// The cache and the inbox each store the account ID and flags in XUID order.
		XUID const *xuid = (XUID const *)&datum->player.identity;
		bool in_session = false;
		dword friend_flags = 0;
		if (has_identifier)
		{
			name_buffer_set((s_name_buffer *)display_name, (wchar_t const *)datum->player.name);
			in_session = network_session_interface_has_user(xuid);
			friend_flags = friend_get_flags(xuid);
		}
		else
		{
			wcsncpy((wchar_t *)display_name, L"", k_ui_text_capacity - 1);
			display_name[k_ui_text_capacity - 1] = 0;
		}
		long player = in_session ? session_active_find_xuid(xuid) : NONE;
		long local_player = voice_find_player(controller_index);
		bool has_voice = player != NONE ? voice_player_can_talk(player) : false;
		bool unavailable = !has_voice || (player != NONE ? voice_player_has_disabled_voice(player) : false);
		bool muted = player != NONE && local_player != NONE ? voice_player_is_muted(local_player, player) : false;
		bool speaking = player != NONE ? voice_player_is_speaking(player) : false;

		/* A game invitation from the player goes before a friend request that the user sent. */
		bool has_game_invite = false;
		bool is_in_party = false;
		bool is_on_leader_machine = false;
		bool has_sent_friend_request = (friend_flags >> _friend_flag_sent_friend_request_bit) & 1;
		if (in_session)
		{
			is_in_party = session_party_has_xuid(xuid);
			if (is_in_party)
			{
				long player_index = session_party_find_xuid(xuid);
				if (player_index != NONE && session_leader_has_player(player_index))
					is_on_leader_machine = true;
			}
		}
		c_online_y_menu_screen *screen = (c_online_y_menu_screen *)parent->parent->parent;
		long count = screen->message_count;
		s_online_message_entry *messages = screen->messages;
		for (long i = 0; i < count; ++i)
		{
			s_online_message_entry *message = &messages[i];
			XUID const *sender = 0;
			if (message)
				sender = (XUID const *)&message->sender;
			if (xuid_equal(xuid, sender, false) && (message->flags & _online_message_game_invite_flag))
			{
				has_game_invite = true;
				break;
			}
		}

		/* The texts and the icons. */
		if (name)
			name->widget_get_text()->set_text(display_name);
		// An invitation takes precedence over the player's party status.
		if (status)
		{
			if (has_game_invite)
				status->widget_text_set_from_screen(_player_text_invite_from_this_title);
			else if (is_on_leader_machine)
				status->widget_text_set_from_screen(_player_text_same_leader_machine);
			else if (is_in_party)
				status->widget_text_set_from_screen(_player_text_in_your_party);
			else if (in_session)
				status->widget_text_set_from_screen(_player_text_in_your_session);
			else
				status->widget_text_set_from_screen(_player_text_recent_player);
		}
		// A muted player keeps the mute icon even while speaking.
		if (voice)
		{
			if (in_session && muted)
			{
				voice->is_visible = true;
				bitmap_widget_set_frame((c_ui_image *)voice, _voice_frame_muted);
			}
			else if (in_session && speaking)
			{
				voice->is_visible = true;
				bitmap_widget_set_frame((c_ui_image *)voice, _voice_frame_speaking);
			}
			else if (in_session && unavailable)
			{
				voice->is_visible = true;
				bitmap_widget_set_frame((c_ui_image *)voice, _voice_frame_cannot_talk);
			}
			else if (in_session && has_voice)
			{
				voice->is_visible = true;
				bitmap_widget_set_frame((c_ui_image *)voice, _voice_frame_can_talk);
			}
			else
				voice->is_visible = false;
		}
		// The session icon distinguishes players on the party leader's console, other party members
		// and players in the session but outside the party.
		if (session)
		{
			if (is_in_party)
			{
				session->is_visible = true;
				if (is_on_leader_machine)
					bitmap_widget_set_frame((c_ui_image *)session, _session_frame_on_leader_machine);
				else
					bitmap_widget_set_frame((c_ui_image *)session, _session_frame_in_party);
			}
			else if (in_session)
			{
				session->is_visible = true;
				bitmap_widget_set_frame((c_ui_image *)session, _session_frame_online);
			}
			else
				session->is_visible = false;
		}
		if (invite)
		{
			if (has_game_invite)
			{
				invite->is_visible = true;
				bitmap_widget_set_frame((c_ui_image *)invite, _message_frame_game_invite);
			}
			else if (has_sent_friend_request)
			{
				invite->is_visible = true;
				bitmap_widget_set_frame((c_ui_image *)invite, _message_frame_sent_request);
			}
			else
				invite->is_visible = false;
		}

		/* The name, the emblem and the level. */
		s_widget_item layout;
		if (has_identifier)
		{
			dword appearance_words[k_ui_appearance_words];
			// The converter copies colors, model and emblem through its own view of the appearance.
			player_configuration_get_appearance((s_player_appearance_output *)appearance_words, &datum->player);
			widget_item_set_value_range(datum->player.highest_level, &layout);
			word *name_text = datum->player.name;
			memcpy(layout.appearance, appearance_words, sizeof(appearance_words));
			layout.flags |= k_widget_item_has_appearance_flag;
			layout.display_text = (long)name_text;
			layout.flags |= k_widget_item_has_text_flag;
		}
		else
		{
			layout.shows_placeholder = true;
			layout.flags = k_widget_item_has_placeholder_flag;
		}
		widget_populate_item_groups(&layout, item, 1);
	}
	else
		widget_populate_item_groups(0, item, 0);
}
