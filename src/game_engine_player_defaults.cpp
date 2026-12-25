// @flags /O2 /Gr
/* Two of the rules that hold in every multiplayer game type that does not replace them: the speed of a player
   and the label of the score column on the scoreboard. */

#include "base_definitions.h"
#include "multiplayer_mode_classes.h"
#include "globals.h"
#include "localized_string_tables.h"

// The speed factor of a player: 1 is the normal speed.
// @retail 0x24dd50
real c_game_engine::get_player_speed_multiplier(long)
{
	return 1.0f;
}

/* the part of the multiplayer globals that has their string list */
struct s_game_engine_string_block
{
	byte field_00[0x1c];
	long string_list_index;
};

/* the multiplayer globals tag */
struct s_game_engine_strings_view
{
	long field_00;
	s_game_engine_string_block *multiplayer_globals;
};

// Treats buffer as the address of the score column label to fill in. If the multiplayer globals tag
// or its string list is missing, the text stays unchanged.
// @retail 0x24ddf0
void c_game_engine::format_score_column_label(long buffer)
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
