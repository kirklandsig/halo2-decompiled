/* The last step of saving the cached configurations of recently met players online: once the statistics
   are written, the players no longer count as changed. */

#ifndef PLAYER_CONFIGURATION_CACHE_WRITTEN_H
#define PLAYER_CONFIGURATION_CACHE_WRITTEN_H

struct s_cache_property_record;

/* After a successful write, clear the changed flag for cached players whose records match the format from
   player_configuration_cache_build_write_requests. */
void __fastcall player_configuration_cache_finish_write(s_cache_property_record *records, long count);

#endif
