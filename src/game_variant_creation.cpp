// @flags /O2 /Ob1 /Gr
/* Creating a saved game variant for the menus, with the defaults of its game type. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "globals.h"
#include "game_variant_validation.h"
#include <string.h>
#include <wchar.h>
#include "game_variant_creation.h"
#include "saved_game_catalog.h"
#include "localized_string_tables.h"

// Creates a file on the hard disk for a variant with this name and the defaults of its game type, and returns
// the index of the file. If the variant cannot be saved, the file is removed again and the result is -1. The
// controller index is not used.
// @retail 0x212380
long game_variant_create_saved_file(long saved_type, long controller_index, byte *variant_name)
{
    long const *controller_index_reference = &controller_index;
    long file_index = saved_game_file_allocate_disk_slot(saved_type, (wchar_t const *)variant_name);
    if (file_index != NONE)
    {
        s_game_variant variant;
        /* Convert the saved file type (e_saved_game_type) to the index used by variant_defaults_initialize.
           For example, King of the Hill is file type 2 but uses defaults index 3. */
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
        variant.flags &= 0xfffe;
        game_variant_validate_or_reset(&variant);
        wcsncpy(variant.name, (wchar_t const *)variant_name, 0x1f);
        variant.name[0x1f] = 0;
        if (!game_variant_store(&variant, file_index))
        {
            saved_game_file_remove_from_storage(file_index);
            file_index = NONE;
        }
    }
    return file_index;
}
