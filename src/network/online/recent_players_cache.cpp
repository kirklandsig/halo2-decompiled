// @flags /O2 /arch:SSE /Gr
/* The cache holds names, appearances and highest levels of local players, players met recently and players
   requested by a screen. It is saved in a file and supplies requests to read and write online statistics.
   Two linked lists share the same entries. The use list decides which player to evict. A player goes to
   its front when added to the cache or read by player_configuration_cache_get_player. Updating a player
   who is already cached leaves the use list alone.
   The meeting list orders the recent players shown in the menu. Even entries without the
   met flag have a place in that list, but the menu skips them.
   Start at player_configuration_cache_update_player and player_configuration_cache_get_player near the end.
   The last lines also define the globals of the network transport (transport_and_bandwidth.h), which lie
   right before the cache in the original's memory. */

#include "transport_and_bandwidth.h"
#include "base_definitions.h"
#include <string.h>
#include <xtl.h>
#include <wchar.h>
#include "recent_players_cache.h"
#include "layout_checks.h"
#include "network_session_records.h"
#include "recent_player_records.h"
#include "file_search.h"
#include "player_team_colors.h"
#include "player_configuration_checks.h"
#include "async_file_tasks.h"
#include "files.h"
#include "crc.h"
#include "async.h"
#include "async_write.h"
#include "bit_vector.h"

enum
{
	k_recent_players_file_version = 8,

	k_cache_save_interval_ms = 10000,
	k_player_refresh_interval = 72, // Six-minute units.
	k_unknown_player_level = 0xff,
	k_unknown_player_color = 10,

	k_cache_visited_words = (k_recent_player_limit + k_bit_vector_dword_mask) / k_bit_vector_dword_bits
};

#define k_statistic_text_size (k_cached_player_name_length * (long)sizeof(word))

// Six minutes in FILETIME units of 100 nanoseconds.
#define k_refresh_time_unit 3600000000ULL

// Version and checksum precede the bytes covered by the checksum.
#define k_recent_players_checksum_size ((long)(sizeof(s_recent_players_file) - offsetof(s_recent_players_file, entry_count)))

/* The first and last entry of a chain, both -1 if it is empty. */
struct s_cache_chain_ends
{
	long first;
	long last;
};

// Tells whether an account exists only on this console.
// The high bits of the Xbox Live account ID (XUID) mark offline accounts.
static inline bool xuid_is_offline(unsigned __int64 xuid)
{
	return (xuid >> k_offline_account_mark_shift) == k_offline_account_mark;
}

/* Returns true when it supplies the current entry and advances the iterator along the meeting chain.
   Returns false if the iterator is already NONE. The chain includes local players and entries
   known only by identifier. The caller decides which entries to show. */
static inline bool player_configuration_cache_iterate(long *iterator, s_player_configuration_cache_entry **entry)
{
	long index = *iterator;
	if (index == NONE)
		return false;
	*entry = &RECENT_PLAYER_ENTRIES[index];
	*iterator = (*entry)->next_met;
	return true;
}

// Tells whether the player is a guest of another account. The low two flag bits give the guest number.
static inline bool cached_player_is_guest(s_recent_player const *player)
{
	return (player->xuid_flags & k_user_guest_number_mask) != 0;
}

/* Returns true when it finds the next recently met player who is neither local nor a guest and
   has an online account and a name. Copies the player if player is not null.
   Start iterator at g_recent_players_file.newest_met_index. A match at the last entry
   still returns true and leaves iterator at -1. Returns false when no match remains. */
// @retail 0x805e0
bool player_configuration_cache_next_recent_player(s_recent_player *player, long *iterator)
{
	bool result = false;
	s_player_configuration_cache_entry *entry;
	for (bool more = player_configuration_cache_iterate(iterator, &entry); more;
		more = player_configuration_cache_iterate(iterator, &entry))
	{
		if (!(entry->flags & k_recent_player_local_flag) && (entry->flags & k_recent_player_met_flag) &&
			entry->player.xuid != 0 &&
			!xuid_is_offline(entry->player.xuid) &&
			!cached_player_is_guest(&entry->player) &&
			entry->player.name[0] != 0)
		{
			if (player)
				memcpy(player, &entry->player, sizeof(s_recent_player));
			result = true;
			break;
		}
	}
	return result;
}

// Builds requests to read the online statistics of players due for a refresh.
// buffer_capacity and buffer_count count names. The list stops when there is no room for another
// record, its properties or its name buffer.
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
		s_player_configuration_cache_entry *entry = &RECENT_PLAYER_ENTRIES[i];
		if (entry->flags & k_recent_player_due_flag)
		{
			if (record_capacity <= 0 || property_capacity < k_recent_player_statistic_count || buffer_capacity <= 0)
				break;
			memcpy(records[record_index].identity, &entry->player.identity, sizeof(records[record_index].identity));
			s_cache_property *first_property = &properties[property_index];
			records[record_index].board = k_recent_player_statistics_board;
			records[record_index].count = k_recent_player_statistic_count;
			records[record_index].properties = first_property;
			record_index++;
			record_capacity--;

			// Three consecutive numeric properties follow the name.
			first_property->id = (word)k_recent_player_name_statistic;
			properties[property_index].type = _cache_property_text;
			properties[property_index].value = (long)&buffers[k_statistic_text_size * buffer_index];
			property_index++;
			buffer_index++;
			property_capacity--;
			buffer_capacity--;
			for (long j = 0; j < k_recent_player_number_count; j++)
			{
				properties[property_index].id = (word)(j + k_recent_player_first_number_statistic);
				properties[property_index].type = _cache_property_number;
				properties[property_index].value = 0;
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

// Takes an entry out of the chain that orders the players by their last use.
// @retail 0x7fd10
void player_configuration_cache_unlink_from_use_order(long index)
{
	s_player_configuration_cache_entry *entry = &RECENT_PLAYER_ENTRIES[index];
	if (entry->previous_used != NONE)
		RECENT_PLAYER_ENTRIES[entry->previous_used].next_used = entry->next_used;
	if (entry->next_used != NONE)
		RECENT_PLAYER_ENTRIES[entry->next_used].previous_used = entry->previous_used;
	if (g_recent_players_file.newest_used_index == index)
		g_recent_players_file.newest_used_index = entry->next_used;
	if (g_recent_players_file.oldest_used_index == index)
		g_recent_players_file.oldest_used_index = entry->previous_used;
}

// Takes an entry out of the chain that orders the recent players list.
// @retail 0x7fd80
void player_configuration_cache_unlink_from_met_order(long index)
{
	s_player_configuration_cache_entry *entry = &RECENT_PLAYER_ENTRIES[index];
	if (entry->previous_met != NONE)
		RECENT_PLAYER_ENTRIES[entry->previous_met].next_met = entry->next_met;
	if (entry->next_met != NONE)
		RECENT_PLAYER_ENTRIES[entry->next_met].previous_met = entry->previous_met;
	if (g_recent_players_file.newest_met_index == index)
		g_recent_players_file.newest_met_index = entry->next_met;
	if (g_recent_players_file.oldest_met_index == index)
		g_recent_players_file.oldest_met_index = entry->previous_met;
}

// Finds a player's cache entry by binary search and returns its index or NONE.
// The search compares the whole identity, including the account flags, in memory order.
// If supplied, position receives the matching index or the insertion point.
// @retail 0x7fc80
long __stdcall player_configuration_cache_find(const void *identity, long *position)
{
	long middle = 0;
	long lower = 0;
	long upper = g_recent_players_file.entry_count - 1;
	long result = NONE;
	bool last_candidate = false;
	while (result == NONE && !last_candidate && lower <= upper)
	{
		last_candidate = lower == upper;
		middle = (lower + upper) >> 1;
		long comparison = memcmp(identity, &RECENT_PLAYER_ENTRIES[middle].player.identity, sizeof(s_cached_player_identity));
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

// The cache takes the name, appearance and highest level from s_player_properties.
struct s_cached_player_source
{
	word name[k_cached_player_name_length];
	union
	{
		dword colors;
		byte color_indices[k_appearance_color_count];
	};
	byte model;
	byte emblem_foreground;
	byte emblem_background;
	byte emblem_flags;
	// The rest of s_player_appearance. As a 64-bit field it aligns the record to match the original's code.
	unsigned __int64 unused_appearance_bytes;
	byte unused_properties_before_level[(long)offsetof(s_player_properties, highest_level) -
		(long)offsetof(s_player_properties, appearance) - (long)sizeof(s_player_appearance)];
	byte highest_level;
	byte unused_properties_after_level[(long)sizeof(s_player_properties) -
		(long)offsetof(s_player_properties, highest_level) - (long)sizeof(byte)];
};
CHECK_SIZE(s_cached_player_source, sizeof(s_player_properties));
CHECK_OFFSET(s_cached_player_source, colors, offsetof(s_player_properties, appearance));
CHECK_OFFSET(s_cached_player_source, highest_level, offsetof(s_player_properties, highest_level));

// A player as player_configuration_cache_reset builds it for the empty slots.
struct s_cached_player_record
{
	s_cached_player_identity identity;
	byte source_bytes[sizeof(s_cached_player_source)];
};

// Fills a cached player from its identifier and properties. If the highest level is unknown, the player
// keeps the previous one when there is one.
// @retail 0x7f8b0
void player_configuration_build(s_recent_player *result, const s_cached_player_identity *identity,
	const s_cached_player_source *source, const s_recent_player *previous)
{
	memset(result, 0, sizeof(*result));
	result->identity = *identity;
	memcpy(result->name, source->name, sizeof(result->name));
	result->colors = source->colors;
	result->model = source->model;
	result->emblem_foreground = source->emblem_foreground;
	result->emblem_background = source->emblem_background;
	result->emblem_flags = source->emblem_flags;
	byte level = source->highest_level;
	if (level == k_unknown_player_level && previous)
		result->highest_level_byte = previous->highest_level_byte;
	else
		result->highest_level_byte = level;
}

// Moves an entry to the front of the last used players.
// @retail 0x7fdf0
void player_configuration_cache_mark_used(long index)
{
	if (g_recent_players_file.newest_used_index != index)
	{
		player_configuration_cache_unlink_from_use_order(index);
		if (g_recent_players_file.newest_used_index != NONE)
			RECENT_PLAYER_ENTRIES[g_recent_players_file.newest_used_index].previous_used = (short)index;
		s_player_configuration_cache_entry *entry = &RECENT_PLAYER_ENTRIES[index];
		entry->previous_used = NONE;
		entry->next_used = (short)g_recent_players_file.newest_used_index;
		g_recent_players_file.newest_used_index = index;
	}
}

// Moves an entry to the front of the meeting chain without setting the met flag.
// @retail 0x7fe40
void player_configuration_cache_move_to_front_of_met_list(long index)
{
	if (g_recent_players_file.newest_met_index != index)
	{
		player_configuration_cache_unlink_from_met_order(index);
		if (g_recent_players_file.newest_met_index != NONE)
			RECENT_PLAYER_ENTRIES[g_recent_players_file.newest_met_index].previous_met = (short)index;
		s_player_configuration_cache_entry *entry = &RECENT_PLAYER_ENTRIES[index];
		entry->previous_met = NONE;
		entry->next_met = (short)g_recent_players_file.newest_met_index;
		g_recent_players_file.newest_met_index = index;
	}
}

// Tells whether the cache is sound: its version, the entry count, strict identifier order, appearances
// and identifier flags. Each chain must visit every entry once unless both ends are -1, which skips that
// chain even when the cache contains players.
// @retail 0x80660
bool player_configuration_cache_is_valid(void)
{
	// Check the file header before using the count as an array bound.
	bool valid = true;
	if (g_recent_players_file.format_version != k_recent_players_file_version)
		valid = false;
	if (g_recent_players_file.entry_count < 0 || g_recent_players_file.entry_count > k_recent_player_limit)
		valid = false;

	// Binary search requires distinct, sorted identities. Validate each saved appearance too.
	for (long i = 0; valid && i < g_recent_players_file.entry_count; i++)
	{
		s_player_configuration_cache_entry *entry = &RECENT_PLAYER_ENTRIES[i];
		if (i > 0 && memcmp(&entry[-1].player.identity, &entry->player.identity, sizeof(s_cached_player_identity)) >= 0)
			valid = false;
		if (valid)
		{
			// The cache supplies the colors as one dword and the model as an unsigned byte.
			s_player_appearance appearance;
			memset(&appearance, 0, sizeof(appearance));
			s_recent_player *player = &entry->player;
			*(dword *)appearance.colors = player->colors;
			appearance.model = player->model;
			appearance.emblem_foreground = player->emblem_foreground;
			appearance.emblem_background = player->emblem_background;
			appearance.emblem_flags = player->emblem_flags;
			valid = player_appearance_is_valid(&appearance);
			if (valid)
				valid = !(player->xuid_flags & k_user_guest_number_mask) &&
					player->xuid_flags != k_local_user_signature;
		}
	}

	// Each list has either two valid ends or two empty ends.
	if ((g_recent_players_file.newest_used_index == NONE || g_recent_players_file.oldest_used_index == NONE) &&
		g_recent_players_file.newest_used_index != g_recent_players_file.oldest_used_index)
		valid = false;
	if (g_recent_players_file.newest_used_index != NONE && (g_recent_players_file.newest_used_index < 0 ||
		g_recent_players_file.newest_used_index >= g_recent_players_file.entry_count))
		valid = false;
	if (g_recent_players_file.oldest_used_index != NONE && (g_recent_players_file.oldest_used_index < 0 ||
		g_recent_players_file.oldest_used_index >= g_recent_players_file.entry_count))
		valid = false;
	if ((g_recent_players_file.newest_met_index == NONE || g_recent_players_file.oldest_met_index == NONE) &&
		g_recent_players_file.newest_met_index != g_recent_players_file.oldest_met_index)
		valid = false;
	if (g_recent_players_file.newest_met_index != NONE && (g_recent_players_file.newest_met_index < 0 ||
		g_recent_players_file.newest_met_index >= g_recent_players_file.entry_count))
		valid = false;
	if (g_recent_players_file.oldest_met_index != NONE && (g_recent_players_file.oldest_met_index < 0 ||
		g_recent_players_file.oldest_met_index >= g_recent_players_file.entry_count))
		valid = false;

	// Follow the use list once, rejecting cycles and broken back links.
	if (valid && g_recent_players_file.newest_used_index != NONE)
	{
		dword visited[k_cache_visited_words];
		memset(visited, 0, sizeof(visited));
		long index = g_recent_players_file.newest_used_index;
		for (long j = 0; valid && j < g_recent_players_file.entry_count; j++)
		{
			if (visited[index >> k_bit_vector_dword_shift] & (1 << (index & k_bit_vector_dword_mask)))
				valid = false;
			else
			{
				visited[index >> k_bit_vector_dword_shift] |= 1 << (index & k_bit_vector_dword_mask);
				s_player_configuration_cache_entry *entry = &RECENT_PLAYER_ENTRIES[index];
				if (j == 0)
				{
					if (entry->previous_used != NONE)
						valid = false;
				}
				else if (entry->previous_used < 0 || entry->previous_used >= g_recent_players_file.entry_count)
					valid = false;
				if (j + 1 == g_recent_players_file.entry_count)
				{
					if (entry->next_used != NONE || index != g_recent_players_file.oldest_used_index)
						valid = false;
				}
				else if (entry->next_used < 0 || entry->next_used >= g_recent_players_file.entry_count)
					valid = false;
				else
				{
					long next = entry->next_used;
					if (RECENT_PLAYER_ENTRIES[next].previous_used != index)
						valid = false;
					index = next;
				}
			}
		}
	}

	// Check the meeting list independently. It links the same players in a different order.
	if (valid && g_recent_players_file.newest_met_index != NONE)
	{
		dword visited[k_cache_visited_words];
		memset(visited, 0, sizeof(visited));
		long index = g_recent_players_file.newest_met_index;
		for (long j = 0; valid && j < g_recent_players_file.entry_count; j++)
		{
			if (visited[index >> k_bit_vector_dword_shift] & (1 << (index & k_bit_vector_dword_mask)))
				valid = false;
			else
			{
				visited[index >> k_bit_vector_dword_shift] |= 1 << (index & k_bit_vector_dword_mask);
				s_player_configuration_cache_entry *entry = &RECENT_PLAYER_ENTRIES[index];
				if (j == 0)
				{
					if (entry->previous_met != NONE)
						valid = false;
				}
				else if (entry->previous_met < 0 || entry->previous_met >= g_recent_players_file.entry_count)
					valid = false;
				if (j + 1 == g_recent_players_file.entry_count)
				{
					if (entry->next_met != NONE || index != g_recent_players_file.oldest_met_index)
						valid = false;
				}
				else if (entry->next_met < 0 || entry->next_met >= g_recent_players_file.entry_count)
					valid = false;
				else
				{
					long next = entry->next_met;
					if (RECENT_PLAYER_ENTRIES[next].previous_met != index)
						valid = false;
					index = next;
				}
			}
		}
	}
	return valid;
}

// Empties both chains and resets every slot to the default player properties, including an unknown level.
// The local pair for the ends of the chains and the repeated index into the entries are written this way
// to match the original's code.
// @retail 0x7f930
void player_configuration_cache_reset(void)
{
	g_recent_players_file.checksum = 0;
	g_recent_players_file.entry_count = 0;
	g_recent_players_file.format_version = k_recent_players_file_version;
	s_cache_chain_ends empty;
	memset(&empty, NONE, sizeof(empty));
	g_recent_players_file.oldest_used_index = empty.last;
	g_recent_players_file.newest_used_index = empty.first;
	g_recent_players_file.newest_met_index = empty.first;
	g_recent_players_file.oldest_met_index = empty.last;
	for (long index = 0; index < k_recent_player_limit; index++)
	{
		s_cached_player_record record;
		memset(&record.identity, 0, sizeof(record.identity));
		player_configuration_reset((s_player_properties *)record.source_bytes);
		player_configuration_build(&RECENT_PLAYER_ENTRIES[index].player, &record.identity,
			(const s_cached_player_source *)record.source_bytes, NULL);
		RECENT_PLAYER_ENTRIES[index].previous_met = RECENT_PLAYER_ENTRIES[index].previous_used = NONE;
		RECENT_PLAYER_ENTRIES[index].next_met = RECENT_PLAYER_ENTRIES[index].next_used = NONE;
		RECENT_PLAYER_ENTRIES[index].flags = 0;
		RECENT_PLAYER_ENTRIES[index].last_refresh_time = 0;
	}
}

char const g_player_configuration_cache_path[] = "z:\\player_configuration_cache.dat";
bool g_player_configuration_cache_write_done = true;
s_file_handle g_player_configuration_cache_file = { INVALID_HANDLE_VALUE };

/* Loads the cache from its file and returns true if it passes validation.
   Returns false if the file is missing, has the wrong size or contains a bad checksum or invalid cache.
   The caller must reset the cache on failure. */
// @retail 0x7fa40
bool player_configuration_cache_load(void)
{
	bool is_loaded = false;
	s_file_location file;
	memset(&file, 0, sizeof(file));
	file.signature = FILE_REFERENCE_SIGNATURE;
	file.location = NONE;
	// This path starts empty. The file reference still goes through the usual path append steps.
	if (file.low_flags & _file_reference_flag_is_file)
		file_path_string_cut_last_part(file.path);
	file_path_append_name(file.path, g_player_configuration_cache_path);
	file.low_flags |= (long)_file_reference_flag_is_file;
	if (file_ref_exists(&file))
	{
		dword file_size = 0;
		if (file_ref_size(&file, &file_size) && file_size == sizeof(s_recent_players_file))
		{
			dword open_error;
			if (file_ref_open(&file, _file_open_flag_read, &open_error))
			{
				if (file_ref_read(&file, (long)sizeof(s_recent_players_file), &g_recent_players_file.format_version,
					true))
				{
					dword computed_checksum = NONE;
					crc32_add_bytes(&computed_checksum, &g_recent_players_file.entry_count,
						k_recent_players_checksum_size);
					if (computed_checksum == (dword)g_recent_players_file.checksum &&
						player_configuration_cache_is_valid())
						is_loaded = true;
				}
				file_ref_close(&file);
			}
		}
	}
	return is_loaded;
}

/* Queues the whole cache for writing to its file and returns true once queued. Opens and truncates the
   file on first use and waits for the resize or previous write before queuing the next write.
   The worker reads the cache itself until the write finishes. */
// @retail 0x7fb50
bool player_configuration_cache_save(void)
{
	bool is_started = false;
	s_file_location file;
	file_ref_create(&file, false, g_player_configuration_cache_path);
	if (g_player_configuration_cache_file.handle == INVALID_HANDLE_VALUE)
	{
		async_create_file_blocking(&file, _async_file_access_write,
			_async_file_open_or_create_with_directories,
			_async_file_flag_sequential_access,
			_async_category_map_tags, &g_player_configuration_cache_file);
		g_player_configuration_cache_write_done = true;
		if (g_player_configuration_cache_file.handle != INVALID_HANDLE_VALUE)
			async_resize_queue_task(g_player_configuration_cache_file, 0, _async_category_map_tags,
				k_async_priority_waited_for, NULL, &g_player_configuration_cache_write_done);
	}
	if (g_player_configuration_cache_file.handle != INVALID_HANDLE_VALUE)
	{
		g_recent_players_file.checksum = NONE;
		crc32_add_bytes((dword *)&g_recent_players_file.checksum, &g_recent_players_file.entry_count,
			k_recent_players_checksum_size);
		g_recent_players_file.format_version = k_recent_players_file_version;
		async_wait_until_done(&g_player_configuration_cache_write_done, false);
		async_write_queue_task_no_flush(g_player_configuration_cache_file, &g_recent_players_file.format_version,
			(long)sizeof(s_recent_players_file), 0, _async_category_map_tags, k_async_priority_waited_for,
			NULL,
			&g_player_configuration_cache_write_done);
		is_started = true;
	}
	return is_started;
}

// Builds requests to write the online statistics of players marked as changed by a local update.
// Each request gets a copy of the player's name and the numbers holding the colors, model and emblem,
// and highest level. The mark stays set here. player_configuration_cache_finish_write in
// player_configuration_cache_written.cpp clears it after a successful write.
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
		if (RECENT_PLAYER_ENTRIES[i].flags & k_recent_player_changed_flag)
		{
			if (record_capacity <= 0 || property_capacity < k_recent_player_statistic_count)
				break;
			s_player_configuration_cache_entry *entry = &RECENT_PLAYER_ENTRIES[i];
			long packed_appearance_and_level[k_recent_player_number_count];
			memcpy(packed_appearance_and_level, &entry->player.colors, sizeof(packed_appearance_and_level));
			memcpy(records[record_index].identity, &entry->player.identity, sizeof(records[record_index].identity));
			records[record_index].board = k_recent_player_statistics_board;
			records[record_index].count = k_recent_player_statistic_count;
			s_cache_property *record_properties = &properties[property_index];
			records[record_index].properties = record_properties;
			record_index++;
			record_capacity--;

			// The write owns a copy of the name while the request is pending.
			memcpy(&buffers[k_statistic_text_size * buffer_index], entry->player.name, k_statistic_text_size);
			record_properties->id = (word)k_recent_player_name_statistic;
			properties[property_index].type = _cache_property_text;
			properties[property_index].value = (long)&buffers[k_statistic_text_size * buffer_index];
			property_index++;
			buffer_index++;
			property_capacity--;
			for (long j = 0; j < k_recent_player_number_count; j++)
			{
				properties[property_index].id = (word)(j + k_recent_player_first_number_statistic);
				properties[property_index].type = _cache_property_number;
				properties[property_index].value = packed_appearance_and_level[j];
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

// Recover the statistics record from the address of its properties pointer.
#define CACHE_PROPERTY_RECORD_OF(field) \
	((s_cache_property_record const *)((byte const *)(field) - (long)offsetof(s_cache_property_record, properties)))

// Updates cached players from the statistics that the online service returned. Stores the name and numbers
// only if all four values are present. A missing value preserves the old data but still counts as a
// refresh. An unexpected type or a name without an address prevents the refresh. The walk goes from
// one properties pointer to the next to match the original's code.
// @retail 0x80aa0
void player_configuration_cache_store_read_results(s_cache_property_record *records, long count)
{
	long position;
	if (count <= 0)
		return;
	s_cache_property *const *record_properties = &records->properties;
	long remaining_count = count;
	do
	{
		byte const *identity = CACHE_PROPERTY_RECORD_OF(record_properties)->identity;
		if (CACHE_PROPERTY_RECORD_OF(record_properties)->board == k_recent_player_statistics_board &&
			CACHE_PROPERTY_RECORD_OF(record_properties)->count == k_recent_player_statistic_count)
		{
			long index = player_configuration_cache_find(identity, &position);
			if (index != NONE)
			{
				// Count explicit absences separately from malformed properties.
				s_cache_property *properties = *record_properties;
				long packed_appearance_and_level[k_recent_player_number_count];
				long present = 0;
				long absent = 0;
				if (properties[0].type == _cache_property_none)
					absent = 1;
				else if (properties[0].type == _cache_property_text && properties[0].value != 0)
					present = 1;
				for (long j = 0; j < k_recent_player_number_count; j++)
				{
					if (properties[j + 1].type == _cache_property_none)
						absent++;
					else if (properties[j + 1].type == _cache_property_number)
					{
						packed_appearance_and_level[j] = properties[j + 1].value;
						present++;
					}
				}

				// Missing values still count toward a refresh. Only a complete reply replaces the cached data.
				if (absent + present == k_recent_player_statistic_count)
				{
					s_player_configuration_cache_entry *entry = &RECENT_PLAYER_ENTRIES[index];
					if (present == k_recent_player_statistic_count)
					{
						wchar_t *name = (wchar_t *)entry->player.name;
						wcsncpy(name, (const wchar_t *)properties[0].value, k_cached_player_name_length - 1);
						name[k_cached_player_name_length - 1] = 0;
						memcpy(&entry->player.colors, packed_appearance_and_level, sizeof(packed_appearance_and_level));
						entry->flags &= ~k_recent_player_unknown_flag;
					}
					unsigned __int64 file_time = 0;
					GetSystemTimeAsFileTime((FILETIME *)&file_time);
					entry->last_refresh_time = (dword)(file_time / k_refresh_time_unit);
					entry->flags &= ~k_recent_player_due_flag;
				}
			}
		}
		record_properties =
			(s_cache_property *const *)((byte const *)record_properties + (long)sizeof(s_cache_property_record));
	}
	while (--remaining_count);
}

bool g_player_configuration_cache_dirty;

long player_configuration_cache_insert(const s_cached_player_identity *identity, long position,
	const s_cached_player_source *source);

// Moves the updated player to the front of the meeting chain without changing the met flag.
// The wrappers limit inline expansion to match the original's code.
#pragma inline_depth(0)
static __forceinline void player_configuration_cache_move_updated_player_to_front_of_met_list(long index)
{
	player_configuration_cache_move_to_front_of_met_list(index);
}
#pragma inline_depth(8)

// Adds or updates the player and marks changed local properties for a later statistics write.
// Every update moves the player to the front of the meeting list. A true recent flag marks
// the player as recently met, and false leaves that mark unchanged.
// A new player, changed player data, a new meeting mark or a changed refresh time marks the cache for
// saving. Changing only the local flag or the order of the list does not.
// @retail 0x80490
void player_configuration_cache_update_player(const s_cached_player_identity *identity,
	const s_cached_player_source *source,
	bool local, bool recent)
{
	bool refresh_time_changed = false;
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
		s_player_configuration_cache_entry *entry = &RECENT_PLAYER_ENTRIES[index];
		s_recent_player player;
		player_configuration_build(&player, identity, source, &entry->player);
		changed = memcmp(&entry->player, &player, sizeof(entry->player)) != 0;
		if (changed)
			memcpy(&entry->player, &player, sizeof(entry->player));
		entry->flags &= ~(k_recent_player_due_flag | k_recent_player_unknown_flag);
		unsigned __int64 file_time = 0;
		GetSystemTimeAsFileTime((FILETIME *)&file_time);
		dword six_minute_ticks = (dword)(file_time / k_refresh_time_unit);
		if (six_minute_ticks != entry->last_refresh_time)
			refresh_time_changed = true;
		entry->last_refresh_time = six_minute_ticks;
	}
	s_player_configuration_cache_entry *entry = &RECENT_PLAYER_ENTRIES[index];
	if (local)
	{
		if (changed)
			entry->flags |= k_recent_player_changed_flag;
		entry->flags |= k_recent_player_local_flag;
	}
	else
		entry->flags &= ~k_recent_player_local_flag;
	if (recent)
	{
		changed = changed || !(entry->flags & k_recent_player_met_flag);
		entry->flags |= k_recent_player_met_flag;
	}
	player_configuration_cache_move_updated_player_to_front_of_met_list(index);
	if (changed || refresh_time_changed)
		g_player_configuration_cache_dirty = true;
}

#pragma inline_depth(0)
// Inserts a player known only by identifier and returns the new entry's index. position is the insertion
// point from player_configuration_cache_find. The player gets a default appearance, and the flags make
// player_configuration_cache_build_read_requests ask for the rest.
// @retail 0x80330
long __stdcall player_configuration_cache_insert_unknown(const s_cached_player_identity *identity, long position)
{
	s_cached_player_source source;
	player_configuration_reset((s_player_properties *)&source);
	source.color_indices[2] = 0;
	source.color_indices[3] = 0;
	source.emblem_foreground = 0;
	source.emblem_background = 0;
	source.color_indices[0] = k_unknown_player_color;
	source.color_indices[1] = k_unknown_player_color;
	long index = player_configuration_cache_insert(identity, position, &source);
	if (index != NONE)
	{
		s_player_configuration_cache_entry *entry = RECENT_PLAYER_ENTRIES + index;
		entry->flags |= k_recent_player_due_flag | k_recent_player_unknown_flag;
	}
	return index;
}
#pragma inline_depth(8)

/* Inserts a player at the position from player_configuration_cache_find and returns its index. If the cache
   is full, the player not used for the longest time is removed. The entries between the two places move by
   one, and the chains are corrected for it. The new player goes to the front of the use list and the end
   of the meeting list. The met flag starts clear. */
// @retail 0x7fe90
long player_configuration_cache_insert(const s_cached_player_identity *identity, long position,
	const s_cached_player_source *source)
{
	// Evict the least recently used player from both lists when the cache is full.
	long removed_index = NONE;
	if (g_recent_players_file.entry_count == k_recent_player_limit)
	{
		// An empty use list passes validation even here. Unlink then reads entry -1, as in the original.
		removed_index = g_recent_players_file.oldest_used_index;
		player_configuration_cache_unlink_from_use_order(g_recent_players_file.oldest_used_index);
		player_configuration_cache_unlink_from_met_order(removed_index);
	}

	// Removing an earlier entry moves the insertion point down by one.
	long lower = 0;
	long upper = 0;
	bool shift_to_lower_indices = false;
	if (removed_index != NONE)
	{
		lower = removed_index > position ? position : removed_index;
		upper = removed_index > position ? removed_index : position;
		if (removed_index > position)
			shift_to_lower_indices = false;
		else if (removed_index < position)
		{
			shift_to_lower_indices = true;
			upper--;
			position--;
		}
	}
	else if (position < g_recent_players_file.entry_count)
	{
		lower = position;
		upper = g_recent_players_file.entry_count;
		shift_to_lower_indices = false;
	}

	// Start at the free slot so overlapping copies preserve unread entries.
	if (upper > lower)
	{
		if (shift_to_lower_indices)
		{
			for (long i = lower + 1; i <= upper; i++)
				RECENT_PLAYER_ENTRIES[i - 1] = RECENT_PLAYER_ENTRIES[i];
		}
		else
		{
			for (long i = upper - 1; i >= lower; i--)
				RECENT_PLAYER_ENTRIES[i + 1] = RECENT_PLAYER_ENTRIES[i];
		}

		// Adjust all links into the shifted range, including the four list ends.
		long index_change = shift_to_lower_indices ? -1 : 1;
		for (long i = 0; i < k_recent_player_limit; i++)
		{
			s_player_configuration_cache_entry *entry = &RECENT_PLAYER_ENTRIES[i];
			if (entry->previous_used >= lower && entry->previous_used <= upper)
				entry->previous_used += index_change;
			if (entry->next_used >= lower && entry->next_used <= upper)
				entry->next_used += index_change;
			if (entry->previous_met >= lower && entry->previous_met <= upper)
				entry->previous_met += index_change;
			if (entry->next_met >= lower && entry->next_met <= upper)
				entry->next_met += index_change;
		}
		if (g_recent_players_file.newest_used_index >= lower && g_recent_players_file.newest_used_index <= upper)
			g_recent_players_file.newest_used_index += index_change;
		if (g_recent_players_file.oldest_used_index >= lower && g_recent_players_file.oldest_used_index <= upper)
			g_recent_players_file.oldest_used_index += index_change;
		if (g_recent_players_file.newest_met_index >= lower && g_recent_players_file.newest_met_index <= upper)
			g_recent_players_file.newest_met_index += index_change;
		if (g_recent_players_file.oldest_met_index >= lower && g_recent_players_file.oldest_met_index <= upper)
			g_recent_players_file.oldest_met_index += index_change;
	}

	// Fill the open slot from the supplied player properties.
	s_player_configuration_cache_entry *entry = &RECENT_PLAYER_ENTRIES[position];
	entry->next_used = (short)g_recent_players_file.newest_used_index;
	entry->previous_used = NONE;
	entry->next_met = NONE;
	entry->previous_met = (short)g_recent_players_file.oldest_met_index;
	entry->flags = 0;
	unsigned __int64 now = 0;
	GetSystemTimeAsFileTime((FILETIME *)&now);
	entry->last_refresh_time = (dword)(now / k_refresh_time_unit);
	memset(&entry->player, 0, sizeof(entry->player));
	s_recent_player *player = &entry->player;
	player->identity = *identity;
	memcpy(player->name, source->name, sizeof(player->name));
	player->colors = source->colors;
	player->model = source->model;
	player->emblem_foreground = source->emblem_foreground;
	player->emblem_background = source->emblem_background;
	player->emblem_flags = source->emblem_flags;
	player->highest_level_byte = source->highest_level;

	// Insert at the head of the use chain and tail of the meeting chain. An update moves the player
	// to the head of the meeting chain even when it leaves the met flag clear.
	if (g_recent_players_file.newest_used_index != NONE && g_recent_players_file.newest_used_index != position)
		RECENT_PLAYER_ENTRIES[g_recent_players_file.newest_used_index].previous_used = (short)position;
	g_recent_players_file.newest_used_index = position;
	if (g_recent_players_file.oldest_used_index == NONE)
		g_recent_players_file.oldest_used_index = position;
	if (g_recent_players_file.oldest_met_index != NONE && g_recent_players_file.oldest_met_index != position)
		RECENT_PLAYER_ENTRIES[g_recent_players_file.oldest_met_index].next_met = (short)position;
	g_recent_players_file.oldest_met_index = position;
	if (g_recent_players_file.newest_met_index == NONE)
		g_recent_players_file.newest_met_index = position;
	g_player_configuration_cache_dirty = true;
	if (removed_index == NONE)
		g_recent_players_file.entry_count++;
	return position;
}

// Stores the properties of a player of the session as a recently met player.
// @retail 0x805d0
void __fastcall player_configuration_cache_record_session_player(s_network_session_player *player)
{
	// The identity spans user_id and user_flags. The assigned properties follow the session layout.
	player_configuration_cache_update_player((const s_cached_player_identity *)&player->user_id,
		(const s_cached_player_source *)&player->assigned_properties, false, true);
}

// Moves the displayed entry to the front of the use list with the same inlining limit as for meetings.
#pragma inline_depth(0)
static __forceinline void player_configuration_cache_mark_shown_used(long index)
{
	player_configuration_cache_mark_used(index);
}
#pragma inline_depth(8)

// Copies the cached player with the given identifier and marks the entry most recently used.
// A player who is not in the cache is added, to be read from the statistics later.
// @retail 0x80440
void player_configuration_cache_get_player(const s_cached_player_identity *identity, s_recent_player *player)
{
	long position = 0;
	long index = player_configuration_cache_find(identity, &position);
	if (index == NONE)
		index = player_configuration_cache_insert_unknown(identity, position);
	memcpy(player, &RECENT_PLAYER_ENTRIES[index].player, sizeof(*player));
	player_configuration_cache_mark_shown_used(index);
}

bool g_player_configuration_cache_save_enabled;
dword g_player_configuration_cache_save_time;

// Queues a save if the cache is marked for saving and marks players whose details need a refresh.
// Saving must be enabled and more than ten seconds must pass since the last attempt.
// A queued write clears the mark. A statistics reply can change player details without setting it.
// Players are due for refresh when the six-minute counter advances by more than 72 (7.2 hours).
// @retail 0x80390
void player_configuration_cache_update(void)
{
	if (g_player_configuration_cache_dirty && g_player_configuration_cache_save_enabled)
	{
		dword tick_count = GetTickCount();
		if (tick_count - g_player_configuration_cache_save_time > k_cache_save_interval_ms)
		{
			if (player_configuration_cache_save())
				g_player_configuration_cache_dirty = false;
			g_player_configuration_cache_save_time = tick_count;
		}
	}

	// Mark stale entries for the next statistics request, even when disk saves are off.
	unsigned __int64 file_time = 0;
	GetSystemTimeAsFileTime((FILETIME *)&file_time);
	dword six_minute_ticks = (dword)(file_time / k_refresh_time_unit);
	long index = 0;
	s_player_configuration_cache_entry *entry = RECENT_PLAYER_ENTRIES;
	if (g_recent_players_file.entry_count > 0)
	{
		do
		{
			if (six_minute_ticks - entry->last_refresh_time > k_player_refresh_interval)
				entry->flags |= k_recent_player_due_flag;
			index++;
			entry++;
		}
		while (index < g_recent_players_file.entry_count);
	}
}

// The transport's globals, not part of the cache. They lie right before it in the original's memory.
s_transport_and_bandwidth_globals g_transport_and_bandwidth_globals;
s_recent_players_file g_recent_players_file;
