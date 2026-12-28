/* Reads the Xbox Live inbox and downloads message text and recordings. Sends drafts as messages,
   friend requests or invitations. A draft is an s_online_message_block (online_message_entries.h).
   online_message_block_initialize sets it up (online_message_entry.h). */

#ifndef ONLINE_MESSAGES_H
#define ONLINE_MESSAGES_H

#include <xtl.h>
#include <xonline.h>

/* Maximum inbox entries per user. */
#define k_maximum_messages 125

/* The recording must be shorter than this many bytes. */
enum { k_voice_mail_capacity = 0x499a };

/* The format number that goes with each recording. The game knows only this one. */
enum { k_voice_mail_format = 1 };

struct s_online_message_entry;
struct s_online_message_block;

/* Copies the summaries of the user's inbox into entries, which must have room for k_maximum_messages. Writes the
   number copied to count, zero on failure or offline. The incoming count does not limit the number copied. */
void __stdcall online_messages_enumerate(DWORD controller_index, s_online_message_entry *entries, long *count);

/* Tells whether the user has a message from the sender that qualifies for the selected player's menu. mode is the
   e_selected_player_source of that menu.
   Friends excludes clan invites, Clan excludes friend requests, and Recent Players and Postgame
   require a game invite. The default excludes both friend requests and clan invites. */
bool __fastcall online_messages_find_from(const XUID *sender, DWORD controller_index, long mode);

/* Tells whether the user has a friend request from the sender among the messages. */
bool __fastcall online_messages_has_friend_request_from(const XUID *sender, DWORD controller_index);

/* Deletes a received message and optionally blocks its sender. Does nothing while disconnected. */
void __fastcall online_message_delete(DWORD controller_index, DWORD message_id, bool block_sender);

/* Starts reading the message and marks it as read. Returns the task index or NONE. */
long __fastcall online_message_details(DWORD controller_index, const s_online_message_entry *entry);

/* Reads one e_online_message_property from a finished task of online_message_details and returns true on success.
   size is the buffer's size in bytes. Clears the buffer and both outputs before reading. For a property that is stored
   apart from the message, as a voice recording can be, returns false, sets stored_apart and gives the property's size
   in bytes in stored_size. After any other failure both outputs stay clear. */
bool __fastcall online_message_details_get_property(
	long task_index, long property, void *buffer, DWORD size, bool *stored_apart, DWORD *stored_size);

/* Starts downloading a property that is stored apart from the message, such as its voice recording. The
   details task must already have finished successfully. This function does not wait for it. Returns the task,
   or NONE if no download starts. */
long __fastcall online_message_download_attachment(
	long details_task_index, long property, void *buffer, DWORD size);

/* Sets the draft's text, cut to k_online_message_text_length minus one wide characters. */
void __fastcall online_message_block_set_text(s_online_message_block *block, const wchar_t *text);

/* Attaches a recording to the draft without copying it. voice_recording is its address, the size is in bytes and the
   duration in milliseconds. A size at or above k_voice_mail_capacity leaves the previous recording in place. */
void __fastcall online_message_block_set_voice(
	s_online_message_block *block, long voice_size, long voice_recording, long voice_duration);

/* Frees a message block on the user interface's heap, where it was allocated.
   Resets the block first if it is active. The caller must stop using it. */
void __fastcall online_message_block_free(s_online_message_block *block);

/* Sends a friend request or clan invitation to a gamertag. Returns the task index and leaves the block for
   the task screen to free. If no task starts, frees the block immediately and returns NONE. */
long __fastcall online_message_send_to_gamertag(
	s_online_message_block *block, long controller_index, const char *gamertag);

/* Starts sending the draft to users given by their Xbox Live IDs. Friend requests and clan invites use only the
   first recipient. Game invites and plain messages use recipient_count. A plain message needs text or a voice
   recording. Returns the task index and leaves the block for the task screen to free. If no task starts, frees the
   block and returns NONE. */
long __fastcall online_message_send_to_users(
	s_online_message_block *block, long controller_index, const XUID *recipients, long recipient_count);

#endif
