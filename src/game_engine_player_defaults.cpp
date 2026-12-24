#include "base_definitions.h"
#include "multiplayer_mode_classes.h"
#include "globals.h"

// @flags /O2 /Gr

// @retail 0x24dd50
real c_game_engine::v41(long)
{
	return 1.0f;
}

struct s_game_engine_string_block
{
	byte field_00[0x1c];
	long string_list_index;
};

struct s_game_engine_strings_view
{
	long field_00;
	s_game_engine_string_block *multiplayer_globals;
};

void localized_text_copy(long tag_index, long string_handle, word *buffer);

// @retail 0x24ddf0
void c_game_engine::v50(long buffer)
{
	s_tag_header_globals *view = g_globals_tag;
	if (view && view->index != NONE)
	{
		s_game_engine_strings_view *tag = (s_game_engine_strings_view *)g_tag_instances[view->index & 0xffff].data;
		long value = tag->multiplayer_globals->string_list_index;
		if (value != NONE)
			localized_text_copy(value, 0x8000102, (word *)buffer);
	}
}
