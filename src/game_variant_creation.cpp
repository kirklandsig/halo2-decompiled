// @flags /O2 /Ob1 /Gr
/* Creating a saved game variant for the menus, with the defaults of its game type. */

#include "base_definitions.h"
#include "globals.h"
#include "game_variant_validation.h"
#include <string.h>
#include <wchar.h>

long saved_game_file_allocate_disk_slot(long type, wchar_t const *display_name);
void __stdcall saved_game_file_remove_from_storage(long file_index);
void localized_text_copy(long tag_index, long string_handle, word *buffer);
bool game_variant_validate_or_reset(s_game_variant *variant);
bool game_variant_store(s_game_variant *variant, long file_index);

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
        /* From the type of the file (e_saved_game_type) to the type of the defaults, which has other numbers:
           slayer, king of the hill, oddball, juggernaut, capture the flag, assault and territories. */
        switch (saved_type)
        {
        case 1:
            variant_defaults_initialize(&variant, 0);
            break;
        case 2:
            variant_defaults_initialize(&variant, 3);
            break;
        case 4:
            variant_defaults_initialize(&variant, 1);
            break;
        case 5:
            variant_defaults_initialize(&variant, 2);
            break;
        case 7:
            variant_defaults_initialize(&variant, 4);
            break;
        case 8:
            variant_defaults_initialize(&variant, 5);
            break;
        case 9:
            variant_defaults_initialize(&variant, 6);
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
