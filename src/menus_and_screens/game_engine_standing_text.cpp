// @flags /O2 /Gr
/* The text for a place in the standings of a multiplayer game, as the results after a game show it. */

#include "base_definitions.h"
#include "tag_links.h"
#include "game_variant_validation.h"
#include "game_engine_standing_text.h"
#include "localized_string_tables.h"

// Gets the localized text for a place in the standings. The string handles run from first place at index 0
// to sixteenth at index 15. Other indices use handle zero, which means no string.
// Without the multiplayer globals tag or its string list, the buffer stays as it is.
// @retail 0x159050
void game_engine_get_standing_text(long index, word *buffer)
{
	long place_handle = 0;
	// Taking the address keeps the output pointer on the stack.
	word *const *buffer_reference = &buffer;
	long const place_handles[k_variant_player_limit] =
	{
		0x0c0000ec, 0x0c0000ed, 0x0c0000ee, 0x0c0000ef,
		0x0c0000f0, 0x0c0000f1, 0x0c0000f2, 0x0c0000f3,
		0x0c0000f4, 0x0d0000f5, 0x0d0000f6, 0x0d0000f7,
		0x0d0000f8, 0x0d0000f9, 0x0d0000fa, 0x0d0000fb
	};

	if (index >= 0 && index < k_variant_player_limit)
	{
		place_handle = place_handles[index];
	}
	if (g_globals_tag && g_globals_tag->multiplayer_globals_tag_index != NONE)
	{
		s_multiplayer_globals *labels = (s_multiplayer_globals *)g_tag_instances[
			g_globals_tag->multiplayer_globals_tag_index & k_tag_index_mask].bytes;
		long string_list_index = labels->universal->string_list_tag_index;

		if (string_list_index != NONE)
		{
			localized_text_copy(string_list_index, place_handle, *buffer_reference);
		}
	}
}
