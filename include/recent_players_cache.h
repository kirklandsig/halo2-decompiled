/* The cache of the names, appearances and highest levels of up to 350 players who are local, were met
   recently or were asked for by a screen. */

#ifndef RECENT_PLAYERS_CACHE_H
#define RECENT_PLAYERS_CACHE_H

#include "base_definitions.h"

struct s_recent_player;
struct s_cache_property_record;
struct s_cache_property;
struct s_cached_player_identity;
struct s_cached_player_source;
struct s_network_session_player;

/* Gets the next player met recently who is neither local nor a guest and has an online account and a name.
   iterator starts as g_recent_players_file.newest_met_index and becomes -1 at the end. player may be
   null. */
bool __fastcall player_configuration_cache_next_recent_player(s_recent_player *player, long *iterator);

/* Lists the players that are due for a refresh as statistics to read. Each takes one record, four
   properties and a buffer of 0x40 bytes for the name; the list ends early when one of the three runs
   out. */
void __fastcall player_configuration_cache_build_read_requests(
	long record_capacity, s_cache_property_record *records, long property_capacity,
	s_cache_property *properties, long buffer_capacity, byte *buffers, long *record_count,
	long *property_count, long *buffer_count);

/* Finds the entry of a player by a binary search. Returns -1 if there is none; position is then the place
   where the entry belongs. */
long __stdcall player_configuration_cache_find(const void *identity, long *position);

void __fastcall player_configuration_cache_reset(void);

/* Loads the cache from its file. Returns false if the file is missing or has another size, if the checksum
   is wrong or if the cache in it is not sound; the caller then has to reset the cache. */
bool __fastcall player_configuration_cache_load(void);

/* Lists the changed local players as statistics to write: the name, which is copied into a buffer of 0x40
   bytes, and the three numbers. */
void __fastcall player_configuration_cache_build_write_requests(
	long record_capacity, s_cache_property_record *records, long property_capacity,
	s_cache_property *properties, byte *buffers, long *record_count, long *property_count,
	long *buffer_count);

/* Stores the name and numbers only if all four values are present. A missing value (type 0) preserves the
   old data but still counts as a refresh. An unexpected type or a null string pointer for type 4
   prevents the refresh. */
void __fastcall player_configuration_cache_store_read_results(s_cache_property_record *records, long count);

/* Adds or updates the player and queues changed local properties for a statistics write. */
void __fastcall player_configuration_cache_update_player(
	const s_cached_player_identity *identity, const s_cached_player_source *source, bool local,
	bool recent);

/* Stores the properties of a player of the session as a recently met player. */
void __fastcall player_configuration_cache_record_session_player(s_network_session_player *player);

/* Copies the cached player with the given identifier. A player who is not in the cache is added, to be
   read from the statistics later. */
void __fastcall player_configuration_cache_get_player(
	const s_cached_player_identity *identity, s_recent_player *player);

/* When saving is enabled, retries a dirty cache only after more than ten seconds since the last attempt.
   Players are due for refresh when the six-minute counter advances by more than 72 (7.2 hours). */
void __fastcall player_configuration_cache_update(void);

extern bool g_player_configuration_cache_save_enabled;
extern dword g_player_configuration_cache_save_time;

#endif
