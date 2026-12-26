// @flags /O2 /Gr
/* Small helpers for online messages: copying the service's summary of a received message into the game's own
   record, translating message properties to the service's tags, and starting an empty message to write. */
#include "base_definitions.h"
#include <string.h>
#include "online_message_entries.h"
#include "online_message_entry.h"

/* the part of a message record up to the sender's name */
struct s_named_entry
{
	byte unknown0[0xc];
	char name[0x10];
};

/* the sender's user id and what follows it, copied as one block */
struct s_entry_header
{
	long unknown0;
	long unknown4;
	long unknown8;
};

// Gets the name of the sender of a message, or an empty string if there is no message.
// @retail 0x8ebc0
const char *online_message_get_sender(s_named_entry *entry)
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
	memset(entry, 0, sizeof(s_online_message_entry));
	*(s_entry_header *)entry = *(s_entry_header *)source;
	char *name = entry->name;
	strncpy(name, source->name, sizeof(source->name));
	name[sizeof(source->name) - 1] = 0;
	if (source->low & 0x1)
	{
		entry->flags |= 0x1;
	}
	else
	{
		entry->flags &= ~0x1;
	}
	if (source->low & 0x2)
	{
		entry->flags |= 0x2;
	}
	else
	{
		entry->flags &= ~0x2;
	}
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
	if (source->low & 0x20)
	{
		entry->flags |= 0x20;
	}
	else
	{
		entry->flags &= ~0x20;
	}
	if (source->low & _online_message_clan_flag)
	{
		entry->flags |= _online_message_clan_flag;
	}
	else
	{
		entry->flags &= ~_online_message_clan_flag;
	}
	if (source->low & 0x80)
	{
		entry->flags |= 0x80;
	}
	else
	{
		entry->flags &= ~0x80;
	}
	if (source->all & 0x100)
	{
		entry->flags |= 0x100;
	}
	else
	{
		entry->flags &= ~0x100;
	}
	if (source->all & 0xff000000)
	{
		entry->flags |= _online_message_high_flags_flag;
	}
	else
	{
		entry->flags &= ~_online_message_high_flags_flag;
	}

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
	case 5:
		entry->flags |= _online_message_type_5_flag;
		break;
	case 6:
		entry->flags |= _online_message_type_6_flag;
		break;
	case 7:
		entry->flags |= _online_message_type_7_flag;
		break;
	case _online_message_type_plain:
		entry->flags |= _online_message_plain_flag;
		break;
	}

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
// NONE. online_message_property_get_tag has the tags of those that can be written.
// @retail 0x8eda0
long online_message_get_details_tag(long property)
{
	switch (property)
	{
	case _message_property_voice_mail:
		return 0x9c1;
	case _message_property_voice_format:
		return 0x3c2;
	case _message_property_voice_duration:
		return 0x4c3;
	case _message_property_text:
		return 0x6c4;
	case _message_property_text_language:
		return 0x4c5;
	case _message_property_session_id:
		return 0x581;
	case _message_property_clan_name:
		return 0x681;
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

// Sets up an empty message to be written: no text, no voice recording, no task.
// @retail 0x8eeb0
void online_message_block_initialize(s_state_block *block)
{
	block->message_text = 0;
	memset(&block->message_text, 0, sizeof(block->message_text));  /* the original clears this twice */
	block->voice_size = 0;
	block->voice_recording = 0;
	block->message_kind = _online_message_kind_none;
	block->send_state = _online_message_not_created;
	block->outgoing_message = 0;
	block->send_task_index = NONE;
	block->active = true;
}
