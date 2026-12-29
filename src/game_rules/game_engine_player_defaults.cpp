// @flags /O2 /Gr
/* Two of the rules that hold in every multiplayer game type that does not replace them: the speed of a player
   and the label of the score column on the scoreboard. */

#include "base_definitions.h"
#include "multiplayer_mode_classes.h"
#include "game_variant_validation.h"
#include "localized_string_tables.h"
#include "game_engine_scoreboard.h"

// Returns the multiplier for normal player speed. Game modes can override it.
// @retail 0x24dd50
real c_game_engine::get_player_speed_multiplier(long player_index)
{
	return 1.0f;
}

// Copies the score column label from the multiplayer globals into the buffer.
// The game mode interface passes the wide character buffer as a long.
// A missing string list leaves the label alone. A missing entry in a loaded list clears it.
// @retail 0x24ddf0
void c_game_engine::format_score_column_label(long buffer_address)
{
	s_tag_header_globals *globals = g_globals_tag;
	if (globals && globals->multiplayer_globals_tag_index != NONE)
	{
		s_multiplayer_globals *tag = (s_multiplayer_globals *)g_tag_instances[globals->multiplayer_globals_tag_index & k_tag_index_mask].bytes;
		long string_list_index = tag->universal->string_list_tag_index;
		if (string_list_index != NONE)
			localized_text_copy(string_list_index, k_scoreboard_score_label, (word *)buffer_address);
	}
}
