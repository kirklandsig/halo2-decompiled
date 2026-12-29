// Tests that the game loads a level only if its data goes into the memory that the level asks for. The data is one block at
// the beginning of that memory and can have a second one at its end. The start of the file gives the sizes. The first block
// has the list of the level's tags. If it names a scenario, the game needs both the scenario and the common settings.
// Before reading the first block, port_level_blocks_fit checks its original size against the available memory.
// A first block of 0xfffffff0 bytes is too large. Only the second block can count as empty when rounding the
// read up to a whole disk sector wraps the size to zero. That happens at 0xfffffff0 bytes. At 0xf0000000
// bytes the size does not wrap, so the second block must fit in the remaining memory.

#include "../../../src/maps/map_tags_and_load_progress.cpp"
#include "made_level.h"

static void port_test(void)
{
	make_level();
	limit_check(loads() && player_told == 0, "a level that fits is loaded");
	made_start.trailing_tag_size = LEVEL_ROOM / 2;
	limit_check(loads() && player_told == 0, "so is one with a second block at the end of its memory");

	made_start.trailing_tag_size = LEVEL_ROOM - sizeof(made_data);
	limit_check(loads() && player_told == 0, "and one whose two blocks fill the memory to the last byte");
	made_start.trailing_tag_size = 0xfffffff0;
	limit_check(loads() && player_told == 0, "and one whose second block has a size that the game reads as none");
	made_start.trailing_tag_size = 0;

	limit_check(is_refused_with(made_start.tag_data_size, LEVEL_ROOM + 1), "one with more data than memory is refused");
	limit_check(is_refused_with(made_start.tag_data_size, sizeof(s_cache_tags_header) - 1),
		"so is one without the list of its tags");
	limit_check(is_refused_with(made_start.trailing_tag_size, LEVEL_ROOM - sizeof(made_data) + 1),
		"so is one whose two blocks lie over each other");
	limit_check(is_refused_with(made_start.tag_data_size, 0xfffffff0) &&
		is_refused_with(made_start.trailing_tag_size, 0xf0000000),
		"and one with a size of almost 4 GB");
	limit_check(is_refused_with(made_start.tag_memory_size, 0) && is_refused_with(made_start.tag_memory_size, 0x80000000),
		"and one that asks for no memory or for less than none");
	limit_check(is_refused_with(made_data.head.instance_count, 1000000),
		"a tag list that extends past available memory is refused");
	limit_check(is_refused_with(made_data.tags[VEHICLE_TAG].address, 0),
		"so is a vehicle without a place, which the game reads at once");
	limit_check(is_refused_with(made_data.head.scenario_index, MADE_TAGS),
		"a scenario that the list does not have is refused");
	limit_check(is_refused_with(made_data.tags[GLOBALS_TAG].address, 0), "so are common settings without a place");
	limit_check(loads() && player_told == 0, "the level without these is loaded");
}
