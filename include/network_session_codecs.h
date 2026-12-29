/* These routines pack and unpack player profiles and matchmaking probe replies.
   Matchmaking rates the roster, finds openings for parties and teams and estimates how many players
   a host candidate can support. Host election is separate.
   The transport looks up this console's address, starts secure connections, generates random
   identifiers and manages the pool of network probes. */

#ifndef NETWORK_SESSION_CODECS_H
#define NETWORK_SESSION_CODECS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "network_session_records.h"

struct s_bitstream;
struct s_player_appearance;

/* A player or clan ID in a matchmaking message. The last four bytes hold the user flags.
   The browser stores the same XUID as words in s_session_player_identifier for alignment. */
struct s_message_identity
{
	dword words[sizeof(XUID) / sizeof(dword)];
};
CHECK_SIZE(s_message_identity, 0xc);
CHECK_OFFSET(s_message_identity, words, 0x0);

/* Matchmaking rates the players in the host's roster for a playlist, called a hopper in the code.
   Guests take slots but do not contribute levels. */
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
	/* The level used for matching, or NONE if unknown. The playlist can raise a low level
	   to the lowest one that can play with the party's highest. */
	long adjusted_levels[MAXIMUM_PLAYERS_PER_SESSION];
	long party_indices[MAXIMUM_PLAYERS_PER_SESSION];

	/* The roster lists one group per party. */
	long group_count;
	long rated_counts[MAXIMUM_PLAYERS_PER_SESSION];
	long total_counts[MAXIMUM_PLAYERS_PER_SESSION];
	long averages[MAXIMUM_PLAYERS_PER_SESSION];
	s_message_identity group_identities[MAXIMUM_PLAYERS_PER_SESSION];  /* shared clan IDs */
	long imbalance;  /* player count of the largest team minus that of the smallest, or zero without teams */
	dword add_mask;    /* allowed party sizes, with bit zero for a party of one */
	dword group_mask;  /* same as add_mask while the match needs more whole teams, otherwise zero */
};
CHECK_SIZE(s_matchmaking_ratings, 0x364);
CHECK_OFFSET(s_matchmaking_ratings, average, 0x0);
CHECK_OFFSET(s_matchmaking_ratings, add_mask, 0x35c);
CHECK_OFFSET(s_matchmaking_ratings, group_mask, 0x360);

/* The host of a match sends this description in its reply to a matchmaking probe.
   The session browser uses another record for a party, s_session_description. */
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
	long hopper_index;
	long elapsed_time;  /* seconds since the session started */
	long average_level;
	long maximum_level;
	long minimum_level;
	long adjusted_minimum_level;  /* minimum raised if needed to the lowest level that can play with the maximum */
	/* The four-bit count fits 0 to 15 clan IDs, though the list has room for 16. */
	long group_count;  /* zero outside clan matches */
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
CHECK_OFFSET(s_session_description_payload, hopper_index, 0x70);
CHECK_OFFSET(s_session_description_payload, elapsed_time, 0x74);
CHECK_OFFSET(s_session_description_payload, average_level, 0x78);
CHECK_OFFSET(s_session_description_payload, maximum_level, 0x7c);
CHECK_OFFSET(s_session_description_payload, minimum_level, 0x80);
CHECK_OFFSET(s_session_description_payload, adjusted_minimum_level, 0x84);
CHECK_OFFSET(s_session_description_payload, group_count, 0x88);
CHECK_OFFSET(s_session_description_payload, identities, 0x8c);

/* Looks up this console's own network address and returns true once it has one. Each call retries a pending
   or unsuccessful lookup. After a success is_title_address_resolved keeps later calls from repeating it. */
bool __fastcall transport_title_address_update(void);

/* Requests a secure connection to the address and returns true if the attempt starts.
   The observer checks its status separately. */
bool __fastcall transport_security_connect(const s_network_address_and_port *address);

/* Returns the state of a secure connection as an e_transport_connect_status. */
long __fastcall transport_security_get_connect_status(const s_network_address_and_port *address);

/* Generate an eight-byte random identifier for a System Link search or a join attempt.
   Retry until at least one byte is nonzero. */
void __fastcall transport_get_random_identifier(byte *buffer);

/* Saves the console's six-byte Ethernet address, which the transport keeps separately from its network address. */
void __fastcall transport_store_hardware_address(void);

/* Allocates the pool of 32 probe lookups. The transport makes it available when network startup succeeds. */
void __fastcall qos_attempts_initialize(void);

/* Frees every lookup slot at shutdown and marks the pool unavailable. A slot is freed even if the transport
   fails to release its probe. */
void __fastcall qos_attempts_release_all(void);

/* Estimates how many players the member best placed to host could carry, and gives its two rates. It makes nobody the
   host.
   Start with current_host or NONE. The current host stays the default even if it fails the tests
   for a replacement. A replacement must reach every machine, meet the connection limits and improve
   upload bandwidth by the configured margin. Each output is optional. Rates are bits per second. */
void __fastcall network_session_estimate_hosting_capacity(
	long current_host, const s_network_session_membership *membership, long *host_out, long *download_out,
	long *upload_out, long *player_limit_out);

/* Write a player's colors, model and emblem. Zero represents NONE for colors and model. */
void __fastcall player_appearance_encode(s_bitstream *stream, const s_player_appearance *appearance);
/* Read the player's appearance and return true if it is valid. */
bool __fastcall player_appearance_decode(s_bitstream *stream, s_player_appearance *appearance);

/* Writes the s_player_properties at source. The clan name travels only with a clan ID. The rated playlist has
   its own presence bit, and its adjusted level, original level and rating can each be absent. */
void __fastcall player_properties_encode(s_bitstream *stream, const void *source);

/* Reads s_player_properties and returns true if the length of the name, the appearance, the team and the access
   level are valid. An absent clan ID clears both the ID and the clan name. Missing playlist and rating values
   become NONE. The enclosing message checks for stream overflow. */
byte __fastcall player_properties_decode(s_bitstream *stream, void *destination);

/* Returns true if the party has players and all have the same nonzero clan ID, and copies the ID to common_clan_id
   if supplied. The optional flags report missing and conflicting IDs independently. */
bool __fastcall session_players_share_clan(
	const s_network_session_membership *membership, s_message_identity *common_clan_id, bool *missing_out,
	bool *different_out);

/* Writes the host's reply to a matchmaking probe. It advertises the party and team sizes the host can accept.
   Bit zero in either mask represents one player. The session age is in seconds. */
void __fastcall matchmaking_session_encode(s_bitstream *stream, const s_session_description_payload *description);

/* Reads the matchmaking probe reply and returns true if a valid description fits in reply_size bytes.
   An empty, truncated or invalid reply returns false. */
bool __fastcall matchmaking_session_decode_buffer(
	const byte *reply, long reply_size, s_session_description_payload *description);

/* Returns true if the roster and session capacity pass the playlist's checks.
   Unless more whole teams are needed, open slots must cover any imbalance above the allowed limit.
   Reports the levels of the players and parties and the party sizes that can still join.
   Each party must have at least one player who is not a guest, or its average divides by zero. */
bool __fastcall matchmaking_session_rate_players(c_network_game_session *session, s_matchmaking_ratings *out);

#endif
