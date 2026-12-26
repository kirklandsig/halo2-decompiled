/* Completing an online write of recently met players from the configuration cache. */

#ifndef PLAYER_CONFIGURATION_CACHE_WRITTEN_H
#define PLAYER_CONFIGURATION_CACHE_WRITTEN_H

struct s_cache_property_record;

/* Clears the changed flag for each cached identity whose record on the recent players board
   has a name and three numbers. Call this after a successful write. Only the types are checked,
   so even changes made while the write was in progress lose the flag. */
void __fastcall player_configuration_cache_finish_write(s_cache_property_record *records, long count);

#endif
