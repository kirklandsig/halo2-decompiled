/* Xbox Live supplies a summary for each incoming message. The menus keep a copy in the inbox and
   use a separate draft for outgoing messages. */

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

	/* What the service means by these three is unknown. The inbox keeps a flag for each of them. The message screen
	   gives each a title of its own and offers no reply. */
	_online_message_type_5,
	_online_message_type_6,
	_online_message_type_7
};

/* Where the flags for the message type begin in e_online_message_flag. The service's nine low bits and one flag for
   its high byte come before them. */
enum
{
	k_online_message_first_type_bit = 10,
	_message_flag_friend_request_bit = k_online_message_first_type_bit,
	_message_flag_game_invite_bit,
	_message_flag_clan_invite_bit
};

/* The flags of a message in the inbox. They are the service's nine low bits, one flag for its whole high byte and one
   flag for the message type. */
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
	_online_message_friend_request_flag = 1 << _message_flag_friend_request_bit,
	_online_message_game_invite_flag = 1 << _message_flag_game_invite_bit,
	_online_message_clan_invite_flag = 1 << _message_flag_clan_invite_bit,
	_online_message_type_5_flag = 0x2000,
	_online_message_type_6_flag = 0x4000,
	_online_message_type_7_flag = 0x8000,
	_online_message_plain_flag = 0x10000      /* set only for _online_message_type_plain */
};

enum { k_online_message_gamertag_length = 16 }; /* Includes the terminating zero. */

/* The eight highest service flags. */
#define k_online_message_service_high_flags 0xff000000

/* What the user writes (s_online_message_block::message_kind). The composer stores the kind directly.
   online_message_block_create translates them to e_online_message_type for the service. */
enum e_online_message_kind
{
	_online_message_kind_none,
	_online_message_kind_friend_request,
	_online_message_kind_clan_invite,
	_online_message_kind_game_invite,
	_online_message_kind_plain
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

/* Progress of an outgoing message (s_online_message_block::send_state). */
enum e_online_message_send_state
{
	_online_message_not_created,
	_online_message_created,
	_online_message_has_properties,
	_online_message_being_sent,
	_online_message_failed
};

enum { k_online_message_text_length = 256 };    /* with the zero at the end */

/* the sender's XUID, copied as one block */
struct s_message_sender_xuid
{
	long low;
	long high;
	long flags;
};

/* the FILETIME at which a message was sent, copied in halves */
struct s_message_sent_time
{
	long low;
	long high;
};

/* One result from the inbox query. The sender's ID and flags together form an XUID. */
struct s_online_message_service_summary
{
	s_message_sender_xuid sender;
	byte type;  /* an e_online_message_type */
	byte unknownd[3];
	long context_low; /* The context holds the clan ID for a clan invitation. */
	long context_high;
	s_message_sent_time sent_time; /* The answer to an invitation gives it back to the service. */
	long message_id;
	/* the service's flags, of which low is the first byte */
	union
	{
		byte low;
		dword all;
	};
	long title_id;
	short unknown2c; /* Copied to unknown38 in the inbox entry. */
	short unknown2e; /* Copied to unknown3a in the inbox entry. */
	char name[k_online_message_gamertag_length];
};

/* The same flags as e_online_message_flag. is_personal_message corresponds to _online_message_plain_flag. */
struct s_online_message_flag_bits
{
	dword service_flags : k_online_message_first_type_bit;
	dword is_friend_request : 1;
	dword is_game_invite : 1;
	dword is_clan_invite : 1;
	dword is_type_5 : 1;
	dword is_type_6 : 1;
	dword is_type_7 : 1;
	dword is_personal_message : 1;
};

/* The inbox copies the context and timestamp in halves. The display screen's s_online_message_view
   reads them as a clan ID and FILETIME and treats the message and title IDs as unsigned. */
struct s_online_message_entry
{
	s_message_sender_xuid sender;
	char name[k_online_message_gamertag_length];
	/* e_online_message_flag */
	union
	{
		dword flags;
		s_online_message_flag_bits flag_bits;
	};
	long message_id;
	long title_id;
	long context_low; /* The context holds the clan ID for a clan invitation. */
	long context_high;
	s_message_sent_time sent_time; /* The answer to an invitation gives it back to the service. */
	/* The inbox keeps both shorts from the summary but never interprets them. */
	short unknown38;
	short unknown3a;
	byte unknown3c[4];
};

/* The composer allocates a draft on the UI heap. The wait screen takes it when sending starts. */
struct s_online_message_block
{
	bool active;  /* Set on initialization. An active draft needs a reset before it is freed. */
	byte unknown1[3];
	long message_kind;  /* an e_online_message_kind */
	long send_state;  /* an e_online_message_send_state */
	word message_text[k_online_message_text_length];
	long voice_recording;  /* the address of the recording, which the message does not own */
	long voice_size;  /* in bytes */
	long voice_duration;  /* in milliseconds */
	long send_task_index; /* NONE until a send task starts. */
	long outgoing_message;  /* the service's handle of the message, 0 when there is none */
};

#endif
