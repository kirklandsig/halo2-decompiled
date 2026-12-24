#include "base_definitions.h"
#include "globals.h"
#include "game_variant_validation.h"
#include <string.h>
#include <wchar.h>

// @flags /O2 /Ob1 /Gr

long saved_game_file_allocate_disk_slot(long arg_0, wchar_t const *arg_1);
void __stdcall saved_game_file_remove_from_storage(long arg_0);
void localized_text_copy(long arg_0, long arg_1, word *arg_2);
bool game_variant_validate_or_reset(s_game_variant *arg_0);
bool game_variant_store(s_game_variant *arg_0, long arg_1);

// Creates and saves a named default variant, removing the new file and returning -1 if saving fails.
// @retail 0x212380
long game_variant_create_saved_file(long arg_0, long arg_1, byte *arg_2)
{
    long const *local_0 = &arg_1;
    long local_2 = saved_game_file_allocate_disk_slot(arg_0, (wchar_t const *)arg_2);
    if (local_2 != NONE)
    {
        s_game_variant local_6;
        switch (arg_0)
        {
        case 1:
            variant_defaults_initialize(&local_6, 0);
            break;
        case 2:
            variant_defaults_initialize(&local_6, 3);
            break;
        case 4:
            variant_defaults_initialize(&local_6, 1);
            break;
        case 5:
            variant_defaults_initialize(&local_6, 2);
            break;
        case 7:
            variant_defaults_initialize(&local_6, 4);
            break;
        case 8:
            variant_defaults_initialize(&local_6, 5);
            break;
        case 9:
            variant_defaults_initialize(&local_6, 6);
            break;
        default:
            __assume(0);
        }
        local_6.flags &= 0xfffe;
        game_variant_validate_or_reset(&local_6);
        wcsncpy(local_6.name, (wchar_t const *)arg_2, 0x1f);
        local_6.name[0x1f] = 0;
        if (!game_variant_store(&local_6, local_2))
        {
            saved_game_file_remove_from_storage(local_2);
            local_2 = NONE;
        }
    }
    return local_2;
}
