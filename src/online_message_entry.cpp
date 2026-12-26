// @flags /O2 /Gr
/* Converts the online service's message summaries into inbox entries, looks up property tags for reading
   message details and attachments, and sets up an empty draft for the send screen. */

#include "base_definitions.h"
#include <string.h>
#include "online_message_entries.h"
#include "online_message_entry.h"

// Gets the sender's name, or an empty string if there is no message.
// @retail 0x8ebc0
const char *online_message_get_sender(s_online_message_entry *entry)
{
	const char *name = "";
	if (entry)
	{
		name = entry->name;
	}
	return name;
}

// Fills the game's record of a message from the service's summary. The nine low flags are copied as they are,
// and the type of the message becomes a flag as well.
// @retail 0x8ebd0
void online_message_entry_from_summary(s_online_message_service_summary *source, s_online_message_entry *entry)
{
	// Both records start with the sender ID and its flags. The gamertag moves beside them.
	memset(entry, 0, sizeof(s_online_message_entry));
	entry->sender = source->sender;
	char *name = entry->name;
	strncpy(name, source->name, sizeof(source->name));
	name[sizeof(source->name) - 1] = 0;

	// Keep the individual flag tests and stores for the original compiler.
	if (source->low & _online_message_service_bit_0_flag)
	{
		entry->flags |= _online_message_service_bit_0_flag;
	}
	else
	{
		entry->flags &= ~_online_message_service_bit_0_flag;
	}
	if (source->low & _online_message_service_bit_1_flag)
	{
		entry->flags |= _online_message_service_bit_1_flag;
	}
	else
	{
		entry->flags &= ~_online_message_service_bit_1_flag;
	}
	// One message can carry both voice and text.
	if (source->low & _online_message_voice_flag)
	{
		entry->flags |= _online_message_voice_flag;
	}
	else
	{
		entry->flags &= ~_online_message_voice_flag;
	}
	if (source->low & _online_message_text_flag)
	{
		entry->flags |= _online_message_text_flag;
	}
	else
	{
		entry->flags &= ~_online_message_text_flag;
	}
	if (source->low & _online_message_read_flag)
	{
		entry->flags |= _online_message_read_flag;
	}
	else
	{
		entry->flags &= ~_online_message_read_flag;
	}
	if (source->low & _online_message_service_bit_5_flag)
	{
		entry->flags |= _online_message_service_bit_5_flag;
	}
	else
	{
		entry->flags &= ~_online_message_service_bit_5_flag;
	}
	if (source->low & _online_message_clan_flag)
	{
		entry->flags |= _online_message_clan_flag;
	}
	else
	{
		entry->flags &= ~_online_message_clan_flag;
	}
	if (source->low & _online_message_service_bit_7_flag)
	{
		entry->flags |= _online_message_service_bit_7_flag;
	}
	else
	{
		entry->flags &= ~_online_message_service_bit_7_flag;
	}

	// Copy bit 8 separately. Any of bits 24 through 31 sets one shared flag.
	if (source->all & _online_message_service_bit_8_flag)
	{
		entry->flags |= _online_message_service_bit_8_flag;
	}
	else
	{
		entry->flags &= ~_online_message_service_bit_8_flag;
	}
	if (source->all & k_online_message_service_high_flags)
	{
		entry->flags |= _online_message_high_flags_flag;
	}
	else
	{
		entry->flags &= ~_online_message_high_flags_flag;
	}

	// The message screen uses these flags to choose its title and the actions it offers.
	switch (source->type)
	{
	case _online_message_type_friend_request:
		entry->flags |= _online_message_friend_request_flag;
		break;
	case _online_message_type_game_invite:
		entry->flags |= _online_message_game_invite_flag;
		break;
	case _online_message_type_clan_invite:
		entry->flags |= _online_message_clan_invite_flag;
		break;
	case _online_message_type_5:
		entry->flags |= _online_message_type_5_flag;
		break;
	case _online_message_type_6:
		entry->flags |= _online_message_type_6_flag;
		break;
	case _online_message_type_7:
		entry->flags |= _online_message_type_7_flag;
		break;
	case _online_message_type_plain:
		entry->flags |= _online_message_plain_flag;
		break;
	}

	// A clan invitation carries the clan ID in its context. The inbox uses the timestamp to sort messages.
	entry->message_id = source->message_id;
	entry->title_id = source->title_id;
	entry->context_low = source->context_low;
	entry->context_high = source->context_high;
	entry->sent_time_low = source->sent_time_low;
	entry->sent_time_high = source->sent_time_high;
	entry->unknown38 = source->unknown2c;
	entry->unknown3a = source->unknown2e;
}

// Gets the service's tag of an e_online_message_property that can be read from the details of a message, or
// NONE. online_message_property_get_tag has the tags of those that can be written. Nothing asks for properties 7 to 23.
// @retail 0x8eda0
long online_message_get_details_tag(long property)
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
	// The game never requests these remaining property tags.
	case 7:
		return 0xb81;
	case 8:
		return 0x481;
	case 9:
		return 0x682;
	case 10:
		return 0x783;
	case 11:
		return 0x384;
	case 12:
		return 0xb85;
	case 13:
		return 0x586;
	case 14:
		return 0x787;
	case 15:
		return 0x388;
	case 16:
		return 0x389;
	case 17:
		return 0x38a;
	case 18:
		return 0x38b;
	case 19:
		return 0x38c;
	case 20:
		return 0x68d;
	case 21:
		return 0x68e;
	case 22:
		return 0x590;
	case 23:
		return 0x791;
	default:
		return NONE;
	}
}

// Sets up an empty draft for writing a message. The draft has no service handle until the message is created.
// @retail 0x8eeb0
void online_message_block_initialize(s_online_message_block *block)
{
	// The original clears the first character twice. The memset covers only the first character.
	block->message_text[0] = 0;
	memset(block->message_text, 0, sizeof(block->message_text[0]));
	block->voice_size = 0;
	block->voice_recording = 0;
	block->message_kind = _online_message_kind_none;
	block->send_state = _online_message_not_created;
	block->outgoing_message = 0;
	block->send_task_index = NONE;
	block->active = true;
}
