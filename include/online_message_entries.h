/* ONLINE_MESSAGE_ENTRIES.H: the views of a message summary, of the game's
   copy of it and of a message being read, shared by src/online_message_entry.cpp
   (online_message_entry_from_summary, online_message_get_details_tag) and src/online_messages.cpp */

#ifndef ONLINE_MESSAGE_ENTRIES_H
#define ONLINE_MESSAGE_ENTRIES_H

#include "base_definitions.h"

struct s_entry_source
{
	long unknown0;
	long unknown4;
	long unknown8;
	byte type;
	byte unknownd[3];
	long context_low;
	long context_high;
	long sent_time_low;
	long sent_time_high;
	long message_id;
	union
	{
		byte low;
		dword all;
	};
	long title_id;
	short unknown2c;
	short unknown2e;
	char name[0x10];
};

struct s_entry
{
	long sender_xuid_low;
	long unknown4;
	long unknown8;
	char name[0x10];
	union
	{
		dword flags;
		struct
		{
			dword unknown_bits0 : 10;
			dword is_friend_request : 1;
			dword is_game_invite : 1;
			dword is_clan_invite : 1;
		} flag_bits;
	};
	long message_id;
	long title_id;
	long context_low;
	long context_high;
	long sent_time_low;
	long sent_time_high;
	short unknown38;
	short unknown3a;
	byte unknown3c[4];
};

struct s_state_block
{
	byte active;
	byte unknown1[3];
	long message_kind;
	long send_state;
	short message_text;
	byte unknownE[0x1fe];
	long voice_recording;
	long voice_size;
	byte voice_duration[4];
	long send_task_index;
	long outgoing_message;
};

#endif
