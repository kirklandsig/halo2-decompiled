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

extern bool g_player_configuration_cache_save_enabled;
extern dword g_player_configuration_cache_save_time; /* Startup or last save attempt (ms). */

/* Returns true if it finds the next recently met player who is neither local nor a guest and has
   an online account and a name. Copies the player if player is not null.
   Start iterator at g_recent_players_file.newest_met_index. Each call leaves it at the next entry
   or NONE, even when player is null. A match at the last entry still returns true.
   Returns false when no match remains. */
bool __fastcall player_configuration_cache_next_recent_player(s_recent_player *player, long *iterator);

/* Lists the players that are due for a refresh as statistics to read. Each takes one record, four
   properties and one 64-byte name buffer. Record and property capacities count array entries.
   buffer_capacity and buffer_count count whole name buffers.
   Stops when any runs out and writes the counts to whichever outputs are supplied. */
void __fastcall player_configuration_cache_build_read_requests(
	long record_capacity, s_cache_property_record *records, long property_capacity,
	s_cache_property *properties, long buffer_capacity, byte *buffers, long *record_count,
	long *property_count, long *buffer_count);

/* Finds a player by identity and returns the cache entry index or NONE.
   The search compares all 12 bytes of s_cached_player_identity in memory order, including the account flags.
   If supplied, position receives the matching index or the insertion point. */
long __stdcall player_configuration_cache_find(const void *identity, long *position);

/* Empties the list ordered by last use and the list ordered by meetings.
   Restores every slot to the default player configuration. */
void __fastcall player_configuration_cache_reset(void);

/* Loads the cache from disk and returns true if it passes validation.
   Returns false for a missing file, wrong size, bad checksum or invalid cache contents.
   The caller then resets the cache. */
bool __fastcall player_configuration_cache_load(void);

/* Builds requests to write the statistics of entries with k_recent_player_changed_flag while room
   remains for a record and four properties. The player need no longer be local.
   Supply one 64-byte name buffer per record. All three count outputs are optional.
   The flag stays set. After a successful write, call player_configuration_cache_finish_write
   (player_configuration_cache_written.h) to clear it. */
void __fastcall player_configuration_cache_build_write_requests(
	long record_capacity, s_cache_property_record *records, long property_capacity,
	s_cache_property *properties, byte *buffers, long *record_count, long *property_count,
	long *buffer_count);

/* Updates cached names, appearances and highest levels from complete statistics replies.
   Skips other statistics boards, records without exactly four properties and players absent
   from the cache. Expects the name first, then the three numbers.
   The types are those of e_cache_property_type in recent_player_records.h.
   A missing value (_cache_property_none) preserves the old data but still counts as a refresh.
   An unexpected type or a name (_cache_property_text) with a null address prevents the refresh. */
void __fastcall player_configuration_cache_store_read_results(s_cache_property_record *records, long count);

/* Adds or updates the player. Pass an s_player_properties cast to s_cached_player_source as source.
   That type is defined in recent_players_cache.cpp and has the same size. An unknown highest level
   preserves the previous level. Moves the player to the front of the meeting list and marks
   changed local properties for a later statistics write.
   Setting recent marks a meeting. Passing false preserves any earlier mark. */
void __fastcall player_configuration_cache_update_player(
	const s_cached_player_identity *identity, const s_cached_player_source *source, bool local,
	bool recent);

/* Stores the properties of a player of the session as a recently met player. */
void __fastcall player_configuration_cache_record_session_player(s_network_session_player *player);

/* Copies the player and marks the entry most recently used. A new player gets a default appearance
   pending a statistics read. Adding a player to a full cache evicts the least recently used entry. */
void __fastcall player_configuration_cache_get_player(
	const s_cached_player_identity *identity, s_recent_player *player);

/* Queues a save if the cache is marked for saving and marks players whose details need a refresh.
   Saving must be enabled and more than ten seconds must pass since the last attempt.
   A queued write clears the mark. A statistics reply can change player details without setting it.
   Players are due for refresh when the six-minute counter advances by more than 72 (7.2 hours). */
void __fastcall player_configuration_cache_update(void);

#endif
