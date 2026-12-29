/* Completing an online write of names, appearances and highest levels after a local update. The recent
   players cache (recent_players_cache.h) holds them even after the players cease to be local. */

#ifndef PLAYER_CONFIGURATION_CACHE_WRITTEN_H
#define PLAYER_CONFIGURATION_CACHE_WRITTEN_H

struct s_cache_property_record;

/* After a successful write, pass the records from player_configuration_cache_build_write_requests.
   Clears k_recent_player_changed_flag for each cached identity whose record on the recent players
   board has a name followed by three numbers. Only the property types are checked, so even changes
   made during the write lose the flag. */
void __fastcall player_configuration_cache_finish_write(s_cache_property_record *records, long count);

#endif
