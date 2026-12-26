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
	_online_message_type_clan_invite,

	/* The game passes these on and does nothing with them. */
	_online_message_type_5,
	_online_message_type_6,
	_online_message_type_7
};

/* What a message says about itself. The service sets the nine lowest, the game adds the rest to its own copy
   (s_online_message_entry::flags). It copies the ones called service_bit and never reads them. */
enum e_online_message_flag
{
	_online_message_service_bit_0_flag = 0x1,
	_online_message_service_bit_1_flag = 0x2,
	_online_message_voice_flag = 0x4,
	_online_message_text_flag = 0x8,
	_online_message_read_flag = 0x10,          /* XONLINE_MSG_FLAG_READ */
	_online_message_service_bit_5_flag = 0x20,
	_online_message_clan_flag = 0x40,          /* its context is a clan */
	_online_message_service_bit_7_flag = 0x80,
	_online_message_service_bit_8_flag = 0x100,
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

/* the eight highest of the service's flags */
#define k_online_message_service_high_flags 0xff000000

/* What the user writes (s_online_message_block::message_kind). */
enum e_online_message_kind
{
	_online_message_kind_none,
	_online_message_kind_friend_request,
	_online_message_kind_clan_invite,
	_online_message_kind_game_invite,
	_online_message_kind_plain
};

/* the service's summary of a received message; it starts with the sender's XUID */
struct s_online_message_service_summary
{
	long sender_xuid_low;
	long sender_xuid_high;
	long sender_xuid_flags;
	byte type;  /* an e_online_message_type */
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

/* the game's copy of a summary; the sender's XUID, an id of 64 bits and its flags, fills the first three
   fields */
struct s_online_message_entry
{
	long sender_xuid_low;
	long sender_xuid_high;
	long sender_xuid_flags;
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

/* What a message can carry besides its summary. online_message_get_details_tag knows seventeen more, up to
   number 23, which the game never asks for. */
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

/* The service's numbers of these properties. */
enum e_online_message_property_tag
{
	_message_property_tag_voice_mail = 0x9c1,
	_message_property_tag_voice_format = 0x3c2,
	_message_property_tag_voice_duration = 0x4c3,
	_message_property_tag_text = 0x6c4,
	_message_property_tag_text_language = 0x4c5,
	_message_property_tag_session_id = 0x581,
	_message_property_tag_clan_name = 0x681
};

/* How far a message is that is to be sent (s_online_message_block::send_state). */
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
struct s_online_message_block
{
	bool active;
	byte unknown1[3];
	long message_kind;  /* an e_online_message_kind */
	long send_state;  /* an e_online_message_send_state */
	word message_text[k_online_message_text_length];
	long voice_recording;  /* the address of the recording, which the message does not own */
	long voice_size;  /* in bytes */
	long voice_duration;  /* in milliseconds */
	long send_task_index;
	long outgoing_message;  /* the service's handle of the message, 0 when there is none */
};

#endif
