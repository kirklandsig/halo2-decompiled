/* Completing an online write of the appearances and levels that local players changed. The recent players
   cache (recent_players_cache.h) holds them. */

#ifndef PLAYER_CONFIGURATION_CACHE_WRITTEN_H
#define PLAYER_CONFIGURATION_CACHE_WRITTEN_H

struct s_cache_property_record;

/* Marks the written players as saved. Clears the changed flag (k_recent_player_changed_flag, a local change
   that still needs a write) for each cached identity whose record on the recent players board
   has a name and three numbers. Call this after a successful write. Only the types are checked,
   so even changes made while the write was in progress lose the flag. */
void __fastcall player_configuration_cache_finish_write(s_cache_property_record *records, long count);

#endif
