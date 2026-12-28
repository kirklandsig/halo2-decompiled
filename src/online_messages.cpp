// @flags /O2 /Ob1 /Gr
/* Lists, reads and deletes online messages for the inbox. Sends plain messages, friend requests and
   invitations to games or clans. Start at online_messages_enumerate for the inbox and at
   online_message_send_to_users or online_message_send_to_gamertag at the end for sending.
   A draft is an outgoing message held in an s_online_message_block (online_message_entries.h). The comments
   here call it the draft or the block. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include <wchar.h>
#include "online_tasks.h"
#include "online_message_entries.h"
#include "loop_allocator.h"
#include "globals.h"
#include "network_session_records.h"
#include "party_and_match_sessions.h"
#include "dialog_screens.h"
#include "online_task_screen.h"
#include "online_messages.h"
#include "online_y_menu_selected_player.h"
#include "online_task_results.h"
#include "online_teams.h"
#include "online_message_entry.h"
#include "ui_heap_setup.h"
#include "session_local_users.h"
#include "player_slots.h"
#include "window_manager.h"
#include "local_clan_info.h"
#include "friends_and_clan_lists.h"

/* The property is a file stored apart from the message, which has to be downloaded. */
#define k_online_error_property_stored_apart 0x80155a02

enum
{
	k_plain_message_lifetime_minutes = 14 * 24 * 60,
	k_voice_property_count = 3,    /* recording, format and duration */
	k_text_property_count = 2      /* text and language */
};

// Copies the user's inbox summaries into entries, which must have room for k_maximum_messages.
// The count is output only. It stays zero if the service is unavailable.
// online_message_details starts reading the contents of an individual message.
// @retail 0x8e750 standard
void __stdcall online_messages_enumerate(DWORD controller_index, s_online_message_entry *entries, long *count)
{
	XONLINE_MSG_SUMMARY summaries[k_maximum_messages];
	DWORD summary_count;

	*count = 0;
	if (online_logon_connected() && SUCCEEDED(XOnlineMessageEnumerate(controller_index, summaries, &summary_count)))
	{
		// The service summary view splits the sender and context IDs into 32-bit halves.
		for (DWORD i = 0; i < summary_count; i++)
			online_message_entry_from_summary((s_online_message_service_summary *)&summaries[i], &entries[i]);
		*count = summary_count;
	}
}

// Tells whether the user has a message from the sender that qualifies for the selected player's menu.
// Friends excludes clan invitations, Clan excludes friend requests, and Recent Players and Postgame
// require a game invitation. The default mode excludes both friend requests and clan invitations.
// @retail 0x8e7e0
bool online_messages_find_from(const XUID *sender, DWORD controller_index, long mode)
{
	bool found = false;
	s_online_message_entry entries[k_maximum_messages];
	long count = k_maximum_messages;

	online_messages_enumerate(controller_index, entries, &count);
	for (long i = 0; i < count; i++)
	{
		s_online_message_entry *entry = &entries[i];
		// The first two longs form the 64-bit account ID in an Xbox user ID (XUID).
		// The third holds flags, including the guest number, which this search ignores.
		if (((XUID const *)&entry->sender)->qwUserID == sender->qwUserID &&
			(mode == _selected_player_friend || !TEST_FIELD_BIT(entry->flag_bits.is_friend_request)) &&
			(mode == _selected_player_clan_member || !TEST_FIELD_BIT(entry->flag_bits.is_clan_invite)) &&
			(mode != _selected_player_recent && mode != _selected_player_postgame ||
				TEST_FIELD_BIT(entry->flag_bits.is_game_invite)))
		{
			found = true;
			break;
		}
	}
	return found;
}

// Tells whether the user has received a friend request from the sender.
// @retail 0x8e890
bool online_messages_has_friend_request_from(const XUID *sender, DWORD controller_index)
{
	bool found = false;
	s_online_message_entry entries[k_maximum_messages];
	long count = k_maximum_messages;

	online_messages_enumerate(controller_index, entries, &count);
	for (long i = 0; i < count; i++)
	{
		// The first two longs hold the account ID. Guest flags do not affect this test.
		if (((XUID const *)&entries[i].sender)->qwUserID == sender->qwUserID &&
			TEST_FIELD_BIT(entries[i].flag_bits.is_friend_request))
		{
			found = true;
			break;
		}
	}
	return found;
}

// Deletes a received message and, if asked to, blocks its sender.
// @retail 0x8e920
void online_message_delete(DWORD controller_index, DWORD message_id, bool block_sender)
{
	if (online_logon_connected())
		XOnlineMessageDelete(controller_index, message_id, block_sender);
}

// Starts reading the contents of a message, which also marks it as read. Returns the task, or NONE.
// @retail 0x8e950
long online_message_details(DWORD controller_index, const s_online_message_entry *entry)
{
	long task_index = online_task_new_if_logged_on();

	if (task_index != NONE)
	{
		s_online_operation_record *task = online_task_try_get(task_index);
		if (task)
		{
			if (SUCCEEDED(XOnlineMessageDetails(controller_index, entry->message_id, XONLINE_MSG_FLAG_READ, 0, NULL,
				(PXONLINETASK_HANDLE)&task->handle)))
			{
				task->flags = _online_task_started_flag;
				task->type = _online_task_type_message_details;
				task->controller_index = controller_index;
			}
			else
			{
				online_task_close(task_index);
				task_index = NONE;
			}
		}
	}
	return task_index;
}

// Reads an e_online_message_property from the finished details task and returns true on success.
// Clears the buffer before reading. For a property that is stored apart from the message, returns false, sets
// stored_apart and writes its size in bytes to stored_size.
// @retail 0x8e9e0
bool online_message_details_get_property(long task_index, long property, void *buffer, DWORD size, bool *stored_apart,
	DWORD *stored_size)
{
	bool read_property = false;

	if (size > 0)
		memset(buffer, 0, size);
	*stored_apart = false;
	*stored_size = 0;

	s_online_operation_record *task = online_task_try_get(task_index);
	if (task && online_logon_connected())
	{
		HRESULT hr = XOnlineMessageDetailsGetResultsProperty((XONLINETASK_HANDLE)task->handle,
			(WORD)online_message_get_details_tag(property), size, buffer, &size, NULL);
		read_property = SUCCEEDED(hr);
		if (!read_property && hr == k_online_error_property_stored_apart)
		{
			*stored_apart = true;
			*stored_size = size;
		}
	}
	return read_property;
}

// Starts downloading a property that is stored apart from the message, such as its voice recording. The details
// task must already have finished successfully. This function does not wait for it. Returns the task, or NONE if
// no download starts.
// @retail 0x8eab0
long online_message_download_attachment(long details_task_index, long property, void *buffer, DWORD size)
{
	long task_index = NONE;

	if (online_task_poll(details_task_index) == _online_task_finished)
	{
		s_online_operation_record *message_request = online_task_from_index(details_task_index);
		if (message_request && online_logon_connected())
		{
			task_index = online_task_new_if_logged_on();
			s_online_operation_record *task = online_task_from_index(task_index);
			if (task)
			{
				if (SUCCEEDED(XOnlineMessageDownloadAttachmentToMemory((XONLINETASK_HANDLE)message_request->handle,
					(WORD)online_message_get_details_tag(property), (PBYTE)buffer, size, NULL,
					(PXONLINETASK_HANDLE)&task->handle)))
				{
					long request_controller = message_request->controller_index;
					task->flags = _online_task_started_flag;
					task->type = _online_task_type_message_attachment;
					task->controller_index = request_controller;
				}
				else
				{
					online_task_close(task_index);
					task_index = NONE;
				}
			}
		}
	}
	return task_index;
}

// Returns true if the service supplies the attachment and both byte counts after the download finishes.
// The counts give the bytes received and the total size. The attachment and both counts stay empty
// until the download finishes.
// @retail 0x8eb50
bool online_message_download_get_results(long task_index, DWORD *received_size, BYTE **attachment, DWORD *total_size)
{
	*attachment = 0;
	*received_size = 0;
	*total_size = 0;
	if (online_task_poll(task_index) == _online_task_finished)
	{
		s_online_operation_record *task = online_task_from_index(task_index);
		if (task && online_logon_connected() &&
			SUCCEEDED(XOnlineMessageDownloadAttachmentToMemoryGetResults((XONLINETASK_HANDLE)task->handle, attachment,
				received_size, total_size)))
		{
			return true;
		}
	}
	return false;
}

// Closes the send task and deactivates the block without freeing it. Clears the text and voice reference
// but keeps the message handle if the service fails to destroy it.
// @retail 0x8eee0
void online_message_block_reset(s_online_message_block *block)
{
	if (block->send_task_index != NONE)
	{
		online_task_close(block->send_task_index);
		block->send_task_index = NONE;
	}
	XONLINE_MSG_HANDLE message = (XONLINE_MSG_HANDLE)block->outgoing_message;
	if (message && message != (XONLINE_MSG_HANDLE)NONE && SUCCEEDED(XOnlineMessageDestroy(message)))
		block->outgoing_message = 0;
	block->message_text[0] = 0;
	block->voice_recording = 0;
	block->active = false;
}

/* Sets the text of a message being written, cut to what fits. */
// @retail 0x8ef40
void online_message_block_set_text(s_online_message_block *block, const wchar_t *text)
{
	wchar_t *block_text = (wchar_t *)block->message_text;
	wcsncpy(block_text, text, k_online_message_text_length - 1);
	block_text[k_online_message_text_length - 1] = 0;
}

// Attaches a voice recording to the draft without copying it. The size is in bytes and the duration
// in milliseconds. A recording that fills or exceeds the buffer leaves the previous one in place.
// @retail 0x8ef60
void online_message_block_set_voice(s_online_message_block *block, long voice_size, long voice_recording,
	long voice_duration)
{
	if (k_voice_mail_capacity > voice_size)
	{
		block->voice_recording = (long)voice_recording;
		block->voice_size = voice_size;
		block->voice_duration = voice_duration;
	}
}

/* Gets the service's tag of an e_online_message_property that can be written, or NONE. */
// @retail 0x8f3f0
long online_message_property_get_tag(long property)
{
	switch (property)
	{
	case _message_property_voice_mail:
		return _message_property_tag_voice_mail;
	case _message_property_voice_format:
		return _message_property_tag_voice_format;
	case _message_property_voice_duration:
		return _message_property_tag_voice_duration;
	case _message_property_text:
		return _message_property_tag_text;
	case _message_property_text_language:
		return _message_property_tag_text_language;
	case _message_property_session_id:
		return _message_property_tag_session_id;
	case _message_property_clan_name:
		return _message_property_tag_clan_name;
	default:
		return NONE;
	}
}

// Tells whether a property may have this size. The text and the clan name are 16-bit characters, so their
// size must be even.
// @retail 0x8f450
bool online_message_property_size_valid(long property, DWORD size)
{
	bool valid;

	switch (property)
	{
	case _message_property_voice_mail:
		valid = size > 0;
		break;
	case _message_property_voice_format:
		valid = size == sizeof(word);
		break;
	case _message_property_voice_duration:
		valid = size == sizeof(long);
		break;
	case _message_property_text:
		valid = size > 0 && !(size & 1);
		break;
	case _message_property_text_language:
		valid = size == sizeof(long);
		break;
	case _message_property_session_id:
		valid = size == sizeof(s_session_id);
		break;
	case _message_property_clan_name:
		valid = size > 0 && !(size & 1);
		break;
	default:
		valid = false;
		break;
	}
	return valid;
}

// Sets a property of the outgoing message. An unknown property or a wrong size fails the draft.
// Ignores the return value of XOnlineMessageSetProperty.
// @retail 0x8f4b0
void online_message_block_set_property(s_online_message_block *block, long property, const void *contents, DWORD size)
{
	long tag = online_message_property_get_tag(property);

	if (tag == NONE)
		block->send_state = _online_message_failed;
	else if (!online_message_property_size_valid(property, size))
		block->send_state = _online_message_failed;
	else if (online_logon_connected())
		XOnlineMessageSetProperty((XONLINE_MSG_HANDLE)block->outgoing_message, (WORD)tag, size, contents, 0);
}

/* Gives a memory block back to its allocator. This is loop_free, written out here as the original inlines it. */
static inline void loop_free_inline(s_loop_allocator *loop, void **pointer)
{
	s_loop_block *block = (s_loop_block *)*pointer - 1;

	loop->free += block->size;
	if (block->previous)
	{
		block->previous->next = block->next;
	}
	else
	{
		loop->first = block->next;
	}
	if (block->next)
	{
		block->next->previous = block->previous;
	}
	else
	{
		loop->last = block->previous;
	}
}

/* Gives a block back to the user interface's heap. This is user_interface_memory_pool_return_block, written out too. */
static inline void user_interface_free_inline(void *pointer)
{
	loop_free_inline(g_ui_heap, &pointer);
}

/* Frees a message block on the user interface's heap, where it was allocated.
   Resets the block first if it is active. The caller must stop using it. */
// @retail 0x8fa30
void online_message_block_free(s_online_message_block *block)
{
	if (block->active)
		online_message_block_reset(block);
	user_interface_free_inline(block);
}

/* Forgets the cached clan details. This is clan_identity_cache_clear, written out here as the original inlines it. */
static inline void local_clan_clear(void)
{
	g_online_player_data.local_clan.valid = false;
	memset(&g_online_player_data.local_clan.info, 0, sizeof(g_online_player_data.local_clan.info));
}

/* Stops polling and releases the task so the wait screen closes on its next update.
   This is online_task_screen_finish, written out too. */
static inline void online_task_screen_finish_inline(c_online_task_screen *screen)
{
	screen->poll_task = 0;
	online_task_screen_dispose_task(screen);
}

/* Returns the four controller slots as full player records so the sender's clan can be read. */
static inline s_player_slot_view *message_player_slots(void)
{
	return (s_player_slot_view *)g_player_slots;
}

// Gets the message's context ID, which identifies the sender's clan for a clan invitation and is zero otherwise.
// @retail 0x8f390
ULONGLONG online_message_block_get_context(long controller_index, s_online_message_block *block)
{
	ULONGLONG context = 0;

	if (block->message_kind == _online_message_kind_clan_invite)
	{
		s_player_slot_view *slot = &message_player_slots()[controller_index];
		if (slot->clan.xuid.qwUserID != 0)
		{
			s_local_clan_info clan = slot->clan;
			context = clan.xuid.qwUserID;
		}
	}
	return context;
}

// Creates a message handle with the draft's type, content flags and property count.
// A failed creation clears the handle and leaves the send state unchanged, so the caller skips the send.
// @retail 0x8f070
void online_message_block_create(s_online_message_block *block, long controller_index)
{
	if (online_logon_connected())
	{
		byte message_type;
		DWORD flags;
		WORD property_count;

		// The service numbers message types differently from the draft's message kinds.
		switch (block->message_kind)
		{
		case _online_message_kind_friend_request:
			message_type = _online_message_type_friend_request;
			break;
		case _online_message_kind_game_invite:
			message_type = _online_message_type_game_invite;
			break;
		case _online_message_kind_clan_invite:
			message_type = _online_message_type_clan_invite;
			break;
		case _online_message_kind_plain:
			message_type = _online_message_type_plain;
			break;
		default:
			message_type = _online_message_type_plain;
			break;
		}

		// Advertise the contents in the summary before the recipient opens it.
		flags = 0;
		if (block->voice_size > 0)
			flags = _online_message_voice_flag;
		if (wcslen((wchar_t *)block->message_text) > 0)
			flags |= _online_message_text_flag;
		if (block->message_kind == _online_message_kind_clan_invite)
			flags |= _online_message_clan_flag;

		// Reserve one extra property for the session ID or clan name on an invitation.
		property_count = 0;
		if (block->voice_size > 0)
			property_count = k_voice_property_count;
		if (wcslen((wchar_t *)block->message_text) > 0)
			property_count += (long)k_text_property_count;
		if (block->message_kind == _online_message_kind_game_invite ||
			block->message_kind == _online_message_kind_clan_invite)
			property_count++;

		// The game supplies an expiry time only for plain messages.
		ULONGLONG context = online_message_block_get_context(controller_index, block);
		WORD lifetime_minutes = 0;
		if (block->message_kind == _online_message_kind_plain)
			lifetime_minutes = k_plain_message_lifetime_minutes;
		if (SUCCEEDED(XOnlineMessageCreate(message_type, property_count, 0, context,
			flags, lifetime_minutes, (XONLINE_MSG_HANDLE *)&block->outgoing_message)))
		{
			block->send_state = _online_message_created;
		}
		else
		{
			block->outgoing_message = 0;
		}
	}
}

/* Gives the listing ID of a session, or null unless the session is live and listed. This stands apart from the next
   function, with optimization switched off, to match the original's code. */
#pragma optimize("g", off)
PRIVATE __forceinline s_session_id *online_message_get_session_id(c_network_game_session *session, long session_state)
{
	s_session_id *session_id = 0;
	if (SESSION_STATE_IS_LIVE(session_state))
	{
		bool is_listed = session->has_listing_id;
		if (is_listed)
			session_id = &session->listing_id;
	}
	return session_id;
}
#pragma optimize("", on)

/* Gives the listing ID of the party session for the message property of a game invitation, or null. The send itself
   calls network_session_interface_get_listing_id. */
PRIVATE __forceinline s_session_id *online_message_get_current_session_id(void)
{
	s_session_id *session_id = 0;
	if (g_session_lifecycle_state.initialized)
	{
		c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.party_session;
		long session_state = session->state;
		if (session_state)
			session_id = online_message_get_session_id(session, session_state);
	}
	return session_id;
}

// Adds any text and its language, plus any voice recording, format and duration. A game invitation
// fails without a session listing ID. A clan invitation fails if the sender's clan identity cannot
// be read to supply the clan name.
// @retail 0x8f170
void online_message_block_set_properties(s_online_message_block *block, long controller_index)
{
	wchar_t *text = (wchar_t *)block->message_text;
	DWORD language_or_format;
	s_local_clan_info clan;

	// Include the text terminator and the language of the sending console.
	if (wcslen(text) > 0)
	{
		long length = wcslen(text);
		language_or_format = XGetLanguage();
		long text_size = (length + 1) * sizeof(wchar_t);
		online_message_block_set_property(block, _message_property_text, text, text_size);
		online_message_block_set_property(block, _message_property_text_language, &language_or_format,
			sizeof(language_or_format));
	}
	if (block->voice_size > 0)
	{
		// The service reads only the low word for the recording format.
		language_or_format = k_voice_mail_format;
		online_message_block_set_property(block, _message_property_voice_mail, (const void *)block->voice_recording,
			block->voice_size);
		online_message_block_set_property(block, _message_property_voice_format, &language_or_format, sizeof(word));
		online_message_block_set_property(block, _message_property_voice_duration, &block->voice_duration,
			sizeof(long));
	}

	// Invitations need a destination the recipient can identify.
	if (block->message_kind == _online_message_kind_game_invite)
	{
		s_session_id *session_id;
		session_id = online_message_get_current_session_id();
		if (session_id)
			online_message_block_set_property(block, _message_property_session_id, session_id, sizeof(*session_id));
		else
			block->send_state = _online_message_failed;
	}
	else if (block->message_kind == _online_message_kind_clan_invite)
	{
		if (player_slot_get_clan(controller_index, (s_local_clan_info *)&clan))
		{
			long name_length = wcslen(clan.name);
			long name_size = (name_length + 1) * sizeof(wchar_t);
			online_message_block_set_property(block, _message_property_clan_name, clan.name, name_size);
		}
		else
			block->send_state = _online_message_failed;
	}
	if (block->send_state != _online_message_failed)
		block->send_state = _online_message_has_properties;
}

// Starts sending a friend request by user ID or, without an ID, by gamertag.
// Returns the service result or E_FAIL if it never calls the service.
// Leaves the task index in the block, or NONE if no task starts.
// @retail 0x8f6e0
HRESULT online_message_block_send_friend_request(const XUID *xuid, s_online_message_block *block, long controller_index,
	const char *gamertag)
{
	HRESULT result = E_FAIL;
	long task_index = online_task_new_if_logged_on();

	block->send_task_index = task_index;
	s_online_operation_record *task = online_task_try_get(task_index);
	if (task)
	{
		bool by_xuid = true;

		if (xuid)
		{
			result = XOnlineFriendsRequestEx(controller_index, *xuid, (XONLINE_MSG_HANDLE)block->outgoing_message, NULL,
				(PXONLINETASK_HANDLE)&task->handle);
		}
		else
		{
			if (!gamertag)
				goto failed;
			by_xuid = false;
			result = XOnlineFriendsRequestByNameEx(controller_index, gamertag,
				(XONLINE_MSG_HANDLE)block->outgoing_message,
				NULL, (PXONLINETASK_HANDLE)&task->handle);
		}
		if (SUCCEEDED(result))
		{
			task->flags = _online_task_started_flag;
			task->controller_index = controller_index;
			task->type = by_xuid ? _online_task_type_friend_request : _online_task_type_friend_request_by_name;
			return result;
		}
	failed:
		online_task_close(block->send_task_index);
	}
	block->send_task_index = NONE;
	return result;
}

// Invites a player to the sender's clan by user ID or, without an ID, by gamertag.
// Returns the service result, including any error. Returns E_FAIL if it never calls the service,
// including when the sender has no clan.
// @retail 0x8f500
HRESULT online_message_block_send_team_recruit(s_online_message_block *block, long controller_index, const XUID *xuid,
	const char *gamertag)
{
	HRESULT result = E_FAIL;
	long task_index = online_task_new_if_logged_on();

	block->send_task_index = task_index;
	s_online_operation_record *task = online_task_try_get(task_index);
	if (task)
	{
		s_player_slot_view *slot = &message_player_slots()[controller_index];
		if (slot->clan.xuid.qwUserID != 0)
		{
			s_local_clan_info clan = slot->clan;
			bool by_xuid = true;
			XONLINE_TEAM_MEMBER_PROPERTIES properties;

			// New members can invite other players to the clan.
			properties.dwPrivileges = k_clan_member_privileges;
			properties.TeamMemberDataSize = 0;
			if (xuid)
			{
				result = XOnlineTeamMemberRecruit(controller_index, clan.xuid, *xuid, &properties,
					(XONLINE_MSG_HANDLE)block->outgoing_message, NULL, (PXONLINETASK_HANDLE)&task->handle);
			}
			else
			{
				if (!gamertag)
					goto failed;
				by_xuid = false;
				result = XOnlineTeamMemberRecruitByName(controller_index, clan.xuid, gamertag, &properties,
					(XONLINE_MSG_HANDLE)block->outgoing_message, NULL, (PXONLINETASK_HANDLE)&task->handle);
			}
			// The wait screen takes the task if sending starts.
			if (SUCCEEDED(result))
			{
				task->flags = _online_task_started_flag;
				task->controller_index = controller_index;
				task->type = by_xuid ? _online_task_type_team_recruit : _online_task_type_team_recruit_by_name;
				goto done;
			}
		failed:
			online_task_close(block->send_task_index);
			block->send_task_index = NONE;
			goto done;
		}
		online_task_close(task_index);
		block->send_task_index = NONE;
		goto done;
	}
	block->send_task_index = NONE;
done:
	return result;
}

// Starts sending the message as an invitation to the game session, to one or more users.
// Returns the service result or E_FAIL without a task. XNKID is the service's session ID.
// @retail 0x8f7e0
HRESULT online_message_block_send_game_invite(long controller_index, s_session_id *session_id,
	s_online_message_block *block, const XUID *recipients, long recipient_count)
{
	long task_index = online_task_new_if_logged_on();

	block->send_task_index = task_index;
	s_online_operation_record *task = online_task_try_get(task_index);
	if (task)
	{
		HRESULT result = XOnlineGameInviteSend(controller_index, (word)recipient_count, recipients,
			*(XNKID *)session_id, 0, (XONLINE_MSG_HANDLE)block->outgoing_message, NULL,
			(PXONLINETASK_HANDLE)&task->handle);
		if (SUCCEEDED(result))
		{
			task->controller_index = controller_index;
			task->flags = _online_task_started_flag;
			task->type = _online_task_type_send_game_invite;
			return result;
		}
		online_task_close(block->send_task_index);
		block->send_task_index = NONE;
		return result;
	}
	block->send_task_index = NONE;
	return E_FAIL;
}

// Starts sending a plain message to one or more users and returns the service result or E_FAIL without a task.
// Advances the task once before the wait screen opens.
// @retail 0x8f8b0
HRESULT online_message_block_send_message(long controller_index, s_online_message_block *block, const XUID *recipients,
	long recipient_count)
{
	HRESULT result = E_FAIL;
	long task_index = online_task_new_if_logged_on();

	block->send_task_index = task_index;
	s_online_operation_record *task = online_task_try_get(task_index);
	if (task)
	{
		result = XOnlineMessageSend(controller_index, (XONLINE_MSG_HANDLE)block->outgoing_message, recipient_count,
			recipients, NULL, (PXONLINETASK_HANDLE)&task->handle);
		if (SUCCEEDED(result))
		{
			task->flags = _online_task_started_flag;
			task->type = _online_task_type_send_message;
			task->controller_index = controller_index;
			online_task_continue(task);
			return result;
		}
		online_task_close(block->send_task_index);
	}
	block->send_task_index = NONE;
	return result;
}

// Checks the send task for the wait screen. When the task ends, frees the draft and stops polling
// so the screen closes on its next update. online_task_screen_open stores the draft pointer in
// the screen's callback_argument bytes. Read the pointer back from those bytes before freeing it.
// A failed send shows an error dialog unless the error maps to _dialog_not_shown_after_send.
// A clan invitation invalidates the cached clan details even if the send fails.
// @retail 0x8f960
void __stdcall online_message_block_send_finished(c_online_task_screen *screen)
{
	long task_index = screen->task_index;
	bool has_failed = false;
	long error = _dialog_message_not_sent;

	if (task_index != NONE)
	{
		long status = online_task_poll(task_index);
		if (status != _online_task_finished)
		{
			if (status <= _online_task_finished || status > _online_task_gone)
				return;
			s_online_operation_record *task = online_task_from_index(task_index);
			if (task)
				error = online_result_get_error_dialog(online_task_continue(task));
			has_failed = true;
		}
	}
	s_online_message_block *block = *(s_online_message_block **)screen->callback_argument;
	if (block && block->message_kind == _online_message_kind_clan_invite)
		local_clan_clear();
	online_message_block_free(block);
	online_task_screen_finish_inline(screen);
	if (has_failed && error != _dialog_not_shown_after_send)
		dialog_ok_show(_window_channel_dialog, error, k_window_channel_shared_window, screen->user_flags, 0, 0);
}

// Starts the task that delivers the draft, by its e_online_message_kind. If it starts, the wait screen takes
// ownership of the draft. Otherwise a dialog shows the error.
// @retail 0x8f2c0
void online_message_block_send(s_online_message_block *block, long controller_index, const XUID *recipients,
	const char *gamertag, long recipient_count)
{
	HRESULT result = E_FAIL;

	switch (block->message_kind)
	{
	case _online_message_kind_friend_request:
		result = online_message_block_send_friend_request(recipients, block, controller_index, gamertag);
		break;
	case _online_message_kind_game_invite:
	{
		s_session_id *session_id = network_session_interface_get_listing_id();
		result = online_message_block_send_game_invite(controller_index, session_id, block, recipients,
			recipient_count);
	}
		break;
	case _online_message_kind_plain:
		result = online_message_block_send_message(controller_index, block, recipients, recipient_count);
		break;
	case _online_message_kind_clan_invite:
		result = online_message_block_send_team_recruit(block, controller_index, recipients, gamertag);
		break;
	}
	if (block->send_task_index == NONE)
	{
		dialog_ok_show(_window_channel_dialog, online_result_get_error_dialog(result), k_window_channel_shared_window,
			1 << controller_index, 0, 0);
	}
	else
	{
		block->send_state = _online_message_being_sent;
		online_task_screen_open(controller_index, block->send_task_index, (long)online_message_block_send_finished, 0,
			(long)block);
	}
}

/* Sends a friend request or clan invitation to a gamertag. Returns the task index and leaves the block
   for the task screen to free. If no task starts, frees the block immediately and returns NONE. */
// @retail 0x8ef90
long online_message_send_to_gamertag(s_online_message_block *block, long controller_index, const char *gamertag)
{
	if (block->message_kind > _online_message_kind_none && block->message_kind <= _online_message_kind_clan_invite)
		online_message_block_create(block, controller_index);
	if (block->send_state == _online_message_created)
	{
		online_message_block_set_properties(block, controller_index);
		if (block->send_state == _online_message_has_properties)
			online_message_block_send(block, controller_index, NULL, gamertag, 1);
	}
	long task_index = block->send_task_index;
	if (task_index == NONE)
		online_message_block_free(block);
	return task_index;
}

/* Starts sending the draft to the specified users. Friend requests and clan invitations use only the first recipient.
   A plain message needs text or a voice recording. Returns the task index and leaves the block for
   the task screen to free. If no task starts, frees the block immediately and returns NONE. */
// @retail 0x8eff0
long online_message_send_to_users(s_online_message_block *block, long controller_index, const XUID *recipients,
	long recipient_count)
{
	long kind = block->message_kind;

	if (kind > _online_message_kind_none && (kind <= _online_message_kind_game_invite ||
		kind == _online_message_kind_plain && (block->voice_size > 0 || wcslen((wchar_t *)block->message_text) > 0)))
		online_message_block_create(block, controller_index);
	if (block->send_state == _online_message_created)
	{
		online_message_block_set_properties(block, controller_index);
		if (block->send_state == _online_message_has_properties)
			online_message_block_send(block, controller_index, recipients, NULL, recipient_count);
	}
	long task_index = block->send_task_index;
	if (task_index == NONE)
		online_message_block_free(block);
	return task_index;
}
