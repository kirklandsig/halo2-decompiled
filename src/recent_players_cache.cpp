#include "transport_and_player_cache.h"
// @flags /O2 /arch:SSE /Gr
/* RECENT_PLAYERS_CACHE.CPP: the cache of the configurations of the
   players met recently (entries of 0x68 bytes at 0x4cf98c, chained through
   their next index). Most of the file is outside region
   (0x7fb50..0x80be7); lane D has the recent-player iterator. */

#include "base_definitions.h"
#include "online_y_menu.h"
#include <string.h>
#include <xtl.h>

struct s_player_configuration_cache_entry
{
	s_recent_player player;
	short previous;
	short next;
	short previous_other;
	short next_other;
	dword flags;
	union
	{
		byte last_refresh_time[4];
		dword refresh_baseline_time;
	};
};

/* the first and last entry of one of the cache's two chains (NONE when the chain
   is empty) */
struct s_cache_chain_ends
{
	long first;
	long last;
};



/* whether a XUID is an offline (machine-local) one */
static inline bool xuid_is_offline(unsigned __int64 xuid)
{
	return (xuid >> 48) == 0xfefe;
}

/* the entry at the iterator, moving the iterator to the next one; false at the
   end of the chain */
static inline bool player_configuration_cache_iterate(long *iterator, s_player_configuration_cache_entry **entry)
{
	long index = *iterator;
	if (index == NONE)
		return false;
	*entry = &(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index];
	*iterator = (*entry)->next;
	return true;
}

static inline bool player_configuration_is_excluded(s_recent_player const *player)
{
	return (player->cached_profile[0] & 3) != 0;
}

/* the next recent player after the iterator's: a valid, online, known player
   with a name; iterator starts at the first entry and ends at NONE */
// @retail 0x805e0
bool player_configuration_cache_next_recent_player(s_recent_player *player, long *iterator)
{
	bool result = false;
	s_player_configuration_cache_entry *entry;
	for (bool more = player_configuration_cache_iterate(iterator, &entry); more;
		more = player_configuration_cache_iterate(iterator, &entry))
	{
		if (!(entry->flags & 4) && (entry->flags & 0x10) &&
			*(unsigned __int64 *)entry->player.xuid != 0 &&
			!xuid_is_offline(*(unsigned __int64 *)entry->player.xuid) &&
			!player_configuration_is_excluded(&entry->player) &&
			*(word *)&entry->player.cached_profile[4] != 0)
		{
			if (player)
				memcpy(player, &entry->player, sizeof(s_recent_player));
			result = true;
			break;
		}
	}
	return result;
}







long __stdcall player_configuration_cache_find(const void *identity, long *position);

struct s_cache_property
{
	long id;
	long type;
	long statistic_payload;
	long unknown0c;
};

struct s_cache_property_record
{
	byte identity[12];
	long type;
	long count;
	s_cache_property *properties;
};

// Lists the players that are due for a refresh as statistics to read, with room for their names.
// @retail 0x80940
void player_configuration_cache_build_read_requests(long record_capacity, s_cache_property_record *records,
	long property_capacity, s_cache_property *properties, long buffer_capacity,
	byte *buffers, long *record_count, long *property_count, long *buffer_count)
{
	long record_index = 0;
	long buffer_index = 0;
	long property_index = 0;
	for (long i = 0; i < g_recent_players_file.entry_count; i++)
	{
		s_player_configuration_cache_entry *entry = &(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[i];
		if (entry->flags & 2)
		{
			if (record_capacity <= 0 || property_capacity < 4 || buffer_capacity <= 0)
				break;
			memcpy(records[record_index].identity, &entry->player, sizeof(records[record_index].identity));
			s_cache_property *first_property = &properties[property_index];
			records[record_index].type = 0x61;
			records[record_index].count = 4;
			records[record_index].properties = first_property;
			record_index++;
			record_capacity--;
			*(short *)&first_property->id = -3;
			properties[property_index].type = 4;
			properties[property_index].statistic_payload = (long)&buffers[0x40 * buffer_index];
			property_index++;
			buffer_index++;
			property_capacity--;
			buffer_capacity--;
			for (long j = 0; j < 3; j++)
			{
				*(short *)&properties[property_index].id = (short)(j + 2);
				properties[property_index].type = 1;
				properties[property_index].statistic_payload = 0;
				property_index++;
				property_capacity--;
			}
		}
	}
	if (record_count)
		*record_count = record_index;
	if (property_count)
		*property_count = property_index;
	if (buffer_count)
		*buffer_count = buffer_index;
}

void player_configuration_cache_finish_write(s_cache_property_record *records, long count);

// Takes an entry out of the chain that orders the players by their last use.
// @retail 0x7fd10
void player_configuration_cache_unlink_from_use_order(long index)
{
	s_player_configuration_cache_entry *entry = &(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index];
	if (entry->previous_other != NONE)
		(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[entry->previous_other].next_other = entry->next_other;
	if (entry->next_other != NONE)
		(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[entry->next_other].previous_other = entry->previous_other;
	if (g_recent_players_file.newest_used_index == index)
		g_recent_players_file.newest_used_index = entry->next_other;
	if (g_recent_players_file.oldest_used_index == index)
		g_recent_players_file.oldest_used_index = entry->previous_other;
}

// Takes an entry out of the chain that orders the players by when they were last met.
// @retail 0x7fd80
void player_configuration_cache_unlink_from_met_order(long index)
{
	s_player_configuration_cache_entry *entry = &(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index];
	if (entry->previous != NONE)
		(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[entry->previous].next = entry->next;
	if (entry->next != NONE)
		(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[entry->next].previous = entry->previous;
	if (g_recent_players_file.newest_met_index == index)
		g_recent_players_file.newest_met_index = entry->next;
	if (g_recent_players_file.oldest_met_index == index)
		g_recent_players_file.oldest_met_index = entry->previous;
}

// Finds the entry of a player, or -1, and the position where it belongs.
// @retail 0x7fc80
long __stdcall player_configuration_cache_find(const void *identity, long *position)
{
	long middle = 0;
	long lower = 0;
	long upper = g_recent_players_file.entry_count - 1;
	long result = NONE;
	bool last = false;
	while (result == NONE && !last && lower <= upper)
	{
		last = lower == upper;
		middle = (lower + upper) >> 1;
		long comparison = memcmp(identity, &(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[middle].player, 12);
		if (comparison == 0)
			result = middle;
		else if (comparison < 0)
			upper = middle - 1;
		else
			lower = ++middle;
	}
	if (position)
		*position = middle;
	return result;
}

struct s_cached_player_identity
{
	dword values[3];
};
struct s_cached_player_source
{
	word name[32];
	dword colors;
	union
	{
		dword field44_47;
		struct
		{
			byte model;
			byte emblem_foreground;
			byte emblem_background;
			byte emblem_flags;
		};
	};
	unsigned __int64 field48;
	byte unknown50[0x70 - 0x50];
	long field70;
	long field74;
	long field78;
	byte unknown7c[3];
	byte highest_level;
	byte unknown80[0x10];
};
struct s_cached_player_view
{
	s_cached_player_identity identity;
	word name[32];
	dword colors;
	byte model;
	byte emblem_foreground;
	byte emblem_background;
	byte emblem_flags;
	byte unknown54[2];
	byte highest_level;
	byte unknown57;
};
struct s_cached_player_record
{
	s_cached_player_identity identity;
	byte source_bytes[0x90];
};

// Fills a cached player from its identifier and properties; an unknown level stays as it was.
// @retail 0x7f8b0
void player_configuration_build(s_cached_player_view *result, const s_cached_player_identity *identity,
	const s_cached_player_source *source, const s_cached_player_view *previous)
{
	memset(result, 0, sizeof(*result));
	result->identity = *identity;
	memcpy(result->name, source->name, sizeof(result->name));
	result->colors = source->colors;
	result->model = source->model;
	result->emblem_foreground = source->emblem_foreground;
	result->emblem_background = source->emblem_background;
	result->emblem_flags = source->emblem_flags;
	byte index = source->highest_level;
	if (index == 0xff && previous)
		result->highest_level = previous->highest_level;
	else
		result->highest_level = index;
}

// Moves an entry to the front of the last used players.
// @retail 0x7fdf0
void player_configuration_cache_mark_used(long index)
{
	if (g_recent_players_file.newest_used_index != index)
	{
		player_configuration_cache_unlink_from_use_order(index);
		if (g_recent_players_file.newest_used_index != NONE)
			(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[g_recent_players_file.newest_used_index].previous_other = (short)index;
		s_player_configuration_cache_entry *entry = &(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index];
		entry->previous_other = NONE;
		entry->next_other = (short)g_recent_players_file.newest_used_index;
		g_recent_players_file.newest_used_index = index;
	}
}

// Moves an entry to the front of the last met players.
// @retail 0x7fe40
void player_configuration_cache_mark_met(long index)
{
	if (g_recent_players_file.newest_met_index != index)
	{
		player_configuration_cache_unlink_from_met_order(index);
		if (g_recent_players_file.newest_met_index != NONE)
			(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[g_recent_players_file.newest_met_index].previous = (short)index;
		s_player_configuration_cache_entry *entry = &(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index];
		entry->previous = NONE;
		entry->next = (short)g_recent_players_file.newest_met_index;
		g_recent_players_file.newest_met_index = index;
	}
}




struct s_player_appearance;
bool player_appearance_is_valid(s_player_appearance *appearance);

// Returns whether the cache is sound: version, order, appearances, identifiers and both chains.
// @retail 0x80660
bool player_configuration_cache_is_valid(void)
{
	bool valid = true;
	if (g_recent_players_file.format_version != 8)
		valid = false;
	if (g_recent_players_file.entry_count < 0 || g_recent_players_file.entry_count > 350)
		valid = false;
	for (long i = 0; valid && i < g_recent_players_file.entry_count; i++)
	{
		s_player_configuration_cache_entry *entry = &(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[i];
		if (i > 0 && memcmp(&entry[-1].player, &entry->player, 12) >= 0)
			valid = false;
		if (valid)
		{
			byte appearance[16];
			memset(appearance, 0, sizeof(appearance));
			s_cached_player_view *view = (s_cached_player_view *)&entry->player;
			*(dword *)appearance = view->colors;
			appearance[4] = view->model;
			appearance[5] = view->emblem_foreground;
			appearance[6] = view->emblem_background;
			appearance[7] = view->emblem_flags;
			valid = player_appearance_is_valid((s_player_appearance *)appearance);
			if (valid)
				valid = !(view->identity.values[2] & 3) && view->identity.values[2] != 0xbad00000;
		}
	}
	if ((g_recent_players_file.newest_used_index == NONE || g_recent_players_file.oldest_used_index == NONE) && g_recent_players_file.newest_used_index != g_recent_players_file.oldest_used_index)
		valid = false;
	if (g_recent_players_file.newest_used_index != NONE && (g_recent_players_file.newest_used_index < 0 || g_recent_players_file.newest_used_index >= g_recent_players_file.entry_count))
		valid = false;
	if (g_recent_players_file.oldest_used_index != NONE && (g_recent_players_file.oldest_used_index < 0 || g_recent_players_file.oldest_used_index >= g_recent_players_file.entry_count))
		valid = false;
	if ((g_recent_players_file.newest_met_index == NONE || g_recent_players_file.oldest_met_index == NONE) && g_recent_players_file.newest_met_index != g_recent_players_file.oldest_met_index)
		valid = false;
	if (g_recent_players_file.newest_met_index != NONE && (g_recent_players_file.newest_met_index < 0 || g_recent_players_file.newest_met_index >= g_recent_players_file.entry_count))
		valid = false;
	if (g_recent_players_file.oldest_met_index != NONE && (g_recent_players_file.oldest_met_index < 0 || g_recent_players_file.oldest_met_index >= g_recent_players_file.entry_count))
		valid = false;
	if (valid && g_recent_players_file.newest_used_index != NONE)
	{
		dword visited[11];
		memset(visited, 0, sizeof(visited));
		long index = g_recent_players_file.newest_used_index;
		for (long j = 0; valid && j < g_recent_players_file.entry_count; j++)
		{
			if (visited[index >> 5] & (1 << (index & 31)))
				valid = false;
			else
			{
				visited[index >> 5] |= 1 << (index & 31);
				s_player_configuration_cache_entry *entry = &(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index];
				if (j == 0)
				{
					if (entry->previous_other != NONE)
						valid = false;
				}
				else if (entry->previous_other < 0 || entry->previous_other >= g_recent_players_file.entry_count)
					valid = false;
				if (j + 1 == g_recent_players_file.entry_count)
				{
					if (entry->next_other != NONE || index != g_recent_players_file.oldest_used_index)
						valid = false;
				}
				else if (entry->next_other < 0 || entry->next_other >= g_recent_players_file.entry_count)
					valid = false;
				else
				{
					long next = entry->next_other;
					if ((*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[next].previous_other != index)
						valid = false;
					index = next;
				}
			}
		}
	}
	if (valid && g_recent_players_file.newest_met_index != NONE)
	{
		dword visited[11];
		memset(visited, 0, sizeof(visited));
		long index = g_recent_players_file.newest_met_index;
		for (long j = 0; valid && j < g_recent_players_file.entry_count; j++)
		{
			if (visited[index >> 5] & (1 << (index & 31)))
				valid = false;
			else
			{
				visited[index >> 5] |= 1 << (index & 31);
				s_player_configuration_cache_entry *entry = &(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index];
				if (j == 0)
				{
					if (entry->previous != NONE)
						valid = false;
				}
				else if (entry->previous < 0 || entry->previous >= g_recent_players_file.entry_count)
					valid = false;
				if (j + 1 == g_recent_players_file.entry_count)
				{
					if (entry->next != NONE || index != g_recent_players_file.oldest_met_index)
						valid = false;
				}
				else if (entry->next < 0 || entry->next >= g_recent_players_file.entry_count)
					valid = false;
				else
				{
					long next = entry->next;
					if ((*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[next].previous != index)
						valid = false;
					index = next;
				}
			}
		}
	}
	return valid;
}

struct s_profile_record;
void player_configuration_reset(s_profile_record *record);

/* resets the cache: no entries, both chains empty, every entry cleared */
// The four chain ends are read from a local pair filled with NONE: the fill takes the -1 once as a copy, so the
// constant is not hoisted across the loop and the entry's source record keeps EBP as in retail (four plain NONE
// stores hoist the -1 into EBP). Indexing the entry at each use bases the loop at the view's field 0x4c.
// @retail 0x7f930
void player_configuration_cache_reset(void)
{
	g_recent_players_file.checksum = 0;
	g_recent_players_file.entry_count = 0;
	g_recent_players_file.format_version = 8;
	/* both chains start empty: NONE in each end */
	s_cache_chain_ends empty;
	memset(&empty, NONE, sizeof(empty));
	g_recent_players_file.oldest_used_index = empty.last;
	g_recent_players_file.newest_used_index = empty.first;
	g_recent_players_file.newest_met_index = empty.first;
	g_recent_players_file.oldest_met_index = empty.last;
	for (long index = 0; index < 350; index++)
	{
		s_cached_player_record record;
		memset(&record.identity, 0, sizeof(record.identity));
		player_configuration_reset((s_profile_record *)record.source_bytes);
		player_configuration_build((s_cached_player_view *)&(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index].player, &record.identity,
			(const s_cached_player_source *)record.source_bytes, NULL);
		(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index].previous = (*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index].previous_other = NONE;
		(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index].next = (*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index].next_other = NONE;
		(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index].flags = 0;
		(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index].refresh_baseline_time = 0;
	}
}

#include "files.h"
#include "crc.h"
#include "async.h"
#include "async_write.h"

struct file_reference_data;
void async_create_file_blocking(file_reference_data const *s_file_path_record, dword access_flags, long disposition, dword file_flags, long category, s_file_handle *file);
bool file_ref_exists(s_file_path_record *file);

char const g_player_configuration_cache_path[] = "z:\\player_configuration_cache.dat";
bool g_player_configuration_cache_write_done = true;
s_file_handle g_player_configuration_cache_file = { INVALID_HANDLE_VALUE };

/* loads the cache from its file; true when the file has the cache's size,
   its checksum and a consistent cache */
// @retail 0x7fa40
bool player_configuration_cache_load(void)
{
	bool local_0 = false;
	s_file_path_record local_1;
	memset(&local_1, 0, sizeof(local_1));
	local_1.signature = FILE_REFERENCE_SIGNATURE;
	local_1.location = NONE;
	if ((byte)local_1.flags & 1)
		file_path_string_cut_last_part(local_1.path);
	file_path_append_name(local_1.path, g_player_configuration_cache_path);
	*(byte *)&local_1.flags |= 1;
	if (file_ref_exists(&local_1))
	{
		dword local_2 = 0;
		if (file_ref_size(&local_1, &local_2) && local_2 == 0x8e4c)
		{
			dword local_3;
			if (file_ref_open(&local_1, 1, &local_3))
			{
				if (file_ref_read(&local_1, 0x8e4c, &g_recent_players_file.format_version, true))
				{
					dword local_4 = NONE;
					crc32_add_bytes(&local_4, &g_recent_players_file.entry_count, 0x8e44);
					if (local_4 == (dword)g_recent_players_file.checksum && player_configuration_cache_is_valid())
						local_0 = true;
				}
				file_ref_close(&local_1);
			}
		}
	}
	return local_0;
}

/* starts writing the cache to its file, opening the file the first time;
   false when the file can't be opened */
// @retail 0x7fb50
bool player_configuration_cache_save(void)
{
	bool local_0 = false;
	s_file_path_record local_1;
	file_ref_create(&local_1, false, g_player_configuration_cache_path);
	if (g_player_configuration_cache_file.handle == INVALID_HANDLE_VALUE)
	{
		async_create_file_blocking((file_reference_data const *)&local_1, 2, 4, 4, 2, &g_player_configuration_cache_file);
		g_player_configuration_cache_write_done = true;
		if (g_player_configuration_cache_file.handle != INVALID_HANDLE_VALUE)
			async_resize_queue_task(g_player_configuration_cache_file, 0, 2, 6, NULL, &g_player_configuration_cache_write_done);
	}
	if (g_player_configuration_cache_file.handle != INVALID_HANDLE_VALUE)
	{
		g_recent_players_file.checksum = NONE;
		crc32_add_bytes((dword *)&g_recent_players_file.checksum, &g_recent_players_file.entry_count, 0x8e44);
		g_recent_players_file.format_version = 8;
		async_wait_until_done(&g_player_configuration_cache_write_done, false);
		function_1a1050_no_flush(g_player_configuration_cache_file, &g_recent_players_file.format_version, 0x8e4c, 0, 2, 6, NULL, &g_player_configuration_cache_write_done);
		local_0 = true;
	}
	return local_0;
}

// Lists the changed local players as statistics to write: their name and appearance.
// @retail 0x80bf0
void player_configuration_cache_build_write_requests(long record_capacity, s_cache_property_record *records,
	long property_capacity, s_cache_property *properties, byte *buffers,
	long *record_count, long *property_count, long *buffer_count)
{
	long record_index = 0;
	long property_index = 0;
	long buffer_index = 0;
	for (long i = 0; i < g_recent_players_file.entry_count; i++)
	{
		if ((*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[i].flags & 1)
		{
			if (record_capacity <= 0 || property_capacity < 4)
				break;
			s_player_configuration_cache_entry *entry = &(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[i];
			long values[3];
			memcpy(values, (byte *)&entry->player + 0x4c, sizeof(values));
			memcpy(records[record_index].identity, &entry->player, sizeof(records[record_index].identity));
			records[record_index].type = 0x61;
			records[record_index].count = 4;
			s_cache_property *record_properties = &properties[property_index];
			records[record_index].properties = record_properties;
			record_index++;
			record_capacity--;
			memcpy(&buffers[0x40 * buffer_index], (byte *)&entry->player + 0xc, 0x40);
			*(short *)&record_properties->id = -3;
			properties[property_index].type = 4;
			properties[property_index].statistic_payload = (long)&buffers[0x40 * buffer_index];
			property_index++;
			buffer_index++;
			property_capacity--;
			for (long j = 0; j < 3; j++)
			{
				*(short *)&properties[property_index].id = (short)(j + 2);
				properties[property_index].type = 1;
				properties[property_index].statistic_payload = values[j];
				property_index++;
				property_capacity--;
			}
		}
	}
	if (record_count)
		*record_count = record_index;
	if (property_count)
		*property_count = property_index;
	if (buffer_count)
		*buffer_count = buffer_index;
}

#include <xtl.h>
#include <wchar.h>

// Stores the names and appearances that were read, and marks those players as refreshed.
// @retail 0x80aa0
void player_configuration_cache_store_read_results(s_cache_property_record *records, long count)
{
	long position;
	if (count <= 0) return;
 s_cache_property *const *local_0 = &records->properties;
 long local_2 = count;
 do
	{
		const s_cached_player_identity *local_1 = (const s_cached_player_identity *)((byte const *)local_0 - 0x14);
		if (*(long const *)((byte const *)local_0 - 8) == 0x61 && *(long const *)((byte const *)local_0 - 4) == 4)
		{
			long index = player_configuration_cache_find(local_1, &position);
			if (index != NONE)
			{
				s_cache_property *properties = *local_0;
				long values[3];
				long present = 0;
				long absent = 0;
				if (properties[0].type == 0)
					absent = 1;
				else if (properties[0].type == 4 && properties[0].statistic_payload != 0)
					present = 1;
				for (long j = 0; j < 3; j++)
				{
					if (properties[j + 1].type == 0)
						absent++;
					else if (properties[j + 1].type == 1)
					{
						values[j] = properties[j + 1].statistic_payload;
						present++;
					}
				}
				if (absent + present == 4)
				{
					s_player_configuration_cache_entry *entry = &(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index];
					if (present == 4)
					{
						wchar_t *name = (wchar_t *)((byte *)&entry->player + 0xc);
						wcsncpy(name, (const wchar_t *)properties[0].statistic_payload, 31);
						name[31] = 0;
						memcpy((byte *)&entry->player + 0x4c, values, sizeof(values));
						entry->flags &= ~8;
					}
					unsigned __int64 time = 0;
					GetSystemTimeAsFileTime((FILETIME *)&time);
					*(dword *)entry->last_refresh_time = (dword)(time / 3600000000ULL);
					entry->flags &= ~2;
				}
			}
		}
  local_0 = (s_cache_property *const *)((byte const *)local_0 + 0x18);
	} while (--local_2);
}

bool g_player_configuration_cache_dirty;

struct s_profile_record;
void player_configuration_reset(s_profile_record *record);
long player_configuration_cache_insert(const s_cached_player_identity *identity, long position, const s_cached_player_source *source);

#pragma inline_depth(0)
static __forceinline void player_configuration_cache_mark_updated_met(long arg_0)
{
 player_configuration_cache_mark_met(arg_0);
}
#pragma inline_depth(8)
// Stores the properties of a player, adding it if it is new, and marks it as local or recently met.
// @retail 0x80490
void player_configuration_cache_update_player(const s_cached_player_identity *identity, const s_cached_player_source *source,
	bool local, bool recent)
{
	bool time_changed = false;
	long position = 0;
	long index = player_configuration_cache_find(identity, &position);
	bool changed;
	if (index == NONE)
	{
		index = player_configuration_cache_insert(identity, position, source);
		changed = true;
	}
	else
	{
		s_player_configuration_cache_entry *entry = &(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index];
		s_cached_player_view player;
		player_configuration_build(&player, identity, source, (const s_cached_player_view *)&entry->player);
		changed = memcmp(&entry->player, &player, sizeof(entry->player)) != 0;
		if (changed)
			memcpy(&entry->player, &player, sizeof(entry->player));
		entry->flags &= ~10;
		unsigned __int64 time = 0;
		GetSystemTimeAsFileTime((FILETIME *)&time);
		dword hours = (dword)(time / 3600000000ULL);
		if (hours != *(dword *)entry->last_refresh_time)
			time_changed = true;
		*(dword *)entry->last_refresh_time = hours;
	}
	s_player_configuration_cache_entry *entry = &(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index];
	if (local)
	{
		if (changed)
			entry->flags |= 1;
		entry->flags |= 4;
	}
	else
		entry->flags &= ~4;
	if (recent)
	{
		changed = changed || !(entry->flags & 16);
		entry->flags |= 16;
	}
	player_configuration_cache_mark_updated_met(index);
	if (changed || time_changed)
		g_player_configuration_cache_dirty = true;
}

#pragma inline_depth(0)
// Adds a player of whom only the identifier is known, to be read from the statistics later.
// @retail 0x80330
long __stdcall player_configuration_cache_insert_unknown(const s_cached_player_identity *identity, long position)
{
	s_cached_player_source source;
	player_configuration_reset((s_profile_record *)&source);
	((byte *)&source.colors)[2] = 0;
	((byte *)&source.colors)[3] = 0;
	source.emblem_foreground = 0;
	source.emblem_background = 0;
	((byte *)&source.colors)[0] = 10;
	((byte *)&source.colors)[1] = 10;
	long index = player_configuration_cache_insert(identity, position, &source);
	if (index != NONE)
 {
  s_player_configuration_cache_entry *local_0 = (*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries) + index;
  local_0->flags |= 10;
 }
	return index;
}
#pragma inline_depth(8)

/* inserts a player at the given position of the recent-players cache, evicting the oldest when it is full */
// @retail 0x7fe90
long player_configuration_cache_insert(const s_cached_player_identity *identity, long position, const s_cached_player_source *source)
{
	long removed = NONE;
	if (g_recent_players_file.entry_count == 350)
	{
		removed = g_recent_players_file.oldest_used_index;
		player_configuration_cache_unlink_from_use_order(g_recent_players_file.oldest_used_index);
		player_configuration_cache_unlink_from_met_order(removed);
	}
	long lower = 0;
	long upper = 0;
	bool downward = false;
	if (removed != NONE)
	{
		lower = removed > position ? position : removed;
		upper = removed > position ? removed : position;
		if (removed > position)
			downward = false;
		else if (removed < position)
		{
			downward = true;
			upper--;
			position--;
		}
	}
	else if (position < g_recent_players_file.entry_count)
	{
		lower = position;
		upper = g_recent_players_file.entry_count;
		downward = false;
	}
	if (upper > lower)
	{
		if (downward)
		{
			for (long i = lower + 1; i <= upper; i++)
				(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[i - 1] = (*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[i];
		}
		else
		{
			for (long i = upper - 1; i >= lower; i--)
				(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[i + 1] = (*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[i];
		}
		long change = downward ? -1 : 1;
		for (long i = 0; i < 350; i++)
		{
			s_player_configuration_cache_entry *entry = &(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[i];
			if (entry->previous_other >= lower && entry->previous_other <= upper) entry->previous_other += change;
			if (entry->next_other >= lower && entry->next_other <= upper) entry->next_other += change;
			if (entry->previous >= lower && entry->previous <= upper) entry->previous += change;
			if (entry->next >= lower && entry->next <= upper) entry->next += change;
		}
		if (g_recent_players_file.newest_used_index >= lower && g_recent_players_file.newest_used_index <= upper) g_recent_players_file.newest_used_index += change;
		if (g_recent_players_file.oldest_used_index >= lower && g_recent_players_file.oldest_used_index <= upper) g_recent_players_file.oldest_used_index += change;
		if (g_recent_players_file.newest_met_index >= lower && g_recent_players_file.newest_met_index <= upper) g_recent_players_file.newest_met_index += change;
		if (g_recent_players_file.oldest_met_index >= lower && g_recent_players_file.oldest_met_index <= upper) g_recent_players_file.oldest_met_index += change;
	}
	s_player_configuration_cache_entry *entry = &(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[position];
	entry->next_other = (short)g_recent_players_file.newest_used_index;
	entry->previous_other = NONE;
	entry->next = NONE;
	entry->previous = (short)g_recent_players_file.oldest_met_index;
	entry->flags = 0;
	unsigned __int64 now = 0;
	GetSystemTimeAsFileTime((FILETIME *)&now);
	*(dword *)entry->last_refresh_time = (dword)(now / 3600000000ui64);
	memset(&entry->player, 0, sizeof(entry->player));
	s_cached_player_view *player = (s_cached_player_view *)&entry->player;
	player->identity = *identity;
	memcpy(player->name, source->name, sizeof(player->name));
	player->colors = source->colors;
	player->model = source->model;
	player->emblem_foreground = source->emblem_foreground;
	player->emblem_background = source->emblem_background;
	player->emblem_flags = source->emblem_flags;
	player->highest_level = source->highest_level;
	if (g_recent_players_file.newest_used_index != NONE && g_recent_players_file.newest_used_index != position)
		(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[g_recent_players_file.newest_used_index].previous_other = (short)position;
	g_recent_players_file.newest_used_index = position;
	if (g_recent_players_file.oldest_used_index == NONE) g_recent_players_file.oldest_used_index = position;
	if (g_recent_players_file.oldest_met_index != NONE && g_recent_players_file.oldest_met_index != position)
		(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[g_recent_players_file.oldest_met_index].next = (short)position;
	g_recent_players_file.oldest_met_index = position;
	if (g_recent_players_file.newest_met_index == NONE) g_recent_players_file.newest_met_index = position;
	g_player_configuration_cache_dirty = true;
	if (removed == NONE) g_recent_players_file.entry_count++;
	return position;
}

struct s_network_session_player;

// Stores the properties of a player of the session as a recently met player.
// @retail 0x805d0
void __fastcall player_configuration_cache_record_session_player(s_network_session_player *player)
{
 player_configuration_cache_update_player((const s_cached_player_identity *)player,
  (const s_cached_player_source *)((const byte *)player + 0xa8), false, true);
}

#pragma inline_depth(0)
static __forceinline void player_configuration_cache_mark_shown_used(long arg_0)
{
 player_configuration_cache_mark_used(arg_0);
}
#pragma inline_depth(8)
// Copies the cached player with the given identifier; adds an unknown one so that it gets read.
// @retail 0x80440
void player_configuration_cache_get_player(const s_cached_player_identity *identity, s_recent_player *player)
{
 long position = 0;
 long index = player_configuration_cache_find(identity, &position);
 if (index == NONE)
  index = player_configuration_cache_insert_unknown(identity, position);
 memcpy(player, &(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index].player, sizeof(*player));
 player_configuration_cache_mark_shown_used(index);
}

bool g_player_configuration_cache_save_enabled;
dword g_player_configuration_cache_save_time;
bool player_configuration_cache_save(void);

// Saves a changed cache every ten seconds and marks players not refreshed for about 7 hours as due.
// @retail 0x80390
void player_configuration_cache_update(void)
{
 if (g_player_configuration_cache_dirty && g_player_configuration_cache_save_enabled)
 {
  dword local_0 = GetTickCount();
  if (local_0 - g_player_configuration_cache_save_time > 10000)
  {
   if (player_configuration_cache_save())
    g_player_configuration_cache_dirty = false;
   g_player_configuration_cache_save_time = local_0;
  }
 }
 unsigned __int64 local_1 = 0;
 GetSystemTimeAsFileTime((FILETIME *)&local_1);
 dword local_2 = (dword)(local_1 / 3600000000ULL);
 long local_3 = 0;
 s_player_configuration_cache_entry *local_4 = (*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries);
 if (g_recent_players_file.entry_count > 0)
 {
  do
  {
   if (local_2 - local_4->refresh_baseline_time > 72)
    local_4->flags |= 2;
   local_3++;
   local_4++;
  } while (local_3 < g_recent_players_file.entry_count);
 }
}

s_transport_and_bandwidth_globals g_transport_and_bandwidth_globals;
s_recent_players_file g_recent_players_file;
