/* The messages that the machines of a session send each other, as they lie in memory. The session
   fills them in and handles them (network_session_host_and_peers.cpp), and the message table packs them
   (network_messages_membership.cpp, network_messages_parameters.cpp and join_and_election_messages.cpp).
   A message that holds nothing but the session's ID is an s_session_id. */

#ifndef NETWORK_SESSION_MESSAGES_H
#define NETWORK_SESSION_MESSAGES_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "network_session_records.h"
#include "network_connection_messages.h"

/* How many bits these messages use for a value, besides those of network_connection_messages.h. */
enum
{
	k_character_bits = 8,
	k_wide_character_bits = 16,
	k_machine_address_bits = 48,           /* s_session_machine */
	k_user_id_bits = 96,                   /* XUID */
	k_session_key_bits = 128,
	k_member_identity_bits = 288,          /* s_session_member_identity */

	k_session_index_bits = 4,              /* one of the 16 members or players, or a limit minus one */
	k_session_count_bits = 5,              /* up to 16 of them, or an index plus one */
	k_session_mask_bits = 16,
	k_player_slot_bits = 2,                /* one of a machine's four players */
	k_controller_index_bits = 2,

	k_session_mode_bits = 5,
	k_network_type_bits = 2,
	k_privacy_bits = 2,
	k_lobby_mode_bits = 2,
	k_simulation_kind_bits = 2,
	k_language_bits = 4,
	k_engine_type_bits = 4,                /* what a match is about */
	k_hopper_index_bits = 5,               /* an index plus one */
	k_lobby_status_bits = 5,
	k_difficulty_bits = 3,                 /* a difficulty plus one */
	k_countdown_delay_bits = 2,
	k_countdown_seconds_bits = 12,
	k_matchmaking_progress_bits = 3,
	k_search_step_bits = 4,
	k_search_result_count_bits = 6,
	k_search_player_count_bits = 10,
	k_progress_time_bits = 10,

	k_hopper_level_bits = 7,
	k_hopper_rating_bits = 30,
	k_map_load_status_bits = 3,
	k_map_load_percent_bits = 7,
	k_address_translation_bits = 2,
	k_latency_bits = 11,
	k_hopper_map_status_bits = 2,
	k_online_round_status_bits = 4,
	k_player_change_kind_bits = 2,
	k_change_count_bits = 5,               /* up to k_membership_update_maximum_changes */

	k_join_type_bits = 2,
	k_join_level_bits = 8,                 /* a player's level plus one */
	k_join_rating_bits = 31,               /* a player's rating plus one */
	k_join_refusal_bits = 4,
	k_election_refusal_bits = 4,
	k_time_synchronize_bits = 1
};

/* A peer asks the host to change settings. Each change has a flag of its own. The host takes most
   changes only from the leader, but any member can ask to stop matchmaking. */
struct s_network_message_parameters_request
{
	s_session_id session_id;
	bool change_mode;
	byte unknown09[3];
	long mode;
	bool change_language;
	byte unknown11[3];
	long language;
	bool change_privacy;
	byte unknown19[3];
	long privacy;
	bool change_lobby_mode;
	byte unknown21[3];
	long lobby_mode;
	bool change_end_request;
	bool game_end_requested;
	bool change_hopper;
	byte unknown2b;
	long matchmaking_list_index;
	bool change_stop_request;
	bool matchmaking_stop_requested;
	bool change_lobby_status;
	byte unknown33;
	long lobby_status;
	bool change_summary;
	bool has_summary;
	byte unknown3a[2];
	byte summary[0x308];
	bool change_map;
	byte unknown345[3];
	long campaign_id;
	long map_id;
	char scenario_path[0x80];
	bool change_simulation_kind;
	byte unknown3d1[3];
	long simulation_kind;
	bool change_game_variant;
	byte unknown3d9[3];
	byte multiplayer_rules[0x130];
	bool change_name;
	byte unknown50d;
	union { wchar_t name[32]; word name_words[32]; };
	bool change_editing_status;
	union { byte leader_is_editing; bool leader_is_editing_flag; };
	bool change_difficulty;
	byte unknown551;
	short difficulty;
	bool change_destination;
	bool has_destination;
	byte unknown556[2];
	s_session_join_destination destination;
};
CHECK_SIZE(s_network_message_parameters_request, 0x59c);
CHECK_OFFSET(s_network_message_parameters_request, summary, 0x3c);
CHECK_OFFSET(s_network_message_parameters_request, multiplayer_rules, 0x3dc);
CHECK_OFFSET(s_network_message_parameters_request, destination, 0x558);

/* The leader starts or stops the countdown, or a player delays it. */
struct s_network_message_countdown_timer
{
	s_session_id session_id;
	bool start;
	byte unknown09[3];
	long countdown;
	long mode;                      /* an e_countdown_delay */
	long delaying_player_id[3];
};
CHECK_SIZE(s_network_message_countdown_timer, 0x20);

/* A peer confirms a play mode. The count tells the host which change the peer has seen. */
struct s_network_message_mode_acknowledge
{
	s_session_id session_id;
	long mode;
	long mode_count;
};
CHECK_SIZE(s_network_message_mode_acknowledge, 0x10);

/* A peer adds one of its local players. Identities are a user's online ID and flags. */
struct s_network_message_player_add
{
	s_session_id session_id;
	long slot;
	dword identity[3];
	long controller_index;
	byte properties[0x90];
	long voice_flags;
};
CHECK_SIZE(s_network_message_player_add, 0xb0);

/* The host's refusal repeats the slot and identity of the request. */
struct s_network_message_player_refuse
{
	s_session_id session_id;
	long slot;
	dword identity[3];
};
CHECK_SIZE(s_network_message_player_refuse, 0x18);

/* The host knows the machine from the channel, so the slot is enough to name the player. */
struct s_network_message_player_remove
{
	s_session_id session_id;
	long slot;
};
CHECK_SIZE(s_network_message_player_remove, 0xc);

struct s_network_message_player_properties
{
	s_session_id session_id;
	long slot;
	long controller_index;
	byte properties[0x90];
	long voice_flags;
};
CHECK_SIZE(s_network_message_player_properties, 0xa4);

/* A machine reports its map progress and connection quality (s_session_parameters). */
struct s_network_message_peer_properties
{
	s_session_id session_id;
	byte properties[0xc8];
};
CHECK_SIZE(s_network_message_peer_properties, 0xd0);

/* The leader names the machine that is to lead the session, or to be booted. */
struct s_network_message_peer_identity
{
	s_session_id session_id;
	s_session_member_identity identity;
};
CHECK_SIZE(s_network_message_peer_identity, 0x2c);

/* A machine asks to join, or to have such a request forgotten. */
struct s_network_message_join_request
{
	word version;                   /* k_session_query_version */
	word unknown02;
	s_session_id session_id;
	s_session_join_request request;
};
CHECK_SIZE(s_network_message_join_request, 0x1b8);
CHECK_OFFSET(s_network_message_join_request, request, 0xc);

struct s_network_message_join_abort
{
	s_session_id session_id;
	long nonce[2];
};
CHECK_SIZE(s_network_message_join_abort, 0x10);

struct s_network_message_join_refuse
{
	s_session_id session_id;
	long reason;                    /* an e_join_refusal */
};
CHECK_SIZE(s_network_message_join_refuse, 0xc);

/* The host proposes a successor, and each peer sends the proposal back to confirm it. */
#pragma pack(push, 2)
struct s_network_message_handoff
{
	s_session_id session_id;
	s_session_member_identity identity;
	short member_index;
};
#pragma pack(pop)
CHECK_OFFSET(s_network_message_handoff, member_index, 0x2c);

/* A machine that is not the host answers with the host it knows of, if any. */
struct s_network_message_host_decline
{
	s_session_id session_id;
	bool has_reason;
	bool recognizes_sender;
	bool has_identity;
	byte unknown0b;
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

/* An s_session_member_identity at any address. */
struct s_member_identity_bytes
{
	byte bytes[sizeof(s_session_member_identity)];
};

/* The answer to an election message from a machine that takes no part in the election. */
struct s_network_message_election_refuse
{
	s_session_id session_id;
	long reason;                    /* an e_election_refusal */
	bool has_identity;              /* the sender names the host that it follows */
	s_member_identity_bytes identity;
	byte unknown31[3];
};
CHECK_SIZE(s_network_message_election_refuse, 0x34);

enum e_election_refusal
{
	_election_refusal_no_session = 1,
	_election_refusal_joining,             /* or canceling a join */
	_election_refusal_leaving,
	_election_refusal_host_responds,       /* the lost host still answers the machine that refuses */
	_election_refusal_unknown_to_host,     /* the sender is no member of the host that refuses */
	_election_refusal_other_host,
	_election_refusal_other_candidate,     /* the sender proposes someone this machine does not know */
	_election_refusal_no_roster,
	_election_refusal_unknown_sender,
	_election_refusal_closed,

	k_election_refusal_end
};

/* When the peer sent and received the exchange, by its own clock, and when the host received and sent it,
   by the clock of the session. */
enum e_time_synchronize_time
{
	_peer_send_time,
	_peer_receive_time,
	_host_receive_time,
	_host_send_time,

	k_time_synchronize_time_count
};

/* A peer asks for the host's clock. */
struct s_network_message_time_synchronize
{
	s_session_id session_id;
	long times[k_time_synchronize_time_count];
	word type;                      /* an e_time_synchronize_type */
	byte unknown1a[2];
};
CHECK_SIZE(s_network_message_time_synchronize, 0x1c);

enum e_time_synchronize_type
{
	_time_synchronize_request,
	_time_synchronize_reply,

	k_time_synchronize_type_count
};

#endif
