/* The records and operations of a session: a party, or a match from matchmaking. The main record is
   c_network_game_session. Its state tells how this machine is linked to the session (e_network_session_state),
   its session_mode what all the members do together (e_network_session_mode).
   A session has one member per machine and up to four players per member.
   A peer is a member other than the host. The session uses one channel per remote machine.
   The leader chooses what to play. The host sends the roster and settings to the other machines.
   If the host leaves, it can hand the session over or the remaining machines can elect a successor. */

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
#include "network_player_limits.h"
#include "machine_address.h"
#include "game_option_records.h"
#include "matchmaking_hopper.h"
#include "online_clan_name_cache.h"
#include "player_team_colors.h"
#include "session_property_value.h"

/* The three sessions of g_network_game_sessions. A session's owner_index is its place there and in the lists of the
   session interface. When a new party is ready, the session owner swaps its pointers to the first two. */
enum e_network_session_slot
{
	_network_session_slot_party,
	_network_session_slot_joining,          /* the party that is being joined */
	_network_session_slot_match,

	k_network_session_count
};

/* How this machine takes part in the session. A peer goes from joining to established.
   A machine that opens a session starts as its host. */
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

/* This machine hosts the session, including while disbanding it or changing hosts. */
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

/* The leader chooses between a game of the party's own and matchmaking. */
enum e_party_purpose
{
	_party_purpose_none,
	_party_purpose_own_game,        /* a campaign or custom game */
	_party_purpose_matchmaking,

	k_party_purpose_count
};

/* What a session is for. */
enum e_network_session_kind
{
	_network_session_kind_none,
	_network_session_kind_party,
	_network_session_kind_match,

	k_network_session_kind_count
};

/* The network a session runs on (c_network_game_session::network_type). */
enum e_network_session_type
{
	_network_session_type_offline,
	_network_session_type_system_link,
	_network_session_type_online,

	k_network_session_type_count
};

/* Each member reports its progress loading the selected map. */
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

/* The host advertises this protocol version alongside the game build number. */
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

/* Only matchmaking sets a nonzero join type. */
enum { _join_type_matchmaking = 2 };

/* The flags of a user ID (XUID::dwUserFlags). An account's guests have a number in the two lowest bits. An ID
   that a machine makes for a player without an account (local_user_identifier_build) has the signature. */
#define k_local_user_signature 0xbad00000
enum { k_user_guest_number_mask = 3 };

/* A member's name and description, with the zero at the end. */
enum
{
	k_member_name_length = 16,
	k_member_description_length = 32
};

/* The words of a member's latency. A message sends the mask in 16 bits and each round-trip time in 11. */
enum e_member_latency_index
{
	_reachable_member_mask,
	_minimum_latency,
	_average_latency,
	_maximum_latency,

	k_member_latency_word_count
};

enum { k_member_latency_maximum = 2000 };  /* milliseconds */

/* The machine block ends where the player list begins in s_game_options. */
enum
{
	k_game_roster_machine_bytes = offsetof(s_game_options, players) - offsetof(s_game_options, machine_mask)
};

enum
{
	k_member_identity_words = sizeof(XNADDR) / sizeof(dword),
	k_join_nonce_words = sizeof(__int64) / sizeof(long),
	k_hopper_status_columns = 4,            /* the decoder checks four playlists per row */
	k_hopper_status_rows = k_matchmaking_hopper_count / k_hopper_status_columns,
	k_session_scenario_path_length = 0x80,  /* bytes including the terminator */
	k_session_replicated_name_length = 32,  /* wide characters including the terminator */
	k_session_summary_size = 0x308,         /* s_session_summary in network_session_summary.h */
	k_session_parameters_snapshot_size = 0x14b0 /* s_session_parameters_snapshot in session_parameters_update.h */
};

/* All link states share enough room for the joining state, which keeps a complete request. */
#define SESSION_STATE_DATA_SIZE 0x1f8

/* A 64-bit identifier stored low half first. Sessions, listings and online rounds each have their own. */
struct s_session_id
{
	long low;
	long high;
};

/* The session ID starts each membership and settings update. */
struct s_message_header
{
	byte data[sizeof(s_session_id)];
};

/* The party host publishes the new session's address and key so the other machines can follow.
   The byte arrays hold the session ID (XNKID), its key (XNKEY) and the host's network address (XNADDR). */
struct s_session_join_destination
{
	long uses_local_addresses;
	byte session_id[sizeof(XNKID)];
	byte session_key[sizeof(XNKEY)];
	byte host_address[sizeof(XNADDR)];
	long network_mode;              /* e_network_session_type */
};
CHECK_SIZE(s_session_join_destination, 0x44);

/* The session stores the whole XNADDR. The election map lists machines by their six-byte addresses. */
struct s_session_member_identity
{
	union
	{
		dword words[k_member_identity_words];
		struct
		{
			byte ip_addresses_and_port[offsetof(XNADDR, abEnet)];
			s_machine_address machine;
			byte online_address_data[sizeof(((XNADDR *)0)->abOnline)];
		};
	};
};
CHECK_SIZE(s_session_member_identity, 0x24);
CHECK_OFFSET(s_session_member_identity, machine, 0xa);
CHECK_OFFSET(s_session_member_identity, online_address_data, 0x10);

/* Each machine reports its names, map progress and connection quality to the host.
   The codec reads the bandwidths as unsigned and checks playlists by row in s_message_peer_properties. */
struct s_session_parameters
{
	wchar_t name[k_member_name_length];              /* machine name */
	wchar_t description[k_member_description_length]; /* session name */
	long map_load_status;           /* an e_map_load_status */
	long map_load_percent;          /* 0 to 100 */
	long downstream_bandwidth;      /* probe result in bits per second, zero before a result */
	long estimated_bandwidth;       /* upload in bits per second, zero before the first report, NONE if unknown */
	long address_translation_mode;  /* e_online_nat_type */
	/* The mask includes this machine and each remote member with a probe result.
	   The next three values give the minimum, trimmed mean and maximum of the remote
	   members' median round-trip times. Each median is clamped to 50 through
	   k_member_latency_maximum milliseconds. */
	byte member_latency[k_member_latency_word_count * sizeof(long)];
	long hopper_map_status[k_matchmaking_hopper_count]; /* one e_hopper_map_status per playlist */
	long online_round_status;                           /* e_online_round_status for the session's round key */
};
CHECK_SIZE(s_session_parameters, 0xc8);

/* Each group carries the corresponding fields of s_session_parameters. The host marks all groups
   for a new member and only changed groups for an update. */
struct s_session_parameters_update
{
	bool name_changed;
	byte unknown01;
	union
	{
		wchar_t name[k_member_name_length];
		word name_words[k_member_name_length];
	};
	union
	{
		wchar_t description[k_member_description_length];
		word description_words[k_member_description_length];
	};

	bool map_status_changed;
	byte unknown63;
	long map_load_status;
	long map_load_percent;

	bool network_quality_changed;
	byte unknown6d[3];
	union
	{
		long downstream_bandwidth;
		dword downstream_bandwidth_bits;
	};
	union
	{
		long estimated_bandwidth;
		dword estimated_bandwidth_bits;
	};
	long address_translation_mode;
	long member_latency[k_member_latency_word_count];

	bool hopper_map_status_changed;
	byte unknown8d[3];
	union
	{
		byte hopper_map_status[k_matchmaking_hopper_count * sizeof(long)];
		long map_status[k_hopper_status_rows][k_hopper_status_columns];
	};

	bool online_round_status_changed;
	byte unknownd1[3];
	long online_round_status;
};
CHECK_SIZE(s_session_parameters_update, 0xd8);
CHECK_OFFSET(s_session_parameters_update, member_latency, 0x7c);
CHECK_OFFSET(s_session_parameters_update, hopper_map_status, 0x90);

/* One machine in the session roster. The host maps its local slots to session player indices. */
struct s_session_member
{
	union
	{
		dword words[k_member_identity_words];
		s_session_member_identity identity;
	};
	/* In a union, so that a compiler may not assume that nothing else reaches these bytes. The updates
	   of the roster copy them as a block. */
	union
	{
		struct
		{
			union
			{
				bool properties_valid;
				byte properties_valid_byte;
			};
			byte unknown25[3];
			s_session_parameters properties;
		};
		byte properties_block[sizeof(dword) + sizeof(s_session_parameters)];
	};
	s_session_id party_session_id;  /* party that brought this machine, zero if none supplied */
	long player_count;
	long player_indices[MAXIMUM_PLAYERS_PER_MACHINE]; /* NONE for an empty local slot */
};
CHECK_SIZE(s_session_member, 0x10c);
CHECK_OFFSET(s_session_member, words, 0x0);
CHECK_OFFSET(s_session_member, properties_valid, 0x24);
CHECK_OFFSET(s_session_member, properties_valid_byte, 0x24);
CHECK_OFFSET(s_session_member, properties, 0x28);

/* The host starts the game roster with a machine mask and addresses in member order.
   Each console fills in its own local address after copying the block into the game options. */
struct s_game_roster_machines
{
	union
	{
		long data[k_game_roster_machine_bytes / sizeof(long)];
		struct
		{
			long machine_mask;      /* bit i marks machines[i] in use */
			s_machine_address machines[MAXIMUM_PLAYERS_PER_SESSION];
		};
	};
};
CHECK_SIZE(s_game_roster_machines, k_game_roster_machine_bytes);
CHECK_OFFSET(s_game_roster_machines, machines, offsetof(s_game_options, machines) - offsetof(s_game_options, machine_mask));

/* The host builds the starting player list from session players with assigned controllers. */
struct s_game_roster_players
{
	union
	{
		long data[MAXIMUM_PLAYERS_PER_SESSION * sizeof(s_session_player) / sizeof(long)];
		s_session_player players[MAXIMUM_PLAYERS_PER_SESSION];
	};
};
CHECK_SIZE(s_game_roster_players, sizeof(((s_game_options *)0)->players));

/* Each session player keeps the settings their machine requests and those the host assigns.
   The codec (s_player_message_properties) and lobby (s_matchmaking_player) read the clan name
   as wide characters. The codec reads both level bytes as signed, so 0xff means NONE.
   The lobby reads displayed_level as signed and highest_level as unsigned.
   s_match_player_properties in session_states.cpp uses different field widths for the copy
   made when assigning teams. */
struct s_player_properties
{
	wchar_t name[k_session_player_name_length];
	long appearance[sizeof(s_player_appearance) / sizeof(long)];
	byte group_title[k_clan_name_length * sizeof(wchar_t)]; /* wide clan name, read as words in s_y_menu_record_view */
	long clan_id[sizeof(XUID) / sizeof(long)]; /* zero without a clan */
	char team;                      /* NONE if unassigned */
	byte handicap;                  /* 0 to 3 */
	byte displayed_level;           /* saved playlist level, 0 to 127 or NONE */
	byte highest_level;             /* highest ranked playlist level, 0 to 127 or NONE */
	byte has_reached_betrayal_limit;
	byte access_level;              /* playlist access level, 0 to 7 */
	byte unknown82[2];
	long matchmaking_list_index;    /* NONE if no playlist was selected */
	short adjusted_level;           /* level used for matching, or NONE */
	short hopper_level;             /* playlist level, or NONE */
	long hopper_rating;             /* playlist rating, or NONE */
};
CHECK_SIZE(s_player_properties, 0x90);

#pragma pack(push, 1)
/* One occupied player slot in the session. The user ID and flags together form the player's XUID. */
struct s_network_session_player
{
	unsigned __int64 user_id;
	dword user_flags;
	union
	{
		long member_index;
		short member_index_low;
	};
	union
	{
		long slot;                  /* local user slot on the member machine, 0 to 3 */
		short slot_low;
	};
	long controller_index;          /* NONE until the player supplies settings */
	byte requested_properties[sizeof(s_player_properties)];
	byte assigned_properties[sizeof(s_player_properties)];
	long voice_flags;               /* low word holds the mute mask, high word the voice flags */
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

/* The host saves the current roster after each update pass, even if it sent nothing.
   A peer whose last update differs from this saved version receives the whole roster. */
struct s_network_session_membership
{
	long version;                   /* NONE without a roster */
	long leader_index;              /* member that chooses the settings, possibly a peer */
	long member_count;
	s_session_member members[MAXIMUM_PLAYERS_PER_SESSION];
	long player_count;
	/* Member indices are consecutive. Player indices can have gaps, so each occupied slot has a bit. */
	dword player_mask;
	s_network_session_player players[MAXIMUM_PLAYERS_PER_SESSION];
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
/* The session tracks each member's channel separately from the roster it shares with peers. */
struct s_network_session_member_state
{
	byte is_initialized;
	bool has_channel;              /* assigned, even while the connection is opening */
	bool owes_mode_ack;             /* the host is waiting for this member to confirm the new mode */
	bool needs_reestablishment;     /* hold updates until the peer reestablishes its connection */
	long channel_index;             /* observer channel, or NONE */
	long last_membership_version;   /* NONE forces a full roster */
	long last_parameters_version;   /* NONE forces a full settings update */
	long join_time;                 /* network time in milliseconds when the slot was initialized */
};

/* The host holds a place for a party member. An active reservation costs an extra slot
   only while the player is absent, including after the player leaves. */
struct s_network_session_reservation
{
	bool active;
	bool joined;
	byte party_session_id[sizeof(s_session_id)];
	byte identity[sizeof(XUID)];
	byte unknown16[2];
	long hopper_level;              /* playlist level or NONE */
	long time;                      /* network time in milliseconds when reserved */
	long timeout;                   /* milliseconds, or NONE for no expiry */
};

#pragma pack(pop)

/* The searching party reports its host's bandwidth, search duration and player levels.
   Only matchmaking requests send the fields after join_type. */
struct s_matchmaking_join_details
{
	long join_type;                 /* _join_type_matchmaking or zero */
	long host_downstream_bandwidth; /* bits per second for both rates */
	long host_upstream_bandwidth;
	long search_time;               /* seconds since the search began */
	long median_round_trip_time;    /* milliseconds to the selected session */
	long average_level;
	long maximum_level;
	long minimum_level;
	dword common_group_id[sizeof(XUID) / sizeof(dword)]; /* shared clan ID or zero */
};
CHECK_SIZE(s_matchmaking_join_details, 0x2c);
CHECK_OFFSET(s_matchmaking_join_details, join_type, 0x0);
CHECK_OFFSET(s_matchmaking_join_details, search_time, 0xc);
CHECK_OFFSET(s_matchmaking_join_details, average_level, 0x14);
CHECK_OFFSET(s_matchmaking_join_details, maximum_level, 0x18);
CHECK_OFFSET(s_matchmaking_join_details, minimum_level, 0x1c);
CHECK_OFFSET(s_matchmaking_join_details, common_group_id, 0x20);

/* A joining machine lists its players and can reserve places for its whole party.
   It generates a number called a nonce for each join attempt and repeats it on retries and cancellation.
   The host recognizes repeated requests by the machine's identity. */
struct s_session_join_request
{
	long player_count;
	XUID player_identities[MAXIMUM_PLAYERS_PER_SESSION];
	long hopper_levels[MAXIMUM_PLAYERS_PER_SESSION];   /* playlist level per player, or NONE */
	long hopper_ratings[MAXIMUM_PLAYERS_PER_SESSION];  /* playlist rating per player, or NONE */
	byte party_session_id[sizeof(s_session_id)];
	bool reserves_places;          /* for the whole party, whose members join later */
	byte unknown14d[3];
	long reservation_timeout;      /* milliseconds, NONE for no expiry, ignored unless reserving */
	s_matchmaking_join_details details;
	long nonce[k_join_nonce_words];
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
	long host_member_index;         /* proposed host's index in the session roster */
	long host_bandwidth_estimate;   /* proposed host's upload estimate in bits per second */
	long machine_count;
	s_machine_address machines[MAXIMUM_PLAYERS_PER_SESSION];
	dword reachable_mask;
	dword agreement_mask;
};
CHECK_SIZE(s_session_peer_map, 0xc0);
CHECK_OFFSET(s_session_peer_map, membership_version, 0x48);
CHECK_OFFSET(s_session_peer_map, reachable_mask, 0xb8);

/* The session keeps one of the following records at a time. Times use the network clock in milliseconds. */

/* A joining machine repeats the same request while it waits for the host's first roster and settings.
   It needs both to finish joining. The connection and the wait for updates have separate time limits. */
struct s_network_session_joining_data
{
	long host_channel_index;
	s_session_member_identity host_identity;
	s_network_address_and_port host_address;
	s_session_join_request request;
	long start_time;
	long channel_connected_time;    /* zero until the connection opens */
	long request_count;
	long request_time;              /* last join request */
};
CHECK_SIZE(s_network_session_joining_data, SESSION_STATE_DATA_SIZE);

/* After discarding its provisional roster, the machine repeats the join nonce in each cancellation.
   The host finds the member by the sender's address. */
struct s_network_session_leaving_join_data
{
	s_session_member_identity host_identity;
	s_network_address_and_port host_address;
	s_session_member_identity member_identity;
	long nonce[k_join_nonce_words];
	long join_start_time;
	long start_time;
	long last_send_time;            /* last cancellation request */
};

/* A departing peer repeats its request until the host releases it or the wait expires. */
struct s_network_session_leaving_data
{
	long start_time;
	long last_request_time;         /* NONE before the first request */
};

/* The outgoing host proposes a successor and waits for acknowledgements before committing. */
struct s_network_session_handoff_data
{
	bool is_leaving;                /* the host goes once another machine has taken over */
	byte unknown01[3];
	dword candidate_mask;           /* members still eligible for selection */
	long search_start_time;
	long selected_host_index;       /* NONE while searching */
	bool is_proposed;
	byte unknown11[3];
	long proposal_time;
	dword acknowledged_mask;        /* members that accepted the proposal */
	bool is_committed;
	byte unknown1d[3];
	long commit_time;
};
CHECK_SIZE(s_network_session_handoff_data, 0x24);
CHECK_OFFSET(s_network_session_handoff_data, acknowledged_mask, 0x18);

/* The new host tracks which members it has notified, which are ready and which plan to leave. */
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

/* After losing the host, each peer circulates its choice until the remaining machines agree. */
struct s_network_session_election_data
{
	long start_time;
	long send_time;                 /* last proposal sent, initially zero */
	long selection_time;            /* when the choice or agreement last changed */
	long selected_host_index;
	s_session_peer_map map;
	/* These masks use roster indices. The masks in map use its own machine order. */
	dword pending_member_mask;      /* this machine and peers with recent valid proposals */
	dword failed_member_mask;       /* initially the former host, then also peers that drop out */
	union
	{
		long answer_times[MAXIMUM_PLAYERS_PER_SESSION]; /* time of each member's last valid election proposal */
		__int64 stack_alignment;    /* the original aligns a local copy of this record to eight bytes */
	};
};
CHECK_SIZE(s_network_session_election_data, 0x118);
CHECK_OFFSET(s_network_session_election_data, map, 0x10);
CHECK_OFFSET(s_network_session_election_data, pending_member_mask, 0xd0);

#pragma pack(push, 1)
/* The session remembers refusals by local slot and user ID so a replacement player can still join. */
struct s_session_refused_player
{
	bool is_refused;
	XUID user_id;
};
#pragma pack(pop)
CHECK_SIZE(s_session_refused_player, 0xd);

#pragma pack(push, 1)
/* The session manager keeps one of these for the party, one for a party being joined and one
   for the match. Each owns its channels, roster, game settings and current link state. */
class c_network_game_session : public c_network_channel_owner
{
public:
	/* accepts_channel returns true if the observer should send a packet to keep an idle channel open.
	   channel_is_trusted returns true if the channel qualifies for a target packet rate and extra
	   traffic during a bandwidth probe. Both tests require a live session.
	   A peer accepts only the host's channel. The host accepts any member's channel. */
	bool accepts_channel(long channel_index);
	bool channel_is_trusted(long channel_index);

	/* Return true if the channel may retry its connection. The channel needs a member slot.
	   Setting force lets the host retry a machine without players.
	   A departing peer cannot retry even with force set. */
	bool channel_may_retry_connection(long channel_index, bool force);

	/* Handle a channel opening or closing. In a live session, a peer announces itself when
	   its channel to the host opens. On loss, the host clears the peer's saved versions.
	   A peer losing the host resets refusals and clock requests. The function ignores local_sequence. */
	void channel_connection_changed(long channel_index, long local_sequence, bool connected);

	/* Return the index of the member that uses this channel, or NONE if no member does.
	   The search covers initialized slots even before the roster arrives. */
	long find_member_by_channel(long channel_index);

	void *out_of_band_sender;
	struct s_network_observer *observer;
	struct s_network_session_list *session_list;
	long owner_index;               /* an e_network_session_slot */
	long session_kind;              /* an e_network_session_kind */
	long network_type;              /* e_network_session_type, initially NONE */
	long session_id_low;
	long session_id_high;
	byte has_session_key;
	byte session_key[sizeof(XNKEY)];
	byte unknown35[3];
	long key_index;                 /* slot in the transport key registry */
	long uses_local_addresses;      /* NONE when the session releases its key */
	long host_member_index;         /* NONE without a host */
	long pending_host_index;        /* proposed successor, or NONE */
	bool has_membership_error;      /* a bad roster update closes the session without a leave request */
	byte unknown49[3];

	/* The live s_network_session_membership starts here. A second copy starts at
	   baseline_membership_version. A peer with that version needs only the changes. */
	long membership_version;        /* NONE before the first roster */
	long leader_index;              /* member that chooses the settings */
	long member_count;
	s_session_member members[MAXIMUM_PLAYERS_PER_SESSION];
	long player_count;
	dword player_mask;
	s_network_session_player players[MAXIMUM_PLAYERS_PER_SESSION];
	long baseline_membership_version; /* NONE forces a full roster */
	byte baseline_membership_data[sizeof(s_network_session_membership) - sizeof(long)];
	byte unknown4974[4];

	/* The host keeps two copies of s_session_parameters_snapshot. The current settings begin
	   at update_count. Each update pass saves them at baseline_parameters_version, even if nothing was sent. */
	long update_count;              /* settings version, NONE before the first update */
	long mode_change_count;         /* identifies which change a peer acknowledges */
	long session_mode;              /* an e_network_session_mode */
	long mode_start_time;           /* network time in milliseconds when this mode began */
	long language;
	long privacy;                   /* an e_network_session_privacy */
	long max_member_count;          /* machine limit, 1 to 16 */
	long max_player_count;          /* player limit across all machines, 1 to 16 */
	byte has_listing_id;
	s_session_id listing_id;        /* valid only while has_listing_id is set */
	byte leader_is_editing[3];      /* editing flag in the first byte, then two bytes of padding */
	long lobby_mode;                /* an e_party_purpose */

	bool is_countdown_active;
	byte unknown49a9[3];
	long countdown_time;            /* seconds remaining */
	long countdown_mode;            /* an e_countdown_delay */
	long delay_start_time;          /* countdown seconds remaining when delayed, or NONE */
	byte delaying_player_id[sizeof(XUID)]; /* only for _countdown_delay_by_player */
	byte is_end_requested;          /* the leader asked to end the game */
	byte unknown49c5[3];

	long matchmaking_list_index;    /* playlist index, or NONE */
	dword matchmaking_progress[sizeof(s_session_property_value) / sizeof(dword)];
	bool has_round_id;              /* the next ID is the registration key for the online round */
	byte unknown49e9[7];
	long round_id_low;
	long round_id_high;
	long lobby_status_code;         /* an e_matchmaking_status */
	bool is_matchmaking_stop_requested;
	byte has_roster_summary;
	byte unknown49fe[2];
	byte roster_summary[k_session_summary_size]; /* parties expected in the match, including reservations */

	long campaign_id;               /* NONE for multiplayer */
	long map_id;                    /* NONE without a selection */
	union
	{
		byte scenario_path_start;
		char scenario_path[k_session_scenario_path_length];
	};
	byte unknown4d90[0x4da0 - 0x4d90];
	union
	{
		__int64 game_id;            /* identifies this game in its results */
		struct
		{
			long game_id_low;
			long game_id_high;
		};
	};
	long initial_random_state;      /* seed shared by all machines */
	long simulation_kind;           /* e_session_simulation_kind */
	byte multiplayer_rules[k_game_variant_size]; /* s_game_variant */
	wchar_t replicated_name[k_session_replicated_name_length];
	byte has_game_roster;           /* the host has built the starting roster below */
	byte unknown4f21[3];
	s_game_roster_machines game_machines;
	s_game_roster_players game_players;
	short selected_difficulty;      /* 0 to 3 for campaign, NONE for multiplayer */
	byte unknown5dd2[6];
	bool has_join_destination;
	byte unknown5dd9[3];
	s_session_join_destination join_destination;
	long voice_relay_index;         /* member relaying chat, or NONE for no relay */
	byte unknown5e24[4];
	long baseline_parameters_version; /* NONE forces a full settings update */
	byte baseline_parameters_data[k_session_parameters_snapshot_size - sizeof(long)];

	/* Removing a member can move this machine to a new roster index. NONE means no local slot. */
	long local_member_index;
	s_network_session_member_state member_states[MAXIMUM_PLAYERS_PER_SESSION];

	/* The link state (e_network_session_state) selects one of the records below. */
	long state;
	union
	{
		byte state_data[SESSION_STATE_DATA_SIZE];
		long established_time;         /* network time in milliseconds when this peer joined */
		s_network_session_joining_data joining;
		s_network_session_leaving_join_data leaving_join;
		s_network_session_leaving_data leaving;
		s_network_session_handoff_data handoff;
		s_network_session_transition_data transition;
		s_network_session_election_data election;
		long disconnect_reason;        /* e_network_session_disconnect_reason */
		bool is_leaving_after_handoff;  /* the first field of both states of a change of host */
	};

	long membership_change_count;   /* local count of roster changes */
	s_session_refused_player refused_players[MAXIMUM_PLAYERS_PER_MACHINE];
	long user_reset_count;          /* the session interface drops old request timers and refusals */
	long last_sync_reply_time;      /* network time in milliseconds, NONE until a reply arrives */
	long last_sync_request_time;    /* network time in milliseconds, NONE before the first request */
	union
	{
		bool is_awaiting_mode_acks;
		byte awaiting_mode_acks_byte;
	};
	byte unknown765d[3];
	long previous_mode;             /* mode before a change, or the current mode when a new host asks for confirmation */
	long mode_ack_start_time;       /* network time in milliseconds when the host began waiting */
	s_network_session_reservation reservations[MAXIMUM_PLAYERS_PER_SESSION];

	/* The optional listener handles join requests and receives departure notices. */
	class c_network_session_listener *listener;
	bool has_clock_offset;
	byte unknown78ad[3];
	long clock_offset_ticks;        /* add to the network clock to get session time in milliseconds */
	long creation_time;             /* host creation time in seconds from time(NULL) */

	/* True only for a live session whose leader has requested the end of the game. */
	byte has_end_request();

	/* Returns the index of the selected matchmaking playlist, called a hopper.
	   Returns NONE if the session is not live or no playlist is selected. */
	long get_hopper_index();

	/* Returns the host's s_session_summary or NULL if the session is inactive or the summary is missing. */
	byte *get_roster_summary();

	/* Returns the relay member index or NONE if the session is inactive or no relay is selected. */
	long get_voice_relay_index();

	/* Return true if the session is live and has a map ID and a nonempty scenario path.
	   On success, supply the campaign ID, map ID and a pointer to the session's scenario path.
	   Otherwise return false and leave all three outputs untouched. */
	bool get_map_selection(long *campaign_id_out, long *map_id_out, byte **scenario_path_out);

	/* Return the game ID for a live session or NONE otherwise. */
	__int64 get_game_id();

	/* These four functions change game settings and return true if this machine hosts a live session.
	   Otherwise they return false and leave the settings alone.
	   Each change advances update_count. The player limit includes split-screen players. */
	bool set_max_player_count(long player_limit);
	bool set_game_id(long low, long high);
	bool clear_end_requested();
	bool write_initial_random_seed(long seed);

	/* Set or clear the starting roster and return true if this machine hosts a live session.
	   A machine list requires a player list. Passing NULL for roster_machines clears both. */
	bool set_game_roster(
		const s_game_roster_machines *roster_machines, const s_game_roster_players *roster_players);

	/* Set or clear the online listing ID and return true if this machine hosts a live session.
	   The online service lists the session under this ID.
	   NULL clears has_listing_id but leaves the stored ID intact. */
	bool set_listing_id(const s_session_id *new_listing_id);

	/* Set the voice relay on a live host and always return false.
	   NONE removes the relay. Each change advances update_count. */
	bool set_voice_relay_index(long member_index);

	/* Return true if this machine hosts the session.
	   This includes disbanding, handoff and the new host's transition. */
	bool is_session_host();

	/* Begin this machine's departure from the session.
	   A peer cancels a join or asks to leave. A host seeks a successor unless immediately is set
	   or there are no peers, in which case it disbands. A new host waits out the transition.
	   During an election leave(true) only sends a refusal. Otherwise the machine closes the session,
	   which calls leave(true) to send the refusal before closing.
	   Closed sessions, pending departures and membership errors do nothing. */
	void leave(bool immediately);
};
#pragma pack(pop)
CHECK_SIZE(c_network_game_session, 0x78b8);
CHECK_OFFSET(c_network_game_session, session_list, 0xc);
CHECK_OFFSET(c_network_game_session, update_count, 0x4978);
CHECK_OFFSET(c_network_game_session, baseline_parameters_version, 0x5e28);
CHECK_OFFSET(c_network_game_session, state_data, 0x7420);
CHECK_OFFSET(c_network_game_session, membership_change_count, 0x7618);
CHECK_OFFSET(c_network_game_session, awaiting_mode_acks_byte, 0x765c);

/* Switch the session to the new link state and store its data.
   Clear the shared state block before copying size bytes. A smaller record leaves the rest zero.
   The caller supplies at most SESSION_STATE_DATA_SIZE bytes. */
static inline void network_session_enter_state_with_data(
	c_network_game_session *session, long state, void const *data, long size)
{
	memset(session->state_data, 0, SESSION_STATE_DATA_SIZE);
	memcpy(session->state_data, data, size);
	session->state = state;
}

/* Begins this machine's departure. An immediate request can disband a hosted session. */
inline void network_session_leave(c_network_game_session *session, bool immediately)
{
	session->leave(immediately);
}

/* Request a transfer of leadership or the removal of a member and return true if this machine
   leads a live session and names another member. Both functions return false for a missing
   member or the leader's own machine. A peer sends the request to the host if it has a channel.
   It still returns true without one.
   Delegating leadership leaves the host in place. A handoff or disband can prevent removal
   even when the boot request returns true. */
bool __stdcall network_session_delegate_leader(
	c_network_game_session *session, const s_session_member_identity *identity);
bool __stdcall network_session_boot_machine(
	c_network_game_session *session, const s_session_member_identity *identity);

/* The next six functions request changes to session settings. Only the leader of a live
   session can make a request. Other calls return false. A leader who hosts the session
   applies the change directly. A peer returns true even if it has no channel to send the request. */

/* Request a party purpose and return true if this machine leads a live session.
   Choose between a campaign or custom game and matchmaking (e_party_purpose). */
bool network_session_parameters_set_lobby_mode(c_network_game_session *session, long lobby_mode);

/* Ask to end the current game and return true if this machine leads a live session.
   The host clears the request before the next game. */
bool network_session_parameters_request_end(c_network_game_session *session);

/* Request a map selection and return true if this machine leads a live session.
   Supply the campaign ID, map ID and scenario path.
   The copy truncates the path to leave room for a terminator. */
bool network_session_parameters_set_map_selection(
	c_network_game_session *session, long campaign_id, long map_id, const char *scenario_path);

/* Request an update to the leader's editing status and return true if this machine leads a live session.
   The first byte of leader_edits tells the other members whether the leader is editing settings.
   The function reads only that byte. */
bool network_session_parameters_set_leader_editing_flags(c_network_game_session *session, const byte *leader_edits);

/* Request a campaign difficulty and return true if this machine leads a live session.
   Values from 0 to 3 select campaign. NONE selects multiplayer. */
bool network_session_parameters_set_campaign_difficulty(c_network_game_session *session, short difficulty);

/* Request a change to who can join and return true if this machine leads a live session.
   Supply an e_network_session_privacy value. */
bool network_session_parameters_set_privacy(c_network_game_session *session, long privacy);

/* Stops the countdown and returns true if this machine hosts a live session,
   even if the countdown has already stopped. */
bool network_session_stop_countdown(c_network_game_session *session);

/* Request a change to the countdown before a game and return true if the session is live.
   A peer sends the request only if it has a channel to the host. True does not mean that
   the countdown changed. Only the leader can start or stop the countdown. Other members
   can shorten or delay it. Supply seconds remaining, an e_countdown_delay and, for a player delay,
   a pointer to that player's XUID. */
bool network_session_request_countdown_change(
	c_network_game_session *session, bool start, long countdown, long mode, const long *delaying_player_id);

/* Copy the session ID, XNKEY, registry slot and local address flag and return true if the
   session is open and has a key. All outputs are optional. A closed session or one without
   a key returns false and leaves the outputs alone. */
bool network_session_get_key(
	c_network_game_session *session, s_session_id *id, byte *key, long *key_index, long *uses_local_addresses);

/* Copies the destination and returns true only for a live session with a published destination. */
bool network_session_get_join_destination(c_network_game_session *session, s_session_join_destination *destination);

/* Return true if the host publishes or clears the party's join destination.
   Only a live host can do so, even when another member leads. NULL clears the destination.
   The current session's own ID returns false. */
bool network_session_host_set_join_destination(
	c_network_game_session *session, const s_session_join_destination *destination);

#endif
