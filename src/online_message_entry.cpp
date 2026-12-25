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
// any of the top eight sets bit 9, and the type of the message becomes one of the bits 10 to 16.
// @retail 0x8ebd0
void online_message_entry_from_summary(s_online_message_service_summary *source, s_online_message_entry *entry)
{
	memset(entry, 0, sizeof(s_online_message_entry));
	*(s_entry_header *)entry = *(s_entry_header *)source;
	char *name = entry->name;
	strncpy(name, source->name, 0x10);
	name[0xf] = 0;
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
	if (source->low & 0x4)
	{
		entry->flags |= 0x4;
	}
	else
	{
		entry->flags &= ~0x4;
	}
	if (source->low & 0x8)
	{
		entry->flags |= 0x8;
	}
	else
	{
		entry->flags &= ~0x8;
	}
	if (source->low & 0x10)
	{
		entry->flags |= 0x10;
	}
	else
	{
		entry->flags &= ~0x10;
	}
	if (source->low & 0x20)
	{
		entry->flags |= 0x20;
	}
	else
	{
		entry->flags &= ~0x20;
	}
	if (source->low & 0x40)
	{
		entry->flags |= 0x40;
	}
	else
	{
		entry->flags &= ~0x40;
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
		entry->flags |= 0x200;
	}
	else
	{
		entry->flags &= ~0x200;
	}

	switch (source->type)
	{
	case 2:
		entry->flags |= 0x400;
		break;
	case 3:
		entry->flags |= 0x800;
		break;
	case 4:
		entry->flags |= 0x1000;
		break;
	case 5:
		entry->flags |= 0x2000;
		break;
	case 6:
		entry->flags |= 0x4000;
		break;
	case 7:
		entry->flags |= 0x8000;
		break;
	case 1:
		entry->flags |= 0x10000;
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

// Gets the service's tag of a property that can be read from the details of a message, or NONE. The argument
// is the number of the property; 0 to 6 are the ones online_message_property_get_tag knows for writing.
// @retail 0x8eda0
long online_message_get_details_tag(long state)
{
	switch (state)
	{
	case 0:
		return 0x9c1;
	case 1:
		return 0x3c2;
	case 2:
		return 0x4c3;
	case 3:
		return 0x6c4;
	case 4:
		return 0x4c5;
	case 5:
		return 0x581;
	case 6:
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
	block->message_kind = 0;
	block->send_state = 0;
	block->outgoing_message = 0;
	block->send_task_index = NONE;
	block->active = 1;
}
