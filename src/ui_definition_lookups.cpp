// @flags /O1 /Oi /Gr
/* Lookups in the user interface globals tag: the text of a screen's subtitle, and the range of player levels
   that a level falls in. */

#include "base_definitions.h"
#include "string_handles.h"
#include "window_channels.h"
#include "ui_definition.h"
#include "ui_definition_lookups.h"
#include "localized_string_tables.h"

/* Each subtitle type maps to a handle in the subtitle string list. The handles in the table below stay numbers,
   because only the strings in the map files tell what they say. */
struct s_subtitle_string
{
	long type;
	long string_handle;
};

enum
{
	_ui_subtitle_none = 0,
	k_ui_subtitle_count = 23
};

/* Copies the text of one subtitle type into a buffer of 256 UTF-16 code units. The types run from 0 through 22,
   and type 0 looks up handle 0. A missing handle gives empty text. An out-of-range type, missing UI globals,
   a missing string list or an unloaded language table leaves the buffer unchanged. */
// @retail 0x1496f6
void ui_definition_get_subtitle_text(long subtitle_type, word *buffer)
{
	s_ui_globals_definition *ui_definition = ui_definition_get();
	s_subtitle_string strings[k_ui_subtitle_count] =
	{
		{ _ui_subtitle_none, _string_id_none },
		{ 1, 0xf0006ce },
		{ 2, 0x110006cf },
		{ 3, 0x100006d0 },
		{ 4, 0x130006d1 },
		{ 5, 0x110006d2 },
		{ 6, 0xe0006d3 },
		{ 7, 0x180006d4 },
		{ 8, 0x90006d5 },
		{ 9, 0x80006d6 },
		{ 10, 0x1a0006d7 },
		{ 11, 0x180006d8 },
		{ 12, 0x80006d9 },
		{ 13, 0x80006da },
		{ 14, 0x230006db },
		{ 15, 0x250006dc },
		{ 16, 0x240006dd },
		{ 17, 0x1c0006de },
		{ 18, 0x230006df },
		{ 19, 0x1c0006e0 },
		{ 20, 0x1c0006e1 },
		{ 21, 0x180006e2 },
		{ 22, 0x40006e3 }
	};

	if (subtitle_type >= _ui_subtitle_none && subtitle_type < k_ui_subtitle_count && ui_definition &&
		ui_definition->subtitle_string_list_index != NONE)
	{
		localized_text_copy(ui_definition->subtitle_string_list_index, strings[subtitle_type].string_handle, buffer);
	}
}

/* Finds the first range that holds a player level, both ends included, or NONE. The index of the range picks
   the level's icon. */
// @retail 0x149ead
long ui_definition_find_range(long player_level)
{
	long result = NONE;
	s_ui_globals_definition *ui_definition = ui_definition_get();

	if (ui_definition)
	{
		for (long index = 0; index < ui_definition->range_count; index++)
		{
			s_ui_globals_definition::s_user_interface_globals_range *range = &ui_definition->ranges[index];

			if ((player_level < range->lower ? range->lower :
				(player_level > range->upper ? range->upper : player_level)) == player_level)
			{
				result = index;
				break;
			}
		}
	}
	return result;
}
