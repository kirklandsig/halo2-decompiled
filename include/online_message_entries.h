/* The records of online messages: the summary the online service gives of a received message, the game's own
   copy of that summary, and a message the user is writing. */

#ifndef ONLINE_MESSAGE_ENTRIES_H
#define ONLINE_MESSAGE_ENTRIES_H

#include "base_definitions.h"

/* The type that the service gives a message. */
enum e_online_message_type
{
	_online_message_type_plain = 1,
	_online_message_type_friend_request,
	_online_message_type_game_invite,
	_online_message_type_clan_invite
};

/* What a message says about itself. The service keeps the low byte and the bit of 0x100, the game adds the
   rest to its own copy (s_online_message_entry::flags). */
enum e_online_message_flag
{
	_online_message_voice_flag = 0x4,
	_online_message_text_flag = 0x8,
	_online_message_read_flag = 0x10,          /* XONLINE_MSG_FLAG_READ */
	_online_message_clan_flag = 0x40,          /* its context is a clan */
	_online_message_high_flags_flag = 0x200,   /* the service set any of its eight highest flags */

	/* the type of the message */
	_online_message_friend_request_flag = 0x400,
	_online_message_game_invite_flag = 0x800,
	_online_message_clan_invite_flag = 0x1000,
	_online_message_type_5_flag = 0x2000,
	_online_message_type_6_flag = 0x4000,
	_online_message_type_7_flag = 0x8000,
	_online_message_plain_flag = 0x10000      /* no request and no invitation */
};

/* What the user writes (s_state_block::message_kind). */
enum e_online_message_kind
{
	_online_message_kind_none,
	_online_message_kind_friend_request,
	_online_message_kind_clan_invite,
	_online_message_kind_game_invite,
	_online_message_kind_plain
};

/* the service's summary of a received message; it starts with the sender's user id */
struct s_online_message_service_summary
{
	long unknown0;
	long unknown4;
	long unknown8;
	byte type;  /* an e_online_message_type, or 5 to 7 */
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

/* the game's copy of a summary; the sender's 64-bit user id fills the first two fields */
struct s_online_message_entry
{
	long sender_xuid_low;
	long unknown4;
	long unknown8;
	char name[0x10];
	/* e_online_message_flag */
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

/* What a message can carry besides its summary. A received message can have seventeen more, up to number 23. */
enum e_online_message_property
{
	_message_property_voice_mail,     /* the recording */
	_message_property_voice_format,
	_message_property_voice_duration, /* milliseconds */
	_message_property_text,
	_message_property_text_language,
	_message_property_session_id,     /* of the game a user is invited to */
	_message_property_clan_name
};

/* How far a message is that is to be sent (s_state_block::send_state). */
enum e_online_message_send_state
{
	_online_message_not_created,
	_online_message_created,
	_online_message_has_properties,
	_online_message_being_sent,
	_online_message_failed
};

enum { k_online_message_text_length = 256 };    /* with the zero at the end */

/* a message being written and sent */
struct s_state_block
{
	byte active;
	byte unknown1[3];
	long message_kind;  /* an e_online_message_kind */
	long send_state;  /* an e_online_message_send_state */
	short message_text;  /* the first of k_online_message_text_length characters, which run on through the next field */
	byte unknownE[0x1fe];
	long voice_recording;  /* the address of the recording, which the message does not own */
	long voice_size;  /* in bytes */
	byte voice_duration[4];  /* The duration is in milliseconds. */
	long send_task_index;
	long outgoing_message;  /* the service's handle of the message, 0 when there is none */
};

#endif
