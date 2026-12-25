// @flags /O2 /Oi /arch:SSE /Gr
// The last step of saving the cached configurations of recently met players online: once the statistics are
// written, the players no longer count as changed.
#include "transport_and_player_cache.h"
#include "base_definitions.h"
#include "online_y_menu.h"
#include "player_configuration_cache_written.h"
#include "recent_players_cache.h"
#include "record_pool.h"

// Flag 1 marks a cached player with changes to write.
struct s_player_configuration_cache_entry
{
	s_recent_player player;
	short unknown58;
	short next;
	short previous_other;
	short next_other;
	dword flags;
	union
	{
		byte unknown64[4];
		dword field_64;
	};
};

// Type 4 carries the player's name and type 1 carries a number.
struct s_cache_property
{
	long unknown00;
	long type;
	long unknown08;
	long unknown0c;
};

struct s_cache_property_record
{
	byte identity[12];
	long type;
	long count;
	s_cache_property *properties;
};

// After a successful write, clear the changed flag for cached players whose records match the format
// from player_configuration_cache_build_write_requests. Type 0x61 requires a name and three numbers.
// Only the property types are checked, so changes made during the write also lose their flag.
// @retail 0x80d70
void player_configuration_cache_finish_write(s_cache_property_record *records, long count)
{
	long position;
	for (long i = 0; i < count; i++)
	{
		s_cache_property_record *record = &records[i];
		if (record->type == 0x61 && record->count == 4)
		{
			long index = player_configuration_cache_find(record->identity, &position);
			if (index != NONE)
			{
				s_cache_property *properties = record->properties;
				long valid = 0;
				if (properties[0].type == 4)
					valid++;
				if (properties[1].type == 1)
					valid++;
				if (properties[2].type == 1)
					valid++;
				if (properties[3].type == 1)
					valid++;
				if (valid == 4)
    {
     s_player_configuration_cache_entry *entry = (*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries) + index;
     entry->flags &= ~1;
    }
			}
		}
	}
}
