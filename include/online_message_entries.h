/* The records of online messages: the summary the online service gives of a received message, the game's own
   copy of that summary, and a message the user is writing. */

#ifndef ONLINE_MESSAGE_ENTRIES_H
#define ONLINE_MESSAGE_ENTRIES_H

#include "base_definitions.h"

/* the service's summary of a received message; it starts with the sender's user id */
struct s_online_message_service_summary
{
	long unknown0;
	long unknown4;
	long unknown8;
	byte type;  /* 1 plain message, 2 friend request, 3 game invitation, 4 clan invitation */
	byte unknownd[3];
	long context_low;
	long context_high;
	long sent_time_low;
	long sent_time_high;
	long message_id;
	/* the service's flags */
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

/* s_online_message_entry::flags: the message is a plain one, no request and no invitation. */
enum { k_online_message_is_plain_flag = 1 << 16 };

/* the game's copy of a summary; the sender's 64-bit user id fills the first two fields */
struct s_online_message_entry
{
	long sender_xuid_low;
	long unknown4;
	long unknown8;
	char name[0x10];
	/* Bits 0 to 8 copy the service flags. Bit 9 means at least one of bits 24 to 31 was set.
	   Types 2 through 7 set bits 10 through 15 respectively. Type 1 sets bit 16. */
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

/* a message being written and sent */
struct s_state_block
{
	byte active;
	byte unknown1[3];
	long message_kind;  /* 1 friend request, 2 clan invitation, 3 game invitation, 4 plain message */
	long send_state;  /* 0 not created, 1 created, 2 contents set, 3 being sent, 4 failed */
	short message_text;  /* the first of 256 characters, which run on through the next field */
	byte unknownE[0x1fe];
	long voice_recording;  /* the address of the recording, which the message does not own */
	long voice_size;  /* in bytes */
	byte voice_duration[4];  /* The duration is in milliseconds. */
	long send_task_index;
	long outgoing_message;  /* the service's handle of the message, 0 when there is none */
};

#endif
