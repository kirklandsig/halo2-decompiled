/* Machines exchange player profiles, probe one another and advertise openings for parties and teams.
   The connection tests and matchmaking rules help the party choose a host. */

#ifndef NETWORK_SESSION_CODECS_H
#define NETWORK_SESSION_CODECS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "network_session_records.h"

struct s_bitstream;
struct s_player_appearance;

/* Both queries below take the session's s_network_session_membership block, starting at its version. */
struct s_message_identities;
struct s_member_quality_collection;

/* A player or clan ID in a matchmaking message. The last four bytes hold the user flags. */
struct s_message_identity
{
	dword words[sizeof(XUID) / sizeof(dword)];
};
CHECK_SIZE(s_message_identity, 0xc);
CHECK_OFFSET(s_message_identity, words, 0x0);

/* Matchmaking rates the players in the host's roster. Guests take slots but do not contribute levels. */
struct s_matchmaking_ratings
{
	long average;  /* level of the rated players, or NONE if there are none */
	long maximum;
	long minimum;
	long player_count;
	long rated_count;
	s_message_identity identities[MAXIMUM_PLAYERS_PER_SESSION];
	long hopper_levels[MAXIMUM_PLAYERS_PER_SESSION];
	long hopper_ratings[MAXIMUM_PLAYERS_PER_SESSION];
	long adjusted_levels[MAXIMUM_PLAYERS_PER_SESSION];
	long machine_indices[MAXIMUM_PLAYERS_PER_SESSION];

	/* The roster lists one group per party. */
	long group_count;
	long rated_counts[MAXIMUM_PLAYERS_PER_SESSION];
	long total_counts[MAXIMUM_PLAYERS_PER_SESSION];
	long averages[MAXIMUM_PLAYERS_PER_SESSION];
	s_message_identity group_identities[MAXIMUM_PLAYERS_PER_SESSION];  /* shared clan IDs */
	long imbalance;  /* player count of the largest team minus that of the smallest, or zero without teams */
	dword add_mask;    /* bit zero admits a party of one */
	dword group_mask;  /* sizes that can join as a whole team, also starting at one */
};
CHECK_SIZE(s_matchmaking_ratings, 0x364);
CHECK_OFFSET(s_matchmaking_ratings, average, 0x0);
CHECK_OFFSET(s_matchmaking_ratings, add_mask, 0x35c);
CHECK_OFFSET(s_matchmaking_ratings, group_mask, 0x360);

/* The host sends this description in its reply to a matchmaking probe. */
struct s_session_description_payload
{
	short version;
	short uses_local_transport;
	long protocol;
	long build;  /* either build number can be NONE */
	long compatible_build;
	long language;
	byte session_id[sizeof(XNKID)];
	byte session_key[sizeof(XNKEY)];
	byte host_address[sizeof(XNADDR)];
	/* The address above belongs to the current host. Both rates are for the best host candidate, in bits per second. */
	long host_downstream_bandwidth;
	long host_upstream_bandwidth;
	long public_player_count;
	long private_player_count;
	long open_public_slot_count;
	long available_slot_count;  /* the host puts the same number here as in open_public_slot_count */
	union
	{
		dword party_size_mask;
		long signed_party_size_mask;
	};
	union
	{
		dword team_size_mask;
		long signed_team_size_mask;
	};
	long matchmaking_list_index;
	long elapsed_time;  /* seconds since the session started */
	long average_level;
	long maximum_level;
	long minimum_level;
	long adjusted_minimum_level;  /* minimum raised if necessary to match the maximum level */
	long group_count;  /* number of clan IDs that follow, zero outside clan matches */
	dword identities[MAXIMUM_PLAYERS_PER_SESSION][sizeof(s_message_identity) / sizeof(dword)];  /* clan IDs */
};
CHECK_SIZE(s_session_description_payload, 0x14c);
CHECK_OFFSET(s_session_description_payload, version, 0x0);
CHECK_OFFSET(s_session_description_payload, uses_local_transport, 0x2);
CHECK_OFFSET(s_session_description_payload, protocol, 0x4);
CHECK_OFFSET(s_session_description_payload, build, 0x8);
CHECK_OFFSET(s_session_description_payload, compatible_build, 0xc);
CHECK_OFFSET(s_session_description_payload, language, 0x10);
CHECK_OFFSET(s_session_description_payload, session_id, 0x14);
CHECK_OFFSET(s_session_description_payload, session_key, 0x1c);
CHECK_OFFSET(s_session_description_payload, host_address, 0x2c);
CHECK_OFFSET(s_session_description_payload, host_downstream_bandwidth, 0x50);
CHECK_OFFSET(s_session_description_payload, host_upstream_bandwidth, 0x54);
CHECK_OFFSET(s_session_description_payload, public_player_count, 0x58);
CHECK_OFFSET(s_session_description_payload, private_player_count, 0x5c);
CHECK_OFFSET(s_session_description_payload, open_public_slot_count, 0x60);
CHECK_OFFSET(s_session_description_payload, available_slot_count, 0x64);
CHECK_OFFSET(s_session_description_payload, party_size_mask, 0x68);
CHECK_OFFSET(s_session_description_payload, team_size_mask, 0x6c);
CHECK_OFFSET(s_session_description_payload, matchmaking_list_index, 0x70);
CHECK_OFFSET(s_session_description_payload, elapsed_time, 0x74);
CHECK_OFFSET(s_session_description_payload, average_level, 0x78);
CHECK_OFFSET(s_session_description_payload, maximum_level, 0x7c);
CHECK_OFFSET(s_session_description_payload, minimum_level, 0x80);
CHECK_OFFSET(s_session_description_payload, adjusted_minimum_level, 0x84);
CHECK_OFFSET(s_session_description_payload, group_count, 0x88);
CHECK_OFFSET(s_session_description_payload, identities, 0x8c);

/* Each call retries a pending or unsuccessful lookup. Once the console has an address,
   is_title_address_resolved keeps later calls from repeating the lookup. */
bool __fastcall transport_title_address_update(void);

/* Success means the connection attempt has started. The observer checks its status separately. */
bool __fastcall transport_security_connect(const s_network_address_and_port *address);

/* Returns an e_transport_connect_status. */
long __fastcall transport_security_get_connect_status(const s_network_address_and_port *address);

/* Fill the eight bytes of a session ID, retrying until at least one byte is nonzero. */
void __fastcall transport_get_random_identifier(byte *buffer);

/* The transport keeps the console's six-byte Ethernet address separately from its network address. */
void __fastcall transport_store_hardware_address(void);

/* The pool holds 32 lookups. The transport makes it available when network startup succeeds. */
void __fastcall qos_attempts_initialize(void);

/* Shutdown releases every outstanding lookup before marking the pool unavailable. */
void __fastcall qos_attempts_release_all(void);

/* Start with current_host or NONE. A replacement must reach every machine, meet the connection limits
   and improve upload bandwidth by the configured margin. Each output is optional. Rates are bits per second. */
void __fastcall network_session_choose_best_host(
	long current_host, const s_member_quality_collection *collection, long *host_out, long *download_out,
	long *upload_out, long *player_limit_out);

/* Zero represents NONE for colors and model. The decoder returns whether the appearance is valid. */
void __fastcall player_appearance_encode(s_bitstream *stream, const s_player_appearance *appearance);
bool __fastcall player_appearance_decode(s_bitstream *stream, s_player_appearance *appearance);

/* The clan name travels only with a clan ID. The rated playlist has its own presence bit, and its adjusted
   level, original level and rating can each be absent. */
void __fastcall player_properties_encode(s_bitstream *stream, const void *source);

/* An absent clan ID clears both the ID and the clan name. Missing playlist and rating values become NONE.
   Check the name, appearance, team and access level. The enclosing message checks for stream overflow. */
byte __fastcall player_properties_decode(s_bitstream *stream, void *destination);

/* A party shares a clan only if it has players and every player has the same nonzero clan ID. On success, copy
   the ID to common if supplied. The optional flags report missing and conflicting IDs independently. */
bool __fastcall session_players_share_group(
	const s_message_identities *message, s_message_identity *common, bool *missing_out,
	bool *different_out);

/* The host advertises the party and team sizes it can accept. Bit zero in either mask represents one
   player. The session age is in seconds. */
void __fastcall matchmaking_session_encode(s_bitstream *stream, const s_session_description_payload *message);

/* A probe supplies the reply size in bytes. An empty or truncated reply fails the search check. */
bool __fastcall matchmaking_session_decode_buffer(
	const byte *reply, long reply_size, s_session_description_payload *description);

/* Matchmaking checks whether the roster fits the playlist and whether open slots can make up for uneven
   teams. On success it reports player levels and the party sizes that can join. */
bool __fastcall matchmaking_session_rate_players(c_network_game_session *session, s_matchmaking_ratings *out);

#endif
