// @flags /O2 /Ob1 /Gr
/* Creates a saved game variant file on the hard disk with the defaults of its game type. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "game_variant_validation.h"
#include <wchar.h>
#include "game_variant_creation.h"
#include "saved_game_catalog.h"

enum { k_new_variant_flags_mask = (word)~k_variant_header_flag_mask };

// Reserves a file on the hard disk, saves the defaults for a playable game type and returns the file index.
// The name must be a wide string. A failed reservation or save returns NONE. If saving fails, the game
// also requests removal of the reserved file.
// @retail 0x212380
long game_variant_create_saved_file(long saved_type, long controller_index, byte *variant_name)
{
	// The address of the unused controller index is taken to match the original's code.
	// The file goes on the hard disk.
	long const *controller_index_reference = &controller_index;
	long file_index = saved_game_file_allocate_disk_slot(saved_type, (wchar_t const *)variant_name);
	if (file_index != NONE)
	{
		s_game_variant variant;
		// Saved files and the defaults table number game types differently.
		switch (saved_type)
		{
		case _saved_game_type_slayer:
			variant_defaults_initialize(&variant, _variant_defaults_slayer);
			break;
		case _saved_game_type_king_of_the_hill:
			variant_defaults_initialize(&variant, _variant_defaults_king_of_the_hill);
			break;
		case _saved_game_type_oddball:
			variant_defaults_initialize(&variant, _variant_defaults_oddball);
			break;
		case _saved_game_type_juggernaut:
			variant_defaults_initialize(&variant, _variant_defaults_juggernaut);
			break;
		case _saved_game_type_capture_the_flag:
			variant_defaults_initialize(&variant, _variant_defaults_capture_the_flag);
			break;
		case _saved_game_type_assault:
			variant_defaults_initialize(&variant, _variant_defaults_assault);
			break;
		case _saved_game_type_territories:
			variant_defaults_initialize(&variant, _variant_defaults_territories);
			break;
		default:
			__assume(0);
		}

		// A new variant starts with bit 0 of its flags clear. What the bit marks is unknown.
		variant.flags &= k_new_variant_flags_mask;
		game_variant_validate_or_reset(&variant);
		wcsncpy(variant.name, (wchar_t const *)variant_name, k_variant_name_limit);
		variant.name[k_variant_name_limit] = 0;
		if (!game_variant_store(&variant, file_index))
		{
			saved_game_file_remove_from_storage(file_index);
			file_index = NONE;
		}
	}
	return file_index;
}
