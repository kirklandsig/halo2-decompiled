/* A network session tracks the machines in a party or match and the players on each machine.
   The host sends changes to the membership and game settings separately. The session keeps
   a copy of each so it can send just the changes to peers that have the previous version. */

#ifndef NETWORK_SESSION_RECORDS_H
#define NETWORK_SESSION_RECORDS_H

#include <xtl.h>
#include <xonline.h>
#include "base_definitions.h"
#include "layout_checks.h"
#include <wchar.h>
#include <string.h>
#include "network_address_checks.h"
#include "network_channel_owner.h"

/* A session holds up to 16 machines and 16 players. One machine brings up to four of them. */
#define MAXIMUM_PLAYERS_PER_SESSION 16
#define MAXIMUM_PLAYERS_PER_MACHINE 4

/* The state of a session's link: how this machine takes part in it (c_network_game_session::state).
   A peer goes from joining to established, a machine that opens a session starts as its host. */
enum e_network_session_state
{
	_network_session_state_none,            /* closed */
	_network_session_state_joining,         /* waits for the host's first roster and settings */
	_network_session_state_leaving_join,    /* asks the host to forget the join request */
	_network_session_state_established,     /* a peer of the host */
	_network_session_state_leaving,         /* a peer that asked the host to let it go */
	_network_session_state_hosting,
	_network_session_state_disbanding,      /* the host has told its peers and closes on the next tick */
	_network_session_state_host_handoff,    /* the host looks for a successor */
	_network_session_state_host_transition, /* the new host waits for the peers to confirm it */
	_network_session_state_election,        /* the peers of a lost host agree on a new one */
	_network_session_state_disconnected     /* keeps the reason until the session manager reads it */
};

/* A live session has a roster and settings. It can still be about to end. */
#define SESSION_STATE_IS_LIVE(state) \
	((state) > _network_session_state_leaving_join && (state) <= _network_session_state_host_transition)

/* This machine is the host, also while it disbands the session or hands it over. */
#define SESSION_STATE_IS_HOSTING(state) \
	((state) == _network_session_state_hosting || (state) == _network_session_state_disbanding || \
	(state) == _network_session_state_host_handoff || (state) == _network_session_state_host_transition)

/* What the members of a session do together (c_network_game_session::session_mode). The host sets the
   mode and every member confirms it. A party goes through the matchmaking and party join modes. */
enum e_network_session_mode
{
	_network_session_mode_none,
	_network_session_mode_lobby,
	_network_session_mode_start_game,       /* the host builds the roster and may hand over the session */
	_network_session_mode_start_game_alternate, /* nothing sets it, the readers treat it as start_game */
	_network_session_mode_in_game,
	_network_session_mode_post_game,

	/* The party looks for a match. */
	_network_session_mode_matchmaking_role_choice,    /* the host chooses between searching and hosting */
	_network_session_mode_matchmaking_search,
	_network_session_mode_matchmaking_joining,        /* the host joins the match it found */
	_network_session_mode_matchmaking_party_transfer, /* the other machines follow the host into it */
	_network_session_mode_matchmaking_hosting,        /* the host opens a match of its own */
	_network_session_mode_matchmaking_gathering,      /* that match waits for more players */
	_network_session_mode_matchmaking_match_start,    /* that match has its players and teams */
	_network_session_mode_matchmaking_joined_wait,    /* the party waits for the other host to start */
	_network_session_mode_match_departure,  /* the host of a match asks its members to leave */

	/* The party moves into another session that its leader chose. */
	_network_session_mode_party_join_reserve,   /* the host asks for places for the whole party */
	_network_session_mode_party_join_connect,   /* the host waits for its own link to the target */
	_network_session_mode_party_join_transfer,  /* the other machines join the target */
	_network_session_mode_party_join_departure, /* the host lets the others leave first */

	k_network_session_mode_count
};

/* What the party gathers for (c_network_game_session::lobby_mode): a game that its leader sets up, or the
   matchmaking. */
enum e_party_purpose
{
	_party_purpose_none,
	_party_purpose_own_game,        /* a campaign or custom game */
	_party_purpose_matchmaking,

	k_party_purpose_count
};

/* The network a session runs on (c_network_game_session::network_type). */
enum e_network_session_type
{
	_network_session_type_offline,
	_network_session_type_system_link,
	_network_session_type_online,

	k_network_session_type_count
};

/* How far a machine is with the selected map (s_session_parameters::map_load_status). */
enum e_map_load_status
{
	_map_load_status_none,
	_map_load_status_failed,
	_map_load_status_copying,
	_map_load_status_ready,
	_map_load_status_in_game, /* the game already runs on this map */

	k_map_load_status_count
};

/* Who may join a session (c_network_game_session::privacy). */
enum e_network_session_privacy
{
	_network_session_privacy_public,
	_network_session_privacy_private,       /* only with an invitation */
	_network_session_privacy_closed,

	k_network_session_privacy_count
};

/* A session's host puts it in the session's description, together with k_game_build_number. */
enum { k_network_session_protocol = 4 };

/* What holds up a countdown in the lobby (c_network_game_session::countdown_mode). */
enum e_countdown_delay
{
	_countdown_delay_none,
	_countdown_delay_by_player,   /* delaying_player_id names the player */
	_countdown_delay_by_machines, /* a machine does not have the map ready yet */

	k_countdown_delay_count
};

/* How the machines of a session share the simulation of a game (c_network_game_session::simulation_kind). */
enum e_session_simulation_kind
{
	_session_simulation_local,         /* one machine simulates by itself */
	_session_simulation_synchronous,   /* every machine runs the whole game in step with the host */
	_session_simulation_distributed,   /* the host decides, the others predict */

	k_session_simulation_kind_count
};

/* Why this machine lost a session (kept with _network_session_state_disconnected). */
enum e_network_session_disconnect_reason
{
	_network_session_disconnect_reason_booted = 1
};

/* What the host answers to a request to join. Zero lets the machine in. */
enum e_join_refusal
{
	_join_refusal_none,
	_join_refusal_private = 2,
	_join_refusal_unavailable = 3,      /* no host, or one that cannot take the request now */
	_join_refusal_full = 4,
	_join_refusal_member_without_channel = 5,
	_join_refusal_no_channel = 7,       /* the observer has no channel left */
	_join_refusal_canceled,             /* as the machine asked */
	_join_refusal_cancel_failed,

	/* The host of a match also checks the request against its roster and playlist. */
	_join_refusal_not_from_search = 10,
	_join_refusal_player_not_on_roster = 11,
	_join_refusal_no_players = 12,
	_join_refusal_no_common_group = 14,
	_join_refusal_group_already_listed = 15
};

/* The first 64 bits of each message identify the session. */
struct s_message_header
{
	byte data[8];
};

/* The destination tells the party which session to join. It starts at offset 0x558 in
   a parameter request and 0x1488 in an update. Both use the same destination codec. */
struct s_session_join_destination
{
	long uses_local_key;
	byte session_id[8];
	byte session_key[16];
	byte host_address[36];
	long network_mode;
};

/* The hardware address of a machine. It stays the same when the machine's network address changes. */
struct s_session_machine
{
	byte address[6];
};

/* A machine in a session: its network address as the console's library keeps it (XNADDR). */
struct s_session_member_identity
{
	union
	{
		dword words[9];
		struct
		{
			byte unknown00[0xa];
			s_session_machine machine;
			byte unknown10[0x24 - 0x10];
		};
	};
};
CHECK_SIZE(s_session_member_identity, 0x24);
CHECK_OFFSET(s_session_member_identity, machine, 0xa);

struct s_session_player_id
{
	byte index;
	byte unknown1;
	byte unknown2;
	byte unknown3;
	byte unknown4[8];
};

enum { k_session_player_name_length = 32 };  /* with the zero at the end */

struct s_session_player
{
	byte active;
	byte has_left_game;
	short index;
	long controller;
	s_session_machine machine;
	s_session_player_id id;
	byte unknown1a[2];
	wchar_t name[k_session_player_name_length];
	byte appearance[16];
	byte unknown6c[0x98 - 0x6c];
	byte team_index;
	byte unknown99[0xa0 - 0x99];
	long matchmaking_list_index;
	short adjusted_level;
	short hopper_level;
	long hopper_rating;
	byte unknownac[0xe4 - 0xac];
};
CHECK_SIZE(s_session_player, 0xe4);
CHECK_OFFSET(s_session_player, name, 0x1c);
CHECK_OFFSET(s_session_player, team_index, 0x98);
CHECK_OFFSET(s_session_player, matchmaking_list_index, 0xa0);
CHECK_OFFSET(s_session_player, hopper_rating, 0xa8);

/* The game starts with the selected map, rules and roster. Each machine adds its own address. */
struct s_session_options
{
	long type;                      /* the kind of game, an e_game_loop_state */
	char simulation_mode;           /* _simulation_local through _simulation_distributed_authority */
	byte network_type;              /* one more than the session's e_network_session_type, or 0 without a session */
	short updates_per_second;
	byte game_id[8];
	long initial_random_state;
	long campaign_id;
	long map_id;
	char name[0x104];               /* the path of the map's scenario */
	short starting_bsp_index;
	byte unknown122[0x12a - 0x122];
	short selected_difficulty;
	byte is_cooperative;
	byte is_solo_start[3];
	long hopper_index;              /* only for a multiplayer game */
	byte multiplayer_rules[0x130];
	byte unknown264[4];
	long machine_mask;
	s_session_machine machines[MAXIMUM_PLAYERS_PER_SESSION];
	byte local_machine_valid;
	s_session_machine local_machine;
	byte unknown2d3;
	s_session_player players[MAXIMUM_PLAYERS_PER_SESSION];
};

struct s_session_id
{
	long low;
	long high;
};

/* A member's name and description, with the zero at the end. */
enum
{
	k_member_name_length = 16,
	k_member_description_length = 32
};

/* Each member reports 0xc8 bytes of properties, including its map progress and connection quality. */
struct s_session_parameters
{
	wchar_t name[k_member_name_length];
	wchar_t description[k_member_description_length];
	long map_load_status;           /* an e_map_load_status */
	long map_load_percent;
	long downstream_bandwidth;
	long estimated_bandwidth;
	long address_translation_mode;
	/* The mask includes this machine and each peer with a probe result. The next three values
	   give the minimum, trimmed mean and maximum of the peers' median round-trip times.
	   Each median is clamped to 50 through k_member_latency_maximum milliseconds. */
	byte member_latency[16];
	long hopper_map_status[16];
	long online_round_status;
};

/* The words of a member's latency. A message sends the mask in 16 bits and each round-trip time in 11. */
enum e_member_latency_index
{
	_reachable_member_mask,
	_minimum_latency,
	_average_latency,
	_maximum_latency
};

enum { k_member_latency_maximum = 2000 };  /* milliseconds */

/* Each flag covers a group of member properties. A clear flag leaves that group unchanged. */
struct s_session_parameters_update
{
	union { bool name_changed; byte has_names; };
	byte unknown01;
	union { wchar_t name[k_member_name_length]; word name_words[k_member_name_length]; };
	union { wchar_t description[k_member_description_length]; word description_words[k_member_description_length]; };
	union { bool map_status_changed; byte has_map_status; };
	byte unknown63;
	long map_load_status;
	long map_load_percent;
	union { bool network_quality_changed; byte has_network_quality; };
	byte unknown6d[3];
	union { long downstream_bandwidth; dword downstream_bandwidth_bits; };
	union { long estimated_bandwidth; dword estimated_bandwidth_bits; };
	long address_translation_mode;
	long member_latency[4];
	union { bool hopper_map_status_changed; byte has_hopper_map_status; };
	byte unknown8d[3];
	union { byte hopper_map_status[0x40]; long map_status[4][4]; };
	union { bool online_round_status_changed; byte has_round_status; };
	byte unknownd1[3];
	long online_round_status;
};
CHECK_SIZE(s_session_parameters_update, 0xd8);
CHECK_OFFSET(s_session_parameters_update, member_latency, 0x7c);
CHECK_OFFSET(s_session_parameters_update, hopper_map_status, 0x90);

/* Each 0x10c-byte member record maps up to four local slots to indices in the session's player list. */
struct s_session_member
{
	union { dword words[9]; s_session_member_identity identity; };
	/* In a union, so that a compiler may not assume that nothing else reaches these bytes. The updates
	   of the roster copy them as a block. */
	union
	{
		struct
		{
			union { bool properties_valid; byte properties_valid_byte; };
			byte unknown25[3];
			s_session_parameters properties;
		};
		byte properties_block[0xcc];
	};
	s_session_id id;
	long player_count;
	long player_indices[4];
};
CHECK_SIZE(s_session_member, 0x10c);
CHECK_OFFSET(s_session_member, words, 0x0);
CHECK_OFFSET(s_session_member, properties_valid, 0x24);
CHECK_OFFSET(s_session_member, properties_valid_byte, 0x24);
CHECK_OFFSET(s_session_member, properties, 0x28);

/* The game roster starts with a machine mask followed by six-byte addresses in member order. */
struct s_game_roster_machines
{
	long data[27];
};

/* The player part of the roster holds 16 records of type s_session_player. */
struct s_game_roster_players
{
	long data[0x390];
};

/* The player's requested settings and the host's assigned settings each occupy 0x90 bytes. */
struct s_player_properties
{
	wchar_t name[k_session_player_name_length];
	long appearance[4];
	byte group_title[32];
	long clan_id[3];
	char team;
	byte handicap;
	byte displayed_level;
	byte highest_level;
	byte has_reached_betrayal_limit;
	byte access_level;
	byte unknown82[2];
	long matchmaking_list_index;
	short adjusted_level;
	short hopper_level;
	long hopper_rating;
};

#pragma pack(push, 1)
/* The flags of a user ID (XUID::dwUserFlags). An account's guests have a number in the two lowest bits. An ID
   that a machine makes for a player without an account (machine_identifier_build) has the signature. */
#define k_local_user_signature 0xbad00000
enum { k_user_guest_number_mask = 3 };

/* The first 12 bytes of each 0x13c-byte player record identify the user by online ID and flags. */
struct s_network_session_player
{
	unsigned __int64 user_id;
	dword user_flags;
	union { long member_index; short member_index_low; };
	union { long slot; short slot_low; };
	long controller_index;
	byte requested_properties[0x90];
	byte assigned_properties[0x90];
	long voice_flags;
};
CHECK_SIZE(s_network_session_player, 0x13c);
CHECK_OFFSET(s_network_session_player, member_index, 0xc);
CHECK_OFFSET(s_network_session_player, member_index_low, 0xc);
CHECK_OFFSET(s_network_session_player, slot, 0x10);
CHECK_OFFSET(s_network_session_player, slot_low, 0x10);
CHECK_OFFSET(s_network_session_player, controller_index, 0x14);
CHECK_OFFSET(s_network_session_player, requested_properties, 0x18);
CHECK_OFFSET(s_network_session_player, assigned_properties, 0xa8);
CHECK_OFFSET(s_network_session_player, voice_flags, 0x138);

#pragma pack(pop)

/* The machines and players of a session. The session keeps this block from membership_version on, and
   from baseline_membership_version on a copy of the one its host last sent. Peers get the changes. */
struct s_network_session_membership
{
	long version;
	long leader_index;
	long member_count;
	s_session_member members[16];
	long player_count;
	/* Member indices are consecutive. Player indices can have gaps, so each occupied slot has a bit. */
	dword player_mask;
	s_network_session_player players[16];
};
CHECK_SIZE(s_network_session_membership, 0x2494);
CHECK_OFFSET(s_network_session_membership, version, 0x0);
CHECK_OFFSET(s_network_session_membership, leader_index, 0x4);
CHECK_OFFSET(s_network_session_membership, member_count, 0x8);
CHECK_OFFSET(s_network_session_membership, members, 0xc);
CHECK_OFFSET(s_network_session_membership, player_count, 0x10cc);
CHECK_OFFSET(s_network_session_membership, player_mask, 0x10d0);
CHECK_OFFSET(s_network_session_membership, players, 0x10d4);

#pragma pack(push, 1)
/* The table at offset 0x72dc uses 0x14 bytes per member to track its channel and last updates. */
struct s_network_session_member_state
{
	byte is_initialized;
	bool has_channel;
	bool owes_mode_ack;
	bool needs_reestablishment;
	long channel_index;
	long last_membership_version;
	long last_parameters_version;
	long join_time;
};

/* A place held for a player of a party until the player joins. The timeout is in milliseconds. NONE
   keeps the reservation from expiring. */
struct s_network_session_reservation
{
	bool active;
	bool joined;
	byte party_session_id[8];
	byte identity[12];
	byte unknown16[2];
	long hopper_level;
	long time;
	long timeout;
};

#pragma pack(pop)

/* How a machine found the session it asks to join. Any other join leaves the type at zero. */
enum { _join_type_matchmaking = 2 };

struct s_matchmaking_join_details
{
	long join_type;
	long host_downstream_bandwidth;
	long host_upstream_bandwidth;
	long search_time;
	long median_round_trip_time;
	long average_level;
	long maximum_level;
	long minimum_level;
	dword common_group_id[3];
};
CHECK_SIZE(s_matchmaking_join_details, 0x2c);
CHECK_OFFSET(s_matchmaking_join_details, join_type, 0x0);
CHECK_OFFSET(s_matchmaking_join_details, search_time, 0xc);
CHECK_OFFSET(s_matchmaking_join_details, average_level, 0x14);
CHECK_OFFSET(s_matchmaking_join_details, maximum_level, 0x18);
CHECK_OFFSET(s_matchmaking_join_details, minimum_level, 0x1c);
CHECK_OFFSET(s_matchmaking_join_details, common_group_id, 0x20);

/* What a machine tells the host when it asks to join: its players, its party and itself. The nonce lets
   the host recognize the request if the machine cancels it. */
struct s_session_join_request
{
	long player_count;
	XUID player_identities[MAXIMUM_PLAYERS_PER_SESSION];
	long hopper_levels[16];
	long hopper_ratings[16];
	byte party_session_id[8];
	bool reserves_places;          /* for the whole party, whose members join later */
	byte unknown14d[3];
	long reservation_timeout;      /* in milliseconds, or NONE */
	s_matchmaking_join_details details;
	long nonce[2];
	s_session_member_identity member_identity;
};
CHECK_SIZE(s_session_join_request, 0x1ac);
CHECK_OFFSET(s_session_join_request, player_count, 0x0);
CHECK_OFFSET(s_session_join_request, player_identities, 0x4);
CHECK_OFFSET(s_session_join_request, hopper_levels, 0xc4);
CHECK_OFFSET(s_session_join_request, hopper_ratings, 0x104);
CHECK_OFFSET(s_session_join_request, party_session_id, 0x144);
CHECK_OFFSET(s_session_join_request, reserves_places, 0x14c);
CHECK_OFFSET(s_session_join_request, reservation_timeout, 0x150);
CHECK_OFFSET(s_session_join_request, details, 0x154);
CHECK_OFFSET(s_session_join_request, nonce, 0x180);
CHECK_OFFSET(s_session_join_request, member_identity, 0x188);

/* A machine list in the order in which its owner learned of the machines, for an election. The first
   mask marks machines that the proposed host can reach, the second those that agree on it. */
struct s_session_peer_map
{
	s_session_member_identity previous_host;
	s_session_member_identity proposed_host;
	long membership_version;
	long host_member_index;
	long host_bandwidth_estimate;
	long machine_count;
	s_session_machine machines[16];
	dword reachable_mask;
	dword connected_mask;
};
CHECK_SIZE(s_session_peer_map, 0xc0);
CHECK_OFFSET(s_session_peer_map, membership_version, 0x48);
CHECK_OFFSET(s_session_peer_map, reachable_mask, 0xb8);

/* What a session keeps while its link is in one state. These records share one block, which starts
   clear in every state. All times are in milliseconds. */
#define SESSION_STATE_DATA_SIZE 0x1f8

/* joining: the host and the request, which is sent again until the host answers */
struct s_network_session_joining_data
{
	long host_channel_index;
	s_session_member_identity host_identity;
	s_network_address_and_port host_address;
	s_session_join_request request;
	long start_time;
	long channel_connected_time;
	long request_count;
	long request_time;
};
CHECK_SIZE(s_network_session_joining_data, SESSION_STATE_DATA_SIZE);

/* leaving_join: the original nonce tells the host which request is taken back */
struct s_network_session_leaving_join_data
{
	s_session_member_identity host_identity;
	s_network_address_and_port host_address;
	s_session_member_identity member_identity;
	long nonce[2];
	long join_start_time;
	long start_time;
	long last_send_time;
};

/* leaving: a peer repeats its request until the host lets it go */
struct s_network_session_leaving_data
{
	long start_time;
	long last_request_time;
};

/* host_handoff: the host proposes a successor to its peers and gives it the session once they know it */
struct s_network_session_handoff_data
{
	bool is_leaving;                /* the host goes once another machine has taken over */
	byte unknown01[3];
	dword candidate_mask;
	long search_start_time;
	long selected_host_index;
	bool is_proposed;
	byte unknown11[3];
	long proposal_time;
	dword acknowledged_mask;
	bool is_committed;
	byte unknown1d[3];
	long commit_time;
};
CHECK_SIZE(s_network_session_handoff_data, 0x24);
CHECK_OFFSET(s_network_session_handoff_data, acknowledged_mask, 0x18);

/* host_transition: the new host counts the peers that it has told and that have answered */
struct s_network_session_transition_data
{
	bool is_leaving;
	bool should_find_better_host;   /* look for a successor again after the change */
	byte unknown02[2];
	long former_host_index;
	long start_time;
	dword notified_mask;
	dword ready_mask;
	dword leaving_mask;
};
CHECK_SIZE(s_network_session_transition_data, 0x18);
CHECK_OFFSET(s_network_session_transition_data, ready_mask, 0x10);

/* election: every peer sends its map around until all name the same host */
struct s_network_session_election_data
{
	long start_time;
	long send_time;
	long selection_time;
	long selected_host_index;
	s_session_peer_map map;
	dword pending_member_mask;      /* members that have answered lately */
	dword failed_member_mask;
	union
	{
		long answer_times[16];      /* of each member's last message */
		__int64 stack_alignment;    /* the original aligns a local copy of this record to eight bytes */
	};
};
CHECK_SIZE(s_network_session_election_data, 0x118);
CHECK_OFFSET(s_network_session_election_data, map, 0x10);
CHECK_OFFSET(s_network_session_election_data, pending_member_mask, 0xd0);

/* A local player that the host refused, by the slot on this machine. The user ID keeps the refusal from
   applying to the next user of the slot. */
#pragma pack(push, 1)
struct s_session_refused_player
{
	bool is_refused;
	XUID user_id;
};
#pragma pack(pop)
CHECK_SIZE(s_session_refused_player, 0xd);

/* What a session is for. */
enum e_network_session_kind
{
	_network_session_kind_none,
	_network_session_kind_party,
	_network_session_kind_match,

	k_network_session_kind_count
};

#pragma pack(push, 1)
class c_network_game_session : public c_network_channel_owner
{
public:
	bool channel_is_host_or_local(long channel_index);
	bool channel_is_trusted(long channel_index);
	bool channel_may_send(long channel_index, bool force);
	void channel_connection_changed(long channel_index, long remote_index, bool connected);
	long find_member_by_channel(long channel_index);

	void *out_of_band_sender;
	struct s_network_observer *observer;
	byte session_list[4];
	long owner_index;
	long session_kind;              /* an e_network_session_kind */
	long network_type;              /* an e_network_session_type */
	long session_id_low;
	long session_id_high;
	byte has_session_key;
	byte session_key[16];
	byte unknown35[3];
	long key_index;
	long uses_local_addresses;
	long host_member_index;
	long pending_host_index;
	bool has_membership_error;
	byte unknown49[3];
	/* These fields are an s_network_session_membership. */
	long membership_version;
	/* The leader can change lobby settings from another machine. */
	long leader_index;
	long member_count;
	s_session_member members[16];
	long player_count;
	dword player_mask;
	s_network_session_player players[16];
	long baseline_membership_version;
	byte baseline_membership_data[0x4974 - 0x24e4];
	byte unknown4974[4];
	/* The host's settings. These fields up to unknown5e24 are an s_session_parameters_snapshot. */
	long update_count;
	long mode_change_count;
	long session_mode;              /* an e_network_session_mode */
	long mode_start_time;
	long language;
	long privacy;                   /* an e_network_session_privacy */
	long max_member_count;
	long max_player_count;
	byte has_listing_id;
	s_session_id listing_id;
	byte leader_is_editing[3];
	long lobby_mode;                /* an e_party_purpose */
	bool is_countdown_active;
	byte unknown49a9[3];
	long countdown_time;
	long countdown_mode;            /* an e_countdown_delay */
	long delay_start_time;
	byte delaying_player_id[12];
	byte is_end_requested;
	byte unknown49c5[3];
	long matchmaking_list_index;
	dword matchmaking_progress[7];
	bool has_round_id;
	byte unknown49e9[7];
	long round_id_low;
	long round_id_high;
	long lobby_status_code;         /* an e_matchmaking_status */
	bool is_matchmaking_stop_requested;
	byte has_roster_summary;
	byte unknown49fe[2];
	byte roster_summary[0x308];
	long campaign_id;
	long map_id;
	union
	{
		byte scenario_path_start;
		char scenario_path[0x80];
	};
	byte unknown4d90[0x4da0 - 0x4d90];
	union
	{
		__int64 game_id;
		struct
		{
			long game_id_low;
			long game_id_high;
		};
	};
	long initial_random_state;
	long simulation_kind;
	byte multiplayer_rules[0x130];
	wchar_t replicated_name[32];
	byte has_game_roster;
	byte unknown4f21[3];
	s_game_roster_machines game_machines;
	s_game_roster_players game_players;
	short selected_difficulty;
	byte unknown5dd2[6];
	bool has_join_destination;
	byte unknown5dd9[3];
	s_session_join_destination join_destination;
	long voice_relay_index;
	byte unknown5e24[4];
	long baseline_parameters_version;
	byte baseline_parameters_data[0x72d8 - 0x5e2c];
	/* The host can move this machine to a new index when another member leaves. */
	long local_member_index;
	s_network_session_member_state member_states[16];
	/* An e_network_session_state. It determines which of these records is valid. */
	long state;
	union
	{
		byte state_data[SESSION_STATE_DATA_SIZE];
		long established_time;
		s_network_session_joining_data joining;
		s_network_session_leaving_join_data leaving_join;
		s_network_session_leaving_data leaving;
		s_network_session_handoff_data handoff;
		s_network_session_transition_data transition;
		s_network_session_election_data election;
		long disconnect_reason;
		bool is_leaving_after_handoff;  /* the first field of both states of a change of host */
	};
	long membership_change_count;
	s_session_refused_player refused_players[MAXIMUM_PLAYERS_PER_MACHINE];
	long user_reset_count;
	long last_sync_reply_time;
	long last_sync_request_time;
	union { bool is_awaiting_mode_acks; byte awaiting_mode_acks_byte; };
	byte unknown765d[3];
	long previous_mode;
	long mode_ack_start_time;
	s_network_session_reservation reservations[MAXIMUM_PLAYERS_PER_SESSION];
	/* The listener at offset 0x78a8 handles join requests and receives departure notices. */
	class c_network_session_listener *listener;
	bool has_clock_offset;
	byte unknown78ad[3];
	long clock_offset_ticks;
	long creation_time;

	/* The map, roster and game ID are available only in a live session. */
	byte has_end_request();
	long get_hopper_index();
	byte *get_roster_summary();
	long get_voice_relay_index();
	bool get_map_selection(long *campaign_id_out, long *map_id_out, byte **scenario_path_out);
	__int64 get_game_id();

	/* Only the host writes these settings directly. */
	bool set_max_player_count(long player_limit);
	bool set_game_id(long low, long high);
	bool clear_end_requested();
	bool write_initial_random_seed(long seed);
	bool set_game_roster(const s_game_roster_machines *roster_machines, const s_game_roster_players *roster_players);
	bool set_listing_id(const s_session_id *new_listing_id);
	bool set_voice_relay_index(long member_index);

	bool is_session_host();

	void leave(bool immediately);
};
#pragma pack(pop)
CHECK_SIZE(c_network_game_session, 0x78b8);
CHECK_OFFSET(c_network_game_session, update_count, 0x4978);
CHECK_OFFSET(c_network_game_session, baseline_parameters_version, 0x5e28);
CHECK_OFFSET(c_network_game_session, state_data, 0x7420);
CHECK_OFFSET(c_network_game_session, membership_change_count, 0x7618);
CHECK_OFFSET(c_network_game_session, awaiting_mode_acks_byte, 0x765c);


/* The new state may use less space than the previous one, so the entire block starts clear. */
static inline void network_session_enter_state_with_data(c_network_game_session *session, long state, void const *data, long size)
{
	memset(session->state_data, 0, SESSION_STATE_DATA_SIZE);
	memcpy(session->state_data, data, size);
	session->state = state;
}

inline void network_session_leave(c_network_game_session *session, bool immediately)
{
	session->leave(immediately);
}
bool network_session_stop_countdown(c_network_game_session *session);
bool __stdcall network_session_delegate_leader(c_network_game_session *session, const s_session_member_identity *identity);
bool __stdcall network_session_boot_machine(c_network_game_session *session, const s_session_member_identity *identity);
bool network_session_parameters_set_lobby_mode(c_network_game_session *session, long lobby_mode);
bool network_session_parameters_request_end(c_network_game_session *session);
bool network_session_parameters_set_map_selection(c_network_game_session *session, long campaign_id, long map_id, const char *scenario_path);
bool network_session_parameters_set_leader_editing_flags(c_network_game_session *session, const byte *leader_edits);
bool network_session_parameters_set_campaign_difficulty(c_network_game_session *session, short difficulty);
bool network_session_parameters_set_privacy(c_network_game_session *session, long privacy);
bool network_session_start_countdown(c_network_game_session *session, bool start, long countdown, long mode, const long *delaying_player_id);
bool network_session_get_key(c_network_game_session *session, s_session_id *id, byte *key, long *key_index, long *uses_local_addresses);
struct s_session_join_destination;
bool network_session_get_join_destination(c_network_game_session *session, s_session_join_destination *destination);
bool network_session_host_set_join_destination(c_network_game_session *session, const s_session_join_destination *destination);

#endif
