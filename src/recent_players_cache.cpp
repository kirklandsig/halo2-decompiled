// @flags /O2 /arch:SSE /Gr
/* The cache of the names, appearances and highest levels of up to 350 players who are local, were met recently
   or were asked for by a screen. It is saved in a file and exchanged with the online statistics. The entries
   are sorted by the players' identifiers, and two chains order them by last use and by last meeting. */

#include "transport_and_player_cache.h"

#include "base_definitions.h"
#include "online_y_menu.h"
#include <string.h>
#include <xtl.h>

/* An entry of the cache. previous and next chain the players by when they were met, previous_other and
   next_other by last use, the newest first; -1 ends a chain. The time is in units of six minutes. The flags
   are: 1 a local player with changes to be written to the statistics, 2 due to be read from the statistics, 4
   a local player, 8 only the identifier is known, 0x10 met recently. */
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

/* The first and last entry of a chain, both -1 if it is empty. */
struct s_cache_chain_ends
{
	long first;
	long last;
};

/* Tells whether an identifier belongs to an account that exists only on this console. */
static inline bool xuid_is_offline(unsigned __int64 xuid)
{
	return (xuid >> 48) == 0xfefe;
}

/* Gets the entry at the iterator and moves the iterator to the next player met. Returns false at the end of
   the chain. */
static inline bool player_configuration_cache_iterate(long *iterator, s_player_configuration_cache_entry **entry)
{
	long index = *iterator;
	if (index == NONE)
		return false;
	*entry = &(*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries)[index];
	*iterator = (*entry)->next;
	return true;
}

/* Tells whether the player is a guest: the low two bits of the identifier's flags are the guest number. */
static inline bool player_configuration_is_excluded(s_recent_player const *player)
{
	return (player->cached_profile[0] & 3) != 0;
}

/* Gets the next player met recently who is neither local nor a guest and has an online account and a name.
   iterator starts as g_recent_players_file.newest_met_index and becomes -1 at the end. player may be
   null. */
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

/* One statistic of a player. Type 4 is a string, with its address in statistic_payload, type 1 a number, and
   type 0 says that there is no value. */
struct s_cache_property
{
	long id;
	long type;
	long statistic_payload;
	long unknown0c;
};

/* The statistics of one player. The cache uses records of type 0x61 with four statistics: the name (id -3)
   and three numbers (ids 2 to 4), which are the bytes of s_cached_player_view from colors on. */
struct s_cache_property_record
{
	byte identity[12];
	long type;
	long count;
	s_cache_property *properties;
};

// Lists the players that are due for a refresh as statistics to read. Each takes one record, four properties
// and a buffer of 0x40 bytes for the name; the list ends early when one of the three runs out.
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

// Finds the entry of a player by a binary search. Returns -1 if there is none; position is then the place
// where the entry belongs.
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

// Fills a cached player from its identifier and properties. If the highest level is unknown (0xff),
// the player keeps the previous level when available and 0xff otherwise.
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

// Checks version 8, the entry count, strict identifier order, appearances and identifier flags.
// Each chain must visit every entry once unless both ends are -1, which skips that chain even
// when the cache contains players.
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

// Empties the cache and clears every entry. The local pair for the ends of the chains and the repeated index
// into the entries are written this way to match the original's code.
// @retail 0x7f930
void player_configuration_cache_reset(void)
{
	g_recent_players_file.checksum = 0;
	g_recent_players_file.entry_count = 0;
	g_recent_players_file.format_version = 8;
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

/* Loads the cache from its file. Returns false if the file is missing or has another size, if the checksum is
   wrong or if the cache in it is not sound; the caller then has to reset the cache. */
// @retail 0x7fa40
bool player_configuration_cache_load(void)
{
	bool is_loaded = false;
	s_file_path_record file;
	memset(&file, 0, sizeof(file));
	file.signature = FILE_REFERENCE_SIGNATURE;
	file.location = NONE;
	if ((byte)file.flags & 1)
		file_path_string_cut_last_part(file.path);
	file_path_append_name(file.path, g_player_configuration_cache_path);
	*(byte *)&file.flags |= 1;
	if (file_ref_exists(&file))
	{
		dword file_size = 0;
		if (file_ref_size(&file, &file_size) && file_size == 0x8e4c)
		{
			dword open_error;
			if (file_ref_open(&file, 1, &open_error))
			{
				if (file_ref_read(&file, 0x8e4c, &g_recent_players_file.format_version, true))
				{
					dword computed_checksum = NONE;
					crc32_add_bytes(&computed_checksum, &g_recent_players_file.entry_count, 0x8e44);
					if (computed_checksum == (dword)g_recent_players_file.checksum && player_configuration_cache_is_valid())
						is_loaded = true;
				}
				file_ref_close(&file);
			}
		}
	}
	return is_loaded;
}

/* Starts to write the cache to its file, after waiting for the write before it. The first call opens the
   file. Returns false if the file cannot be opened. */
// @retail 0x7fb50
bool player_configuration_cache_save(void)
{
	bool is_started = false;
	s_file_path_record file;
	file_ref_create(&file, false, g_player_configuration_cache_path);
	if (g_player_configuration_cache_file.handle == INVALID_HANDLE_VALUE)
	{
		async_create_file_blocking((file_reference_data const *)&file, 2, 4, 4, 2, &g_player_configuration_cache_file);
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
		is_started = true;
	}
	return is_started;
}

// Lists the changed local players as statistics to write: the name, which is copied into a buffer of 0x40
// bytes, and the three numbers.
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

// Stores the name and numbers only if all four values are present. A missing value (type 0)
// preserves the old data but still counts as a refresh. An unexpected type or a null string
// pointer for type 4 prevents the refresh.
// @retail 0x80aa0
void player_configuration_cache_store_read_results(s_cache_property_record *records, long count)
{
	long position;
	if (count <= 0) return;
 s_cache_property *const *record_properties = &records->properties;
 long remaining_count = count;
 do
	{
		const s_cached_player_identity *identity = (const s_cached_player_identity *)((byte const *)record_properties - 0x14);
		if (*(long const *)((byte const *)record_properties - 8) == 0x61 && *(long const *)((byte const *)record_properties - 4) == 4)
		{
			long index = player_configuration_cache_find(identity, &position);
			if (index != NONE)
			{
				s_cache_property *properties = *record_properties;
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
  record_properties = (s_cache_property *const *)((byte const *)record_properties + 0x18);
	} while (--remaining_count);
}

bool g_player_configuration_cache_dirty;

struct s_profile_record;
void player_configuration_reset(s_profile_record *record);
long player_configuration_cache_insert(const s_cached_player_identity *identity, long position, const s_cached_player_source *source);

// The wrappers limit inline expansion to match the original's code.
#pragma inline_depth(0)
static __forceinline void player_configuration_cache_mark_updated_met(long index)
{
 player_configuration_cache_mark_met(index);
}
#pragma inline_depth(8)
// Adds or updates the player and queues changed local properties for a statistics write.
// Every update moves the player to the front of the meeting list. A true recent flag marks
// the player as recently met, and false leaves that mark unchanged.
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
// Adds a player of whom only the identifier is known, with a default appearance. The flags make
// player_configuration_cache_build_read_requests ask for the rest.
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
  s_player_configuration_cache_entry *entry = (*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries) + index;
  entry->flags |= 10;
 }
	return index;
}
#pragma inline_depth(8)

/* Inserts a player at the position from player_configuration_cache_find and returns its index. If the cache
   is full, the player not used for the longest time is removed. The entries between the two places move by
   one, and the chains are corrected for it. The new player is the newest in use and the oldest met. */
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
static __forceinline void player_configuration_cache_mark_shown_used(long index)
{
 player_configuration_cache_mark_used(index);
}
#pragma inline_depth(8)
// Copies the cached player with the given identifier. A player who is not in the cache is added, to be read
// from the statistics later.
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

// When saving is enabled, retries a dirty cache only after more than ten seconds since the last attempt.
// Players are due for refresh when the six-minute counter advances by more than 72 (7.2 hours).
// @retail 0x80390
void player_configuration_cache_update(void)
{
 if (g_player_configuration_cache_dirty && g_player_configuration_cache_save_enabled)
 {
  dword tick_count = GetTickCount();
  if (tick_count - g_player_configuration_cache_save_time > 10000)
  {
   if (player_configuration_cache_save())
    g_player_configuration_cache_dirty = false;
   g_player_configuration_cache_save_time = tick_count;
  }
 }
 unsigned __int64 file_time = 0;
 GetSystemTimeAsFileTime((FILETIME *)&file_time);
 dword current_time = (dword)(file_time / 3600000000ULL);
 long index = 0;
 s_player_configuration_cache_entry *entry = (*(s_player_configuration_cache_entry (*)[350])g_recent_players_file.entries);
 if (g_recent_players_file.entry_count > 0)
 {
  do
  {
   if (current_time - entry->refresh_baseline_time > 72)
    entry->flags |= 2;
   index++;
   entry++;
  } while (index < g_recent_players_file.entry_count);
 }
}

s_transport_and_bandwidth_globals g_transport_and_bandwidth_globals;
s_recent_players_file g_recent_players_file;
