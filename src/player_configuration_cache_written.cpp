// @flags /O2 /Oi /arch:SSE /Gr
// The last step of saving the cached configurations of recently met players online: once the statistics are
// written, the players no longer count as changed.
#include "transport_and_player_cache.h"
#include "base_definitions.h"
#include "recent_player_records.h"
#include "player_configuration_cache_written.h"
#include "recent_players_cache.h"
#include "record_pool.h"

// After a successful write, clear the changed flag for cached players whose records match the format
// from player_configuration_cache_build_write_requests: a name and three numbers.
// Only the property types are checked, so changes made during the write also lose their flag.
// @retail 0x80d70
void player_configuration_cache_finish_write(s_cache_property_record *records, long count)
{
	long position;
	for (long i = 0; i < count; i++)
	{
		s_cache_property_record *record = &records[i];
		if (record->board == k_recent_player_statistics_board && record->count == k_recent_player_statistic_count)
		{
			long index = player_configuration_cache_find(record->identity, &position);
			if (index != NONE)
			{
				s_cache_property *properties = record->properties;
				long valid = 0;
				if (properties[0].type == _cache_property_text)
					valid++;
				if (properties[1].type == _cache_property_number)
					valid++;
				if (properties[2].type == _cache_property_number)
					valid++;
				if (properties[3].type == _cache_property_number)
					valid++;
				if (valid == k_recent_player_statistic_count)
				{
					s_player_configuration_cache_entry *entry = RECENT_PLAYER_ENTRIES + index;
					entry->flags &= ~k_recent_player_changed_flag;
				}
			}
		}
	}
}
