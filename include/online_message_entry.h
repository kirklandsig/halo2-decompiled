/* Small helpers for online messages: copying the service's summary of a received message into the game's
   own record, translating message properties to the service's tags, and starting an empty message to
   write. */

#ifndef ONLINE_MESSAGE_ENTRY_H
#define ONLINE_MESSAGE_ENTRY_H

struct s_online_message_service_summary;
struct s_online_message_entry;
struct s_online_message_block;

/* Gets the name of the sender of a message, or an empty string if there is no message. */
const char *__fastcall online_message_get_sender(s_online_message_entry *entry);

/* Fills the game's record of a message from the service's summary. The nine low flags are copied as they
   are, and the type of the message becomes a flag as well (e_online_message_flag). */
void __fastcall online_message_entry_from_summary(s_online_message_service_summary *source, s_online_message_entry *entry);

/* Gets the service's tag of an e_online_message_property that can be read from the details of a message, or
   NONE. online_message_property_get_tag has the tags of those that can be written. */
long __fastcall online_message_get_details_tag(long property);

/* Sets up an empty message to be written: no text, no voice recording, no task. */
void __fastcall online_message_block_initialize(s_online_message_block *block);

#endif
