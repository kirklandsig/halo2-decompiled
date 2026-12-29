// @flags /O1 /Oi /arch:SSE /Gr
/* Builds the friends and clan tabs' player rows and the empty rows that offer an action.
   Start at y_menu_fill_player_row. It gathers the player's online status, pending messages
   and session membership, chooses the status text and icons, then adds the cached appearance
   and level. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "data_array.h"
#include "globals.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "online_y_menu.h"
#include "online_message_entries.h"

#include <string.h>
#include <wchar.h>

#include "online_y_menu_player_row.h"
#include "online_player_status_texts.h"
#include "friends_and_clan_lists.h"
#include "name_buffer.h"
#include "player_slot_online_status.h"
#include "session_local_users.h"
#include "session_lobby.h"
#include "network_voice.h"
#include "party_and_match_sessions.h"
#include "online_friends.h"
#include "online_presence.h"
#include "saved_game_localized_names.h"
#include "unicode_strings.h"
#include "unicode_string_format.h"
#include "settings_and_options_screens.h"
#include "recent_players_cache.h"
#include "player_configuration_appearance.h"
#include "record_pool.h"
#include "widget_item_range.h"
#include "ui_widgets.h"

/* Returns the player's index in the active party or NONE and sets in_party to indicate membership.
   A party that this machine has begun to leave counts as inactive. */
PRIVATE __forceinline long y_menu_find_party_player(XUID const *xuid, bool *in_party)
{
	long result;
	if (network_session_manager_has_active_party() && session_party_has_xuid(xuid))
	{
		*in_party = true;
		result = session_party_find_xuid(xuid);
	}
	else
	{
		*in_party = false;
		result = NONE;
	}
	return result;
}

/* Fills in one row of the friends list (friends is true) or the clan members list: the name, the status
   text and the message, session and voice icons. An empty row holds no player; its text offers an action
   instead, with one text for the friends and two for the clan, depending on whether the user has one. */
// @retail 0x2b2ed4
void __stdcall y_menu_fill_player_row(c_y_menu_list *list, bool friends, bool empty,
	c_ui_widget *item, s_friend *datum)
{
	if (!datum)
	{
		return;
	}
	c_ui_widget *name = item->find_child(_ui_widget_label, _row_label_name, false);
	c_label_widget_base *status = (c_label_widget_base *)item->find_child(_ui_widget_label, _row_label_status, false);
	c_ui_widget *message_icon = item->find_child(_ui_widget_image, _row_image_messages, false);
	c_ui_widget *session_icon = item->find_child(_ui_widget_image, _row_image_session, false);
	c_ui_widget *voice_icon = item->find_child(_ui_widget_image, _row_image_voice, false);
	s_string_buffer display_name;
	display_name.text[0] = 0;
	long message_count = 0;
	bool online, voice_enabled, received_friend_request, sent_friend_request;
	bool received_clan_invite, sent_clan_invite, received_game_invite;
	bool has_waiting_message, sent_game_invite;
	bool in_session, voice_available, voice_disabled, muted;
	bool in_party, is_on_leader_machine, self;

	/* What the player is to the user: requests, messages, the session and the voice. */
	if (empty)
	{
		s_local_clan_info clan_info;
		if (friends)
		{
			display_name.load((c_widget *)list->get_screen(), _player_text_add_friend);
		}
		else if (local_clan_get(&clan_info))
		{
			display_name.load((c_widget *)list->get_screen(), _player_text_invite_player_to_clan);
		}
		else
		{
			display_name.load((c_widget *)list->get_screen(), _player_text_empty_row_without_clan);
		}
		online = false;
		voice_enabled = false;
		received_friend_request = false;
		sent_friend_request = false;
		received_game_invite = false;
		has_waiting_message = false;
		received_clan_invite = false;
		sent_clan_invite = false;
		in_session = false;
		voice_available = false;
		voice_disabled = false;
		muted = false;
		in_party = false;
		is_on_leader_machine = false;
		self = false;
		sent_game_invite = false;
	}
	else
	{
		dword flags = datum->status_flags;
		XONLINE_USER signed_in_user;
		// The slot getter copies the entire account through a dword pointer.
		player_slot_get_online_user(list->get_controller_index(), (dword *)&signed_in_user);
		XUID const *xuid = &datum->xuid;
		self = xuid_equal(xuid, &signed_in_user.xuid, false);
		if (!self)
		{
			/* Counts the messages from the player: all but clan invitations for a friend, all but friend
			   requests for a clan member. */
			long count;
			s_online_message_entry *messages = (s_online_message_entry *)list->get_companion_entries(&count);
			for (long i = 0; i < count; ++i)
			{
				s_online_message_entry *entry = &messages[i];
				XUID const *other = NULL;
				if (entry)
				{
					// The inbox stores an XUID as two halves of the account ID followed by the flags.
					other = (XUID const *)&entry->sender;
				}
				if (xuid_equal(xuid, other, false))
				{
					dword entry_flags = entry->flags;
					if ((friends && !(bool)((entry_flags >> _message_flag_clan_invite_bit) & 1)) ||
						(!friends && !(bool)((entry_flags >> _message_flag_friend_request_bit) & 1)))
					{
						flags |= 1 << _friend_flag_has_message_bit;
						++message_count;
					}
				}
			}
		}
		name_buffer_set((s_name_buffer *)display_name.text, (wchar_t *)datum->name);
		// A player can have requests on both tabs.
		received_friend_request = (bool)((flags >> _friend_flag_received_friend_request_bit) & 1);
		sent_friend_request = (bool)((flags >> _friend_flag_sent_friend_request_bit) & 1);
		received_clan_invite = (bool)((flags >> _friend_flag_received_clan_invite_bit) & 1);
		sent_clan_invite = (bool)((flags >> _friend_flag_sent_clan_invite_bit) & 1);
		in_session = network_session_interface_has_user(xuid);
		long player = in_session ? session_active_find_xuid(xuid) : NONE;
		long local = voice_find_player(list->controller_index);
		voice_available = player != NONE ? voice_player_can_talk(player) : false;
		voice_disabled = !voice_available || (player != NONE ? voice_player_has_disabled_voice(player) : false);
		muted = player != NONE && local != NONE ? voice_player_is_muted(local, player) : false;
		long party_player_index = y_menu_find_party_player(xuid, &in_party);
		is_on_leader_machine = party_player_index != NONE && in_party && session_leader_has_player(party_player_index);
		// Pending requests on this list hide the player's online status.
		bool allowed = friends ? !sent_friend_request && !received_friend_request :
			!sent_clan_invite && !received_clan_invite;
		online = allowed && (flags & (1 << _friend_flag_online_bit));
		voice_enabled = online && (flags & (1 << _friend_flag_has_voice_bit));
		received_game_invite = online && (flags & (1 << _friend_flag_received_game_invite_bit));
		has_waiting_message = allowed && (flags & (1 << _friend_flag_has_message_bit));
		sent_game_invite = allowed && (flags & (1 << _friend_flag_sent_game_invite_bit));
	}
	if (name)
	{
		name->widget_get_text()->set_text(display_name.text);
	}

	/* The status text. */
	if (status)
	{
		s_string_buffer status_text;
		status_text.text[0] = 0;
		status->is_visible = (!empty && !self) ? true : false;
		long text = NONE;
		// Incoming requests take priority over the player's activity.
		if (received_friend_request && friends)
		{
			text = _player_text_received_friend_request;
		}
		else if (received_clan_invite && !friends)
		{
			text = _player_text_received_clan_invite;
		}
		else if (received_game_invite && message_count > 0)
		{
			XONLINE_FRIEND friend_;
			friend_get_online_friend(datum, &friend_);
			if (online_friend_is_in_this_title(&friend_))
			{
				text = _player_text_invite_from_this_title;
			}
			else
			{
				text = _player_text_invite_from_other_title;
			}
		}
		else if (sent_clan_invite && !friends)
		{
			text = _player_text_sent_clan_invite;
		}
		else if (sent_friend_request && friends)
		{
			text = _player_text_sent_friend_request;
		}
		else if (online)
		{
			/* An online player: what the player does in this game, or the current or last title. */
			word title[k_ui_text_capacity];
			s_string_buffer suffix;
			title[0] = 0;
			suffix.text[0] = 0;
			XONLINE_FRIEND friend_;
			friend_get_online_friend(datum, &friend_);
			online_friend_get_title_name(&friend_, (wchar_t *)title, k_ui_text_capacity);
			s_friend_presence_status presence;
			bool known = online_friend_get_presence_status(&friend_, &presence);
			if (online_title_is_this_title(friend_.dwTitleID) && known)
			{
				/* In this game: whose session the player is in, or whether one could join the player. */
				XNKID zero = {0};
				bool can_join = memcmp(&friend_.sessionID, &zero, sizeof(zero)) != 0 &&
					(datum->status_flags & (1 << _friend_flag_joinable_bit)) && !in_party;
				if (is_on_leader_machine)
				{
					status_text.load((c_widget *)list->get_screen(), _player_text_same_leader_machine);
				}
				else if (in_party)
				{
					status_text.load((c_widget *)list->get_screen(), _player_text_in_your_party);
				}
				else if (in_session)
				{
					status_text.load((c_widget *)list->get_screen(), _player_text_in_your_session);
				}
				else if (presence.state == _friend_presence_in_menus)
				{
					// Without a party the privacy is _friend_lobby_none, which is zero. Closed and invitation-only
					// lobbies show their restrictions.
					if (presence.lobby_privacy)
					{
						status_text.load((c_widget *)list->get_screen(), _player_text_in_lobby);
						switch (presence.lobby_privacy)
						{
						case _friend_lobby_invite_only:
							suffix.load((c_widget *)list->get_screen(), _player_text_invite_only);
							unicode_string_append(status_text.text, suffix.text, k_ui_text_capacity);
							status_text.text[k_ui_text_capacity - 1] = 0;
							break;
						case _friend_lobby_closed:
							suffix.load((c_widget *)list->get_screen(), _player_text_closed);
							unicode_string_append(status_text.text, suffix.text, k_ui_text_capacity);
							status_text.text[k_ui_text_capacity - 1] = 0;
							break;
						default:
							if (!can_join)
							{
								suffix.load((c_widget *)list->get_screen(), _player_text_not_joinable);
								unicode_string_append(status_text.text, suffix.text, k_ui_text_capacity);
								status_text.text[k_ui_text_capacity - 1] = 0;
							}
							else
							{
								suffix.load((c_widget *)list->get_screen(), _player_text_joinable);
								unicode_string_append(status_text.text, suffix.text, k_ui_text_capacity);
								status_text.text[k_ui_text_capacity - 1] = 0;
							}
							break;
						}
					}
					else
					{
						status_text.load((c_widget *)list->get_screen(), _player_text_in_menus);
						suffix.load((c_widget *)list->get_screen(), _player_text_not_joinable);
						unicode_string_append(status_text.text, suffix.text, k_ui_text_capacity);
						status_text.text[k_ui_text_capacity - 1] = 0;
					}
				}
				else if (presence.state == _friend_presence_in_campaign)
				{
					status_text.load((c_widget *)list->get_screen(), _player_text_in_campaign);
					suffix.load((c_widget *)list->get_screen(), _player_text_not_joinable);
					unicode_string_append(status_text.text, suffix.text, k_ui_text_capacity);
					status_text.text[k_ui_text_capacity - 1] = 0;
				}
				else if (presence.multiplayer_mode == _friend_plays_without_hopper)
				{
					// Custom games use the same privacy rules as lobbies.
					status_text.load((c_widget *)list->get_screen(), _player_text_in_multiplayer_game);
					switch (presence.lobby_privacy)
					{
					case _friend_lobby_invite_only:
						suffix.load((c_widget *)list->get_screen(), _player_text_invite_only);
						unicode_string_append(status_text.text, suffix.text, k_ui_text_capacity);
						status_text.text[k_ui_text_capacity - 1] = 0;
						break;
					case _friend_lobby_closed:
						suffix.load((c_widget *)list->get_screen(), _player_text_closed);
						unicode_string_append(status_text.text, suffix.text, k_ui_text_capacity);
						status_text.text[k_ui_text_capacity - 1] = 0;
						break;
					default:
						if (can_join)
						{
							suffix.load((c_widget *)list->get_screen(), _player_text_joinable);
							unicode_string_append(status_text.text, suffix.text, k_ui_text_capacity);
							status_text.text[k_ui_text_capacity - 1] = 0;
						}
						else
						{
							suffix.load((c_widget *)list->get_screen(), _player_text_not_joinable);
							unicode_string_append(status_text.text, suffix.text, k_ui_text_capacity);
							status_text.text[k_ui_text_capacity - 1] = 0;
						}
						break;
					}
				}
				else if (presence.multiplayer_mode == _friend_plays_in_limited_hopper ||
					presence.multiplayer_mode == _friend_plays_in_open_hopper)
				{
					// Both kinds of playlist show the game as unjoinable.
					status_text.load((c_widget *)list->get_screen(), _player_text_in_hopper_game);
					suffix.load((c_widget *)list->get_screen(), _player_text_not_joinable);
					unicode_string_append(status_text.text, suffix.text, k_ui_text_capacity);
					status_text.text[k_ui_text_capacity - 1] = 0;
				}
				else
				{
					status_text.load((c_widget *)list->get_screen(), _player_text_no_activity);
				}
			}
			else if (known && (long)unicode_string_length_bounded(title) > 0)
			{
				// Recognized presence needs this game's publisher and signature, so another title could get here.
				suffix.load((c_widget *)list->get_screen(), _player_text_last_title);
				unicode_string_format(status_text.text, suffix.text, title);
				switch (presence.state)
				{
				case _friend_presence_in_menus:
					suffix.load((c_widget *)list->get_screen(), _player_text_last_in_menus);
					unicode_string_append(status_text.text, suffix.text, k_ui_text_capacity);
					status_text.text[k_ui_text_capacity - 1] = 0;
					break;
				case _friend_presence_unused_2:
					suffix.load((c_widget *)list->get_screen(), _player_text_last_unused_2);
					unicode_string_append(status_text.text, suffix.text, k_ui_text_capacity);
					status_text.text[k_ui_text_capacity - 1] = 0;
					break;
				case _friend_presence_unused_3:
					suffix.load((c_widget *)list->get_screen(), _player_text_last_unused_3);
					unicode_string_append(status_text.text, suffix.text, k_ui_text_capacity);
					status_text.text[k_ui_text_capacity - 1] = 0;
					break;
				case _friend_presence_unused_4:
					suffix.load((c_widget *)list->get_screen(), _player_text_last_unused_4);
					unicode_string_append(status_text.text, suffix.text, k_ui_text_capacity);
					status_text.text[k_ui_text_capacity - 1] = 0;
					break;
				case _friend_presence_in_campaign:
					suffix.load((c_widget *)list->get_screen(), _player_text_last_in_campaign);
					unicode_string_append(status_text.text, suffix.text, k_ui_text_capacity);
					status_text.text[k_ui_text_capacity - 1] = 0;
					break;
				case _friend_presence_in_multiplayer:
					suffix.load((c_widget *)list->get_screen(), _player_text_last_in_multiplayer);
					unicode_string_append(status_text.text, suffix.text, k_ui_text_capacity);
					status_text.text[k_ui_text_capacity - 1] = 0;
					break;
				}
			}
			else if ((long)unicode_string_length_bounded(title) > 0)
			{
				// The playing flag distinguishes the current game from the last.
				if ((bool)((datum->status_flags >> _friend_flag_playing_bit) & 1))
				{
					suffix.load((c_widget *)list->get_screen(), _player_text_playing_title);
				}
				else
				{
					suffix.load((c_widget *)list->get_screen(), _player_text_last_title);
				}
				unicode_string_format(status_text.text, suffix.text, title);
			}
			else
			{
				text = _player_text_no_activity;
			}
		}
		else
		{
			text = _player_text_offline;
		}
		if (text != NONE)
		{
			status->widget_text_set_from_screen(text);
		}
		else
		{
			status->widget_get_text()->set_text(status_text.text);
		}
	}

	/* The message icon. It shows a number of messages, a single message, a request or an invitation.
	   Two or more messages take priority over individual requests. A game invitation changes the icon.
	   Counts of ten or more share one frame for each case. */
	if (message_icon)
	{
		if (self)
		{
			message_icon->is_visible = false;
		}
		else if (message_count >= k_first_many_messages)
		{
			message_icon->is_visible = true;
			if (received_game_invite)
			{
				bitmap_widget_set_frame((c_ui_image *)message_icon, _message_frame_many_messages_with_invite);
			}
			else
			{
				bitmap_widget_set_frame((c_ui_image *)message_icon, _message_frame_many_messages);
			}
		}
		else if (message_count > 1)
		{
			message_icon->is_visible = true;
			if (received_game_invite)
			{
				bitmap_widget_set_frame((c_ui_image *)message_icon,
					(short)(message_count + k_message_frame_invite_count_offset));
			}
			else
			{
				bitmap_widget_set_frame((c_ui_image *)message_icon,
					(short)(message_count + k_message_frame_count_offset));
			}
		}
		// With fewer than two messages, incoming requests take priority.
		else if ((received_clan_invite && !friends) || (received_friend_request && friends))
		{
			message_icon->is_visible = true;
			bitmap_widget_set_frame((c_ui_image *)message_icon, _message_frame_received_request);
		}
		else if (received_game_invite && message_count > 0)
		{
			message_icon->is_visible = true;
			bitmap_widget_set_frame((c_ui_image *)message_icon, _message_frame_game_invite);
		}
		else if (has_waiting_message)
		{
			message_icon->is_visible = true;
			bitmap_widget_set_frame((c_ui_image *)message_icon, _message_frame_one_message);
		}
		else if ((sent_clan_invite && !friends) || (sent_friend_request && friends))
		{
			message_icon->is_visible = true;
			bitmap_widget_set_frame((c_ui_image *)message_icon, _message_frame_sent_request);
		}
		else if (sent_game_invite)
		{
			message_icon->is_visible = true;
			bitmap_widget_set_frame((c_ui_image *)message_icon, _message_frame_sent_game_invite);
		}
		else
		{
			message_icon->is_visible = false;
		}
	}

	/* The session icon. */
	if (session_icon)
	{
		if (online)
		{
			session_icon->is_visible = true;
			if (is_on_leader_machine)
			{
				bitmap_widget_set_frame((c_ui_image *)session_icon, _session_frame_on_leader_machine);
			}
			else if (in_party)
			{
				bitmap_widget_set_frame((c_ui_image *)session_icon, _session_frame_in_party);
			}
			else
			{
				bitmap_widget_set_frame((c_ui_image *)session_icon, _session_frame_online);
			}
		}
		else
		{
			session_icon->is_visible = false;
		}
	}

	/* The voice icon. */
	if (voice_icon)
	{
		// Session voice settings override the online voice icon.
		if (in_session)
		{
			if (muted)
			{
				voice_icon->is_visible = true;
				bitmap_widget_set_frame((c_ui_image *)voice_icon, _voice_frame_muted);
			}
			else if (voice_disabled)
			{
				voice_icon->is_visible = true;
				bitmap_widget_set_frame((c_ui_image *)voice_icon, _voice_frame_cannot_talk);
			}
			else if (voice_available)
			{
				voice_icon->is_visible = true;
				bitmap_widget_set_frame((c_ui_image *)voice_icon, _voice_frame_can_talk);
			}
			else
			{
				voice_icon->is_visible = false;
			}
		}
		else if (voice_enabled)
		{
			voice_icon->is_visible = true;
			bitmap_widget_set_frame((c_ui_image *)voice_icon, _voice_frame_can_talk);
		}
		else
		{
			voice_icon->is_visible = false;
		}
	}

	/* The player's emblem and level. The lookup adds missing players to the cache. */
	s_recent_player player;
	s_widget_item row_contents;
	dword appearance_words[k_ui_appearance_words];
	row_contents.flags = 0;
	player_configuration_cache_get_player((s_cached_player_identity *)&datum->xuid, &player);
	// The converter copies colors, model and emblem through its own view of the appearance.
	player_configuration_get_appearance((s_player_appearance_output *)appearance_words, &player);
	widget_item_set_value_range(empty ? NONE : player.highest_level, &row_contents);
	memcpy(row_contents.appearance, appearance_words, sizeof(appearance_words));
	row_contents.flags |= k_widget_item_has_appearance_flag;
	row_contents.display_text = 0;
	row_contents.flags |= k_widget_item_has_text_flag;
	widget_populate_item_groups(&row_contents, item, 1);
}
