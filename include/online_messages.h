/* Listing and finding messages from online players. */

#ifndef ONLINE_MESSAGES_H
#define ONLINE_MESSAGES_H

#include <xtl.h>
#include <xonline.h>

struct s_online_message_entry;
struct s_online_message_block;

/* the most messages that a user has */
#define k_maximum_messages 125

/* Copies all of the user's received messages into entries, which must have room for k_maximum_messages.
   The count that comes in is not looked at; it comes back as the number of messages, 0 without a logon. */
void __stdcall online_messages_enumerate(DWORD controller_index, s_online_message_entry *entries, long *count);

/* Tells whether the user has a message from the sender that suits an e_online_message_kind. A friend request
   accepts any but a clan invitation, a clan invitation any but a friend request; a game invitation and a plain
   message both ask for a game invitation. */
bool __fastcall online_messages_find_from(const XUID *sender, DWORD controller_index, long kind);

/* Tells whether the user has a friend request from the sender among the messages. */
bool __fastcall online_messages_has_friend_request_from(const XUID *sender, DWORD controller_index);

/* Deletes a received message and, if asked to, blocks its sender. */
void __fastcall online_message_delete(DWORD controller_index, DWORD message_id, bool block_sender);

/* Starts reading the contents of a message, which also marks it as read. Returns the task, or
   NONE. */
long __fastcall online_message_details(DWORD controller_index, const s_online_message_entry *entry);

/* Reads an e_online_message_property of a message from its finished details task. If buffer is too small, too_small is set and required_size receives the size needed. */
bool __fastcall online_message_details_get_property(
	long task_index, long property, void *buffer, DWORD size, bool *too_small, DWORD *required_size);

/* Starts downloading a property that is stored apart from the message, such as its voice recording, once
   the details task succeeds. Returns the task, or NONE. */
long __fastcall online_message_download_attachment(
	long details_task_index, long property, void *buffer, DWORD size);

/* Sets the text of a message being written, cut to what fits. */
void __fastcall online_message_block_set_text(s_online_message_block *block, const wchar_t *text);

/* The size in bytes from which on a voice recording is too long for a message. */
enum { k_voice_mail_capacity = 0x499a };

/* Attaches a voice recording: its size in bytes, its address and its duration in milliseconds. Recordings of
   k_voice_mail_capacity bytes or more are ignored. */
void __fastcall online_message_block_set_voice(
	s_online_message_block *block, long voice_size, long voice_recording, long voice_duration);

/* Resets a message block and returns it to the user interface's heap, where it was allocated. */
void __fastcall online_message_block_free(s_online_message_block *block);

/* Sends a friend request or clan invitation to a gamertag. Returns the task index and leaves the block for
   the task screen to free. If no task starts, frees the block immediately and returns NONE. */
long __fastcall online_message_send_to_gamertag(
	s_online_message_block *block, long controller_index, const char *gamertag);

/* A plain message needs text or a voice recording. Returns the task index and leaves the block for the
   task screen to free. If no task starts, frees the block immediately and returns NONE. */
long __fastcall online_message_send_to_users(
	s_online_message_block *block, long controller_index, const XUID *recipients, long recipient_count);

#endif
