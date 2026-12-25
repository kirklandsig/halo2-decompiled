/* The session shares game rules and player profiles with other machines. */

#ifndef NETWORK_SESSION_CODECS_H
#define NETWORK_SESSION_CODECS_H

#include "base_definitions.h"

struct s_network_address_and_port;
struct s_bitstream;
struct s_player_appearance;
struct s_session_message_values;
struct s_message_identities;
struct s_message_identity;
struct s_member_quality_collection;
struct s_session_description_payload;
class c_network_game_session;
struct s_matchmaking_ratings;

/* Each call retries a pending or unsuccessful lookup. Once the console has an address,
   is_title_address_resolved keeps later calls from repeating the lookup. */
bool __fastcall transport_title_address_update(void);

/* Success means the connection attempt has started. The observer checks its status separately. */
bool __fastcall transport_security_connect(const s_network_address_and_port *address);

/* Connection states run from 0 through 3. An address that cannot be converted or an unrecognized state
   returns 4. */
long __fastcall transport_security_get_connect_status(const s_network_address_and_port *address);

void __fastcall transport_get_random_identifier(byte *buffer);

/* The transport keeps the console's six-byte Ethernet address separately from its network address. */
void __fastcall transport_store_hardware_address(void);

/* The pool holds 32 lookups. The transport makes it available when network startup succeeds. */
void __fastcall qos_attempts_initialize(void);

/* Shutdown releases every outstanding lookup before marking the pool unavailable. */
void __fastcall qos_attempts_release_all(void);

/* A zero color or model code decodes to NONE. The emblem indices and flags use their stored values. */
bool __fastcall player_appearance_decode(s_bitstream *stream, s_player_appearance *appearance);

/* An absent clan ID clears both the ID and the clan name. Missing playlist and rating values become NONE.
   The enclosing message checks for stream overflow. */
byte __fastcall player_properties_decode(s_bitstream *stream, void *destination);

/* A probe supplies the reply size in bytes. An empty or truncated reply fails the search check. */
bool __fastcall matchmaking_session_decode_buffer(
	const byte *data, long size, s_session_message_values *values);

/* A party shares a clan only if it has players and every player has the same nonzero clan ID. The two
   optional flags report missing IDs and conflicting IDs independently. */
bool __fastcall session_players_share_group(
	const s_message_identities *message, s_message_identity *common, bool *missing_out,
	bool *different_out);

void __fastcall player_appearance_encode(s_bitstream *stream, const s_player_appearance *appearance);

/* The current host starts as the default. */
void __fastcall network_session_choose_best_host(
	long current, const s_member_quality_collection *collection, long *selected, long *first, long *second,
	long *level);

/* The host advertises the party and team sizes it can accept. Bit zero in either mask represents one
   player. The session age is in seconds. */
void __fastcall matchmaking_session_encode(s_bitstream *stream, const s_session_description_payload *message);

/* The clan name travels only with a clan ID. The rated playlist has its own presence bit, and its adjusted
   level, rank and rating can each be absent. */
void __fastcall player_properties_encode(s_bitstream *stream, const void *source);

/* Matchmaking checks whether the roster fits the playlist and whether open slots can make up for uneven
   teams. On success it reports player levels and the party sizes that can join. */
bool __fastcall matchmaking_session_rate_players(c_network_game_session *session, s_matchmaking_ratings *out);

#endif
