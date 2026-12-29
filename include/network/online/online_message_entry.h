/* Copies Xbox Live inbox summaries, looks up the service tags for message properties and prepares new drafts. */

#ifndef ONLINE_MESSAGE_ENTRY_H
#define ONLINE_MESSAGE_ENTRY_H

struct s_online_message_service_summary;
struct s_online_message_entry;
struct s_online_message_block;

/* Gets the name of the sender of a message, or an empty string if there is no message. */
const char *__fastcall online_message_get_sender(s_online_message_entry *entry);

/* Clears the entry and copies the sender and message details. An unknown type leaves all type flags clear.
   Keeps the low nine service flags and folds any bits in the high byte into one flag. */
void __fastcall online_message_entry_from_summary(
	s_online_message_service_summary *source, s_online_message_entry *entry);

/* Returns the service tag for an e_online_message_property or an unused property numbered 7 through 23.
   Returns NONE outside that range. online_message_property_get_tag handles only the seven named properties. */
long __fastcall online_message_get_details_tag(long property);

/* Starts an active draft without text, recording, service handle or task. Voice duration is left alone. */
void __fastcall online_message_block_initialize(s_online_message_block *block);

#endif
