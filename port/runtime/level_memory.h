/* port/runtime/level_memory.h: the memory that a level's data was read into, for
   the two files that look through the data (level_data.cpp, level_parts.cpp).
   They leave out what the game has no room for and what is not there. */

#ifndef PORT_LEVEL_MEMORY_H
#define PORT_LEVEL_MEMORY_H

#include "base_definitions.h"
#include "cache_file_reads.h"
#include "cache_tag_instances.h"
#include "level_limits.h"
#include "map_tags_and_load_progress.h"

static char const k_damaged_words[] = "this level's data is damaged or was made for another version of the game, so the "
	"level cannot be played. Get the level again";
static char const k_not_there_note[] = "this level names data that is not there: the game goes on without it";

/* Shortens a list to what a table has room for. A number below zero becomes zero. */
static void level_shorten(long *count, long limit, char const *note)
{
	if (*count > limit)
	{
		port_game_note(note);
		*count = limit;
	}
	else if (*count < 0)
		*count = 0;
}

/* The memory that a level's data was read into, and the list of its tags there. */
struct s_level_memory
{
	dword start;
	dword size;
	s_cache_tag_instance *instances;
	long instance_count;

	/* Returns true if this many records of this size lie in the memory, all of them. An empty list fits at any address. */
	bool has(void const *records, long count, dword record_size) const
	{
		dword offset = (dword)records - start;

		return !count || (count > 0 && offset <= size && (dword)count <= (size - offset) / record_size);
	}

	/* Empties a list that does not lie in the memory. */
	template <typename t_record>
	void list_keep_inside(t_record const *records, long *count) const
	{
		if (!has(records, *count, sizeof(*records)))
		{
			port_game_note(k_not_there_note);
			*count = 0;
		}
	}

	/* Shortens a list to what a table has room for, and empties one that does not lie in the memory. */
	template <typename t_record>
	void list_fit(t_record const *records, long *count, long limit, char const *note) const
	{
		level_shorten(count, limit, note);
		list_keep_inside(records, count);
	}

	/* Returns this record, or the empty one if it does not lie in the memory. */
	template <typename t_record>
	t_record *record_or_empty(t_record *record, t_record *empty) const
	{
		if (has(record, 1, sizeof(*record)))
			return record;
		port_game_note(k_not_there_note);
		return empty;
	}

	/* Returns the data of a tag. One that lies outside the memory gets the empty record in its place. */
	template <typename t_record>
	t_record *tag_data_or_empty(s_cache_tag_instance *tag, t_record *empty) const
	{
		t_record *data = record_or_empty((t_record *)tag->address, empty);

		tag->address = data;
		return data;
	}

	/* Returns the data of the tag with this index, or NULL if the tag is not of this group or its data is not in the memory. */
	template <typename t_record>
	t_record *data_find(long tag_index, long group_tag) const
	{
		s_cache_tag_instance *tag = find(tag_index, group_tag);

		return tag && has(tag->address, 1, sizeof(t_record)) ? (t_record *)tag->address : NULL;
	}

	/* Returns true if the index selects a slot in the list. The game uses the low half as a signed number.
	   The slot can be empty. */
	bool has_tag(long tag_index) const
	{
		return (short)tag_index >= 0 && (short)tag_index < instance_count;
	}

	/* Returns the tag in the selected slot if the slot is occupied and the group matches, or NULL.
	   The high half of the index is ignored. */
	s_cache_tag_instance *find(long tag_index, long group_tag) const
	{
		s_cache_tag_instance *tag = tag_index != NONE && has_tag(tag_index) ? &instances[(short)tag_index] : NULL;

		return tag && tag->group_tag == group_tag && tag->datum_index != NONE ? tag : NULL;
	}
};

/* Returns the size of the second block of a level's data, or 0 if the game reads none. The game rounds the size up to
   whole sectors. A size in the last sector below 4 GB wraps around to 0 there, so nothing is read. */
static inline dword second_block_size(s_cache_header const *header)
{
	dword size = header->trailing_tag_size;

	return (size + k_cache_file_sector_size - 1) & ~(dword)(k_cache_file_sector_size - 1) ? size : 0;
}

#endif /* PORT_LEVEL_MEMORY_H */
