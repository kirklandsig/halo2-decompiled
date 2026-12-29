/* Machines in a party or match exchange these messages to join, change players and settings,
   choose a new host and synchronize clocks. The field widths in a packet come first. The messages in
   memory begin at s_network_message_parameters_request, with the settings before the roster, joins and
   elections. Some messages carry just the session ID (s_session_id).
   A field named padding_before_ or padding_after_ its neighbor only fills the gap that alignment leaves there.
   The packets omit it.
   The code that packs them is in network_messages_parameters.cpp for the settings,
   network_messages_membership.cpp for the roster and join_and_election_messages.cpp for the rest. */

#ifndef NETWORK_SESSION_MESSAGES_H
#define NETWORK_SESSION_MESSAGES_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "network_session_records.h"
#include "network_connection_messages.h"
#include "network_session_summary.h"
#include "saved_game_variant_types.h"

/* Field widths in the packet. The session ID and other common widths are in network_connection_messages.h. */
enum
{
	k_character_bits = 8,
	k_machine_address_bits = 48,           /* s_machine_address */
	k_user_id_bits = 96,                   /* XUID */
	k_session_key_bits = 128,
	k_member_identity_bits = 288,          /* s_session_member_identity */

	k_session_index_bits = 4,              /* one of the 16 members or players, or a limit minus one */
	k_session_count_bits = 5,              /* a count up to 16, a party index or the voice relay index plus one */
	k_session_mask_bits = 16,
	k_machine_player_slot_bits = 2,        /* one of a machine's four players */
	k_controller_index_bits = 2,

	k_session_mode_bits = 5,
	k_network_type_bits = 2,
	k_privacy_bits = 2,
	k_party_purpose_bits = 2,
	k_simulation_kind_bits = 2,
	k_language_bits = 4,
	k_engine_type_bits = 4,                /* e_match_engine */
	k_hopper_index_bits = 5,               /* A hopper is a matchmaking playlist. Its index travels as index plus one. */
	k_lobby_status_bits = 5,
	k_difficulty_bits = 3,                 /* a difficulty plus one */
	k_countdown_delay_bits = 2,
	k_countdown_seconds_bits = 12,
	k_matchmaking_progress_bits = 3,
	k_search_step_bits = 4,
	k_search_result_count_bits = 6,
	k_search_player_count_bits = 10,
	k_progress_time_bits = 10,             /* seconds left to gather players or start the match */

	k_hopper_level_bits = 7,
	k_hopper_rating_bits = 30,
	k_map_load_status_bits = 3,
	k_map_load_percent_bits = 7,
	k_address_translation_bits = 2,
	k_latency_bits = 11,                   /* round trip in milliseconds */
	k_hopper_map_status_bits = 2,
	k_online_round_status_bits = 4,
	k_player_change_kind_bits = 2,
	k_change_count_bits = 5,               /* 0 to 31, though each change list has room for 32 */

	k_join_type_bits = 2,
	k_join_level_bits = 8,                 /* a player's level plus one */
	k_join_rating_bits = 31,               /* a player's rating plus one */
	k_join_refusal_bits = 4,
	k_election_refusal_bits = 4,
	k_time_synchronize_bits = 1
};

/* Why a machine rejects a proposed host or leaves an election. */
enum e_election_refusal
{
	_election_refusal_no_session = 1,
	_election_refusal_joining,             /* or canceling a join */
	_election_refusal_leaving,
	_election_refusal_host_responds,       /* this peer still hears from the host the sender lost */
	_election_refusal_unknown_to_host,     /* the host does not recognize the sender */
	_election_refusal_other_host,          /* this peer hears from a different host */
	_election_refusal_other_candidate,     /* the proposed identity and roster index disagree */
	_election_refusal_no_roster,
	_election_refusal_unknown_sender,
	_election_refusal_closed,

	k_election_refusal_end
};

/* The four times a peer uses to follow the host's clock. The reply carries three times.
   The peer records the fourth when the reply arrives. The peer uses its local clock and the host
   uses the session clock. Both count milliseconds. */
enum e_time_synchronize_time
{
	_peer_send_time,
	_peer_receive_time,
	_host_receive_time,
	_host_send_time,

	k_time_synchronize_time_count
};

/* Whether an s_network_message_time_synchronize asks for the host's time or gives it. */
enum e_time_synchronize_type
{
	_time_synchronize_request,
	_time_synchronize_reply,

	k_time_synchronize_type_count
};

/* A peer asks the host to change settings of the session. It sets a change flag for each setting it sends.
   Only the leader can change settings, except that any peer can ask to stop matchmaking or withdraw that request. */
struct s_network_message_parameters_request
{
	s_session_id session_id;
	bool change_mode;
	byte padding_before_mode[3];
	long mode;                      /* e_network_session_mode */
	bool change_language;
	byte padding_before_language[3];
	long language;                  /* The host tests for a nonzero value here, even if the flag is clear. */
	bool change_privacy;
	byte padding_before_privacy[3];
	long privacy;                   /* e_network_session_privacy */
	bool change_party_purpose;
	byte padding_before_party_purpose[3];
	long party_purpose;             /* e_party_purpose */
	bool change_end_request;
	bool game_end_requested;

	bool change_hopper;
	byte padding_before_hopper_index;
	long hopper_index;              /* Playlist 0 through 15, or NONE to clear it. */
	bool change_stop_request;
	bool matchmaking_stop_requested;
	bool change_lobby_status;
	byte padding_before_lobby_status;
	long lobby_status;              /* e_matchmaking_status */

	bool change_summary;
	bool has_summary;               /* False with change_summary clears the roster summary. */
	byte padding_before_summary[2];
	byte summary[sizeof(s_session_summary)];

	bool change_map;
	byte padding_before_campaign_id[3];
	long campaign_id;               /* NONE for multiplayer. */
	long map_id;                    /* NONE if no map is selected. */
	char scenario_path[k_session_scenario_path_length];
	bool change_simulation_kind;
	byte padding_before_simulation_kind[3];
	long simulation_kind;           /* e_session_simulation_kind */
	bool change_game_variant;
	byte padding_before_multiplayer_rules[3];
	byte multiplayer_rules[k_game_variant_size];

	bool change_name;
	byte padding_before_name;
	union
	{
		wchar_t name[k_session_replicated_name_length];
		word name_words[k_session_replicated_name_length];
	};
	bool change_editing_status;
	union
	{
		byte leader_is_editing;
		bool leader_is_editing_flag;
	};
	bool change_difficulty;
	byte padding_before_difficulty;
	short difficulty;               /* Campaign difficulty 0 through 3, or NONE. */

	bool change_destination;
	bool has_destination;           /* False with change_destination clears the party's destination. */
	byte padding_before_destination[2];
	s_session_join_destination destination;
};
CHECK_SIZE(s_network_message_parameters_request, 0x59c);
CHECK_OFFSET(s_network_message_parameters_request, summary, 0x3c);
CHECK_OFFSET(s_network_message_parameters_request, multiplayer_rules, 0x3dc);
CHECK_OFFSET(s_network_message_parameters_request, destination, 0x558);

/* A peer asks the host to change the countdown before play starts. */
struct s_network_message_countdown_timer
{
	s_session_id session_id;
	bool start;                     /* Only the leader can start or stop the timer. Any peer can delay it. */
	byte padding_before_countdown[3];
	long countdown;                 /* Seconds remaining. */
	long countdown_mode;            /* an e_countdown_delay */
	long delaying_player_id[sizeof(XUID) / sizeof(long)];    /* Only for a delay by a player. */
};
CHECK_SIZE(s_network_message_countdown_timer, 0x20);

/* A peer confirms the session mode and the particular change it has seen. */
struct s_network_message_mode_acknowledge
{
	s_session_id session_id;
	long mode;                      /* e_network_session_mode */
	long mode_count;                /* The host increments this on each mode change. */
};
CHECK_SIZE(s_network_message_mode_acknowledge, 0x10);

/* The three 32-bit words of a player's identity (an XUID): the two halves of the user ID, then the user's flags. */
enum e_session_xuid_word
{
	_xuid_low,
	_xuid_high,
	_xuid_flags
};

/* A peer asks the host to add a local player. The XUID holds the user's online ID and flags.
   Here and in s_network_message_player_properties, the low word of voice_flags holds the mask
   of players this player has muted. The high word holds the voice flags. */
struct s_network_message_player_add
{
	s_session_id session_id;
	long slot;                      /* Local player slot on the sending machine, 0 through 3. */
	dword identity[sizeof(XUID) / sizeof(dword)];
	long controller_index;          /* Controller on that machine, 0 through 3. */
	byte properties[sizeof(s_player_properties)];
	long voice_flags;
};
CHECK_SIZE(s_network_message_player_add, 0xb0);

/* The host refuses to add a player. The slot and identity are those of the request. */
struct s_network_message_player_refuse
{
	s_session_id session_id;
	long slot;
	dword identity[sizeof(XUID) / sizeof(dword)];
};
CHECK_SIZE(s_network_message_player_refuse, 0x18);

/* A peer asks the host to remove one of its local players. The host knows the machine from the channel, so the slot
   is enough to name the player. */
struct s_network_message_player_remove
{
	s_session_id session_id;
	long slot;
};
CHECK_SIZE(s_network_message_player_remove, 0xc);

/* A peer updates an occupied local slot. The host keeps the requested and assigned settings separately. */
struct s_network_message_player_properties
{
	s_session_id session_id;
	long slot;
	long controller_index;
	byte properties[sizeof(s_player_properties)];
	long voice_flags;
};
CHECK_SIZE(s_network_message_player_properties, 0xa4);

/* A peer sends its s_session_member_properties as one block. The codec in network_messages_membership.cpp
   uses s_message_peer_properties to pack the individual fields. */
struct s_network_message_peer_properties
{
	s_session_id session_id;
	byte properties[sizeof(s_session_member_properties)];
};
CHECK_SIZE(s_network_message_peer_properties, 0xd0);

/* The leader names the machine that is to lead the session, or to be booted. */
struct s_network_message_peer_identity
{
	s_session_id session_id;
	s_session_member_identity identity;
};
CHECK_SIZE(s_network_message_peer_identity, 0x2c);

/* A machine asks to join. The version and session ID form the same header as a session query. */
struct s_network_message_joining_request
{
	word version;                   /* k_session_query_version */
	word padding_before_session_id;
	s_session_id session_id;
	s_session_join_request request;
};
CHECK_SIZE(s_network_message_joining_request, 0x1b8);
CHECK_OFFSET(s_network_message_joining_request, request, 0xc);

/* A machine cancels a join by repeating its nonce, the number it generates for that join attempt.
   The host uses only the address to find the member. */
struct s_network_message_join_abort
{
	s_session_id session_id;
	long nonce[k_join_nonce_words];
};
CHECK_SIZE(s_network_message_join_abort, 0x10);

/* The host refuses a join or reports whether it could cancel one. */
struct s_network_message_join_refusal
{
	s_session_id session_id;
	long reason;                    /* an e_join_refusal */
};
CHECK_SIZE(s_network_message_join_refusal, 0xc);

#pragma pack(push, 2)
/* The host proposes a successor. A peer confirms by echoing the index and identity together. */
struct s_network_message_handoff
{
	s_session_id session_id;
	s_session_member_identity identity;
	short member_index;             /* Index of the proposed host in the current roster. */
};
#pragma pack(pop)
CHECK_SIZE(s_network_message_handoff, 0x2e);
CHECK_OFFSET(s_network_message_handoff, member_index, 0x2c);

/* A machine that is not the host sends this reply when a peer announces itself on a new channel.
   If the session is missing or the host does not recognize the peer, the reply has no details.
   An outgoing host also uses this message to name its successor. */
struct s_network_message_host_decline
{
	s_session_id session_id;
	bool has_details;               /* Set if the fields below count. If clear, the message ends here. */
	bool recognizes_sender;         /* The peer that announced itself has a roster entry. */
	bool has_identity;              /* Set if identity names the host this machine follows, or the successor. */
	byte padding_before_identity;
	s_session_member_identity identity;
};
CHECK_SIZE(s_network_message_host_decline, 0x30);

/* A peer that has lost the host sends the others its choice of a new one. */
struct s_network_message_election
{
	s_session_id session_id;
	s_session_peer_map map;
};
CHECK_SIZE(s_network_message_election, 0xc8);

/* An s_session_member_identity as plain bytes. In the message below it follows a single flag without padding for
   alignment, as the dispatcher copies it. */
struct s_member_identity_bytes
{
	byte bytes[sizeof(s_session_member_identity)];
};

/* A machine refuses a proposed host and gives the reason.
   It can reject a proposal while still taking part in the election.
   A machine that leaves during an election tries to send this message to each member with a channel.
   The reason is _election_refusal_closed. */
struct s_network_message_election_refuse
{
	s_session_id session_id;
	long reason;                    /* an e_election_refusal */
	bool has_identity;              /* the sender names the host that it follows */
	s_member_identity_bytes identity;
	byte padding_after_identity[3];
};
CHECK_SIZE(s_network_message_election_refuse, 0x34);

/* A peer asks for the host's time, or the host answers. The request carries the peer's send time. The reply echoes
   it and adds both host times.
   The peer records arrival locally. Times still missing from a decoded request are NONE. */
struct s_network_message_time_synchronize
{
	s_session_id session_id;
	long times[k_time_synchronize_time_count];
	word type;                      /* an e_time_synchronize_type */
	byte padding_after_type[2];
};
CHECK_SIZE(s_network_message_time_synchronize, 0x1c);

#endif
