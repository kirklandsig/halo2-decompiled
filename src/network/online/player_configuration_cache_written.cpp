// @flags /O2 /Oi /arch:SSE /Gr
/* The last step of saving names, appearances and highest levels online after a local update.
   The matching entries in the recent players cache no longer count as changed, even if the players
   are no longer local. */
#include "transport_and_bandwidth.h"
#include "base_definitions.h"
#include "recent_player_records.h"
#include "player_configuration_cache_written.h"
#include "recent_players_cache.h"

// Clears the changed flag for cached players whose records match the write request format.
// Call this after a successful write. player_configuration_cache_build_write_requests supplies
// a name and three numbers. Only the property types are checked, so changes made during the
// write also lose their flag.
// @retail 0x80d70
void player_configuration_cache_finish_write(s_cache_property_record *records, long count)
{
	long position;
	for (long i = 0; i < count; i++)
	{
		s_cache_property_record *record = &records[i];
		if (record->board == k_recent_player_statistics_board && record->count == k_recent_player_statistic_count)
		{
			long entry_index = player_configuration_cache_find(record->identity, &position);
			if (entry_index != NONE)
			{
				s_cache_property *properties = record->properties;
				long matching_types = 0;
				if (properties[0].type == _cache_property_text)
					matching_types++;
				if (properties[1].type == _cache_property_number)
					matching_types++;
				if (properties[2].type == _cache_property_number)
					matching_types++;
				if (properties[3].type == _cache_property_number)
					matching_types++;
				if (matching_types == k_recent_player_statistic_count)
				{
					s_player_configuration_cache_entry *entry = RECENT_PLAYER_ENTRIES + entry_index;
					entry->flags &= ~k_recent_player_changed_flag;
				}
			}
		}
	}
}
